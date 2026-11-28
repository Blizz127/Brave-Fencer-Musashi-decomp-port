/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MINE_3047_GLOW_H
#define BFM_VILLAGE_MINE_3047_GLOW_H

#include "bedroom_figure.h"

typedef struct {
    int16_t root[3];
    const uint8_t *anchors, *layers;
    int initialized, submitting;
} BfmMine3047Glow;

/* Initial placement services the actor once. Mode 3 postpones initialization.
 * Retain the mounted scene until the last submission. */
int bfm_mine_3047_glow_open(BfmMine3047Glow *glow, const uint8_t *scene, size_t bytes,
    unsigned field_mode);
void bfm_mine_3047_glow_step(BfmMine3047Glow *glow, unsigned field_mode);
int bfm_mine_3047_glow_draw(void *glow, BfmBedroomFigure *figure, const BfmBedroomView *view);

#endif
