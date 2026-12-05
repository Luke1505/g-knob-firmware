// Reine Logik: welche Taste loest welchen Medienbefehl aus. Werte sind HID-Consumer-Usages.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    MEDIA_NONE = 0,
    MEDIA_NEXT = 0xB5,
    MEDIA_PREV = 0xB6,
    MEDIA_PLAY_PAUSE = 0xCD,
    MEDIA_MUTE = 0xE2,
    MEDIA_VOL_UP = 0xE9,
    MEDIA_VOL_DOWN = 0xEA,
    MEDIA_MIC = 0x1000, // eigener Bericht: Telefonie "Phone Mute", unter Linux Mikrofon stumm
} media_t;

typedef enum { KEY_TOP_LEFT, KEY_TOP_RIGHT, KEY_BOTTOM_LEFT, KEY_BOTTOM_RIGHT } media_key_t;

#define MEDIA_SHORT_PRESS_MS 1000

static inline media_t media_for_key(media_key_t key, bool pressed, uint32_t held_ms)
{
    switch (key) {
    case KEY_TOP_LEFT:     return MEDIA_NONE; // Seitenwechsel
    case KEY_TOP_RIGHT:    return pressed ? MEDIA_PLAY_PAUSE : MEDIA_NONE;
    case KEY_BOTTOM_RIGHT: return pressed ? MEDIA_NEXT : MEDIA_NONE;
    case KEY_BOTTOM_LEFT:  return !pressed && held_ms < MEDIA_SHORT_PRESS_MS ? MEDIA_PREV : MEDIA_NONE;
    default:               return MEDIA_NONE;
    }
}
