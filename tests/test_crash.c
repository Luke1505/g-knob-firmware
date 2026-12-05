#include <assert.h>
#include <stdio.h>
#include "health.h"

int main(void)
{
    uint32_t n = 0;
    n = crash_count(n, true); n = crash_count(n, true); assert(!crash_safe_mode(n));
    n = crash_count(n, true); assert(crash_safe_mode(n));
    assert(crash_count(n, false) == 0);   // normaler Neustart setzt zurueck
    puts("OK");
    return 0;
}
