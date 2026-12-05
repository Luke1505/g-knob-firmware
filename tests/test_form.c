#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "form.h"

int main(void)
{
    char out[33];
    assert(form_get("ssid=Mein+Netz&pass=a%26b%3Dc", "ssid", out, sizeof out) && !strcmp(out, "Mein Netz"));
    assert(form_get("ssid=x&pass=a%26b%3Dc", "pass", out, sizeof out) && !strcmp(out, "a&b=c"));
    assert(form_get("ssid=%C3%BC", "ssid", out, sizeof out) && !strcmp(out, "\xc3\xbc"));
    assert(form_get("pass=&ssid=a", "pass", out, sizeof out) && !strcmp(out, ""));
    assert(!form_get("xssid=a", "ssid", out, sizeof out));          // nur ganze Schluessel
    assert(!form_get("ssid=%4", "ssid", out, sizeof out));          // kaputte Kodierung
    assert(!form_get("ssid=%zz", "ssid", out, sizeof out));
    assert(!form_get("ssid=%00a", "ssid", out, sizeof out));        // kein NUL
    char small[4];
    assert(form_get("k=abc", "k", small, sizeof small));
    assert(!form_get("k=abcd", "k", small, sizeof small));          // zu lang statt abgeschnitten
    puts("OK");
    return 0;
}
