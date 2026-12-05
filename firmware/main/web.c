// Einrichtungsseite und OTA-Upload. HTTP ohne TLS, nur fuers eigene Netz.
#include "web.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ble_media.h"
#include "esp_heap_caps.h"
#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_check.h"
#include "esp_http_server.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "form.h"
#include "ha.h"
#include "net.h"
#include "origin.h"
#include "pc.h"
#include "ui.h"

#define CHUNK          4096
#define MAX_TIMEOUTS   6
#define DESC_OFFSET    (sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t))
#define HEADER_BYTES   (DESC_OFFSET + sizeof(esp_app_desc_t))

static const char *TAG = "web";
static const char PAGE_HEAD[] =
    "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'>"
    "<title>G-Knob</title><body style='font-family:sans-serif;max-width:24em;margin:auto;padding:1em'><h1>G-Knob</h1>";
static const char PAGE_WIFI[] =
    "<h2>WLAN einrichten</h2><form id=w>"
    "<p>Name<br><input name=ssid maxlength=32 required>"
    "<p>Passwort<br><input name=pass type=password maxlength=63>"
    "<p><button>Speichern und neu starten</button></form><p id=wm></p>"
    "<script>w.onsubmit=e=>{e.preventDefault();fetch('/wifi',{method:'POST',headers:{'X-Gknob-Update':'1',"
    "'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(new FormData(w))})"
    ".then(r=>r.text()).then(t=>wm.textContent=t).catch(x=>wm.textContent=x)}</script>";
static const char PAGE_UPDATE[] =
    "<h2>Update</h2><p><input id=f type=file accept=.bin>"
    "<p><button onclick=\"s.textContent='lade hoch...';fetch('/update',{method:'POST',headers:{'X-Gknob-Update':'1'},body:f.files[0]})"
    ".then(r=>r.text()).then(t=>s.textContent=t).catch(e=>s.textContent=e)\">Hochladen</button><p id=s></p>";

static const char PAGE_HA_FORM[] =
    "<p>Token<br><input name=token type=password autocomplete=off>"
    "<p><button>Speichern und neu starten</button></form><p id=m></p>"
    "<script>h.onsubmit=e=>{e.preventDefault();fetch('/ha',{method:'POST',headers:{'X-Gknob-Update':'1',"
    "'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(new FormData(h))})"
    ".then(r=>r.text()).then(t=>m.textContent=t).catch(x=>m.textContent=x)}</script>";

// Adresse und Geraeteliste sind vor dem Speichern auf harmlose Zeichen geprueft. Das Token wird nie ausgegeben.
// Ein leerer Teil wuerde die Antwort beenden, deshalb nie leer senden.
static void chunk(httpd_req_t *r, const char *s)
{
    if (s[0]) httpd_resp_sendstr_chunk(r, s);
}

static void send_ha_section(httpd_req_t *r)
{
    char url[128];
    char *entities = malloc(HA_MAX * HA_ID_LEN);
    if (!entities) return;
    bool has_token;
    ha_read_config(url, sizeof(url), entities, HA_MAX * HA_ID_LEN, &has_token);
    httpd_resp_sendstr_chunk(r, "<h2>Home Assistant</h2><form id=h><p>Adresse<br><input name=url size=32 placeholder='https://...' value='");
    chunk(r, url);
    httpd_resp_sendstr_chunk(r, "'><p>Ger&auml;te: leer lassen = alle automatisch (sonst eine ID pro Zeile)<br><textarea name=entities rows=8 cols=32 placeholder='light.wohnzimmer'>");
    for (char *p = entities; *p; p++) if (*p == ' ') *p = '\n';
    chunk(r, entities);
    httpd_resp_sendstr_chunk(r, has_token ? "</textarea><p>Token ist gespeichert (leer lassen zum Behalten)."
                                          : "</textarea><p>Token: in Home Assistant auf dein Profil, Reiter Sicherheit, &bdquo;Langlebige Zugriffstoken&ldquo;, "
                                          "erstellen, kopieren, unten einf&uuml;gen.");
    httpd_resp_sendstr_chunk(r, PAGE_HA_FORM);
    free(entities);
}

static void restart_now(void *arg)
{
    esp_restart();
}

static void restart_soon(void)
{
    static esp_timer_handle_t t;
    const esp_timer_create_args_t args = { .callback = restart_now, .name = "restart" };
    if (!t) ESP_ERROR_CHECK(esp_timer_create(&args, &t));
    esp_timer_start_once(t, 1500000);
}

static esp_err_t reply(httpd_req_t *r, const char *status, const char *text)
{
    httpd_resp_set_status(r, status);
    httpd_resp_set_type(r, "text/plain; charset=utf-8");
    return httpd_resp_sendstr(r, text);
}

static esp_err_t get_root(httpd_req_t *r)
{
    net_status_t n;
    net_get_status(&n);
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    httpd_resp_sendstr_chunk(r, PAGE_HEAD);
    if (n.ap_active) httpd_resp_sendstr_chunk(r, PAGE_WIFI);
    send_ha_section(r);
    httpd_resp_sendstr_chunk(r, PAGE_UPDATE);
    return httpd_resp_sendstr_chunk(r, NULL);
}

// Kein Passwort. Abgewehrt werden nur fremde Webseiten im Browser: der eigene Header erzwingt
// bei ihnen eine CORS-Vorabfrage, die der Knob nicht beantwortet, und der Host muss die eigene IP sein.
static bool from_page_at(httpd_req_t *r, const char *ip)
{
    char flag[4] = "", host[32] = "";
    return httpd_req_get_hdr_value_str(r, "X-Gknob-Update", flag, sizeof(flag)) == ESP_OK &&
           httpd_req_get_hdr_value_str(r, "Host", host, sizeof(host)) == ESP_OK && host_is_self(host, ip);
}

static bool from_own_page_or_tool(httpd_req_t *r)
{
    net_status_t n;
    net_get_status(&n);
    return from_page_at(r, n.ip);
}

#define SETUP_IP "192.168.4.1" // Adresse des Knobs im Einrichtungs-WLAN

static esp_err_t post_wifi(httpd_req_t *r)
{
    net_status_t n;
    net_get_status(&n);
    if (!n.ap_active) return reply(r, "403 Forbidden", "Nur im Einrichtungs-WLAN.");
    if (!from_page_at(r, SETUP_IP)) {
        reply(r, "403 Forbidden", "Bitte die Seite unter http://" SETUP_IP " verwenden.");
        return ESP_FAIL;
    }

    char body[400];
    if (r->content_len == 0 || r->content_len >= sizeof(body)) return reply(r, "400 Bad Request", "Ungültig.");
    size_t got = 0;
    while (got < r->content_len) {
        int len = httpd_req_recv(r, body + got, r->content_len - got);
        if (len <= 0) return ESP_FAIL;
        got += len;
    }
    body[got] = '\0';

    char ssid[33], pass[64];
    if (!form_get(body, "ssid", ssid, sizeof(ssid)) || !form_get(body, "pass", pass, sizeof(pass)) ||
        !ssid[0] || (pass[0] && strlen(pass) < 8)) {
        return reply(r, "400 Bad Request", "Name oder Passwort ungültig (Passwort: 8 bis 63 Zeichen).");
    }
    if (net_save_credentials(ssid, pass) != ESP_OK) return reply(r, "500 Internal Server Error", "Speichern fehlgeschlagen.");
    restart_soon();
    return reply(r, "200 OK", "Gespeichert. Der Knob startet neu.");
}

static int receive(httpd_req_t *r, char *buf, size_t len)
{
    for (int timeouts = 0; timeouts < MAX_TIMEOUTS; timeouts++) {
        int got = httpd_req_recv(r, buf, len);
        if (got != HTTPD_SOCK_ERR_TIMEOUT) return got;
    }
    return -1;
}

// Liest das Image, prueft den Kopf vor dem ersten Schreiben und aktiviert es nur, wenn alles stimmt.
static const char *install(httpd_req_t *r, char *buf)
{
    const esp_partition_t *target = esp_ota_get_next_update_partition(NULL);
    size_t left = r->content_len;
    if (!target || left < HEADER_BYTES || left > target->size) return "Dateigröße passt nicht.";

    size_t have = 0;
    while (have < HEADER_BYTES) {
        int got = receive(r, buf + have, (left < CHUNK ? left : CHUNK) - have);
        if (got <= 0) return "Übertragung abgebrochen.";
        have += got;
    }
    esp_app_desc_t desc;
    memcpy(&desc, buf + DESC_OFFSET, sizeof(desc));
    if ((uint8_t)buf[0] != ESP_IMAGE_HEADER_MAGIC || desc.magic_word != ESP_APP_DESC_MAGIC_WORD ||
        strncmp(desc.project_name, esp_app_get_description()->project_name, sizeof(desc.project_name)) != 0) {
        return "Das ist keine G-Knob-Firmware.";
    }

    esp_ota_handle_t ota;
    if (esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, &ota) != ESP_OK) return "Update gerade nicht möglich.";
    while (true) {
        if (esp_ota_write(ota, buf, have) != ESP_OK) break;
        left -= have;
        if (left == 0) {
            if (esp_ota_end(ota) != ESP_OK) return "Image ist beschädigt.";
            if (esp_ota_set_boot_partition(target) != ESP_OK) return "Aktivieren fehlgeschlagen.";
            return NULL;
        }
        int got = receive(r, buf, left < CHUNK ? left : CHUNK);
        if (got <= 0) break;
        have = got;
    }
    esp_ota_abort(ota);
    return "Übertragung oder Schreiben abgebrochen.";
}

static esp_err_t post_update(httpd_req_t *r)
{
    if (!from_own_page_or_tool(r)) {
        reply(r, "403 Forbidden", "Anfrage abgelehnt (Header oder Adresse passen nicht).");
        return ESP_FAIL; // Verbindung schliessen, Rest nicht lesen
    }
    char *buf = malloc(CHUNK);
    if (!buf) return reply(r, "500 Internal Server Error", "Zu wenig Speicher.");
    const char *error = install(r, buf);
    free(buf);
    if (error) {
        ESP_LOGW(TAG, "Update abgelehnt: %s", error);
        reply(r, "400 Bad Request", error);
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "Update geschrieben, Neustart");
    restart_soon();
    return reply(r, "200 OK", "Update geschrieben. Der Knob startet neu.");
}

static esp_err_t post_ha(httpd_req_t *r)
{
    if (!from_own_page_or_tool(r)) {
        reply(r, "403 Forbidden", "Anfrage abgelehnt (Header oder Adresse passen nicht).");
        return ESP_FAIL;
    }
    const size_t max = 8192;
    if (r->content_len == 0 || r->content_len >= max) return reply(r, "400 Bad Request", "Eingabe zu lang.");
    char *buf = calloc(1, max + 128 + HA_TOKEN_MAX + 2 + HA_MAX * HA_ID_LEN);
    if (!buf) return reply(r, "500 Internal Server Error", "Zu wenig Speicher.");
    char *url = buf + max, *token = url + 128, *entities = token + HA_TOKEN_MAX + 2;
    size_t got = 0;
    while (got < r->content_len) {
        int len = httpd_req_recv(r, buf + got, r->content_len - got);
        if (len <= 0) { free(buf); return ESP_FAIL; }
        got += len;
    }
    const char *error = "Felder fehlen oder sind zu lang.";
    if (form_get(buf, "url", url, 128) && form_get(buf, "token", token, HA_TOKEN_MAX + 2) &&
        form_get(buf, "entities", entities, HA_MAX * HA_ID_LEN)) {
        error = ha_save_config(url, token, entities);
    }
    memset(buf, 0, max + 128 + HA_TOKEN_MAX + 2); // Token nicht im Speicher liegen lassen
    free(buf);
    if (error) return reply(r, "400 Bad Request", error);
    restart_soon();
    return reply(r, "200 OK", "Gespeichert. Der Knob startet neu.");
}

static esp_err_t post_pc(httpd_req_t *r)
{
    if (!from_own_page_or_tool(r)) {
        reply(r, "403 Forbidden", "abgelehnt");
        return ESP_FAIL;
    }
    char body[600];
    if (r->content_len == 0 || r->content_len >= sizeof(body)) return reply(r, "400 Bad Request", "zu lang");
    size_t got = 0;
    while (got < r->content_len) {
        int len = httpd_req_recv(r, body + got, r->content_len - got);
        if (len <= 0) return ESP_FAIL;
        got += len;
    }
    body[got] = '\0';
    pc_info_t info = { .volume = -1 };
    char value[200];
    if (form_get(body, "title", value, sizeof(value))) ha_copy_text(value, info.title, sizeof(info.title));
    if (form_get(body, "artist", value, sizeof(value))) ha_copy_text(value, info.artist, sizeof(info.artist));
    if (form_get(body, "state", value, sizeof(value))) info.playing = strcmp(value, "Playing") == 0;
    if (form_get(body, "mic", value, sizeof(value))) info.mic_muted = strcmp(value, "1") == 0;
    if (form_get(body, "vol", value, sizeof(value))) {
        int v = atoi(value);
        info.volume = v < 0 ? -1 : v > 150 ? 150 : v;
    }
    pc_set(&info);
    return reply(r, "200 OK", pc_take_mic_toggle() ? "mic" : "ok");
}

// Eine Zeile "mic=0" oder "mic=1" von tools/mikro.sh
static esp_err_t post_mic(httpd_req_t *r)
{
    if (!from_own_page_or_tool(r)) {
        reply(r, "403 Forbidden", "abgelehnt");
        return ESP_FAIL;
    }
    char body[8] = "";
    if (r->content_len != 5 || httpd_req_recv(r, body, 5) != 5 || (strcmp(body, "mic=0") && strcmp(body, "mic=1"))) {
        reply(r, "400 Bad Request", "erwartet mic=0 oder mic=1");
        return ESP_FAIL;
    }
    pc_set_mic(body[4] == '1');
    return reply(r, "200 OK", "ok");
}

static bool safe_mode;

void web_set_safe_mode(bool safe)
{
    safe_mode = safe;
}

// Nur Betriebszustand, nie Zugangsdaten.
static esp_err_t get_status(httpd_req_t *r)
{
    net_status_t n;
    net_get_status(&n);
    ble_diag_t ble = {0};
    if (!safe_mode) ble_media_diag(&ble);
    char subs[64] = "";
    for (int i = 0, n = 0; i < BLE_DIAG_SUBS; i++) {
        if (ble.subs[i]) n += snprintf(subs + n, sizeof(subs) - n, "%s%u", n ? "," : "", ble.subs[i]);
    }
    ui_diag_t ui;
    ui_diag(&ui);
    char s[960];
    snprintf(s, sizeof(s),
             "{\"version\":\"%s\",\"laufzeit_s\":%u,\"neustartgrund\":%d,\"frei_intern\":%u,\"groesster_block\":%u,"
             "\"frei_psram\":%u,\"wlan\":%d,\"sicherer_modus\":%d,\"bluetooth\":%d,\"ha_status\":%d,\"ha_geraete\":%d,"
             "\"min_frei_intern\":%u,\"mikro\":%d,"
             "\"ble_abos\":[%s],\"medien_gesendet\":%u,\"mikro_gesendet\":%u,\"mikro_fehler\":%d,"
             "\"drehungen\":%u,\"drehposition\":%d,\"ring_wechsel\":%u,\"ring\":%u,\"ausfaelle\":%u,\"ansicht\":\"%s\"}",
             esp_app_get_description()->version, (unsigned)(esp_timer_get_time() / 1000000), (int)esp_reset_reason(),
             (unsigned)esp_get_free_internal_heap_size(), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), n.sta_connected, safe_mode,
             safe_mode ? 0 : ble_media_connected(), safe_mode ? 0 : (int)ha_status(), safe_mode ? 0 : ha_device_count(),
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), pc_mic(),
             subs, ble.media_sent, ble.mic_sent, ble.mic_error,
             ui.turn_events, ui.position, ui.ring_changes, (unsigned)ui.segments, ui.alerts, safe_mode ? "sicher" : ui_view());
    httpd_resp_set_type(r, "application/json");
    return httpd_resp_sendstr(r, s);
}

esp_err_t web_start(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.max_uri_handlers = 14;
    cfg.stack_size = 8192;
    cfg.lru_purge_enable = true;
    httpd_handle_t server;
    ESP_RETURN_ON_ERROR(httpd_start(&server, &cfg), TAG, "Start");
    const httpd_uri_t routes[] = {
        { .uri = "/", .method = HTTP_GET, .handler = get_root },
        { .uri = "/status", .method = HTTP_GET, .handler = get_status },
        { .uri = "/wifi", .method = HTTP_POST, .handler = post_wifi },
        { .uri = "/ha", .method = HTTP_POST, .handler = post_ha },
        { .uri = "/mic", .method = HTTP_POST, .handler = post_mic },
        { .uri = "/pc", .method = HTTP_POST, .handler = post_pc },
        { .uri = "/update", .method = HTTP_POST, .handler = post_update },
    };
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); i++) {
        ESP_RETURN_ON_ERROR(httpd_register_uri_handler(server, &routes[i]), TAG, "Route");
    }
    return ESP_OK;
}
