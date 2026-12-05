#include <assert.h>
#include <stdio.h>
#include "health.h"

int main(void)
{
    health_t h = {0};
    // nie bereit: nach 180 s Rueckfall
    assert(health_step(&h, false, 179999) == HEALTH_WAIT);
    assert(health_step(&h, false, 180000) == HEALTH_ROLLBACK);
    // 20 s ununterbrochen bereit: gut
    h = (health_t){0};
    assert(health_step(&h, true, 5000) == HEALTH_WAIT);
    assert(health_step(&h, true, 24999) == HEALTH_WAIT);
    assert(health_step(&h, true, 25000) == HEALTH_GOOD);
    // Unterbrechung setzt die Zeit zurueck
    h = (health_t){0};
    assert(health_step(&h, true, 1000) == HEALTH_WAIT);
    assert(health_step(&h, false, 15000) == HEALTH_WAIT);
    assert(health_step(&h, true, 16000) == HEALTH_WAIT);
    assert(health_step(&h, true, 30000) == HEALTH_WAIT);
    assert(health_step(&h, true, 36000) == HEALTH_GOOD);
    puts("OK");
    return 0;
}
