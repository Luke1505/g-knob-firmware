#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "media_keys.h"

// Bluetooth-LE-Tastatur mit Medientasten. Setzt initialisiertes NVS voraus.
esp_err_t ble_media_start(void);
bool ble_media_connected(void);

#define BLE_DIAG_SUBS 8
typedef struct {
    uint16_t subs[BLE_DIAG_SUBS]; // vom Rechner abonnierte Merkmale (0 = frei)
    unsigned media_sent, mic_sent;
    int mic_error;                // Ergebnis der letzten Mikrofonmeldung, -1 = noch keine
} ble_diag_t;
void ble_media_diag(ble_diag_t *out);
void ble_media_send(media_t usage); // blockiert nicht; ohne Verbindung wirkungslos
