// Bedientests: die echten Oberflaechen-Dateien auf dem PC, mit nachgestellten Tasten und Daten.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
size_t __sanitizer_get_current_allocated_bytes(void); // von AddressSanitizer
#include "ble_media.h"
#include "display.h"
#include "ha.h"
#include "leds.h"
#include "lvgl.h"
#include "pc.h"
#include "ui.h"

/* ---------- nachgestellte Umgebung ---------- */
static ha_model_t model;
static ha_status_t ha_state = HA_READY;
static int light = -1, sent[64], sent_count, toggles, last_toggle = -1, sets, last_set = -1;
static float last_value;
void backlight_set(uint8_t p) { light = p; }
bool ble_media_connected(void) { return true; }
void ble_media_send(media_t m) { if (sent_count < 64) sent[sent_count] = m; sent_count++; }
ha_status_t ha_status(void) { return ha_state; }
void ha_snapshot(ha_model_t *out) { *out = model; }
int ha_device_count(void) { return model.count; }
void ha_toggle(int i) { toggles++; last_toggle = i; }
void ha_set(int i, float v) { sets++; last_set = i; last_value = v; }
static int mic_known = -1;
int pc_mic(void) { return mic_known; }
bool pc_get(pc_info_t *out) { memset(out, 0, sizeof(*out)); return false; }
void pc_request_mic_toggle(void) {}
static led_out_t lamp;
void leds_apply(led_out_t o) { lamp = o; }
#define RED_RING (lamp.segments == LED_ALL && lamp.red && !lamp.green && !lamp.blue)

static uint32_t now = 1000;
static uint32_t tick(void) { return now; }
static uint32_t frame[240 * 240];
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *px) { (void)a; (void)px; lv_display_flush_ready(d); }
static net_status_t net = { .has_credentials = true, .sta_connected = true, .ip = "192.168.1.50" };

/* ---------- Bedienung ---------- */
static void wait_ms(uint32_t ms, uint32_t step)
{
    for (uint32_t t = 0; t < ms; t += step) {
        now += step;
        ui_tick(now, step, &net, false);
        lv_timer_handler();
    }
}
static void settle(void) { wait_ms(400, 20); }
static void hold(media_key_t k, uint32_t ms)
{
    ui_key(k, true, 0, now);
    wait_ms(ms, 20);
    ui_key(k, false, ms, now);
    settle();
}
static void press(media_key_t k) { hold(k, 80); }
static void turn(int d) { ui_turn(d, now); settle(); }
static void menu_to(int steps) { hold(KEY_TOP_LEFT, 800); turn(steps); press(KEY_TOP_RIGHT); }
static void reset_log(void) { sent_count = toggles = sets = 0; }

static int failures, checks;
#define CHECK(cond, what) do { checks++; if (!(cond)) { failures++; printf("FEHLER: %s (Ansicht %s, Zeile %d)\n", what, ui_view(), __LINE__); } } while (0)
#define VIEW(v) CHECK(strcmp(ui_view(), v) == 0, "erwartet " v)

static void shot(const char *name)
{
    static int n;
    wait_ms(3000, 50); // Tastenhilfe ausblenden lassen
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(NULL);
    char path[256];
    snprintf(path, sizeof(path), "%02d_%s.ppm", ++n, name);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6 240 240 255\n");
    for (int i = 0; i < 240 * 240; i++) {
        unsigned char rgb[3] = { frame[i] >> 16, frame[i] >> 8, frame[i] };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static void shot_now(const char *name)
{
    static char path[256];
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(NULL);
    snprintf(path, sizeof(path), "90_%s.ppm", name);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6 240 240 255\n");
    for (int i = 0; i < 240 * 240; i++) {
        unsigned char rgb[3] = { frame[i] >> 16, frame[i] >> 8, frame[i] };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static void load_home(void)
{
    ha_apply_discovery(&model, "weather.zuhause|;light.decke|Wohnzimmer;light.stehlampe|Wohnzimmer;cover.rollo|Küche;"
                               "switch.kaffee|Küche;media_player.spotify|;scene.abend|;");
    cJSON *j = cJSON_Parse("{\"a\":{\"weather.zuhause\":{\"s\":\"partlycloudy\",\"a\":{\"temperature\":7}},"
        "\"light.decke\":{\"s\":\"on\",\"a\":{\"friendly_name\":\"Deckenlicht\",\"brightness\":166}},"
        "\"light.stehlampe\":{\"s\":\"off\",\"a\":{\"friendly_name\":\"Stehlampe am Sofa\"}},"
        "\"cover.rollo\":{\"s\":\"open\",\"a\":{\"friendly_name\":\"Rollladen\",\"current_position\":80}},"
        "\"switch.kaffee\":{\"s\":\"off\",\"a\":{\"friendly_name\":\"Kaffeemaschine\"}},"
        "\"media_player.spotify\":{\"s\":\"playing\",\"a\":{\"media_title\":\"Nächtliche Fahrt\",\"media_artist\":\"Die Beispielband\",\"volume_level\":0.42}},"
        "\"scene.abend\":{\"s\":\"unknown\",\"a\":{\"friendly_name\":\"Abendlicht\"}}}}");
    ha_apply_event(&model, j);
    cJSON_Delete(j);
}

static void scenarios(void)
{
    settle(); VIEW("uhr");
    shot("Uhr");
    reset_log(); turn(2);
    CHECK(sent_count == 2 && sent[0] == MEDIA_VOL_UP, "Uhr: zwei Rasten = zweimal lauter");
    reset_log(); turn(-1);
    CHECK(sent_count == 1 && sent[0] == MEDIA_VOL_DOWN, "Uhr: leiser");

    press(KEY_TOP_LEFT); VIEW("musik");
    shot_now("Tastenhilfe");
    shot("Musik");
    reset_log(); press(KEY_TOP_RIGHT);
    CHECK(sent_count == 1 && sent[0] == MEDIA_PLAY_PAUSE, "Play/Pause genau einmal");
    reset_log(); press(KEY_BOTTOM_LEFT);
    CHECK(sent_count == 1 && sent[0] == MEDIA_PREV, "voriger Titel");
    reset_log(); press(KEY_BOTTOM_RIGHT);
    CHECK(sent_count == 1 && sent[0] == MEDIA_NEXT, "naechster Titel");
    reset_log(); hold(KEY_BOTTOM_LEFT, 1500);
    CHECK(sent_count == 0, "langes Halten springt keinen Titel");

    press(KEY_TOP_LEFT); VIEW("mikrofon");
    reset_log(); press(KEY_TOP_RIGHT);
    CHECK(sent_count == 1 && sent[0] == MEDIA_MIC, "Mikrofontaste");
    shot("Mikrofon");

    // Seitenmenue
    hold(KEY_TOP_LEFT, 800); VIEW("menue");
    shot("Seitenmenue");
    hold(KEY_TOP_LEFT, 800); turn(0);
    press(KEY_TOP_LEFT); CHECK(strcmp(ui_view(), "menue") != 0, "kurz oben links schliesst das Menue");
    hold(KEY_TOP_LEFT, 800); wait_ms(9000, 100); CHECK(strcmp(ui_view(), "menue") != 0, "Menue schliesst von selbst");
    press(KEY_TOP_LEFT);
    menu_to(0);
    while (strncmp(ui_view(), "home", 4) != 0) press(KEY_TOP_LEFT);

    // Home: Gruppen -> Geraete -> Regeln
    VIEW("home/gruppen");
    shot("Home Gruppen");
    press(KEY_TOP_RIGHT); VIEW("home/geraete"); // erste Gruppe: Raum Kueche (Rollladen, Kaffeemaschine)
    shot("Home Geraete");
    reset_log(); turn(1); press(KEY_TOP_RIGHT);
    CHECK(toggles == 1 && last_toggle == 4, "Schalter wird direkt geschaltet"); // 4 = Kaffeemaschine
    VIEW("home/geraete");
    turn(-1); press(KEY_TOP_RIGHT); VIEW("home/regeln");
    shot("Home Regeln");
    reset_log(); turn(-2); wait_ms(600, 20);
    CHECK(sets == 1 && last_set == 3 && (int)last_value == 70, "Rollladen 80 -> 70, einmal gesendet"); // 3 = Rollladen
    reset_log(); press(KEY_TOP_RIGHT);
    CHECK(toggles == 1 && last_toggle == 3, "oben rechts schaltet um");
    press(KEY_BOTTOM_RIGHT);
    press(KEY_BOTTOM_LEFT); VIEW("home/geraete");
    press(KEY_BOTTOM_LEFT); VIEW("home/gruppen");
    press(KEY_TOP_RIGHT); VIEW("home/geraete"); // Favoritengruppe steht jetzt davor oder die gewaehlte bleibt
    press(KEY_BOTTOM_LEFT);

    // Timer
    while (strcmp(ui_view(), "timer") != 0) press(KEY_TOP_LEFT);
    press(KEY_BOTTOM_LEFT);          // Vorwahl 10 min
    press(KEY_TOP_RIGHT);            // Start
    shot("Timer");
    wait_ms(10 * 60000, 500);
    VIEW("alarm");
    shot("Timer fertig");
    reset_log(); press(KEY_TOP_RIGHT); VIEW("timer");
    wait_ms(2000, 100); CHECK(strcmp(ui_view(), "alarm") != 0, "Alarm quittiert");

    // Ruhe und Stromsparen
    while (strcmp(ui_view(), "musik") != 0) press(KEY_TOP_LEFT);
    wait_ms(61000, 500); VIEW("uhr");
    CHECK(!ui_asleep() && light > 0, "nach 1 min gedimmt, noch an");
    wait_ms(5 * 60000, 1000);
    CHECK(ui_asleep() && light == 0, "nach 5 min Display aus");
    reset_log(); press(KEY_TOP_RIGHT);
    CHECK(!ui_asleep() && sent_count == 0 && light > 0, "erster Druck weckt nur");
    press(KEY_TOP_RIGHT); CHECK(sent_count == 1, "zweiter Druck wirkt");
    wait_ms(6 * 60000, 1000); reset_log(); turn(3);
    CHECK(!ui_asleep() && sent_count == 0, "Drehen weckt ohne Lautstaerke");
    wait_ms(6 * 60000, 1000); reset_log(); press(KEY_TOP_LEFT);
    CHECK(!ui_asleep() && strcmp(ui_view(), "uhr") == 0, "Wecken mit oben links blaettert nicht");

    // Einstellungen: Display aus auf "nie"
    while (strcmp(ui_view(), "einstellungen") != 0) press(KEY_TOP_LEFT);
    int before = light; turn(2); CHECK(light == before + 10, "Helligkeit in 5er-Schritten");
    shot("Einstellungen");
    press(KEY_TOP_RIGHT); press(KEY_TOP_RIGHT);
    wait_ms(20 * 60000, 2000); CHECK(!ui_asleep(), "nie ausschalten");
    while (strcmp(ui_view(), "einstellungen") != 0) press(KEY_TOP_LEFT);
    press(KEY_TOP_RIGHT); press(KEY_TOP_RIGHT); // zurueck auf 5 min

    // Licht: Seitenwechsel zeigt die Farbe, Tasten weiss, gedrueckte gelb
    while (strcmp(ui_view(), "musik") != 0) press(KEY_TOP_LEFT);
    CHECK(lamp.segments == LED_ALL && lamp.red == 255 && lamp.blue == 60 && lamp.green == 0, "Musik: Kreis pink");
    CHECK(lamp.keys == LED_KEYS_FULL && lamp.yellow == 0, "Tasten weiss");
    wait_ms(3000, 100); CHECK(lamp.segments == LED_ALL && lamp.red == 255, "Kreis bleibt an");
    ui_key(KEY_BOTTOM_RIGHT, true, 0, now); wait_ms(40, 20); CHECK(lamp.yellow == 8, "gedrueckte Taste gelb");
    ui_key(KEY_BOTTOM_RIGHT, false, 80, now); settle(); CHECK(lamp.yellow == 0, "danach wieder weiss");
    turn(1); CHECK(lamp.segments == LED_ALL, "Drehen: Kreis bleibt ruhig");
    while (strcmp(ui_view(), "licht") != 0) press(KEY_TOP_LEFT);
    CHECK(lamp.segments == LED_ALL, "Licht-Seite zeigt Vorschau");
    shot("Licht"); CHECK(lamp.segments == LED_ALL, "bleibt an");
    turn(1); CHECK(lamp.green == 0 && lamp.blue == 0, "Rot gewaehlt");
    turn(1); CHECK(lamp.green == 45 && lamp.blue == 0, "Orange gewaehlt");
    turn(6); CHECK(lamp.segments == 0, "Kreis aus");
    press(KEY_TOP_RIGHT); CHECK(lamp.keys == 0, "Tastenlicht aus");
    press(KEY_TOP_LEFT); CHECK(lamp.segments == 0 && lamp.keys == 0, "bleibt auf anderen Seiten aus");
    while (strcmp(ui_view(), "licht") != 0) press(KEY_TOP_LEFT);
    press(KEY_TOP_RIGHT); turn(1); CHECK(lamp.keys == LED_KEYS_FULL && lamp.segments == LED_ALL, "wieder an, wie Seite");

    // Timer laeuft: Kreis zaehlt herunter
    while (strcmp(ui_view(), "timer") != 0) press(KEY_TOP_LEFT);
    press(KEY_TOP_RIGHT); CHECK(lamp.segments == LED_ALL && lamp.green == 45, "Timer voll, orange");
    wait_ms(6 * 60000, 1000); CHECK(__builtin_popcount(lamp.segments) == 2, "zwei Fuenftel uebrig");
    wait_ms(4 * 60000 + 2000, 500); VIEW("alarm"); CHECK(lamp.segments == LED_ALL, "Alarm leuchtet");
    press(KEY_TOP_RIGHT); press(KEY_BOTTOM_RIGHT);

    // Mikrofon: erst unbekannt, nach Meldung vom PC der echte Stand samt Warnlicht
    while (strcmp(ui_view(), "mikrofon") != 0) press(KEY_TOP_LEFT);
    CHECK(!RED_RING, "unbekannt: kein Warnlicht");
    shot("Mikrofon unbekannt");
    reset_log(); press(KEY_TOP_RIGHT); CHECK(sent_count == 1 && sent[0] == MEDIA_MIC, "sendet Mikrofontaste");
    mic_known = 1; settle(); CHECK(RED_RING, "stumm: Kreis rot"); shot("Mikrofon stumm");
    mic_known = 0; settle(); CHECK(!RED_RING, "an: Warnlicht weg"); shot("Mikrofon an");

    load_home(); mic_known = -1;

    // Einrichtung ohne Daten
    ha_state = HA_NOT_CONFIGURED;
    while (strncmp(ui_view(), "home", 4) != 0) press(KEY_TOP_LEFT);
    press(KEY_TOP_RIGHT); turn(3);
    shot("Home einrichten");
    ha_state = HA_READY;
    net.ap_active = true; strcpy(net.ap_ssid, "G-Knob-1A2B"); strcpy(net.ap_pass, "abcd2345efgh"); settle();
    shot("WLAN einrichten");
    net.ap_active = false; settle(); press(KEY_TOP_LEFT);
}

// Wildes Druecken und Drehen mit wechselnden Daten: darf nie abstuerzen.
static void fuzz(int rounds)
{
    srand(1);
    for (int i = 0; i < rounds; i++) {
        int r = rand() % 100;
        if (r < 35) { media_key_t k = rand() % 4; ui_key(k, true, 0, now); wait_ms(rand() % 5 ? 40 : 900, 20); ui_key(k, false, rand() % 1500, now); }
        else if (r < 65) ui_turn(rand() % 21 - 10, now);
        else if (r < 70) ha_state = rand() % 4;
        else if (r < 71) { // ploetzlich andere Geraetezahl
            char list[HA_MAX * 48] = ""; int n = rand() % (HA_MAX + 1);
            for (int k = 0; k < n; k++) sprintf(list + strlen(list), "light.sehr_langer_name_%d|Raum %d;", k, k % 30);
            ha_apply_discovery(&model, list);
        }
        else if (r < 72) { mic_known = rand() % 3 - 1; }
        else if (r < 73) load_home();
        else if (r == 73) wait_ms(400000, 5000);
        wait_ms(20 + rand() % 200, 20);
        if (i % 2000 == 1999) printf("Speicher nach %d Aktionen: %zu KB\n", i + 1, __sanitizer_get_current_allocated_bytes() / 1024);
    }
}

int main(int argc, char **argv)
{
    load_home();
    lv_init();
    lv_tick_set_cb(tick);
    lv_display_t *d = lv_display_create(240, 240);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_XRGB8888);
    lv_display_set_buffers(d, frame, NULL, sizeof(frame), LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(d, flush);
    ui_init();
    last_toggle = last_set = -1;
    scenarios();
    printf("Szenarien: %d Pruefungen, %d Fehler\n", checks, failures);
    ha_state = HA_READY; load_home();
    fuzz(argc > 1 ? atoi(argv[1]) : 1500);
    puts("Zufallstest ohne Absturz");
    return failures != 0;
}
