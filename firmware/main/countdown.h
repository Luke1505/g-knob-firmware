// Reine Logik: Kurzzeitwecker.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define COUNTDOWN_MAX_MIN 180

typedef struct {
    int set_min;
    uint32_t left_ms;
    bool running, done;
} countdown_t;

static inline void countdown_reset(countdown_t *t)
{
    t->left_ms = (uint32_t)t->set_min * 60000u;
    t->running = t->done = false;
}

static inline countdown_t countdown_init(void)
{
    countdown_t t = { .set_min = 5 };
    countdown_reset(&t);
    return t;
}

static inline uint32_t countdown_left_ms(const countdown_t *t)
{
    return t->left_ms;
}

static inline void countdown_turn(countdown_t *t, int detents)
{
    if (t->running) return;
    int m = t->set_min + detents;
    t->set_min = m < 1 ? 1 : m > COUNTDOWN_MAX_MIN ? COUNTDOWN_MAX_MIN : m;
    countdown_reset(t);
}

static inline void countdown_toggle(countdown_t *t)
{
    if (t->done) countdown_reset(t);
    else t->running = !t->running;
}

static inline void countdown_preset(countdown_t *t)
{
    static const int presets[] = { 5, 10, 25, 45 };
    if (t->running) return;
    int next = presets[0];
    for (int i = 3; i >= 0; i--) {
        if (presets[i] > t->set_min) next = presets[i];
    }
    t->set_min = next;
    countdown_reset(t);
}

// true genau in dem Aufruf, in dem die Zeit ablaeuft.
static inline bool countdown_tick(countdown_t *t, uint32_t ms)
{
    if (!t->running) return false;
    if (ms < t->left_ms) {
        t->left_ms -= ms;
        return false;
    }
    t->left_ms = 0;
    t->running = false;
    t->done = true;
    return true;
}
