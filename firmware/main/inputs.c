#include "inputs.h"
#include <stddef.h>
#include <stdint.h>
#include "board_pins.h"
#include "debounce.h"
#include "driver/pulse_cnt.h"
#include "esp_check.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

// Nur Pins, deren Funktion belegt ist. Keine Pulls auf unbelegten Pins: ein schwacher
// Pull-up kann dort schon einen Transistor schalten und z. B. das Display stoeren.
static const uint8_t WATCH[] = { 17, 15, 18, 0 };
#define WATCH_COUNT (sizeof(WATCH) / sizeof(WATCH[0]))

static debounce_t state[WATCH_COUNT];
static pcnt_unit_handle_t encoder;
static QueueHandle_t events;

#define SAMPLE_US 5000

// Eigener Takt: Tasten werden auch erfasst, waehrend die Hauptschleife auf das Display wartet.
static void sample(void *arg)
{
    for (size_t i = 0; i < WATCH_COUNT; i++) {
        if (debounce_update(&state[i], gpio_get_level(WATCH[i]))) {
            const pin_event_t ev = { .gpio = WATCH[i], .level = state[i].level };
            xQueueSend(events, &ev, 0);
        }
    }
}

static void encoder_init(void)
{
    const pcnt_unit_config_t unit = { .low_limit = -30000, .high_limit = 30000 };
    ESP_ERROR_CHECK(pcnt_new_unit(&unit, &encoder));
    const pcnt_glitch_filter_config_t filter = { .max_glitch_ns = 1000 };
    ESP_ERROR_CHECK(pcnt_unit_set_glitch_filter(encoder, &filter));
    const int pins[2][2] = { { PIN_ENC_A, PIN_ENC_B }, { PIN_ENC_B, PIN_ENC_A } };
    for (int i = 0; i < 2; i++) {
        const pcnt_chan_config_t cfg = { .edge_gpio_num = pins[i][0], .level_gpio_num = pins[i][1] };
        pcnt_channel_handle_t ch;
        ESP_ERROR_CHECK(pcnt_new_channel(encoder, &cfg, &ch));
        ESP_ERROR_CHECK(pcnt_channel_set_edge_action(ch,
            i ? PCNT_CHANNEL_EDGE_ACTION_INCREASE : PCNT_CHANNEL_EDGE_ACTION_DECREASE,
            i ? PCNT_CHANNEL_EDGE_ACTION_DECREASE : PCNT_CHANNEL_EDGE_ACTION_INCREASE));
        ESP_ERROR_CHECK(pcnt_channel_set_level_action(ch,
            PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE));
    }
    ESP_ERROR_CHECK(gpio_pullup_en(PIN_ENC_A));
    ESP_ERROR_CHECK(gpio_pullup_en(PIN_ENC_B));
    ESP_ERROR_CHECK(pcnt_unit_enable(encoder));
    ESP_ERROR_CHECK(pcnt_unit_clear_count(encoder));
    ESP_ERROR_CHECK(pcnt_unit_start(encoder));
}

void inputs_init(void)
{
    for (size_t i = 0; i < WATCH_COUNT; i++) {
        const gpio_config_t cfg = {
            .pin_bit_mask = 1ULL << WATCH[i],
            .mode = GPIO_MODE_INPUT,
            .pull_up_en = GPIO_PULLUP_ENABLE,
        };
        ESP_ERROR_CHECK(gpio_config(&cfg));
    }
    for (size_t i = 0; i < WATCH_COUNT; i++) {
        state[i] = debounce_init(gpio_get_level(WATCH[i]));
    }
    encoder_init();

    events = xQueueCreate(32, sizeof(pin_event_t));
    ESP_ERROR_CHECK(events ? ESP_OK : ESP_ERR_NO_MEM);
    const esp_timer_create_args_t args = { .callback = sample, .name = "tasten" };
    esp_timer_handle_t timer;
    ESP_ERROR_CHECK(esp_timer_create(&args, &timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(timer, SAMPLE_US));
}

void inputs_poll(pin_event_cb_t cb)
{
    pin_event_t ev;
    while (xQueueReceive(events, &ev, 0) == pdTRUE) {
        cb(ev);
    }
}

int inputs_encoder_count(void)
{
    int count = 0;
    ESP_ERROR_CHECK(pcnt_unit_get_count(encoder, &count));
    return count;
}
