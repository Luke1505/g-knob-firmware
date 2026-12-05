#pragma once
#include <stdint.h>
#include "esp_err.h"
#include "lvgl.h"

esp_err_t display_init(lv_display_t **out);

// 0..100, größere Werte werden auf 100 begrenzt.
void backlight_set(uint8_t percent);
