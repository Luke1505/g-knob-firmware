#include "pc.h"
#include <string.h>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

#define STALE_US (5 * 1000000LL)

static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static pc_info_t current;
static int64_t seen;
static int64_t toggle_asked;
static volatile int mic = -1;

void pc_set_mic(bool muted)
{
    mic = muted;
}

int pc_mic(void)
{
    return mic;
}

void pc_set(const pc_info_t *info)
{
    int64_t now = esp_timer_get_time();
    taskENTER_CRITICAL(&lock);
    current = *info;
    seen = now;
    taskEXIT_CRITICAL(&lock);
}

bool pc_get(pc_info_t *out)
{
    int64_t now = esp_timer_get_time();
    taskENTER_CRITICAL(&lock);
    *out = current;
    bool alive = seen && now - seen < STALE_US;
    taskEXIT_CRITICAL(&lock);
    return alive;
}

void pc_request_mic_toggle(void)
{
    int64_t now = esp_timer_get_time();
    taskENTER_CRITICAL(&lock);
    toggle_asked = now;
    taskEXIT_CRITICAL(&lock);
}

bool pc_take_mic_toggle(void)
{
    int64_t now = esp_timer_get_time();
    taskENTER_CRITICAL(&lock);
    bool due = toggle_asked && now - toggle_asked < STALE_US; // alte Wuensche verfallen
    toggle_asked = 0;
    taskEXIT_CRITICAL(&lock);
    return due;
}
