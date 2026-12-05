// LED-Anschluesse. Die Relais-Pins der Originalfirmware (5, 10) werden nie angefasst.
#pragma once
#include "esp_err.h"
#include "led_pattern.h"

esp_err_t leds_init(void);
void leds_apply(led_out_t out);
