#include <assert.h>
#include <stdio.h>
#include "debounce.h"

int main(void)
{
    debounce_t d = debounce_init(1);
    // kurzer Prellimpuls zaehlt nicht
    assert(!debounce_update(&d, 0));
    assert(!debounce_update(&d, 0));
    assert(!debounce_update(&d, 1));
    assert(d.level == 1);
    // drei gleiche Messungen in Folge ergeben genau eine Aenderung
    assert(!debounce_update(&d, 0));
    assert(!debounce_update(&d, 0));
    assert(debounce_update(&d, 0));
    assert(d.level == 0);
    assert(!debounce_update(&d, 0));
    puts("OK");
    return 0;
}
