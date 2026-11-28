/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MINE_CORRIDOR_SPARKS_H
#define BFM_VILLAGE_MINE_CORRIDOR_SPARKS_H

#include "bedroom_figure.h"
#include "gameplay_run.h"

typedef struct BfmVillageMineCorridorSparks BfmVillageMineCorridorSparks;

/* The mounted SC03/108 member must outlive the effects. */
BfmVillageMineCorridorSparks *bfm_village_mine_corridor_sparks_open(const uint8_t *scene, size_t bytes);
/* Mount the equivalent SC03/111 effects for a garden sword contact. */
BfmVillageMineCorridorSparks *bfm_village_mine_corridor_sparks_open_misteria(
    const uint8_t *scene, size_t bytes);
/* Queue one outgoing damage number when its sentry consumes the hit. */
int bfm_village_mine_corridor_sparks_number(BfmVillageMineCorridorSparks *sparks,
    const int16_t point[3], uint16_t amount);
void bfm_village_mine_corridor_sparks_free(BfmVillageMineCorridorSparks *sparks);

/* A resolved blade segment supplies its final contact and outward Q12 normal.
 * actor_only selects the displacement for a solid actor with no terrain hit. */
int bfm_village_mine_corridor_sparks_issue(BfmVillageMineCorridorSparks *sparks,
    unsigned type, unsigned variant, const int16_t point[3], const int16_t normal[3],
    int actor_only, const int32_t eye[3]);
int bfm_village_mine_corridor_sparks_step(BfmVillageMineCorridorSparks *sparks,
    BfmGameplayRun *run, const BfmBedroomView *view);
int bfm_village_mine_corridor_sparks_add(const BfmVillageMineCorridorSparks *sparks,
    BfmBedroomFigure *figure, const BfmBedroomView *view);

#endif
