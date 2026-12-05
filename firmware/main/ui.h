// Oberflaeche. Nur aus der Hauptschleife aufrufen.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "media_keys.h"
#include "net.h"

void ui_init(void);
void ui_load_settings(void); // nach nvs_flash_init
void ui_message(const char *text);
// Jede Taste meldet Druecken und Loslassen; held_ms gilt beim Loslassen.
void ui_key(media_key_t key, bool pressed, uint32_t held_ms, uint32_t now_ms);
void ui_turn(int detents, uint32_t now_ms);
void ui_tick(uint32_t now_ms, uint32_t dt_ms, const net_status_t *net, bool pending);
// Kurzbeschreibung der Ansicht, z. B. "home/geraete" (fuer Tests und Statusseite).
const char *ui_view(void);

typedef struct { unsigned turn_events, ring_changes, alerts; int position; unsigned char segments; } ui_diag_t;
void ui_diag(ui_diag_t *out);
// true, solange das Display im Stromsparmodus aus ist.
bool ui_asleep(void);
