// Reine Logik: wurde der Knob unter seiner eigenen IP angesprochen?
#pragma once
#include <stdbool.h>
#include <string.h>

static inline bool host_is_self(const char *host, const char *ip)
{
    size_t n = strlen(ip);
    return n > 0 && strncmp(host, ip, n) == 0 && (host[n] == '\0' || strcmp(host + n, ":80") == 0);
}
