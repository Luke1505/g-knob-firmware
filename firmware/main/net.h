#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "password.h"

typedef struct {
    bool has_credentials;
    bool sta_connected;
    bool ap_active;
    char ip[16];
    char ap_ssid[20];
    char ap_pass[AP_PASS_LEN + 1];
} net_status_t;

// allow_fallback: nach wiederholtem Scheitern zusaetzlich das Einrichtungs-WLAN oeffnen.
void net_start(bool allow_fallback);
void net_get_status(net_status_t *out);
esp_err_t net_save_credentials(const char *ssid, const char *pass);
esp_err_t net_forget_credentials(void);
