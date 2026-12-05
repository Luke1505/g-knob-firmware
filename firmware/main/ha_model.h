// Reine Logik (nur cJSON): Home-Assistant-Geraete, Ereignisse und Befehle.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "cJSON.h"

#define HA_MAX       48
#define HA_ID_LEN    64
#define HA_NAME_LEN  48
#define HA_ROOM_LEN  32
#define HA_TOKEN_MAX 400

typedef enum { HA_LIGHT, HA_COVER, HA_CLIMATE, HA_MEDIA, HA_FAN, HA_SCENE, HA_OTHER, HA_WEATHER } ha_kind_t;

typedef struct {
    char id[HA_ID_LEN];
    char name[HA_NAME_LEN];
    char state[24];
    char room[HA_ROOM_LEN]; // leer, wenn unbekannt
    char media_title[64], media_artist[48]; // nur Medienspieler
    float value; // Licht/Rollladen/Lueftung/Lautstaerke: Prozent, Klima: Grad
    bool has_value;
} ha_entity_t;

typedef struct {
    ha_entity_t e[HA_MAX];
    int count;
} ha_model_t;

// Liste aus dem Eingabefeld (Komma, Leerzeichen, Zeilen). -1 bei ungueltig oder zu vielen.
int ha_parse_entities(const char *text, ha_model_t *m);
bool ha_valid_url(const char *url);
bool ha_ws_url(const char *url, char *out, size_t len);
bool ha_valid_token(const char *token);
ha_kind_t ha_kind(const char *id);

void ha_copy_text(const char *utf8, char *out, size_t len); // kuerzt nur an Zeichengrenzen
const char *ha_state_de(const char *state);

// Automatische Geraetesuche: Antwort der Vorlage ist "id|Raum;" je Geraet.
void ha_apply_discovery(ha_model_t *m, const char *ids);
char *ha_cmd_discover(int id);
char *ha_cmd_unsubscribe(int subscription, int id);

// "event"-Objekt eines subscribe_entities-Ereignisses.
void ha_apply_event(ha_model_t *m, const cJSON *event);

// "7° Regen" aus der ersten weather-Entitaet; false ohne Werte.
bool ha_weather_text(const ha_model_t *m, char *out, size_t len);

// Index eines Medienspielers mit Titel (spielend vor pausiert), sonst -1.
int ha_now_playing(const ha_model_t *m);

float ha_step(const ha_entity_t *e, float value, int detents);

// Alle liefern JSON, das der Aufrufer mit free() freigibt, oder NULL.
char *ha_cmd_subscribe(const ha_model_t *m, int id);
char *ha_cmd_toggle(const ha_entity_t *e, int id);
char *ha_cmd_set(const ha_entity_t *e, float value, int id);
