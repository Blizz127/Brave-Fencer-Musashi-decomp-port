/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MISTERIA_ENCOUNTERS_H
#define BFM_VILLAGE_MISTERIA_ENCOUNTERS_H

#include "field_input.h"
#include "village_mine_misteria_award.h"
#include "village_misteria_chest.h"

typedef struct BfmMisteriaEncounters BfmMisteriaEncounters;
typedef struct {
    unsigned sound, second_sound, voice_events, voice_bank, voice_cue;
} BfmMisteriaEncounterEvents;

/* The currently mounted room bytes, motion and live record outlive the visit. */
BfmMisteriaEncounters *bfm_misteria_encounters_open(const uint8_t *scene, size_t bytes,
    const uint8_t *main, size_t main_bytes, BfmVillageMotion *motion, BfmSaveRecord *save);
void bfm_misteria_encounters_free(BfmMisteriaEncounters *encounters);
const BfmMisteriaChest *bfm_misteria_encounters_chest(const BfmMisteriaEncounters *encounters);
/* A claimed update replaces the ordinary player step. While the mandatory
 * inventory owns the field the host runs just the existing menu service. */
int bfm_misteria_encounters_before_player(BfmMisteriaEncounters *encounters,
    BfmGameplayRun *run, BfmFieldInput input, const BfmBedroomView *view,
    int allow_examine, const BfmForestTransform *published_model,
    const int16_t published_foot[3], int *claimed);
/* Run after the village clock and before rendering. The window created in
 * this field first accepts a controller edge on the following field. */
int bfm_misteria_encounters_after_player(BfmMisteriaEncounters *encounters,
    BfmGameplayRun *run, BfmFieldInput input, unsigned voice_status);
int bfm_misteria_encounters_draw(const BfmMisteriaEncounters *encounters,
    BfmBedroomFigure *figure, const BfmBedroomView *view);
int bfm_misteria_encounters_talking(const BfmMisteriaEncounters *encounters);
const BfmForestMessageFrame *bfm_misteria_encounters_page(const BfmMisteriaEncounters *encounters);
BfmMisteriaEncounterEvents bfm_misteria_encounters_take_events(BfmMisteriaEncounters *encounters);
int bfm_misteria_encounters_take_inventory_request(BfmMisteriaEncounters *encounters);
/* Signal once, after the forced bag has genuinely closed. */
int bfm_misteria_encounters_inventory_closed(BfmMisteriaEncounters *encounters);

#endif
