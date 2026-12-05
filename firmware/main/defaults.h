// Fest eingebaute Zugangsdaten, falls tools/hardcode.py secrets.h erzeugt hat.
// Auf der Webseite gespeicherte Werte haben Vorrang.
#pragma once
#include <string.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#define SECRET_HA_URL      ""
#define SECRET_HA_ENTITIES ""
#define SECRET_HA_TOKEN    ""
#endif

static inline void use_default(char *value, size_t len, const char *fallback)
{
    if (!value[0] && strlen(fallback) < len) strcpy(value, fallback);
}
