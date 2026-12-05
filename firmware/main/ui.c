// Bedienung: oben links kurz = naechste Seite, lang = Seitenmenue. Der Rest haengt von der Seite ab.
#include "ui.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "ble_media.h"
#include "countdown.h"
#include "display.h"
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_lvgl_port.h"
#include "fonts.h"
#include "ha.h"
#include "ha_menu.h"
#include "leds.h"
#include "nvs.h"
#include "pc.h"
#include "widgets.h"

#define IDLE_MS        60000
#define MENU_HOLD_MS   600
#define MENU_OPEN_MS   8000
#define HINT_MS        2500
#define BRIGHT_MIN     5
#define BRIGHT_MAX     100
#define BRIGHT_DEFAULT 35
#define HA_SEND_QUIET  200
#define HA_HOLD_TARGET 2500

typedef enum { PAGE_CLOCK, PAGE_MUSIC, PAGE_MIC, PAGE_HOME, PAGE_TIMER, PAGE_BRIGHT, PAGE_LIGHT, PAGE_COUNT } page_t;
static const char *PAGE_NAME[PAGE_COUNT] = { "Uhr", "Musik", "Mikrofon", "Home", "Timer", "Einstellungen", "Licht" };

// Eine Farbfamilie je Seite: Grund, Behaelter, Hauptfarbe, Schrift auf Hauptfarbe, helle Schrift.
typedef struct { uint32_t bg, box, main, on, text; } palette_t;
static const palette_t BLUE = { 0x10131c, 0x2d4270, 0xaec6ff, 0x0a1e46, 0xdee6ff };
static const palette_t PURPLE = { 0x17111e, 0x4f3d70, 0xd6bbff, 0x2d1850, 0xeee2ff };
static const palette_t ORANGE = { 0x1c130d, 0x683e14, 0xffb77d, 0x4e2600, 0xffe2cd };
static const palette_t GREEN = { 0x0e1711, 0x225035, 0x96dfaa, 0x00381c, 0xcff5d9 };
static const palette_t RED = { 0x200f0f, 0x7a2a28, 0xffb4ab, 0x690005, 0xffdcd8 };
static const palette_t YELLOW = { 0x191609, 0x524800, 0xe3c84a, 0x3a3000, 0xf8ecb4 };
static const palette_t *PALETTE[PAGE_COUNT] = { &BLUE, &PURPLE, &RED, &GREEN, &ORANGE, &YELLOW, &PURPLE };

static lv_obj_t *content, *message, *big_cookie, *small_cookie, *ring, *qr;
static lv_obj_t *top, *huge, *second, *value, *name, *line, *cookie_icon, *badge, *side_left, *side_right;
static lv_obj_t *rows[4], *row_sub, *hints[4], *toast;

static page_t page = PAGE_CLOCK;
static countdown_t timer;
static int brightness = BRIGHT_DEFAULT, applied = -1;
static uint32_t last_input, note_until, bright_changed, hint_until, now_cache;
static const char *note = "";
// Seitenmenue
static bool menu_open, top_left_down;
static uint32_t top_left_since, menu_until;
static int menu_sel;
// Home: Gruppen -> Geraete -> Regeln
static enum { HOME_GROUPS, HOME_DEVICES, HOME_CONTROL } level;
static EXT_RAM_BSS_ATTR ha_model_t ha;
static EXT_RAM_BSS_ATTR ha_group_t groups[HA_GROUPS_MAX];
static EXT_RAM_BSS_ATTR char favorites[HA_FAV_LEN];
static int group_count, group_sel, member_sel, member_count, ha_index;
static int members[HA_MAX];
static float ha_target;
static bool ha_has_target, ha_unsent;
static uint32_t ha_turned;
static pc_info_t pc;
static bool pc_alive;
static uint32_t turned_until; // kurz nach dem Drehen zeigt der Kreis den Wert
static ui_diag_t counted; // Messwerte fuer die Statusseite
// Stromsparen
static const int SLEEP_MIN[] = { 2, 5, 15, 0 }; // 0 = nie
static int sleep_choice = 1;
static bool asleep;
static uint8_t swallowed; // Tasten, deren Druck nur geweckt hat
// Licht: Kreis in Seitenfarbe, in einer festen Farbe oder aus; Tastensymbole an oder aus
static led_state_t light = { .keys_on = true, .ring_on = true, .gauge = -1 };
#define RING_AUTO 0
#define RING_OFF  (LC_COUNT + 1)
static int ring_choice = RING_AUTO;
static const char *RING_NAME[LC_COUNT + 2] = { "wie Seite", "Rot", "Orange", "Gelb", "Limette", "Pink", "Violett", "Weiß", "aus" };
static const uint32_t RING_SCREEN[LC_COUNT + 2] = { 0xaec6ff, 0xff6b60, 0xffa040, 0xf0d840, 0xb8e850, 0xff8ac0, 0xb08cff, 0xf2f2f5, 0x44444c };
static const led_color_t PAGE_LIGHTS[PAGE_COUNT] = { LC_PURPLE, LC_PINK, LC_LIME, LC_LIME, LC_ORANGE, LC_YELLOW, LC_WHITE };

/* ---------- kleine Helfer ---------- */

static void text(lv_obj_t *l, const char *s)
{
    lv_obj_set_hidden(l, !s[0]);
    if (strcmp(lv_label_get_text(l), s) != 0) lv_label_set_text(l, s);
}

// Stilzuweisungen zeichnen immer neu, deshalb nur bei geaenderter Farbe.
static void color(lv_obj_t *l, uint32_t c)
{
    if (!lv_color_eq(lv_obj_get_style_text_color(l, LV_PART_MAIN), lv_color_hex(c))) {
        lv_obj_set_style_text_color(l, lv_color_hex(c), 0);
    }
}

static void say(lv_obj_t *l, const char *s, uint32_t c)
{
    text(l, s);
    color(l, c);
}

static void background(uint32_t c)
{
    if (!lv_color_eq(lv_obj_get_style_bg_color(lv_screen_active(), LV_PART_MAIN), lv_color_hex(c))) {
        lv_obj_set_style_bg_color(lv_screen_active(), lv_color_hex(c), 0);
    }
}

static lv_obj_t *label(lv_obj_t *parent, int y, int width, const lv_font_t *font)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_width(l, width);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(l, lv_font_get_line_height(font));
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(l, font, 0);
    lv_label_set_text(l, "");
    lv_obj_align(l, LV_ALIGN_CENTER, 0, y);
    return l;
}

static lv_obj_t *pill_at(int x, int y, int w, int h, const lv_font_t *font)
{
    lv_obj_t *p = pill_create(content, w, h, font);
    lv_obj_align(p, LV_ALIGN_CENTER, x, y);
    return p;
}

static lv_obj_t *cookie_at(int y, int size, int bumps, float depth)
{
    lv_obj_t *c = cookie_create(content, size, bumps, depth);
    lv_obj_align(c, LV_ALIGN_CENTER, 0, y);
    return c;
}

static lv_obj_t *mic_cookie;

void ui_init(void)
{
    timer = countdown_init();
    lvgl_port_lock(0);
    fonts_init();
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
    lv_obj_set_scrollable(screen, false);

    content = lv_obj_create(screen);
    lv_obj_remove_style_all(content);
    lv_obj_set_size(content, 240, 240);
    lv_obj_center(content);
    lv_obj_set_scrollable(content, false);

    big_cookie = cookie_at(0, 224, 12, 0.05f);
    mic_cookie = cookie_at(-22, 126, 4, 0.11f);
    ring = ring_create(content);
    small_cookie = cookie_at(50, 60, 8, 0.09f);
    cookie_icon = label(content, 50, 60, font_title);

    top = label(content, -55, 130, font_small);
    huge = label(content, -34, 200, font_huge);
    second = label(content, 26, 200, font_huge);
    value = label(content, -8, 190, font_value);
    name = label(content, -18, 168, font_title);
    lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_WRAP);
    line = label(content, 33, 156, font_body);
    badge = pill_at(0, 73, 134, 30, font_body);
    side_left = pill_at(-56, 50, 38, 32, font_body);
    side_right = pill_at(56, 50, 38, 32, font_body);

    rows[0] = pill_at(0, -50, 124, 28, font_small);
    rows[1] = pill_at(0, 0, 204, 60, font_title);
    rows[2] = pill_at(0, 50, 124, 28, font_small);
    rows[3] = pill_at(0, 83, 118, 22, font_small);
    row_sub = label(rows[1], 0, 180, font_small);
    lv_obj_align(lv_obj_get_child(rows[1], 0), LV_ALIGN_CENTER, 0, -9);
    lv_obj_align(row_sub, LV_ALIGN_CENTER, 0, 14);

    qr = lv_qrcode_create(content);
    lv_qrcode_set_size(qr, 100);
    lv_obj_set_style_border_color(qr, lv_color_white(), 0);
    lv_obj_set_style_border_width(qr, 6, 0);
    lv_obj_align(qr, LV_ALIGN_CENTER, 0, 6);
    lv_obj_set_hidden(qr, true);

    // Tastenhilfe: kurz eingeblendet, passend zur Lage der vier Tasten
    static const int corner[4][2] = { { -37, -83 }, { 37, -83 }, { -37, 84 }, { 37, 84 } }; // innerhalb des runden Glases
    for (int i = 0; i < 4; i++) hints[i] = pill_at(corner[i][0], corner[i][1], 70, 23, font_small);
    toast = pill_at(0, 0, 190, 34, font_body);
    pill_set(toast, "", 0, 0);

    message = label(screen, 0, 188, font_body);
    lv_label_set_long_mode(message, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_height(message, LV_SIZE_CONTENT);
    lv_obj_set_hidden(message, true);
    lvgl_port_unlock();
}

/* ---------- Einstellungen ---------- */

static void save_favorites(void)
{
    nvs_handle_t h;
    if (nvs_open("gknob_ui", NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_str(h, "favs", favorites) == ESP_OK) nvs_commit(h);
    nvs_close(h);
}

void ui_load_settings(void)
{
    nvs_handle_t h;
    int32_t v;
    if (nvs_open("gknob_ui", NVS_READONLY, &h) != ESP_OK) return;
    size_t n = sizeof(favorites);
    if (nvs_get_str(h, "favs", favorites, &n) != ESP_OK) favorites[0] = '\0';
    if (nvs_get_i32(h, "light", &v) == ESP_OK && v >= BRIGHT_MIN && v <= BRIGHT_MAX) brightness = v;
    if (nvs_get_i32(h, "sleep", &v) == ESP_OK && v >= 0 && v < 4) sleep_choice = v;
    if (nvs_get_i32(h, "ring", &v) == ESP_OK && v >= 0 && v <= RING_OFF) ring_choice = v;
    if (nvs_get_i32(h, "keys", &v) == ESP_OK) light.keys_on = v != 0;
    nvs_close(h);
}

static void save_brightness(void)
{
    nvs_handle_t h;
    if (nvs_open("gknob_ui", NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_i32(h, "light", brightness) == ESP_OK && nvs_set_i32(h, "sleep", sleep_choice) == ESP_OK &&
        nvs_set_i32(h, "ring", ring_choice) == ESP_OK && nvs_set_i32(h, "keys", light.keys_on) == ESP_OK) nvs_commit(h);
    nvs_close(h);
}

/* ---------- Aktionen ---------- */

static void set_note(const char *s, uint32_t now)
{
    note = s;
    note_until = now + 1500;
}

static void media(media_t m, uint32_t now)
{
    const char *s = NULL;
    switch (m) {
    case MEDIA_NEXT:       s = "nächster Titel"; break;
    case MEDIA_PREV:       s = "voriger Titel"; break;
    case MEDIA_PLAY_PAUSE: s = "Play / Pause"; break;
    case MEDIA_VOL_UP:     s = "lauter"; break;
    case MEDIA_VOL_DOWN:   s = "leiser"; break;
    case MEDIA_MIC:        s = "umgeschaltet"; break;
    default: return;
    }
    set_note(ble_media_connected() ? s : "nicht gekoppelt", now);
    ble_media_send(m);
}

static void show_page(page_t p, uint32_t now)
{
    page = p;
    note_until = 0;
    hint_until = now + HINT_MS;
}

static int wrap(int v, int count)
{
    return count > 0 ? (v % count + count) % count : 0;
}

// 1 stumm, 0 an, -1 unbekannt (der Rechner meldet nichts von selbst, siehe tools/mikro.sh)
static int mic_state(void)
{
    if (pc_alive) return pc.mic_muted;
    return ble_media_connected() ? pc_mic() : -1;
}

// Gruppen und Mitglieder aus dem aktuellen Stand ableiten; ha_index ist das gewaehlte Geraet.
static void home_update(void)
{
    group_count = ha_groups(&ha, favorites, groups);
    if (!group_count) {
        level = HOME_GROUPS;
        member_count = 0;
        return;
    }
    if (group_sel >= group_count) group_sel = group_count - 1;
    member_count = ha_members(&ha, favorites, &groups[group_sel], members);
    if (member_sel >= member_count) member_sel = member_count ? member_count - 1 : 0;
    ha_index = member_count ? members[member_sel] : 0;
}

static void toggle_favorite(uint32_t now)
{
    if (!member_count) return;
    bool had_group = group_count && groups[0].type == HA_GROUP_FAVORITES;
    ha_group_type_t type = groups[group_sel].type;
    bool is_fav = ha_fav_toggle(favorites, sizeof(favorites), ha.e[ha_index].id);
    set_note(is_fav ? "Favorit gemerkt" : "Favorit entfernt", now);
    save_favorites();
    bool has_group = ha_groups(&ha, favorites, groups) && groups[0].type == HA_GROUP_FAVORITES;
    if (had_group != has_group) { // die Favoritengruppe ist vorn dazugekommen oder verschwunden
        if (type == HA_GROUP_FAVORITES) level = HOME_GROUPS, group_sel = 0;
        else group_sel += has_group ? 1 : -1;
    }
    home_update();
}

static void home_key(media_key_t key, uint32_t now)
{
    if (ha_status() != HA_READY || !group_count) return;
    if (level == HOME_GROUPS) {
        if (key == KEY_TOP_RIGHT) level = HOME_DEVICES, member_sel = 0;
        else if (key == KEY_BOTTOM_RIGHT) group_sel = wrap(group_sel + 1, group_count);
        else if (key == KEY_BOTTOM_LEFT) group_sel = wrap(group_sel - 1, group_count);
    } else if (key == KEY_BOTTOM_LEFT) {
        level--;
        ha_has_target = ha_unsent = false;
    } else if (key == KEY_BOTTOM_RIGHT) {
        toggle_favorite(now);
    } else if (key == KEY_TOP_RIGHT && member_count) {
        // Geraete mit Regelwert oeffnen, Schalter und Szenen direkt ausloesen
        if (level == HOME_DEVICES && ha.e[ha_index].has_value) {
            level = HOME_CONTROL;
        } else {
            ha_has_target = ha_unsent = false;
            ha_toggle(ha_index);
            set_note(ha_kind(ha.e[ha_index].id) == HA_SCENE ? "ausgelöst" : "geschaltet", now);
        }
    }
    home_update();
    hint_until = now + HINT_MS;
}

static void home_turn(int detents, uint32_t now)
{
    if (ha_status() != HA_READY || !group_count) return;
    if (level == HOME_GROUPS) {
        group_sel = wrap(group_sel + detents, group_count);
    } else if (level == HOME_DEVICES) {
        member_sel = wrap(member_sel + detents, member_count);
    } else if (member_count && ha.e[ha_index].has_value) {
        const ha_entity_t *e = &ha.e[ha_index];
        ha_target = ha_step(e, ha_has_target ? ha_target : e->value, detents);
        ha_has_target = ha_unsent = true;
        ha_turned = now;
        return;
    }
    home_update();
}

static void page_key(media_key_t key, uint32_t held_ms, uint32_t now)
{
    switch (page) {
    case PAGE_BRIGHT:
        if (key == KEY_TOP_RIGHT) {
            sleep_choice = (sleep_choice + 1) % 4;
            bright_changed = now | 1;
        } else {
            media(media_for_key(key, key != KEY_BOTTOM_LEFT, held_ms), now);
        }
        break;
    case PAGE_LIGHT:
        if (key == KEY_TOP_RIGHT) light.keys_on = !light.keys_on;
        else ring_choice = wrap(ring_choice + (key == KEY_BOTTOM_LEFT ? -1 : 1), RING_OFF + 1);
        bright_changed = now | 1;
        break;
    case PAGE_CLOCK:
    case PAGE_MUSIC:
        media(media_for_key(key, key != KEY_BOTTOM_LEFT, held_ms), now);
        break;
    case PAGE_MIC:
        if (key == KEY_TOP_RIGHT) {
            if (pc_alive) pc_request_mic_toggle();
            else media(MEDIA_MIC, now);
        } else {
            media(media_for_key(key, key != KEY_BOTTOM_LEFT, held_ms), now);
        }
        break;
    case PAGE_HOME:
        home_key(key, now);
        break;
    case PAGE_TIMER:
        if (key == KEY_TOP_RIGHT) countdown_toggle(&timer);
        else if (key == KEY_BOTTOM_RIGHT) countdown_reset(&timer);
        else countdown_preset(&timer);
        break;
    default:
        break;
    }
}

static void wake(uint32_t now)
{
    last_input = now;
    if (asleep) {
        asleep = false;
        hint_until = now + HINT_MS;
    }
}

bool ui_asleep(void)
{
    return asleep;
}

void ui_key(media_key_t key, bool pressed, uint32_t held_ms, uint32_t now)
{
    bool was_idle = now - last_input >= IDLE_MS;
    if (asleep) { // der erste Druck weckt nur
        wake(now);
        if (pressed) swallowed |= 1u << key;
        return;
    }
    last_input = now;
    if (swallowed >> key & 1) {
        if (!pressed) swallowed &= ~(1u << key);
        return;
    }
    if (pressed) led_key(&light, key, now);
    if (key == KEY_TOP_LEFT) {
        if (pressed) {
            top_left_down = true;
            top_left_since = now;
            return;
        }
        if (!top_left_down) return; // wurde schon als langer Druck verarbeitet
        top_left_down = false;
        if (timer.done) countdown_reset(&timer);
        else if (menu_open) menu_open = false; // kurz im Menue = abbrechen
        else show_page((page_t)((page + 1) % PAGE_COUNT), now);
        return;
    }
    // unten links wirkt beim Loslassen, weil langes Halten das WLAN vergisst
    bool act = key == KEY_BOTTOM_LEFT ? !pressed && held_ms < MEDIA_SHORT_PRESS_MS : pressed;
    if (!act) return;
    if (timer.done) { // jede Taste quittiert den Alarm
        countdown_reset(&timer);
        return;
    }
    if (menu_open) {
        if (key == KEY_TOP_RIGHT) {
            menu_open = false;
            show_page((page_t)menu_sel, now);
        } else if (key == KEY_BOTTOM_LEFT) {
            menu_open = false;
        } else {
            menu_sel = wrap(menu_sel + 1, PAGE_COUNT);
            menu_until = now + MENU_OPEN_MS;
        }
        return;
    }
    if (was_idle) hint_until = now + HINT_MS; // nach Pause kurz erklaeren, was die Tasten tun
    page_key(key, held_ms, now);
}

void ui_turn(int detents, uint32_t now)
{
    if (!detents) return;
    counted.turn_events++;
    counted.position += detents;
    if (asleep) {
        wake(now);
        return;
    }
    last_input = now;
    turned_until = now + 900;
    hint_until = 0; // wer dreht, will den Wert sehen
    if (timer.done) {
        countdown_reset(&timer);
        return;
    }
    if (menu_open) {
        menu_sel = wrap(menu_sel + detents, PAGE_COUNT);
        menu_until = now + MENU_OPEN_MS;
    } else if (page == PAGE_BRIGHT) {
        brightness += detents * 5;
        brightness = brightness < BRIGHT_MIN ? BRIGHT_MIN : brightness > BRIGHT_MAX ? BRIGHT_MAX : brightness;
        bright_changed = now | 1;
    } else if (page == PAGE_CLOCK || page == PAGE_MUSIC || page == PAGE_MIC) {
        int n = detents > 8 ? 8 : detents < -8 ? -8 : detents;
        for (; n > 0; n--) media(MEDIA_VOL_UP, now);
        for (; n < 0; n++) media(MEDIA_VOL_DOWN, now);
    } else if (page == PAGE_LIGHT) {
        ring_choice = wrap(ring_choice + detents, RING_OFF + 1);
        bright_changed = now | 1;
    } else if (page == PAGE_TIMER) {
        countdown_turn(&timer, detents);
    } else if (page == PAGE_HOME) {
        home_turn(detents, now);
    }
}

void ui_diag(ui_diag_t *out)
{
    *out = counted;
}

const char *ui_view(void)
{
    if (timer.done) return "alarm";
    if (menu_open) return "menue";
    if (page == PAGE_HOME) return level == HOME_GROUPS ? "home/gruppen" : level == HOME_DEVICES ? "home/geraete" : "home/regeln";
    static const char *ids[PAGE_COUNT] = { "uhr", "musik", "mikrofon", "home", "timer", "einstellungen", "licht" };
    return ids[page];
}

/* ---------- Darstellung ---------- */

static void icon_font(const lv_font_t *f)
{
    if (lv_obj_get_style_text_font(cookie_icon, LV_PART_MAIN) == f) return;
    lv_obj_set_style_text_font(cookie_icon, f, 0);
    lv_obj_set_height(cookie_icon, lv_font_get_line_height(f));
}

// Alles ausblenden; jede Ansicht zeigt dann nur, was sie braucht.
static void clear_view(void)
{
    lv_obj_t *all[] = { big_cookie, mic_cookie, small_cookie, cookie_icon, top, huge, second, value, name, line,
                        badge, side_left, side_right, rows[0], rows[1], rows[2], rows[3], qr };
    for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); i++) lv_obj_set_hidden(all[i], true);
}

static void show(lv_obj_t *o)
{
    lv_obj_set_hidden(o, false);
}

static void list_view(const palette_t *p, const char *head, const char *before, const char *selected,
                      const char *detail, const char *after, const char *after2)
{
    background(p->bg);
    ring_hide();
    lv_obj_align(top, LV_ALIGN_CENTER, 0, -84);
    say(top, head, p->main);
    pill_set(rows[0], before, p->box, p->text);
    pill_set(rows[1], selected, p->main, p->on);
    say(row_sub, detail, p->on);
    pill_set(rows[2], after, p->box, p->text);
    pill_set(rows[3], after2, p->box, p->text);
}

// QR-Code zur Einrichtungsseite, damit niemand die Adresse abtippen muss.
static void qr_view(const palette_t *p, const char *head, const net_status_t *net)
{
    static char shown[40];
    char url[40];
    snprintf(url, sizeof(url), "http://%s/", net->ip);
    if (strcmp(url, shown) != 0) {
        strcpy(shown, url);
        lv_qrcode_update(qr, shown, strlen(shown));
    }
    background(p->bg);
    ring_hide();
    lv_obj_align(top, LV_ALIGN_CENTER, 0, -70);
    say(top, head, p->main);
    show(qr);
    pill_set(badge, "scannen", p->main, p->on);
    lv_obj_align(badge, LV_ALIGN_CENTER, 0, 84);
}

static void simple_view(const palette_t *p, const char *head, const char *big, const char *below, const char *pill)
{
    background(p->bg);
    lv_obj_align(top, LV_ALIGN_CENTER, 0, -55);
    say(top, head, p->main);
    say(value, big, p->text);
    say(line, below, p->text);
    lv_obj_align(badge, LV_ALIGN_CENTER, 0, 73);
    pill_set(badge, pill, p->main, p->on);
}

static void render_clock(const net_status_t *net, bool pending, uint32_t now)
{
    static const char *days[] = { "So", "Mo", "Di", "Mi", "Do", "Fr", "Sa" };
    const palette_t *p = &BLUE;
    char hours[4] = "--", minutes[4] = "--", pill[96] = "", weather[48];
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    ha_weather_text(&ha, weather, sizeof(weather));
    if (tm.tm_year > 120) {
        snprintf(hours, sizeof(hours), "%02d", tm.tm_hour);
        snprintf(minutes, sizeof(minutes), "%02d", tm.tm_min);
        char *degree = strchr(weather, ' ');
        if (degree) *degree = '\0'; // im Datumsfeld nur die Temperatur
        snprintf(pill, sizeof(pill), "%s %d.%d.%s%s", days[tm.tm_wday], tm.tm_mday, tm.tm_mon + 1,
                 weather[0] ? " · " : "", weather);
    }
    background(p->bg);
    ring_hide();
    show(big_cookie);
    cookie_color(big_cookie, p->box);
    say(huge, hours, p->main);
    say(second, minutes, p->text);
    lv_obj_align(badge, LV_ALIGN_CENTER, 0, 77);
    pill_set(badge, !net->sta_connected ? "kein WLAN" : pending ? "prüfe Update" : now < note_until ? note : pill,
             p->main, p->on);
}

static void render_music(uint32_t now)
{
    const palette_t *p = &PURPLE;
    const char *artist = "Musik", *title = ble_media_connected() ? "Drehen für Lautstärke" : "Mit Bluetooth koppeln";
    int volume = -1;
    bool playing = false;
    int found = ha_now_playing(&ha);
    if (pc_alive) {
        artist = pc.artist[0] ? pc.artist : "Musik";
        title = pc.title[0] ? pc.title : "nichts läuft";
        volume = pc.volume;
        playing = pc.playing;
    } else if (found >= 0) { // z. B. Spotify- oder Fernseher-Integration in Home Assistant
        const ha_entity_t *e = &ha.e[found];
        artist = e->media_artist[0] ? e->media_artist : e->name;
        title = e->media_title;
        volume = e->has_value ? (int)(e->value + 0.5f) : -1;
        playing = strcmp(e->state, "playing") == 0;
    }
    background(p->bg);
    ring_progress(volume < 0 ? (ble_media_connected() ? 1000 : 0) : volume * 10, 135, 270, true, p->main, p->box);
    if (playing) ring_phase((now / 700 * 3) % 360);
    lv_obj_align(top, LV_ALIGN_CENTER, 0, -57);
    say(top, now < note_until ? note : artist, p->main);
    lv_obj_set_height(name, lv_font_get_line_height(font_title) * 2);
    lv_obj_align(name, LV_ALIGN_CENTER, 0, -13);
    say(name, title, p->text);
    show(small_cookie);
    cookie_color(small_cookie, p->main);
    show(cookie_icon);
    say(cookie_icon, playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY, p->on);
    pill_set(side_left, LV_SYMBOL_PREV, p->box, p->text);
    pill_set(side_right, LV_SYMBOL_NEXT, p->box, p->text);
}

static void render_mic(uint32_t now)
{
    int m = mic_state();
    const palette_t *p = m == 1 ? &RED : m == 0 ? &GREEN : &PURPLE;
    background(p->bg);
    ring_hide();
    show(mic_cookie);
    cookie_color(mic_cookie, p->main);
    icon_font(font_value);
    lv_obj_align(cookie_icon, LV_ALIGN_CENTER, 0, -22);
    show(cookie_icon);
    say(cookie_icon, m == 1 ? LV_SYMBOL_MUTE : m == 0 ? LV_SYMBOL_VOLUME_MAX : "?", p->on);
    lv_obj_align(line, LV_ALIGN_CENTER, 0, 58);
    say(line, m == 1 ? "Stumm" : m == 0 ? "Mikro an" : "Mikrofon", p->text);
    lv_obj_align(badge, LV_ALIGN_CENTER, 0, 86);
    const char *hint = !ble_media_connected() && !pc_alive ? "nicht gekoppelt" : now < note_until ? "gesendet" : m < 0 ? "umschalten" : "";
    pill_set(badge, hint, p->box, p->text);
}

static void render_home(const net_status_t *net, uint32_t now)
{
    const palette_t *p = &GREEN;
    ha_status_t st = ha_status();
    if ((st == HA_NOT_CONFIGURED || st == HA_BAD_TOKEN) && net->sta_connected) {
        qr_view(p, st == HA_BAD_TOKEN ? "Token falsch" : "Home einrichten", net);
        return;
    }
    if (st != HA_READY || !group_count) {
        ring_hide();
        simple_view(p, "Home", "...", st == HA_READY ? "keine Geräte" : "verbinde", "");
        return;
    }
    if (level == HOME_GROUPS) {
        char count[24];
        snprintf(count, sizeof(count), "%d %s", groups[group_sel].count, groups[group_sel].count == 1 ? "Gerät" : "Geräte");
        list_view(p, "Home",
                  group_count > 2 ? groups[wrap(group_sel - 1, group_count)].name : "",
                  groups[group_sel].name, count,
                  group_count > 1 ? groups[wrap(group_sel + 1, group_count)].name : "",
                  group_count > 3 ? groups[wrap(group_sel + 2, group_count)].name : "");
        return;
    }
    if (!member_count) return;
    const ha_entity_t *e = &ha.e[ha_index];
    ha_kind_t k = ha_kind(e->id);
    float v = ha_has_target ? ha_target : e->value;
    bool has = ha_has_target || e->has_value;
    char num[16] = "", detail[48];
    if (has && k == HA_CLIMATE) snprintf(num, sizeof(num), "%d.%d°", (int)v, (int)(v * 10) % 10);
    else if (has) snprintf(num, sizeof(num), "%d%%", (int)(v + 0.5f));
    const char *state = k == HA_SCENE ? "Szene" : ha_state_de(e->state);
    if (level == HOME_DEVICES) {
        bool off = !strcmp(e->state, "off") || !strcmp(e->state, "closed");
        snprintf(detail, sizeof(detail), "%s%s%s%s", state, has && !off ? " · " : "", has && !off ? num : "",
                 ha_fav_has(favorites, e->id) ? "  " LV_SYMBOL_OK : "");
        list_view(p, now < note_until ? note : groups[group_sel].name,
                  member_count > 2 ? ha.e[members[wrap(member_sel - 1, member_count)]].name : "",
                  e->name, detail,
                  member_count > 1 ? ha.e[members[wrap(member_sel + 1, member_count)]].name : "",
                  member_count > 3 ? ha.e[members[wrap(member_sel + 2, member_count)]].name : "");
        return;
    }
    p = k == HA_LIGHT ? &ORANGE : k == HA_CLIMATE ? &RED : k == HA_MEDIA ? &PURPLE : &GREEN;
    int share = !has ? 0 : k == HA_CLIMATE ? (int)((v - 5) * 40) : (int)(v * 10);
    ring_progress(share, 135, 270, true, p->main, p->box);
    ring_phase((int)(share / 4));
    const char *kind = k == HA_LIGHT ? "Helligkeit" : k == HA_COVER ? "Position" : k == HA_CLIMATE ? "Temperatur" :
                       k == HA_MEDIA ? "Lautstärke" : "Stufe";
    simple_view(p, now < note_until ? note : kind, has ? num : "--", e->name, ha_has_target ? "..." : state);
}

static void render_timer(uint32_t now)
{
    const palette_t *p = &ORANGE;
    uint32_t s = (countdown_left_ms(&timer) + 999) / 1000;
    char t[16], head[24];
    if (s >= 6000) snprintf(t, sizeof(t), "%u:%02u h", (unsigned)(s / 3600), (unsigned)(s / 60 % 60));
    else snprintf(t, sizeof(t), "%02u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
    snprintf(head, sizeof(head), "Timer %d min", timer.set_min);
    ring_progress((int)((uint64_t)countdown_left_ms(&timer) * 1000 / ((uint64_t)timer.set_min * 60000)),
                  -90, 360, true, p->main, p->box);
    if (timer.running) ring_phase((now / 1000 * 4) % 360);
    simple_view(p, head, t, timer.running ? "läuft" : "drehen: Minuten", timer.running ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
}

static void render_alarm(uint32_t now)
{
    bool flip = (now / 500) % 2;
    background(flip ? ORANGE.box : ORANGE.bg);
    ring_hide();
    show(big_cookie);
    cookie_color(big_cookie, ORANGE.main);
    lv_obj_align(value, LV_ALIGN_CENTER, 0, -14);
    say(value, "Zeit", ORANGE.on);
    lv_obj_align(line, LV_ALIGN_CENTER, 0, 30);
    say(line, "ist um", ORANGE.on);
}

static void render_brightness(const net_status_t *net, uint32_t now)
{
    const palette_t *p = &YELLOW;
    char s[8], pill[24], below[48];
    snprintf(s, sizeof(s), "%d%%", brightness);
    if (SLEEP_MIN[sleep_choice]) snprintf(pill, sizeof(pill), "aus: %d min", SLEEP_MIN[sleep_choice]);
    else snprintf(pill, sizeof(pill), "aus: nie");
    snprintf(below, sizeof(below), "%s", net->sta_connected ? net->ip : "kein WLAN");
    ring_progress((brightness - BRIGHT_MIN) * 1000 / (BRIGHT_MAX - BRIGHT_MIN), 135, 270, true, p->main, p->box);
    simple_view(p, now < note_until ? note : esp_app_get_description()->version, s, below, pill);
}

static void render_light(void)
{
    const palette_t *p = &PURPLE;
    ring_segments(RING_SCREEN, RING_OFF + 1, ring_choice);
    simple_view(p, "Licht im Kreis", "", "drehen: Farbe", light.keys_on ? "Tasten: an" : "Tasten: aus");
    lv_obj_set_height(name, lv_font_get_line_height(font_title));
    lv_obj_align(name, LV_ALIGN_CENTER, 0, -10);
    say(name, RING_NAME[ring_choice], p->text);
}

static void render_menu(void)
{
    const palette_t *p = PALETTE[menu_sel];
    list_view(p, "Seite wählen", PAGE_NAME[wrap(menu_sel - 1, PAGE_COUNT)], PAGE_NAME[menu_sel], "oben rechts: öffnen",
              PAGE_NAME[wrap(menu_sel + 1, PAGE_COUNT)], PAGE_NAME[wrap(menu_sel + 2, PAGE_COUNT)]);
}

// Was die vier Tasten gerade tun, in Worten.
static void render_hints(bool visible)
{
    const char *k[4] = { "Seite", "Play", "zurück", "weiter" };
    if (page == PAGE_MIC) k[1] = "Mikro";
    if (page == PAGE_HOME) {
        bool fav = member_count && ha_fav_has(favorites, ha.e[ha_index].id);
        k[1] = level == HOME_GROUPS ? "öffnen" : level == HOME_CONTROL ? "an/aus" :
               member_count && ha.e[ha_index].has_value ? "regeln" : "schalten";
        k[2] = level == HOME_GROUPS ? "davor" : "zurück";
        k[3] = level == HOME_GROUPS ? "danach" : fav ? "Fav -" : "Fav +";
    }
    if (page == PAGE_BRIGHT) k[1] = "Aus nach";
    if (page == PAGE_LIGHT) k[1] = "Tasten", k[2] = "davor", k[3] = "danach";
    if (page == PAGE_TIMER) {
        k[1] = timer.running ? "Pause" : "Start";
        k[2] = "5/10/25";
        k[3] = "neu";
    }
    const palette_t *p = PALETTE[page];
    for (int i = 0; i < 4; i++) pill_set(hints[i], visible ? k[i] : "", 0xf2f2f5, p->on);
}

void ui_message(const char *s)
{
    lvgl_port_lock(0);
    lv_obj_set_hidden(content, true);
    background(0x000000);
    lv_obj_set_hidden(message, false);
    color(message, 0xeef0f5);
    text(message, s);
    lvgl_port_unlock();
}

// Farbe und Anzeige des Kreises aus der aktuellen Lage
static void update_light(bool idle, bool night, uint32_t now)
{
    page_t shown = menu_open ? (page_t)menu_sel : page;
    light.asleep = asleep;
    light.idle = idle;
    light.night = night;
    light.alarm = timer.done;
    light.muted = mic_state() == 1;
    light.ring_on = ring_choice != RING_OFF;
    light.color = ring_choice > RING_AUTO && ring_choice < RING_OFF ? (led_color_t)(ring_choice - 1) : PAGE_LIGHTS[shown];
    light.gauge = -1;
    if (menu_open) {
        // Menue: voller Kreis in der Farbe der gewaehlten Seite
    } else if (timer.running) {
        light.gauge = (int)((uint64_t)countdown_left_ms(&timer) * 1000 / ((uint64_t)timer.set_min * 60000));
    } else if (page == PAGE_LIGHT && !idle) {
        light.gauge = 1000;
    } else if (now < turned_until && page == PAGE_BRIGHT) {
        light.gauge = brightness * 10;
    } else if (now < turned_until && page == PAGE_HOME && level == HOME_CONTROL && member_count && ha_has_target) {
        const ha_entity_t *e = &ha.e[ha_index];
        light.gauge = ha_kind(e->id) == HA_CLIMATE ? (int)((ha_target - 5) * 40) : (int)(ha_target * 10);
    }
    led_out_t out = led_pattern(&light, now);
    if (out.segments != counted.segments) counted.ring_changes++, counted.segments = out.segments;
    leds_apply(out);
}

void ui_tick(uint32_t now, uint32_t dt, const net_status_t *net, bool pending)
{
    now_cache = now;
    if (countdown_tick(&timer, dt)) {
        page = PAGE_TIMER;
        menu_open = false;
        last_input = now;
    }
    ha_snapshot(&ha);
    home_update();
    pc_alive = pc_get(&pc);
    if (top_left_down && !menu_open && now - top_left_since >= MENU_HOLD_MS) {
        top_left_down = false;
        menu_open = true;
        menu_sel = page;
        menu_until = now + MENU_OPEN_MS;
        last_input = now;
    }
    if (menu_open && now >= menu_until) menu_open = false;
    // Stromsparen: Display und LEDs aus; Wecken durch Taste, Drehen, Alarm oder Ausfall
    int limit = SLEEP_MIN[sleep_choice];
    bool quiet = !timer.running && !timer.done && !net->ap_active;
    if (timer.done) wake(now);
    else if (!asleep && limit && quiet && now - last_input >= (uint32_t)limit * 60000u) asleep = true;
    if (ha_unsent && now - ha_turned >= HA_SEND_QUIET) {
        ha_unsent = false;
        ha_set(ha_index, ha_target);
    }
    if (ha_has_target && !ha_unsent && now - ha_turned >= HA_HOLD_TARGET) ha_has_target = false;
    if (bright_changed && now - bright_changed >= 3000) {
        bright_changed = 0;
        save_brightness();
    }

    bool idle = now - last_input >= IDLE_MS;
    if (idle && !timer.running && !timer.done) {
        page = PAGE_CLOCK;
        menu_open = false;
    }
    time_t wall = time(NULL);
    struct tm clock_now;
    localtime_r(&wall, &clock_now);
    bool night = clock_now.tm_year > 120 && (clock_now.tm_hour >= 23 || clock_now.tm_hour < 7);
    int rest = night ? BRIGHT_MIN : (brightness + 1) / 2;
    update_light(idle, night, now);
    int want = timer.done ? ((now / 500) % 2 ? BRIGHT_MAX : BRIGHT_MIN) : asleep ? 0 : idle ? rest : brightness;
    if (want != applied) {
        applied = want;
        backlight_set(want);
    }

    static uint32_t last_draw;
    if (asleep || now - last_draw < 50) return; // im Schlaf nichts zeichnen
    last_draw = now;

    if (net->ap_active) {
        char s[160];
        snprintf(s, sizeof(s), "WLAN einrichten\n\n%s\nPasswort\n%s\n\nhttp://192.168.4.1", net->ap_ssid, net->ap_pass);
        ui_message(s);
        return;
    }
    lvgl_port_lock(0);
    lv_obj_set_hidden(message, true);
    lv_obj_set_hidden(content, false);

    // Ansicht neu aufbauen; unveraenderte Werte loesen kein Neuzeichnen aus
    static char shown[32];
    bool entered = strcmp(shown, ui_view()) != 0;
    if (entered) {
        snprintf(shown, sizeof(shown), "%s", ui_view());
        clear_view();
        lv_obj_set_height(name, lv_font_get_line_height(font_title) * 2);
        lv_obj_align(value, LV_ALIGN_CENTER, 0, -8);
        lv_obj_align(line, LV_ALIGN_CENTER, 0, 33);
        icon_font(font_title);
        lv_obj_align(cookie_icon, LV_ALIGN_CENTER, 0, 50);
        lv_obj_align(badge, LV_ALIGN_CENTER, 0, 73);
    }
    if (timer.done) render_alarm(now);
    else if (menu_open) render_menu();
    else if (page == PAGE_CLOCK) render_clock(net, pending, now);
    else if (page == PAGE_MUSIC) render_music(now);
    else if (page == PAGE_MIC) render_mic(now);
    else if (page == PAGE_HOME) render_home(net, now);
    else if (page == PAGE_TIMER) render_timer(now);
    else if (page == PAGE_LIGHT) render_light();
    else render_brightness(net, now);
    render_hints(now < hint_until && !menu_open && !timer.done);
    if (entered) { // sanft einblenden
        lv_obj_t *parts[] = { top, huge, second, value, name, line };
        for (int i = 0; i < 6; i++) lv_obj_fade_in(parts[i], 160, 0);
    }
    lvgl_port_unlock();
}
