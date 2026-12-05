// Reine Logik: Zaehler des Drehgebers in Rasten umrechnen (am Geraet: 2 Zaehler je Raste).
#pragma once

#define ENCODER_COUNTS_PER_DETENT 2

static inline int encoder_detents(int *rest, int delta)
{
    *rest += delta;
    int detents = *rest / ENCODER_COUNTS_PER_DETENT;
    *rest -= detents * ENCODER_COUNTS_PER_DETENT;
    return detents;
}
