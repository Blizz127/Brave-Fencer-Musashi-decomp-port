/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MINE_3047_H
#define BFM_VILLAGE_MINE_3047_H

#include "village_mine_lake.h"
#include "village_misteria_encounters.h"
#include "village_misteria_life.h"

typedef struct BfmVillageMine3047 BfmVillageMine3047;

BfmVillageMine3047 *bfm_mine_3047_open(const MusashiDiscMedia *disc,
    const uint8_t *scene, size_t bytes, const uint8_t *main, size_t main_bytes,
    uint16_t tiles[512][1024], BfmVillageMotion *motion, BfmSaveRecord *save,
    const unsigned *age);
void bfm_mine_3047_free(BfmVillageMine3047 *garden);
BfmVillageMineView *bfm_mine_3047_view(BfmVillageMine3047 *garden);
BfmMisteriaEncounters *bfm_mine_3047_encounters(BfmVillageMine3047 *garden);
BfmMisteriaLife *bfm_mine_3047_life(const BfmVillageMine3047 *garden);

/* Run the player, the shared field clock when enabled, then the room actors.
 * The forced inventory owns the entire field until the real menu closes. */
int bfm_mine_3047_player(BfmVillageMine3047 *garden, BfmGameplayRun *run,
    BfmFieldInput input, unsigned tick, int allow_examine,
    BfmMineLakeSound emit, void *context);
int bfm_mine_3047_actors(BfmVillageMine3047 *garden, BfmGameplayRun *run,
    BfmFieldInput input, unsigned tick, unsigned voice_status, int passive);
int bfm_mine_3047_actors_sounding(BfmVillageMine3047 *garden, BfmGameplayRun *run,
    BfmFieldInput input, unsigned tick, unsigned voice_status, int passive,
    BfmMineLakeSound emit, void *context);
int bfm_mine_3047_defeated(const BfmVillageMine3047 *garden);
BfmMisteriaLifeResult bfm_mine_3047_resolve(BfmVillageMine3047 *garden,
    BfmGameplayRun *run, int item_blocked, BfmForestMessage **notice);
int bfm_mine_3047_body(const BfmVillageMine3047 *garden, BfmBedroomPose *pose,
    unsigned *visible);
int bfm_mine_3047_draw_actors(void *context, BfmBedroomFigure *figure,
    const BfmBedroomView *view);

#endif
