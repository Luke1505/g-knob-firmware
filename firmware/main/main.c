// G-Knob: Uhr, Musiksteuerung (Bluetooth), Home Assistant, Timer, WLAN-Einrichtung, OTA mit Rueckfall.
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "ble_media.h"
#include "board.h"
#include "board_pins.h"
#include "esp_attr.h"
#include "esp_wifi.h"
#include "leds.h"
#include "cJSON.h"
#include "encoder.h"
#include "display.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ha.h"
#include "health.h"
#include "inputs.h"
#include "media_keys.h"
#include "net.h"
#include "nvs_flash.h"
#include "ui.h"
#include "web.h"

static const char *TAG = "gknob";

#define BACKLIGHT_START 35
#define POLL_MS         10
#define HOLD_FORGET_MS  5000
#define TIMEZONE        "CET-1CEST,M3.5.0,M10.5.0/3" // Europe/Berlin

// Ueberlebt Neustarts, nicht aber Stromausfall
static RTC_NOINIT_ATTR uint32_t crash_magic, crashes;
#define CRASH_MAGIC 0x6b6e6f62

static uint32_t down_forget; // Zeitpunkt des Drueckens unten links, 0 = nicht gedrueckt

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void on_pin(pin_event_t ev)
{
    static uint32_t down_since[4];
    media_key_t key;
    if (ev.gpio == PIN_KEY1) key = KEY_TOP_LEFT;
    else if (ev.gpio == PIN_KEY2) key = KEY_TOP_RIGHT;
    else if (ev.gpio == PIN_KEY3) key = KEY_BOTTOM_LEFT;
    else if (ev.gpio == PIN_KEY4) key = KEY_BOTTOM_RIGHT;
    else return;

    bool pressed = ev.level == 0;
    uint32_t held = 0;
    if (pressed) down_since[key] = now_ms();
    else held = now_ms() - down_since[key];
    if (key == KEY_BOTTOM_LEFT) down_forget = pressed ? now_ms() | 1 : 0;
    ESP_LOGI(TAG, "taste GPIO%d %s", ev.gpio, pressed ? "gedrueckt" : "los");
    ui_key(key, pressed, held, now_ms());
}

static void handle_forget_hold(void)
{
    if (down_forget && now_ms() - down_forget >= HOLD_FORGET_MS) {
        down_forget = 0;
        ESP_LOGW(TAG, "WLAN-Daten werden vergessen");
        ESP_ERROR_CHECK(net_forget_credentials());
        esp_restart();
    }
}

// JSON aus Home Assistant besteht aus tausenden kleinen Stuecken: ins PSRAM, sonst fehlt TLS der Speicher.
static void *json_alloc(size_t size)
{
    return heap_caps_malloc_prefer(size, 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_DEFAULT);
}

static void storage_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
}

void app_main(void)
{
    board_init_safe();
    cJSON_InitHooks(&(cJSON_Hooks){ .malloc_fn = json_alloc, .free_fn = free });
    esp_reset_reason_t reason = esp_reset_reason();
    if (crash_magic != CRASH_MAGIC) crash_magic = CRASH_MAGIC, crashes = 0;
    crashes = crash_count(crashes, reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT ||
                                   reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT);
    bool safe = crash_safe_mode(crashes);

    lv_display_t *disp;
    ESP_ERROR_CHECK(display_init(&disp));
    ui_init();
    inputs_init();
    vTaskDelay(pdMS_TO_TICKS(200));
    backlight_set(BACKLIGHT_START);

    esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
    bool pending = esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
                   state == ESP_OTA_IMG_PENDING_VERIFY;
    ESP_LOGI(TAG, "Start %s, Reset-Grund %d, %s", esp_app_get_description()->version, reason,
             pending ? "Image in Pruefung" : "Image bestaetigt");

    if (reason == ESP_RST_BROWNOUT) { // sonst Neustartschleife, sobald das Funkmodul anlaeuft
        ESP_LOGW(TAG, "Brownout: Funk bleibt aus, Versorgung pruefen");
        ui_message("Strom zu schwach\n\nFunk bleibt aus.\nBesseres Netzteil,\ndann neu einstecken.");
        while (true) vTaskDelay(portMAX_DELAY);
    }

    storage_init();
    if (safe) { // Absturzschleife: nur WLAN und Update, damit der eingebaute Knob erreichbar bleibt
        ESP_LOGE(TAG, "Sicherer Modus nach %u Abstuerzen", (unsigned)crashes);
        net_start(true);
        web_set_safe_mode(true);
        ESP_ERROR_CHECK(web_start());
        for (;;) {
            net_status_t n;
            net_get_status(&n);
            char s[120];
            snprintf(s, sizeof(s), "Sicherer Modus\n\nUpdate per WLAN\n%s", n.ip[0] ? n.ip : "verbinde");
            ui_message(s);
            if (pending && now_ms() > 20000 && n.sta_connected) esp_ota_mark_app_valid_cancel_rollback();
            vTaskDelay(pdMS_TO_TICKS(1000));
            if (now_ms() > 30 * 60000) crashes = 0, esp_restart(); // spaeter wieder normal versuchen
        }
    }
    ui_load_settings();
    if (leds_init() != ESP_OK) ESP_LOGW(TAG, "LEDs nicht bereit");
    net_start(!pending);
    setenv("TZ", TIMEZONE, 1);
    tzset();
    const esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    ESP_ERROR_CHECK(esp_netif_sntp_init(&sntp));
    ESP_ERROR_CHECK(web_start());
    ESP_ERROR_CHECK(ble_media_start());
    ha_init();

    health_t health = {0};
    int last_count = 0, encoder_rest = 0;
    uint32_t last = now_ms(), last_report = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
        inputs_poll(on_pin);
        handle_forget_hold();
        int count = inputs_encoder_count();
        ui_turn(encoder_detents(&encoder_rest, count - last_count), now_ms());
        last_count = count;

        net_status_t n;
        net_get_status(&n);
        ha_poll(n.sta_connected);
        uint32_t now = now_ms();
        ui_tick(now, now - last, &n, pending);
        last = now;
        if (now > 60000) crashes = 0; // eine Minute ohne Absturz
        static bool saving;
        if (saving != ui_asleep()) { // im Schlaf Funk sparsamer
            saving = ui_asleep();
            esp_wifi_set_ps(saving ? WIFI_PS_MAX_MODEM : WIFI_PS_MIN_MODEM);
        }

        if (now - last_report >= 10000) {
            last_report = now;
            ESP_LOGI(TAG, "alive %u, wlan %d, bt %d, ha %d, frei %u, Block %u, PSRAM %u", (unsigned)(now / 1000),
                     n.sta_connected, ble_media_connected(), ha_status(), (unsigned)esp_get_free_internal_heap_size(),
                     (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        }
        if (pending) {
            bool ready = n.has_credentials ? n.sta_connected : n.ap_active;
            health_result_t result = health_step(&health, ready, now);
            if (result == HEALTH_GOOD) {
                ESP_ERROR_CHECK(esp_ota_mark_app_valid_cancel_rollback());
                ESP_LOGI(TAG, "Update bestaetigt");
                pending = false;
            } else if (result == HEALTH_ROLLBACK) {
                ESP_LOGE(TAG, "Update nicht bestaetigt, Rueckfall");
                esp_ota_mark_app_invalid_rollback_and_reboot();
            }
        }
    }
}
