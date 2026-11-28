/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MISTERIA_CHEST_H
#define BFM_VILLAGE_MISTERIA_CHEST_H

#include "bedroom_figure.h"
#include "gameplay_run.h"
#include "forest_message.h"
#include "village_arrival_motion.h"
#include "forest_guard_contact.h"

typedef struct BfmMisteriaChest BfmMisteriaChest;

/* The room retains its mounted scene and save throughout this visit. */
BfmMisteriaChest *bfm_misteria_chest_open(const uint8_t *scene, size_t bytes,
                                           const uint8_t *main, size_t main_bytes, BfmSaveRecord *save);
void bfm_misteria_chest_free(BfmMisteriaChest *chest);
int bfm_misteria_chest_draw(void *chest, BfmBedroomFigure *figure, const BfmBedroomView *view);
/* Slot 0 is the case, slot 1 is its lid. Only active shapes participate in
 * the room's normal footing and shadow queries. */
int bfm_misteria_chest_shape(const BfmMisteriaChest *chest, unsigned part,
                             const BfmForestGuardBox **box, const BfmForestTransform **root);
/* The rider already attached to a shape is omitted from side resolution.
 * Specifying -1 includes both active parts. */
int bfm_misteria_chest_body_except(const BfmMisteriaChest *chest, const int16_t previous[3],
                                  int16_t foot[3], unsigned tick, int airborne, int skipped_part);
int bfm_misteria_chest_body(const BfmMisteriaChest *chest, const int16_t previous[3],
                            int16_t foot[3], unsigned tick, int airborne);
/* Use the previous published body transform for the hero's reach and his
 * published field position for the angular test. Only the front opens. */
int bfm_misteria_chest_use(BfmMisteriaChest *chest, const BfmForestTransform *hero,
                          const int16_t foot[3], int square_pressed);

typedef struct {
    BfmForestMessage *opened; /* Ownership passes to the room window. */
    unsigned sound;
} BfmMisteriaChestFrame;

int bfm_misteria_chest_active(const BfmMisteriaChest *chest);
/* On the accepted Square field, run the normal examine pose first. On subsequent
 * fields, the player runs before the two chest actors. Each slot returns at most
 * one sound and one new field window. The current window's close edge may be
 * supplied to both slots. */
int bfm_misteria_chest_player(BfmMisteriaChest *chest, BfmVillageMotion *motion,
                              const BfmBedroomView *view, int page_closed, BfmGameplayRun *run,
                              BfmMisteriaChestFrame *frame);
int bfm_misteria_chest_actors(BfmMisteriaChest *chest, BfmVillageMotion *motion,
                              int page_closed, BfmGameplayRun *run, BfmMisteriaChestFrame *frame);

#endif
