#include "leds.h"
#include <string.h>
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_check.h"
#include "board_pins.h"

// Am Geraet bestimmt (Video vom 2026-12-05).
static const gpio_num_t RING[LED_SEGMENTS] = { 48, 38, 39, 45, 46 }; // high = Abschnitt an
#define PIN_RED   PIN_LED_RED // high = Rot an
#define PIN_GREEN 2   // low mischt Gruen zu
#define PIN_BLUE  3   // low mischt Blau zu
#define PIN_KEYS  20  // low = Tastensymbole an
// Farbwahl je Taste: low = weiss, offen = gelb. Nie auf high treiben: ob diese Leitungen auch an
// K1..K4 zur Power-Platine gehen, ist nicht geklaert.
static const gpio_num_t KEY_WHITE[4] = { 4, 19, 42, 9 }; // oben links, oben rechts, unten links, unten rechts

static const char *TAG = "leds";
static led_out_t shown;
static bool ready;

// ohne Pull-Widerstaende; gpio_config loest 19/20 zugleich vom USB-Anschluss
static esp_err_t plain(gpio_num_t pin, gpio_mode_t mode)
{
    const gpio_config_t cfg = { .pin_bit_mask = 1ULL << pin, .mode = mode };
    return gpio_config(&cfg);
}

static esp_err_t pwm(ledc_channel_t channel, int pin, bool active_low)
{
    const ledc_channel_config_t cfg = {
        .gpio_num = pin, .speed_mode = LEDC_LOW_SPEED_MODE, .channel = channel, .timer_sel = LEDC_TIMER_2,
        .flags.output_invert = active_low, // Tastverhaeltnis = Anteil, in dem die LED leuchtet
    };
    return ledc_channel_config(&cfg);
}

static void duty(ledc_channel_t channel, uint32_t value) // 0..256
{
    ledc_set_duty(LEDC_LOW_SPEED_MODE, channel, value);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, channel);
}

static void key_color(int key, bool white)
{
    gpio_set_level(KEY_WHITE[key], 0);
    gpio_set_direction(KEY_WHITE[key], white ? GPIO_MODE_OUTPUT : GPIO_MODE_INPUT);
}

esp_err_t leds_init(void)
{
    for (int i = 0; i < LED_SEGMENTS; i++) {
        gpio_set_level(RING[i], 0);
        ESP_RETURN_ON_ERROR(plain(RING[i], GPIO_MODE_OUTPUT), TAG, "Kreis");
    }
    for (int i = 0; i < 4; i++) {
        ESP_RETURN_ON_ERROR(plain(KEY_WHITE[i], GPIO_MODE_INPUT), TAG, "Tastenfarbe");
    }
    const gpio_num_t dimmed[] = { PIN_RED, PIN_GREEN, PIN_BLUE, PIN_KEYS };
    for (int i = 0; i < 4; i++) ESP_RETURN_ON_ERROR(plain(dimmed[i], GPIO_MODE_INPUT), TAG, "Pin"); // 20 ist sonst USB
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE, .timer_num = LEDC_TIMER_2, .duty_resolution = LEDC_TIMER_8_BIT,
        .freq_hz = 2000, .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "Timer");
    ESP_RETURN_ON_ERROR(pwm(LEDC_CHANNEL_4, PIN_RED, false), TAG, "Rot");
    ESP_RETURN_ON_ERROR(pwm(LEDC_CHANNEL_1, PIN_GREEN, true), TAG, "Gruen");
    ESP_RETURN_ON_ERROR(pwm(LEDC_CHANNEL_2, PIN_BLUE, true), TAG, "Blau");
    ESP_RETURN_ON_ERROR(pwm(LEDC_CHANNEL_3, PIN_KEYS, true), TAG, "Tasten");
    ready = true;
    return ESP_OK;
}

void leds_apply(led_out_t out)
{
    if (!ready || memcmp(&out, &shown, sizeof(out)) == 0) return;
    for (int i = 0; i < LED_SEGMENTS; i++) gpio_set_level(RING[i], out.segments >> i & 1);
    duty(LEDC_CHANNEL_4, out.red ? out.red + 1u : 0);
    duty(LEDC_CHANNEL_1, out.green ? out.green + 1u : 0);
    duty(LEDC_CHANNEL_2, out.blue ? out.blue + 1u : 0);
    // dunkel: Farbleitungen offen lassen
    for (int i = 0; i < 4; i++) key_color(i, out.keys && !(out.yellow >> i & 1));
    duty(LEDC_CHANNEL_3, out.keys * 256u / 100u);
    shown = out;
}
