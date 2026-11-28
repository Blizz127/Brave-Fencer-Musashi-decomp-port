/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MINE_MISTERIA_AWARD_H
#define BFM_VILLAGE_MINE_MISTERIA_AWARD_H

#include "forest_message.h"
#include "gameplay_run.h"
#include "village_arrival_motion.h"
#include "village_mine_misteria.h"

typedef struct BfmMineMisteriaAward BfmMineMisteriaAward;
typedef enum {
    BFM_MISTERIA_NO_PAGE, BFM_MISTERIA_NOT_BLOSSOMED, BFM_MISTERIA_FOUND, BFM_MISTERIA_MAYOR
} BfmMisteriaPage;
typedef struct {
    BfmForestMessage *opened; /* The field takes ownership. */
    BfmMisteriaPage page;
    unsigned sound;
    int request_inventory, attach, harvest, finish;
    int16_t carried_xyz[3];
} BfmMisteriaAwardFrame;

/* Borrow the player's mounted flower placement, award descriptor and pages. */
BfmMineMisteriaAward *bfm_mine_misteria_award_open(const uint8_t *scene, size_t bytes);
void bfm_mine_misteria_award_free(BfmMineMisteriaAward *award);
int bfm_mine_misteria_award_active(const BfmMineMisteriaAward *award);
/* Begin after the player has taken the examine tick, on the plant's script edge. */
int bfm_mine_misteria_award_begin(BfmMineMisteriaAward *award, BfmMisteriaInteraction interaction,
    BfmSaveRecord *save, BfmMisteriaAwardFrame *frame);
/* Step in place of normal player motion. Pause while the requested mandatory
 * item menu owns the field. Feed the closure of this page or menu once when
 * the field next observes it. Attach, harvest and finish are plant events. */
int bfm_mine_misteria_award_step(BfmMineMisteriaAward *award, BfmVillageMotion *motion,
    const BfmBedroomView *view, int page_closed, int inventory_closed, BfmSaveRecord *save,
    BfmGameplayRun *run, BfmMisteriaAwardFrame *frame);

#endif
