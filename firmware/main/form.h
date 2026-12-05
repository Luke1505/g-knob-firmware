// Reine Logik: Wert aus application/x-www-form-urlencoded lesen.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

static inline int form_hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// false: Schluessel fehlt, Kodierung kaputt, NUL enthalten oder Wert passt nicht in out.
static inline bool form_get(const char *body, const char *key, char *out, size_t len)
{
    size_t klen = strlen(key);
    for (const char *p = body; p; p = strchr(p, '&'), p = p ? p + 1 : NULL) {
        if (strncmp(p, key, klen) != 0 || p[klen] != '=') continue;
        size_t n = 0;
        for (p += klen + 1; *p && *p != '&'; p++) {
            char c = *p;
            if (c == '+') {
                c = ' ';
            } else if (c == '%') {
                int hi = form_hex(p[1]);
                int lo = hi < 0 ? -1 : form_hex(p[2]);
                if (lo < 0 || (hi == 0 && lo == 0)) return false;
                c = (char)(hi << 4 | lo);
                p += 2;
            }
            if (n + 1 >= len) return false;
            out[n++] = c;
        }
        out[n] = '\0';
        return true;
    }
    return false;
}
