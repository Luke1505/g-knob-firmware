// Montserrat Bold mit Umlauten (Tiny TTF), Symbole kommen aus den eingebauten Schriften.
#pragma once
#include "lvgl.h"

extern const lv_font_t *font_small, *font_body, *font_title, *font_value, *font_huge;

void fonts_init(void); // nach lv_init, innerhalb der LVGL-Sperre
