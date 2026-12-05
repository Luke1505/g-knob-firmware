#include "ha.h"
#include "defaults.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_attr.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_websocket_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"

#define NAMESPACE    "gknob_ha"
#define RX_MAX       (256 * 1024)
#define URL_LEN      128
#define ENTITIES_LEN (HA_MAX * HA_ID_LEN)

static const char *TAG = "ha";
static SemaphoreHandle_t lock;
static esp_websocket_client_handle_t client;
static EXT_RAM_BSS_ATTR ha_model_t model;
static bool auto_devices, send_discover;
static int discover_id, unsubscribe_id;
static char token[HA_TOKEN_MAX + 1];
static char ws_url[160];
static char *rx;
static size_t rx_len;
static bool configured, send_auth, send_subscribe, ready, bad_token;
static int next_id = 1;

static void load_stored(char *url, size_t url_len, char *entities, size_t ent_len, char *tok, size_t tok_len)
{
    url[0] = entities[0] = tok[0] = '\0';
    nvs_handle_t h;
    if (nvs_open(NAMESPACE, NVS_READONLY, &h) != ESP_OK) return;
    size_t n = url_len;
    if (nvs_get_str(h, "url", url, &n) != ESP_OK) url[0] = '\0';
    n = ent_len;
    if (nvs_get_str(h, "entities", entities, &n) != ESP_OK) entities[0] = '\0';
    n = tok_len;
    if (nvs_get_str(h, "token", tok, &n) != ESP_OK) tok[0] = '\0';
    nvs_close(h);
}

static void load(char *url, size_t url_len, char *entities, size_t ent_len, char *tok, size_t tok_len)
{
    load_stored(url, url_len, entities, ent_len, tok, tok_len);
    // eingebautes Token nur zur eingebauten Adresse, nie an eine auf der Webseite geaenderte
    if (!url[0] || strcmp(url, SECRET_HA_URL) == 0) use_default(tok, tok_len, SECRET_HA_TOKEN);
    use_default(url, url_len, SECRET_HA_URL);
    use_default(entities, ent_len, SECRET_HA_ENTITIES);
}

void ha_read_config(char *url, size_t url_len, char *entities, size_t entities_len, bool *has_token)
{
    char *tok = calloc(1, HA_TOKEN_MAX + 1);
    if (!tok) { url[0] = entities[0] = '\0'; *has_token = false; return; }
    load(url, url_len, entities, entities_len, tok, HA_TOKEN_MAX + 1);
    *has_token = tok[0] != '\0';
    free(tok);
}

const char *ha_save_config(const char *url, const char *new_token, const char *entities)
{
    char clean[URL_LEN];
    if (!ha_valid_url(url) || strlen(url) >= sizeof(clean)) return "Adresse muss so aussehen: https://name.beispiel.de";
    strcpy(clean, url);
    if (clean[strlen(clean) - 1] == '/') clean[strlen(clean) - 1] = '\0';
    static EXT_RAM_BSS_ATTR ha_model_t parsed; // nur der Webserver-Task ruft das auf
    if (ha_parse_entities(entities, &parsed) < 0) return "Geräteliste ungültig (höchstens 12, z. B. light.wohnzimmer).";
    if (new_token[0] && !ha_valid_token(new_token)) return "Token ungültig.";

    char old_url[URL_LEN], old_entities[8];
    bool has_token;
    ha_read_config(old_url, sizeof(old_url), old_entities, sizeof(old_entities), &has_token);
    if (!new_token[0] && (!has_token || strcmp(old_url, clean) != 0)) {
        return "Bitte das Token eingeben (nötig bei neuer Adresse).";
    }

    static EXT_RAM_BSS_ATTR char list[ENTITIES_LEN];
    list[0] = '\0';
    for (int i = 0; i < parsed.count; i++) {
        if (i) strlcat(list, " ", sizeof(list));
        strlcat(list, parsed.e[i].id, sizeof(list));
    }
    if (strlen(list) > 3900) return "Geräteliste zu lang. Feld leer lassen, dann sucht der Knob selbst.";
    nvs_handle_t h;
    if (nvs_open(NAMESPACE, NVS_READWRITE, &h) != ESP_OK) return "Speichern fehlgeschlagen.";
    esp_err_t err = nvs_set_str(h, "url", clean);
    if (err == ESP_OK) err = nvs_set_str(h, "entities", list);
    if (err == ESP_OK && new_token[0]) err = nvs_set_str(h, "token", new_token);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK ? NULL : "Speichern fehlgeschlagen.";
}

static void handle_message(const char *text, size_t len)
{
    cJSON *j = cJSON_ParseWithLength(text, len);
    const cJSON *type = cJSON_GetObjectItem(j, "type");
    if (cJSON_IsString(type)) {
        const char *t = type->valuestring;
        xSemaphoreTake(lock, portMAX_DELAY);
        if (!strcmp(t, "auth_required")) {
            send_auth = true;
        } else if (!strcmp(t, "auth_ok")) {
            if (auto_devices) send_discover = true;
            else send_subscribe = true;
        } else if (!strcmp(t, "auth_invalid")) {
            bad_token = true;
        } else if (!strcmp(t, "event")) {
            const cJSON *event = cJSON_GetObjectItem(j, "event");
            const cJSON *id = cJSON_GetObjectItem(j, "id");
            if (discover_id && cJSON_IsNumber(id) && id->valueint == discover_id) {
                const cJSON *result = cJSON_GetObjectItem(event, "result");
                if (cJSON_IsString(result)) {
                    ha_apply_discovery(&model, result->valuestring);
                    ESP_LOGI(TAG, "%d Geraete gefunden", model.count);
                    unsubscribe_id = discover_id;
                    discover_id = 0;
                    if (model.count) send_subscribe = true;
                    else ready = true;
                }
            } else if (!cJSON_GetObjectItem(event, "result")) {
                ha_apply_event(&model, event);
                ready = true;
            }
        } else if (!strcmp(t, "result") && cJSON_IsFalse(cJSON_GetObjectItem(j, "success"))) {
            ESP_LOGW(TAG, "Befehl abgelehnt");
        }
        xSemaphoreGive(lock);
    }
    cJSON_Delete(j);
}

static void on_ws(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    const esp_websocket_event_data_t *e = data;
    if (id == WEBSOCKET_EVENT_CONNECTED || id == WEBSOCKET_EVENT_DISCONNECTED) {
        xSemaphoreTake(lock, portMAX_DELAY);
        ready = send_auth = send_subscribe = send_discover = false;
        discover_id = unsubscribe_id = 0;
        next_id = 1;
        xSemaphoreGive(lock);
        rx_len = 0;
    } else if (id == WEBSOCKET_EVENT_DATA && (e->op_code == 0x1 || e->op_code == 0x0)) {
        if (e->op_code == 0x1 && e->payload_offset == 0) rx_len = 0;
        if (rx_len + e->data_len > RX_MAX) {
            ESP_LOGW(TAG, "Nachricht zu gross, verworfen");
            rx_len = RX_MAX + 1;
        }
        if (rx_len <= RX_MAX && rx_len + e->data_len <= RX_MAX) {
            memcpy(rx + rx_len, e->data_ptr, e->data_len);
            rx_len += e->data_len;
        }
        if (e->fin && e->payload_offset + e->data_len >= e->payload_len) {
            if (rx_len && rx_len <= RX_MAX) handle_message(rx, rx_len);
            rx_len = 0;
        }
    }
}

void ha_init(void)
{
    lock = xSemaphoreCreateMutex();
    char url[URL_LEN];
    static EXT_RAM_BSS_ATTR char entities[ENTITIES_LEN];
    load(url, sizeof(url), entities, sizeof(entities), token, sizeof(token));
    if (ha_parse_entities(entities, &model) < 0) memset(&model, 0, sizeof(model));
    auto_devices = model.count == 0; // ohne eigene Liste: alle steuerbaren Geraete holen
    rx = heap_caps_malloc(RX_MAX, MALLOC_CAP_SPIRAM);
    configured = lock && rx && token[0] && ha_ws_url(url, ws_url, sizeof(ws_url));
}

static void send_text(char *s)
{
    if (!s) return;
    if (client && esp_websocket_client_is_connected(client)) {
        esp_websocket_client_send_text(client, s, strlen(s), pdMS_TO_TICKS(1000));
    }
    free(s);
}

void ha_poll(bool network_up)
{
    if (!configured) return;
    if (!client) {
        if (!network_up || bad_token) return;
        const esp_websocket_client_config_t cfg = {
            .uri = ws_url,
            .crt_bundle_attach = esp_crt_bundle_attach,
            .buffer_size = 4096,
            .task_stack = 8192,
            .reconnect_timeout_ms = 10000,
            .network_timeout_ms = 10000,
        };
        client = esp_websocket_client_init(&cfg);
        if (!client) return;
        esp_websocket_register_events(client, WEBSOCKET_EVENT_ANY, on_ws, NULL);
        esp_websocket_client_start(client);
        return;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    bool auth = send_auth, discover = send_discover, stop = bad_token;
    int unsub = unsubscribe_id;
    bool sub = send_subscribe && !unsub; // erst die Suche abbestellen, naechster Durchlauf abonniert
    send_auth = send_discover = false;
    if (sub) send_subscribe = false;
    unsubscribe_id = 0;
    int id = sub || discover || unsub ? next_id++ : 0;
    if (discover) discover_id = id;
    xSemaphoreGive(lock);

    if (stop) { // nicht weiter probieren, sonst sperrt Home Assistant die Adresse
        ESP_LOGE(TAG, "Token abgelehnt");
        esp_websocket_client_stop(client);
        esp_websocket_client_destroy(client);
        client = NULL;
    } else if (auth) {
        cJSON *j = cJSON_CreateObject();
        cJSON_AddStringToObject(j, "type", "auth");
        cJSON_AddStringToObject(j, "access_token", token);
        send_text(cJSON_PrintUnformatted(j));
        cJSON_Delete(j);
    } else if (discover) {
        send_text(ha_cmd_discover(id));
    } else if (unsub) {
        send_text(ha_cmd_unsubscribe(unsub, id));
    } else if (sub) {
        xSemaphoreTake(lock, portMAX_DELAY);
        char *s = ha_cmd_subscribe(&model, id);
        xSemaphoreGive(lock);
        send_text(s);
    }
}

ha_status_t ha_status(void)
{
    if (!configured) return HA_NOT_CONFIGURED;
    if (bad_token) return HA_BAD_TOKEN;
    return ready ? HA_READY : HA_CONNECTING;
}

void ha_snapshot(ha_model_t *out)
{
    if (!lock) { memset(out, 0, sizeof(*out)); return; }
    xSemaphoreTake(lock, portMAX_DELAY);
    *out = model;
    xSemaphoreGive(lock);
}

int ha_device_count(void)
{
    return configured ? model.count : 0;
}

static void command(int index, bool set, float value)
{
    if (ha_status() != HA_READY || index < 0 || index >= model.count) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    char *s = set ? ha_cmd_set(&model.e[index], value, next_id) : ha_cmd_toggle(&model.e[index], next_id);
    if (s) next_id++;
    xSemaphoreGive(lock);
    send_text(s);
}

void ha_toggle(int index)
{
    command(index, false, 0);
}

void ha_set(int index, float value)
{
    command(index, true, value);
}
