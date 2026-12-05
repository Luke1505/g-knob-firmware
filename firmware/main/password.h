// Reine Logik: abtippbares Passwort fuer das Einrichtungs-WLAN (12 Zeichen, 60 Bit).
#pragma once
#include <stdint.h>

#define AP_PASS_LEN      12
#define AP_PASS_ALPHABET "abcdefghijkmnpqrstuvwxyz23456789"

static inline void ap_password_from_random(const uint8_t rnd[AP_PASS_LEN], char out[AP_PASS_LEN + 1])
{
    for (int i = 0; i < AP_PASS_LEN; i++) {
        out[i] = AP_PASS_ALPHABET[rnd[i] & 31];
    }
    out[AP_PASS_LEN] = '\0';
}
