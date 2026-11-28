/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MISTERIA_RIPPLES_H
#define BFM_VILLAGE_MISTERIA_RIPPLES_H

#include "bedroom_figure.h"
#include "village_ground.h"

/* Each of the three sentries can spawn at most three overlapping rings.
 * Zero initialization is sufficient on room entry. */
typedef struct {
    int16_t center[3];
    uint8_t active, fresh, remaining, variant;
} BfmMisteriaRipple;

typedef struct {
    BfmMisteriaRipple slot[9];
    uint8_t light[4];
} BfmMisteriaRipples;

/* Return one if the 128-unit vertical segment finds a marked surface.
 * The variant comes from bits 3 and 4 of that sentry's active field count. */
int bfm_misteria_ripples_emit(BfmMisteriaRipples *rings, const BfmVillageGround *ground,
                              const int16_t origin[3], unsigned variant);
/* Service once after all sentries emit, including on the allocation field. */
void bfm_misteria_ripples_step(BfmMisteriaRipples *rings);
int bfm_misteria_ripples_draw(const BfmMisteriaRipples *rings, BfmBedroomFigure *figure,
                              const BfmBedroomView *view);
#endif
