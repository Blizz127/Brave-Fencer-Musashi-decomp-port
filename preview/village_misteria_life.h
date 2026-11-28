/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MISTERIA_LIFE_H
#define BFM_VILLAGE_MISTERIA_LIFE_H

#include "village_field_defeat.h"

typedef struct BfmMisteriaLife BfmMisteriaLife;
typedef enum {
    BFM_MISTERIA_LIFE_ERROR = -1,
    BFM_MISTERIA_REVIVED,
    BFM_MISTERIA_RETRY
} BfmMisteriaLifeResult;

/* The room owns all resources passed here until the holder is freed. */
BfmMisteriaLife *bfm_misteria_life_open(const MusashiDiscMedia *disc,
    const uint8_t *scene, size_t bytes, BfmVillageMotion *motion, BfmSaveRecord *save,
    const BfmVillageFieldDefeat *actor);
void bfm_misteria_life_free(BfmMisteriaLife *life);
/* Call on the shared receiver's check_defeat field. A revival returns the
 * mounted item notice. A collapse keeps the chooser inside the room. */
BfmMisteriaLifeResult bfm_misteria_life_resolve(BfmMisteriaLife *life, BfmGameplayRun *run,
    const BfmVillageCamera *camera, int item_blocked, BfmForestMessage **notice);
BfmRetryScreen *bfm_misteria_life_retry(const BfmMisteriaLife *life);
int bfm_misteria_life_restore(const BfmMisteriaLife *life, const BfmGameplayRun *run,
                            BfmSaveRecord *out);
#endif
