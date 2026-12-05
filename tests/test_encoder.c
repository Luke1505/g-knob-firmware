#include <assert.h>
#include <stdio.h>
#include "encoder.h"

int main(void)
{
    int rest = 0;
    // eine Raste liefert zwei Zaehler: genau ein Schritt
    assert(encoder_detents(&rest, 2) == 1);
    assert(encoder_detents(&rest, -2) == -1);
    // auch wenn die zwei Zaehler einzeln eintreffen
    assert(encoder_detents(&rest, 1) == 0 && encoder_detents(&rest, 1) == 1);
    // Zittern an der Rastung loest nichts aus
    for (int i = 0; i < 20; i++) assert(encoder_detents(&rest, i % 2 ? -1 : 1) == 0);
    assert(rest == 0);
    // schnelles Drehen geht nicht verloren
    assert(encoder_detents(&rest, 11) == 5 && encoder_detents(&rest, 1) == 1);
    puts("OK");
    return 0;
}
