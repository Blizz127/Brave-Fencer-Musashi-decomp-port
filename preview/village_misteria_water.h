/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MISTERIA_WATER_H
#define BFM_VILLAGE_MISTERIA_WATER_H

#include "village_arrival_motion.h"
#include "village_camera.h"
#include "village_misteria_hurt.h"
#include "bedroom_figure.h"

typedef struct BfmMisteriaWater BfmMisteriaWater;
typedef struct {
    unsigned sound;
    uint32_t rumble_program;
    int hide_body;     /* Submerged body. The shared receiver supplies the protection blink. */
    int zero_hp;       /* Debited on this return; check stock on the next eligible player field. */
} BfmMisteriaWaterFrame;

/* Borrow the room's one hurt receiver. It outlives the water presentation. */
BfmMisteriaWater *bfm_misteria_water_open(BfmMisteriaHurt *hurt, const uint8_t *scene, size_t bytes);
void bfm_misteria_water_free(BfmMisteriaWater *water);
/* Once after motion on each running field. Sample the presented camera used by
 * the effect constructor. Room pauses suspend this update. */
int bfm_misteria_water_step(BfmMisteriaWater *water, const BfmVillagePlayer *player,
    const BfmVillageCamera *presented, BfmSaveRecord *save, BfmGameplayRun *run,
    BfmMisteriaWaterFrame *frame);
/* During a player script or outgoing Retry field the room effect pool still
 * runs. Use this in place of step to advance existing effects without input. */
void bfm_misteria_water_advance_effects(BfmMisteriaWater *water);
int bfm_misteria_water_draw(const BfmMisteriaWater *water, BfmBedroomFigure *figure,
                            const BfmBedroomView *view);
#endif
