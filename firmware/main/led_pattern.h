// Reine Logik der LEDs: was Kreis und Tasten gerade zeigen sollen. Anschluesse: docs/hardware.md
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define LED_SEGMENTS 5    // Kreis, im Uhrzeigersinn ab oben
#define LED_ALL      0x1f
#define LED_RING_REST  30 // Helligkeit des Kreises in Ruhe, Prozent
#define LED_RING_NIGHT 8
#define LED_KEY_MS   300
#define LED_ALERT_MS 10000
#define LED_KEYS_FULL  100
#define LED_KEYS_REST  12
#define LED_KEYS_NIGHT 4

// Rot (GPIO1) ist in jeder Farbe voll an; Gruen und Blau werden dazugemischt.
typedef enum { LC_RED, LC_ORANGE, LC_YELLOW, LC_LIME, LC_PINK, LC_PURPLE, LC_WHITE, LC_COUNT } led_color_t;

static inline void led_mix(led_color_t c, uint8_t *green, uint8_t *blue)
{
    static const uint8_t mix[LC_COUNT][2] = {
        { 0, 0 }, { 45, 0 }, { 140, 0 }, { 255, 0 }, { 0, 60 }, { 0, 255 }, { 255, 210 },
    };
    *green = mix[c][0];
    *blue = mix[c][1];
}

typedef struct {
    // Lage
    bool asleep, idle, night, alarm, muted, keys_on, ring_on;
    led_color_t color; // Farbe der Seite oder die gewaehlte
    int gauge;         // 0..1000 als Anzahl Abschnitte, -1 keine
    // Ereignisse
    int key; // 0..3 = oben links, oben rechts, unten links, unten rechts
    uint32_t key_until, alert_until;
} led_state_t;

typedef struct {
    uint8_t segments;      // Bit i = Abschnitt i leuchtet
    uint8_t red, green, blue; // Farbanteile 0..255
    uint8_t keys;          // Helligkeit der Tastensymbole 0..100
    uint8_t yellow;        // Bit je Taste: gelb statt weiss
} led_out_t;

static inline void led_key(led_state_t *s, int key, uint32_t now)
{
    s->key = key;
    s->key_until = now + LED_KEY_MS;
}

static inline uint8_t led_gauge(int value) // ab dem ersten Wert ueber 0 mindestens ein Abschnitt
{
    if (value <= 0) return 0;
    int n = (value * LED_SEGMENTS + 500) / 1000;
    n = n < 1 ? 1 : n > LED_SEGMENTS ? LED_SEGMENTS : n;
    return (uint8_t)((1u << n) - 1);
}

static inline led_out_t led_pattern(const led_state_t *s, uint32_t now)
{
    led_out_t o = {0};
    bool blink = (now / 300) % 2 == 0;
    led_color_t c = s->color;

    // Kreis, wichtigstes zuerst; Warnungen gelten auch, wenn der Kreis sonst ausgeschaltet ist
    int level = s->night && s->idle ? LED_RING_NIGHT : s->idle ? LED_RING_REST : 100;
    if (s->alarm) o.segments = LED_ALL, c = blink ? LC_RED : LC_WHITE, level = 100;
    else if (s->muted && s->asleep) o.segments = LED_ALL, c = LC_RED, level = LED_RING_REST;
    else if (s->asleep) o.segments = 0;
    else if (now < s->alert_until) o.segments = blink ? LED_ALL : 0, c = LC_RED, level = 100;
    else if (s->muted) o.segments = LED_ALL, c = LC_RED;
    else if (!s->ring_on) o.segments = 0;
    else if (s->gauge >= 0) o.segments = led_gauge(s->gauge);
    else o.segments = LED_ALL;
    led_mix(c, &o.green, &o.blue);
    o.red = o.segments ? 255 : 0;
    o.red = (uint8_t)(o.red * level / 100);
    o.green = (uint8_t)(o.segments ? o.green * level / 100 : 0);
    o.blue = (uint8_t)(o.segments ? o.blue * level / 100 : 0);

    // Tasten: weiss beleuchtet, die gedrueckte gelb
    if (s->alarm) o.keys = blink ? LED_KEYS_FULL : 0, o.yellow = 0x0f;
    else if (s->asleep || !s->keys_on) o.keys = 0;
    else {
        o.keys = s->night && s->idle ? LED_KEYS_NIGHT : s->idle ? LED_KEYS_REST : LED_KEYS_FULL;
        if (now < s->key_until) o.yellow = (uint8_t)(1u << s->key), o.keys = LED_KEYS_FULL;
    }
    return o;
}
