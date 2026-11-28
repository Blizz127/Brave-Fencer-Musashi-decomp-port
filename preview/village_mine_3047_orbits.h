/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MINE_3047_ORBITS_H
#define BFM_VILLAGE_MINE_3047_ORBITS_H

#include "bedroom_figure.h"
#include "village_mine_basket.h"

typedef struct BfmMine3047Orbits BfmMine3047Orbits;
enum { BFM_MINE_3047_PLATFORMS = 6 };

/* Open runs the placement constructors. Keep the mounted room alive until free. */
BfmMine3047Orbits *bfm_mine_3047_orbits_open(const uint8_t *scene, size_t bytes);
void bfm_mine_3047_orbits_free(BfmMine3047Orbits *orbits);
const BfmForestTransform *bfm_mine_3047_orbits_shape(const BfmMine3047Orbits *orbits,
    unsigned slot, const BfmForestGuardBox **box);

/* Before the platform update, sweep the ordinary player foot against the last
 * submitted boxes. Set rider to -1 when the player releases support. */
BfmMineBasketContact bfm_mine_3047_orbits_probe(const BfmMine3047Orbits *orbits,
    const int16_t previous[3], const int16_t candidate[3], const int16_t last_supported[3],
    int *rider, int16_t foot[3]);
/* Finish Musashi's ordinary ground-shadow query after the moving platforms
 * have updated. A platform closer than the current terrain hit receives it. */
void bfm_mine_3047_orbits_shadow(const BfmMine3047Orbits *orbits, const int16_t foot[3],
    BfmBedroomRoot *shadow);

/* After player movement, advance each occupied platform one field. The
 * supported foot is Q16; add the returned signed increment to player yaw. */
int bfm_mine_3047_orbits_step(BfmMine3047Orbits *orbits, int rider, int32_t foot_q16[3]);
int bfm_mine_3047_orbits_draw(void *orbits, BfmBedroomFigure *figure, const BfmBedroomView *view);

#endif
