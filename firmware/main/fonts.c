#include "fonts.h"
#include "esp_log.h"

extern const uint8_t ttf_start[] asm("_binary_Montserrat_Bold_ttf_start");
extern const uint8_t ttf_end[] asm("_binary_Montserrat_Bold_ttf_end");

const lv_font_t *font_small = &lv_font_montserrat_14;
const lv_font_t *font_body = &lv_font_montserrat_14;
const lv_font_t *font_title = &lv_font_montserrat_20;
const lv_font_t *font_value = &lv_font_montserrat_48;
const lv_font_t *font_huge = &lv_font_montserrat_48;

static void load(const lv_font_t **target, int size)
{
    lv_font_t *f = lv_tiny_ttf_create_data(ttf_start, (size_t)(ttf_end - ttf_start), size);
    if (!f) {
        ESP_LOGW("fonts", "Schrift %d nicht geladen, ohne Umlaute weiter", size);
        return;
    }
    f->fallback = *target; // Symbole wie Play und Bluetooth
    *target = f;
}

void fonts_init(void)
{
    load(&font_small, 13);
    load(&font_body, 16);
    load(&font_title, 21);
    load(&font_value, 52);
    load(&font_huge, 66);
}
