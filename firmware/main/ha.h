// Home-Assistant-Verbindung (WebSocket ueber TLS). Alle Funktionen ausser den Config-Funktionen
// werden nur aus der Hauptschleife aufgerufen. Das Token wird nie geloggt oder ausgegeben.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "ha_model.h"

typedef enum { HA_NOT_CONFIGURED, HA_CONNECTING, HA_READY, HA_BAD_TOKEN } ha_status_t;

void ha_init(void);
void ha_poll(bool network_up);
ha_status_t ha_status(void);
void ha_snapshot(ha_model_t *out);
int ha_device_count(void);
void ha_toggle(int index);
void ha_set(int index, float value);

// NULL bei Erfolg, sonst Fehlertext. Leeres Token behaelt das alte nur bei unveraenderter Adresse.
const char *ha_save_config(const char *url, const char *token, const char *entities);
void ha_read_config(char *url, size_t url_len, char *entities, size_t entities_len, bool *has_token);
