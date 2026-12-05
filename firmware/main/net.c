// WLAN: Heimnetz, sonst eigenes Einrichtungs-WLAN. Zugangsdaten werden nie geloggt.
#include "net.h"
#include <stdio.h>
#include <string.h>
#include "bootloader_random.h"
#include "esp_check.h"
#include "esp_event.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "nvs.h"

#define NAMESPACE      "gknob_net"
#define FALLBACK_AFTER 10
#define TX_POWER       34 // Einheit 0,25 dBm = 8,5 dBm, schont die Versorgung

static const char *TAG = "net";
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static net_status_t status;
static esp_timer_handle_t retry;
static bool fallback_allowed;
static int failures;

void net_get_status(net_status_t *out)
{
    taskENTER_CRITICAL(&lock);
    *out = status;
    taskEXIT_CRITICAL(&lock);
}

static void set_flags(bool connected, bool ap, const char *ip)
{
    taskENTER_CRITICAL(&lock);
    status.sta_connected = connected;
    status.ap_active = ap;
    strlcpy(status.ip, ip, sizeof(status.ip));
    taskEXIT_CRITICAL(&lock);
}

static void connect_now(void *arg)
{
    esp_wifi_connect();
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START && status.has_credentials) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        bool ap = status.ap_active;
        if (++failures >= FALLBACK_AFTER && !ap && fallback_allowed) {
            ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
            ap = true;
        }
        set_flags(false, ap, ap ? "192.168.4.1" : "");
        esp_timer_stop(retry);
        esp_timer_start_once(retry, (ap ? 30 : 2) * 1000000ULL); // seltener, solange jemand einrichtet
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        char ip[16];
        const ip_event_got_ip_t *e = data;
        snprintf(ip, sizeof(ip), IPSTR, IP2STR(&e->ip_info.ip));
        failures = 0;
        if (status.ap_active) {
            ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        }
        set_flags(true, false, ip);
        ESP_LOGI(TAG, "mit dem Heimnetz verbunden");
    }
}

static bool load_credentials(wifi_config_t *cfg)
{
    nvs_handle_t h;
    if (nvs_open(NAMESPACE, NVS_READONLY, &h) != ESP_OK) {
        return false;
    }
    char ssid[33] = "", pass[65] = "";
    size_t sl = sizeof(ssid), pl = sizeof(pass);
    bool ok = nvs_get_str(h, "ssid", ssid, &sl) == ESP_OK && nvs_get_str(h, "pass", pass, &pl) == ESP_OK && ssid[0];
    nvs_close(h);
    if (ok) {
        memcpy(cfg->sta.ssid, ssid, strnlen(ssid, sizeof(cfg->sta.ssid)));
        memcpy(cfg->sta.password, pass, strnlen(pass, sizeof(cfg->sta.password)));
    }
    return ok;
}

esp_err_t net_save_credentials(const char *ssid, const char *pass)
{
    nvs_handle_t h;
    ESP_RETURN_ON_ERROR(nvs_open(NAMESPACE, NVS_READWRITE, &h), TAG, "NVS");
    esp_err_t err = nvs_set_str(h, "ssid", ssid);
    if (err == ESP_OK) err = nvs_set_str(h, "pass", pass);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

esp_err_t net_forget_credentials(void)
{
    nvs_handle_t h;
    ESP_RETURN_ON_ERROR(nvs_open(NAMESPACE, NVS_READWRITE, &h), TAG, "NVS");
    esp_err_t err = nvs_erase_all(h);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

void net_start(bool allow_fallback)
{
    fallback_allowed = allow_fallback;

    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP));
    snprintf(status.ap_ssid, sizeof(status.ap_ssid), "G-Knob-%02X%02X", mac[4], mac[5]);
    uint8_t rnd[AP_PASS_LEN];
    bootloader_random_enable(); // echter Zufall, solange das Funkmodul noch aus ist
    esp_fill_random(rnd, sizeof(rnd));
    bootloader_random_disable();
    ap_password_from_random(rnd, status.ap_pass);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();
    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));
    const esp_timer_create_args_t t = { .callback = connect_now, .name = "wifi_retry" };
    ESP_ERROR_CHECK(esp_timer_create(&t, &retry));

    wifi_config_t ap = { .ap = { .max_connection = 2, .authmode = WIFI_AUTH_WPA2_PSK, .channel = 1 } };
    strlcpy((char *)ap.ap.ssid, status.ap_ssid, sizeof(ap.ap.ssid));
    strlcpy((char *)ap.ap.password, status.ap_pass, sizeof(ap.ap.password));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA)); // beide Konfigurationen vor dem Start setzen
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));

    wifi_config_t sta = {0};
    status.has_credentials = load_credentials(&sta);
    if (status.has_credentials) {
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta));
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    } else {
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
        set_flags(false, true, "192.168.4.1");
    }
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_max_tx_power(TX_POWER));
}
