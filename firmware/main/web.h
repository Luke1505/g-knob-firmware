#pragma once
#include <stdbool.h>
#include "esp_err.h"

// Einrichtungsseite und OTA. Updates sind bewusst ohne Passwort moeglich (Entscheidung des Besitzers).
esp_err_t web_start(void);
void web_set_safe_mode(bool safe);
