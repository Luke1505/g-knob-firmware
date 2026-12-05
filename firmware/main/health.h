// Reine Logik: wann gilt ein per OTA geladenes Image als gut?
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define HEALTH_STABLE_MS   20000
#define HEALTH_DEADLINE_MS 180000

typedef enum { HEALTH_WAIT, HEALTH_GOOD, HEALTH_ROLLBACK } health_result_t;

typedef struct {
    bool ready;
    uint32_t since_ms;
} health_t;

static inline health_result_t health_step(health_t *h, bool ready, uint32_t now_ms)
{
    if (ready && !h->ready) h->since_ms = now_ms;
    h->ready = ready;
    if (ready && now_ms - h->since_ms >= HEALTH_STABLE_MS) return HEALTH_GOOD;
    return now_ms >= HEALTH_DEADLINE_MS ? HEALTH_ROLLBACK : HEALTH_WAIT;
}

// Absturzschleife erkennen: nach drei Abstuerzen in Folge startet nur das Noetigste (WLAN und Update).
#define CRASH_LIMIT 3

static inline uint32_t crash_count(uint32_t count, bool crashed)
{
    return crashed ? count + 1 : 0;
}

static inline bool crash_safe_mode(uint32_t count)
{
    return count >= CRASH_LIMIT;
}
