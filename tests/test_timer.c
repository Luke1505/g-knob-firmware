#include <assert.h>
#include <stdio.h>
#include "countdown.h"

int main(void)
{
    countdown_t t = countdown_init();
    assert(t.set_min == 5 && !t.running && countdown_left_ms(&t) == 5 * 60000);
    countdown_turn(&t, 3);   assert(t.set_min == 8);
    countdown_turn(&t, -99); assert(t.set_min == 1);
    countdown_turn(&t, 999); assert(t.set_min == 180);
    countdown_reset(&t);     t.set_min = 1; countdown_reset(&t);
    countdown_toggle(&t);    assert(t.running);
    countdown_turn(&t, 5);   assert(t.set_min == 1);        // laufend nicht verstellbar
    assert(!countdown_tick(&t, 59000));
    countdown_toggle(&t);    assert(!t.running);            // Pause behaelt Rest
    assert(!countdown_tick(&t, 5000) && countdown_left_ms(&t) == 1000);
    countdown_toggle(&t);
    assert(countdown_tick(&t, 1500));                       // genau einmal fertig
    assert(t.done && !t.running && countdown_left_ms(&t) == 0);
    assert(!countdown_tick(&t, 1000));
    countdown_toggle(&t);    assert(!t.done && !t.running && countdown_left_ms(&t) == 60000);
    // Vorwahlen: naechste groessere, danach wieder von vorn; laufend nicht
    t = countdown_init();
    countdown_preset(&t); assert(t.set_min == 10);
    countdown_preset(&t); assert(t.set_min == 25);
    countdown_preset(&t); assert(t.set_min == 45);
    countdown_preset(&t); assert(t.set_min == 5);
    countdown_toggle(&t); countdown_preset(&t); assert(t.set_min == 5 && t.running);
    puts("OK");
    return 0;
}
