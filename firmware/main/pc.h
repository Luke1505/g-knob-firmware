// Angaben vom PC-Helfer (tools/pc-helper.py). Gelten nur, solange er sendet.
#pragma once
#include <stdbool.h>

typedef struct {
    char title[96];
    char artist[64];
    bool playing, mic_muted;
    int volume; // Prozent, -1 unbekannt
} pc_info_t;

void pc_set_mic(bool muted);          // vom Webserver, gemeldet nach jedem Umschalten
int pc_mic(void);                     // 1 stumm, 0 an, -1 noch nie gemeldet
void pc_set(const pc_info_t *info);   // vom Webserver
bool pc_get(pc_info_t *out);          // false, wenn der Helfer seit 5 s nichts gesendet hat
void pc_request_mic_toggle(void);     // von der Oberflaeche
bool pc_take_mic_toggle(void);        // vom Webserver, einmalig
