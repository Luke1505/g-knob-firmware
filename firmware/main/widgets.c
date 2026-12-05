#include "widgets.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define RAD(deg)    ((deg) * 0.01745329252f)
#define RING_R      108
#define RING_W      10
#define WAVE_PX     3.2f
#define WAVE_COUNT  22
#define SEG_MAX     12

/* ---------- Zackenform ---------- */

lv_obj_t *cookie_create(lv_obj_t *parent, int size, int bumps, float depth)
{
    lv_image_dsc_t *dsc = calloc(1, sizeof(*dsc));
    uint8_t *alpha = calloc(1, (size_t)size * size);
    lv_obj_t *img = lv_image_create(parent);
    if (!dsc || !alpha) { // ohne Speicher fehlt nur die Zierform
        free(dsc);
        free(alpha);
        return img;
    }
    float c = (size - 1) / 2.0f, base = c / (1.0f + depth);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float dx = x - c, dy = y - c, d = sqrtf(dx * dx + dy * dy);
            float edge = base * (1.0f + depth * cosf(bumps * atan2f(dy, dx)));
            float a = edge - d + 0.5f; // ein Pixel weicher Rand
            alpha[y * size + x] = a <= 0 ? 0 : a >= 1 ? 255 : (uint8_t)(a * 255);
        }
    }
    dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc->header.cf = LV_COLOR_FORMAT_A8;
    dsc->header.w = size;
    dsc->header.h = size;
    dsc->header.stride = size;
    dsc->data_size = (uint32_t)size * size;
    dsc->data = alpha;
    lv_image_set_src(img, dsc);
    lv_obj_set_style_image_recolor_opa(img, LV_OPA_COVER, 0);
    return img;
}

void cookie_color(lv_obj_t *cookie, uint32_t color)
{
    if (!lv_color_eq(lv_obj_get_style_image_recolor(cookie, LV_PART_MAIN), lv_color_hex(color))) {
        lv_obj_set_style_image_recolor(cookie, lv_color_hex(color), 0);
    }
}

/* ---------- runde Flaeche mit Text ---------- */

lv_obj_t *pill_create(lv_obj_t *parent, int w, int h, const lv_font_t *font)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(o, false);
    lv_obj_t *l = lv_label_create(o);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(l, w - 14);
    lv_obj_set_height(l, lv_font_get_line_height(font));
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(l, "");
    lv_obj_center(l);
    return o;
}

void pill_set(lv_obj_t *pill, const char *text, uint32_t bg, uint32_t fg)
{
    lv_obj_set_hidden(pill, !text[0]);
    lv_obj_t *l = lv_obj_get_child(pill, 0);
    if (strcmp(lv_label_get_text(l), text) != 0) lv_label_set_text(l, text);
    if (!lv_color_eq(lv_obj_get_style_bg_color(pill, LV_PART_MAIN), lv_color_hex(bg))) {
        lv_obj_set_style_bg_color(pill, lv_color_hex(bg), 0);
    }
    if (!lv_color_eq(lv_obj_get_style_text_color(l, LV_PART_MAIN), lv_color_hex(fg))) {
        lv_obj_set_style_text_color(l, lv_color_hex(fg), 0);
    }
}

/* ---------- Wellenring ---------- */

static struct {
    lv_obj_t *obj;
    int value, target, start, span, phase;
    bool wave, hidden;
    uint32_t main, rest;
    uint32_t seg[SEG_MAX];
    int segments, selected;
} r = { .target = -1, .hidden = true };

static void stroke(lv_layer_t *layer, int cx, int cy, float a0, float a1, uint32_t color, bool wave)
{
    if (a1 - a0 < 0.5f) return;
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = lv_color_hex(color);
    d.width = RING_W;
    d.round_start = 1;
    d.round_end = 1;
    int n = (int)ceilf((a1 - a0) / (wave ? 1.8f : 5.0f));
    float px = 0, py = 0;
    for (int i = 0; i <= n; i++) {
        float a = a0 + (a1 - a0) * i / n, rr = RING_R;
        if (wave) { // Welle laeuft an beiden Enden aus
            float fade = fminf(1.0f, fminf(a - a0, a1 - a) / 12.0f);
            rr += WAVE_PX * fade * sinf(RAD((a - r.phase) * WAVE_COUNT));
        }
        float x = cx + rr * cosf(RAD(a)), y = cy + rr * sinf(RAD(a));
        if (i) {
            d.p1.x = px;
            d.p1.y = py;
            d.p2.x = x;
            d.p2.y = y;
            lv_draw_line(layer, &d);
        }
        px = x;
        py = y;
    }
}

static void draw(lv_event_t *e)
{
    if (r.hidden) return;
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t area;
    lv_obj_get_coords(r.obj, &area);
    int cx = area.x1 + 120, cy = area.y1 + 120;
    if (r.segments) {
        float step = 360.0f / r.segments, gap = r.segments > 1 ? 8.0f : 0.0f;
        for (int i = 0; i < r.segments; i++) {
            stroke(layer, cx, cy, -90 + i * step + gap, -90 + (i + 1) * step - gap, r.seg[i], i == r.selected);
        }
        return;
    }
    float end = r.start + r.span * r.value / 1000.0f, full = r.start + r.span;
    float gap = r.value > 0 ? 11.0f : 0.0f;
    if (r.span >= 340 && r.value > 0) full -= gap; // Kreis: auch am Anfang eine Luecke
    if (r.value < 970) stroke(layer, cx, cy, end + gap, full, r.rest, false);
    if (r.value > 0) stroke(layer, cx, cy, r.start, end, r.main, r.wave);
}

lv_obj_t *ring_create(lv_obj_t *parent)
{
    r.obj = lv_obj_create(parent);
    lv_obj_remove_style_all(r.obj);
    lv_obj_set_size(r.obj, 240, 240);
    lv_obj_center(r.obj);
    lv_obj_set_clickable(r.obj, false);
    lv_obj_add_event_cb(r.obj, draw, LV_EVENT_DRAW_MAIN, NULL);
    return r.obj;
}

static void step(void *obj, int32_t v)
{
    r.value = v < 0 ? 0 : v > 1000 ? 1000 : v;
    lv_obj_invalidate(obj);
}

void ring_progress(int value, int start, int span, bool wave, uint32_t main, uint32_t rest)
{
    value = value < 0 ? 0 : value > 1000 ? 1000 : value;
    bool changed = r.hidden || r.segments || r.start != start || r.span != span || r.wave != wave ||
                   r.main != main || r.rest != rest;
    r.hidden = false;
    r.segments = 0;
    r.start = start;
    r.span = span;
    r.wave = wave;
    r.main = main;
    r.rest = rest;
    if (value != r.target) {
        r.target = value;
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, r.obj);
        lv_anim_set_exec_cb(&a, step);
        lv_anim_set_values(&a, r.value, value);
        lv_anim_set_duration(&a, 260);
        lv_anim_set_path_cb(&a, lv_anim_path_overshoot);
        lv_anim_start(&a);
    }
    if (changed) lv_obj_invalidate(r.obj);
}

void ring_segments(const uint32_t *colors, int count, int selected)
{
    if (count > SEG_MAX) count = SEG_MAX;
    if (!r.hidden && r.segments == count && r.selected == selected &&
        memcmp(r.seg, colors, count * sizeof(colors[0])) == 0) return;
    r.hidden = false;
    r.segments = count;
    r.selected = selected;
    r.target = -1;
    memcpy(r.seg, colors, count * sizeof(colors[0]));
    lv_obj_invalidate(r.obj);
}

void ring_phase(int degrees)
{
    if (r.hidden || r.phase == degrees || !(r.wave || r.segments)) return;
    r.phase = degrees;
    lv_obj_invalidate(r.obj);
}

void ring_hide(void)
{
    if (r.hidden) return;
    r.hidden = true;
    r.target = -1;
    r.value = 0;
    lv_obj_invalidate(r.obj);
}
