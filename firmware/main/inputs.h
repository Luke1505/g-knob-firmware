#pragma once
#include <stdbool.h>

typedef struct {
    int gpio;
    int level;
} pin_event_t;

void inputs_init(void);

typedef void (*pin_event_cb_t)(pin_event_t ev);

// Meldet die seit dem letzten Aufruf entprellt erfassten Pegelwechsel (Abtastung alle 5 ms im Timer).
void inputs_poll(pin_event_cb_t cb);

int inputs_encoder_count(void);
