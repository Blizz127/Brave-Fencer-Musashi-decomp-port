/* SPDX-License-Identifier: MIT */
#include "village_misteria_life.h"
#include "forest_status.h"
#include "woods_revive.h"
#include "../pc_port/forest_player_bytes.h"
#include <stdlib.h>
#include <string.h>

enum {
    retry_table = 0x80186c90u - 0x80128158u,
    entrances = 0x80186d5cu - 0x80128158u,
    entrance_count = 12
};

struct BfmMisteriaLife {
    const MusashiDiscMedia *disc;
    const uint8_t *scene;
    size_t bytes;
    BfmVillageMotion *motion;
    BfmSaveRecord *save;
    BfmVillageFieldDefeat actor;
    BfmRetryScreen *retry;
};

BfmMisteriaLife *bfm_misteria_life_open(const MusashiDiscMedia *disc,
    const uint8_t *scene, size_t bytes, BfmVillageMotion *motion, BfmSaveRecord *save,
    const BfmVillageFieldDefeat *actor)
{
    if (!disc || !scene || !motion || !save || !actor || !actor->field || !actor->main ||
        !actor->main_bytes || !actor->tiles || !actor->age || actor->motion != motion ||
        actor->save != save || bytes < entrances + entrance_count * sizeof save->destination ||
        u32le(scene + entrances) != 0x3001 ||
        u32le(scene + entrances + 9 * sizeof save->destination) != 0x3054)
        return NULL;
    BfmMisteriaLife *life = calloc(1, sizeof *life);
    if (life) {
        life->disc = disc;
        life->scene = scene;
        life->bytes = bytes;
        life->motion = motion;
        life->save = save;
        life->actor = *actor;
        life->actor.world_cutoff = 19;
    }
    return life;
}

void bfm_misteria_life_free(BfmMisteriaLife *life)
{
    if (life) bfm_retry_screen_free(life->retry);
    free(life);
}

BfmMisteriaLifeResult bfm_misteria_life_resolve(BfmMisteriaLife *life, BfmGameplayRun *run,
    const BfmVillageCamera *camera, int item_blocked, BfmForestMessage **notice)
{
    if (!life || !run || !run->has_player || !camera || !notice || *notice ||
        bfm_forest_status_values(&run->player).hp) return BFM_MISTERIA_LIFE_ERROR;
    if (life->retry) return BFM_MISTERIA_RETRY;
    unsigned slot;
    BfmWoodsReviveResult result = bfm_woods_revive_prepare(run, life->save, item_blocked,
        life->actor.main, life->actor.main_bytes, &slot, notice);
    if (result == BFM_WOODS_REVIVE_ERROR) return BFM_MISTERIA_LIFE_ERROR;
    if (result == BFM_WOODS_REVIVE_READY) {
        uint8_t *status = run->player.record;
        if (!bfm_village_motion_woods_revive(life->motion, bfm_field_tired_stance(status))) {
            bfm_forest_message_free(*notice);
            *notice = NULL;
            return BFM_MISTERIA_LIFE_ERROR;
        }
        if (status[0x49] == 3 || status[0x49] == 12 || status[0x49] == 24) {
            memset(status + 0x49, 0, 4);
            memset(life->save->progress + 0x49, 0, 4);
        }
        bfm_woods_revive_restore(run, life->save, slot);
        bfm_village_motion_woods_condition(life->motion, bfm_field_tired_stance(status));
        return BFM_MISTERIA_REVIVED;
    }
    if (!bfm_village_motion_mine_release_rider(life->motion)) return BFM_MISTERIA_LIFE_ERROR;
    life->retry = bfm_village_field_defeat_open(&life->actor, life->disc, life->scene,
        life->bytes, retry_table, camera, run);
    if (!life->retry) return BFM_MISTERIA_LIFE_ERROR;
    bfm_retry_screen_start_tumble(life->retry);
    return BFM_MISTERIA_RETRY;
}

BfmRetryScreen *bfm_misteria_life_retry(const BfmMisteriaLife *life)
{
    return life ? life->retry : NULL;
}

int bfm_misteria_life_restore(const BfmMisteriaLife *life, const BfmGameplayRun *run,
                            BfmSaveRecord *out)
{
    if (!life || !life->retry || !run || !out) return 0;
    BfmWoodsRetryPage choice = bfm_retry_screen_woods_destination(life->retry);
    if (choice == BFM_WOODS_RESTORE_BOX)
        return bfm_gameplay_field_recovery(run, BFM_CHECKPOINT_MEMORY_BOX, NULL, 0, 0, out);
    if (choice != BFM_WOODS_RESTORE_SAVED || !run->saved_data.present) return 0;
    const BfmSaveRecord *save = &run->saved_data.state;
    /* The garden chooses the saved entrance using a signed story word. Each
       selected row contains the complete 36-byte destination on the disc. */
    uint32_t raw = u32le(save->progress + 8);
    int64_t story = raw <= INT32_MAX ? (int64_t)raw : (int64_t)raw - (INT64_C(1) << 32);
    static const struct { int before; unsigned row; } routes[] = {
        {10, 0}, {200, 8}, {600, 9}, {900, 10}, {1300, 11},
        {1400, 1}, {1500, 2}, {1700, 3}
    };
    unsigned row = 11;
    for (size_t i = 0; i < sizeof routes / sizeof routes[0]; ++i) {
        if (story < routes[i].before) {
            row = routes[i].row;
            break;
        }
    }
    *out = *save;
    memcpy(out->destination, life->scene + entrances + row * sizeof out->destination,
           sizeof out->destination);
    return 1;
}
