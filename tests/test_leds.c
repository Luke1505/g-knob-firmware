#include <assert.h>
#include <stdio.h>
#include "led_pattern.h"

int main(void)
{
    led_state_t s = { .keys_on = true, .ring_on = true, .gauge = -1, .color = LC_PURPLE };
    led_out_t o = led_pattern(&s, 10000);
    assert(o.segments == LED_ALL && o.red == 255 && o.blue == 255 && o.green == 0); // wach: Kreis in Seitenfarbe
    assert(o.keys == LED_KEYS_FULL && o.yellow == 0);
    s.idle = true; o = led_pattern(&s, 10000);
    assert(o.segments == LED_ALL && o.red == 76 && o.blue == 76);             // Ruhe: gedimmt
    s.night = true; assert(led_pattern(&s, 10000).red == 20);                 // nachts staerker
    s.idle = s.night = false;

    assert(led_gauge(0) == 0 && led_gauge(1) == 1 && led_gauge(500) == 7 && led_gauge(1000) == LED_ALL && led_gauge(5000) == LED_ALL);
    s.gauge = 400; assert(led_pattern(&s, 30000).segments == 3); s.gauge = -1;

    led_key(&s, 2, 40000); o = led_pattern(&s, 40000);
    assert(o.yellow == 4 && o.keys == LED_KEYS_FULL);                       // nur die gedrueckte gelb
    assert(led_pattern(&s, 40000 + LED_KEY_MS).yellow == 0);

    s.idle = true;  assert(led_pattern(&s, 50000).keys == LED_KEYS_REST);
    s.night = true; assert(led_pattern(&s, 50000).keys == LED_KEYS_NIGHT);
    s.asleep = true; o = led_pattern(&s, 50000); assert(o.keys == 0 && o.segments == 0);

    s.muted = true; o = led_pattern(&s, 50000);                             // stumm: Kreis rot, auch im Schlaf
    assert(o.segments == LED_ALL && o.red == 76 && o.green == 0 && o.blue == 0 && o.keys == 0);
    s.asleep = false; s.ring_on = false; assert(led_pattern(&s, 50000).segments == LED_ALL); // Warnung trotz "Kreis aus"

    s = (led_state_t){ .alarm = true, .asleep = true, .gauge = -1 };
    o = led_pattern(&s, 0);   assert(o.segments == LED_ALL && o.green == 0 && o.keys == 100 && o.yellow == 0x0f);
    o = led_pattern(&s, 300); assert(o.segments == LED_ALL && o.green == 255 && o.keys == 0);

    s = (led_state_t){ .ring_on = true, .gauge = -1, .alert_until = 1000 };
    assert(led_pattern(&s, 0).segments == LED_ALL && led_pattern(&s, 300).segments == 0);
    assert(led_pattern(&s, 0).keys == 0);                                   // Tastenlicht ausgeschaltet
    puts("OK");
    return 0;
}
