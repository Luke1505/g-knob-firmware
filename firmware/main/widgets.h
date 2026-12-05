// Bausteine im Stil "Material 3 Expressive": Zackenform, Wellenring, runde Flaechen.
#pragma once
#include <stdint.h>
#include "lvgl.h"

// Zackenform (Durchmesser size) als Alphamaske; Farbe ueber widget_color().
lv_obj_t *cookie_create(lv_obj_t *parent, int size, int bumps, float depth);
void cookie_color(lv_obj_t *cookie, uint32_t color);

lv_obj_t *pill_create(lv_obj_t *parent, int w, int h, const lv_font_t *font);
// Leerer Text blendet die Flaeche aus.
void pill_set(lv_obj_t *pill, const char *text, uint32_t bg, uint32_t fg);

lv_obj_t *ring_create(lv_obj_t *parent);
// Anteil 0..1000 ab start (Grad) ueber span; erledigter Teil als Welle. Gleitet federnd zum Wert.
void ring_progress(int value, int start, int span, bool wave, uint32_t main, uint32_t rest);
// Ein Segment je Eintrag; das gewaehlte ist gewellt.
void ring_segments(const uint32_t *colors, int count, int selected);
void ring_phase(int degrees); // verschiebt die Welle
void ring_hide(void);
