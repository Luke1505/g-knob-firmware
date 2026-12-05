// Reine Logik ohne ESP-IDF, damit sie auf dem PC testbar ist.
#pragma once
#include <stdbool.h>

#define DEBOUNCE_SAMPLES 3

typedef struct {
    int level;
    int count;
} debounce_t;

static inline debounce_t debounce_init(int level)
{
    return (debounce_t){ .level = level, .count = 0 };
}

// true genau dann, wenn sich der entprellte Pegel gerade geaendert hat.
static inline bool debounce_update(debounce_t *d, int raw)
{
    if (raw == d->level) {
        d->count = 0;
        return false;
    }
    if (++d->count < DEBOUNCE_SAMPLES) {
        return false;
    }
    d->level = raw;
    d->count = 0;
    return true;
}
