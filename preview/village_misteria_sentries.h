/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MISTERIA_SENTRIES_H
#define BFM_VILLAGE_MISTERIA_SENTRIES_H

#include "gameplay_run.h"
#include "village_misteria_projectiles.h"
#include "village_misteria_swimmers.h"

typedef struct BfmMisteriaSentries BfmMisteriaSentries;

BfmMisteriaSentries *bfm_misteria_sentries_open(const uint8_t *scene, size_t bytes);
BfmMisteriaSentries *bfm_misteria_sentries_open_option(const uint8_t *scene, size_t bytes,
    unsigned hp_option);
void bfm_misteria_sentries_free(BfmMisteriaSentries *sentries);

/* The receiving station initializes links on its setup field. Later fields
 * turn the moving platforms, service parents, step the room crystal actors,
 * and then service the trailing links and launched projectiles. */
int bfm_misteria_sentries_begin(BfmMisteriaSentries *sentries, BfmGameplayRun *run);
int bfm_misteria_sentries_parents(BfmMisteriaSentries *sentries, BfmGameplayRun *run,
    const BfmVillageGround *ground, const int16_t raw_foot[3], const int16_t *published_target);
int bfm_misteria_sentries_children(BfmMisteriaSentries *sentries, BfmGameplayRun *run,
    const BfmVillageGround *ground, const int16_t model_foot[3], const int32_t eye[3],
    BfmMisteriaProjectileHit post_hit, void *hit_context);
/* The room's ordinary blade reducer may query the last submitted parent
 * volumes. Its following actor field can read the resulting reaction edges. */
BfmMisteriaSwimmers *bfm_misteria_sentries_actors(BfmMisteriaSentries *sentries);
const BfmMisteriaSwimmerEvents *bfm_misteria_sentries_events(const BfmMisteriaSentries *sentries);
int bfm_misteria_sentries_draw(const BfmMisteriaSentries *sentries,
    BfmBedroomFigure *figure, const BfmBedroomView *view);

#endif
