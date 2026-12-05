#include <assert.h>
#include <stdio.h>
#include "media_keys.h"

int main(void)
{
    assert(media_for_key(KEY_TOP_RIGHT, true, 0) == MEDIA_PLAY_PAUSE);
    assert(media_for_key(KEY_TOP_RIGHT, false, 100) == MEDIA_NONE);
    assert(media_for_key(KEY_TOP_LEFT, true, 0) == MEDIA_NONE); // oben links blaettert Seiten
    assert(media_for_key(KEY_BOTTOM_RIGHT, true, 0) == MEDIA_NEXT);
    // unten links: erst beim Loslassen, damit langes Halten (WLAN vergessen) nichts springt
    assert(media_for_key(KEY_BOTTOM_LEFT, true, 0) == MEDIA_NONE);
    assert(media_for_key(KEY_BOTTOM_LEFT, false, 200) == MEDIA_PREV);
    assert(media_for_key(KEY_BOTTOM_LEFT, false, 1000) == MEDIA_NONE);
    assert(media_for_key((media_key_t)99, true, 0) == MEDIA_NONE);
    puts("OK");
    return 0;
}
