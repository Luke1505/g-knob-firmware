#include "board.h"
#include <stddef.h>
#include <stdint.h>
#include "board_pins.h"
#include "esp_check.h"

void board_init_safe(void)
{
    static const uint8_t held[] = PIN_RELAY_LIST;
    gpio_config_t cfg = {
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    for (size_t i = 0; i < sizeof(held); i++) {
        cfg.pin_bit_mask |= 1ULL << held[i];
    }
    ESP_ERROR_CHECK(gpio_config(&cfg));
}
