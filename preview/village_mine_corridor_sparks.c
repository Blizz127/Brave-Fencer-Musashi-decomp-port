/* SPDX-License-Identifier: MIT */
#include "village_mine_corridor_sparks.h"
#include "forest_bullet_art.h"
#include "woods_fusion_art.h"
#include "../pc_port/forest_player_bytes.h"

#include <stdlib.h>
#include <string.h>

struct BfmVillageMineCorridorSparks {
    BfmWoodsChargedImpact impact;
    const uint8_t *tilts;
    const uint8_t *number_palette;
    BfmForestTransform strip_transform;
};

static BfmVillageMineCorridorSparks *open_scene(const uint8_t *scene, size_t bytes,
    size_t binding, uint32_t room, size_t directions, size_t program)
{
    if (!scene || bytes < program + BFM_FOREST_IMPACT_PROGRAM_BYTES ||
        u32le(scene + binding) != room) return NULL;

    BfmVillageMineCorridorSparks *sparks = calloc(1, sizeof *sparks);
    if (!sparks) return NULL;
    if (!bfm_forest_impact_art_load(&sparks->impact.art, scene + program, bytes - program, 0)) {
        free(sparks);
        return NULL;
    }
    sparks->impact.fork_orientations = scene + directions;
    sparks->tilts = scene + program;
    return sparks;
}

BfmVillageMineCorridorSparks *bfm_village_mine_corridor_sparks_open(const uint8_t *scene, size_t bytes)
{
    const uint32_t base = UINT32_C(0x80128158);
    return open_scene(scene, bytes, UINT32_C(0x80180c54) - base, UINT32_C(0x80184870),
                      UINT32_C(0x80183c84) - base, UINT32_C(0x80183ccc) - base);
}

BfmVillageMineCorridorSparks *bfm_village_mine_corridor_sparks_open_misteria(
    const uint8_t *scene, size_t bytes)
{
    const uint32_t base = UINT32_C(0x80128158);
    const size_t palette = UINT32_C(0x80187a84) - base;
    if (bytes <= palette) return NULL;
    BfmVillageMineCorridorSparks *sparks = open_scene(scene, bytes,
        UINT32_C(0x801848d4) - base, UINT32_C(0x80188ba8),
        UINT32_C(0x80187904) - base, UINT32_C(0x8018794c) - base);
    if (sparks) sparks->number_palette = scene + palette;
    return sparks;
}

int bfm_village_mine_corridor_sparks_number(BfmVillageMineCorridorSparks *sparks,
    const int16_t point[3], uint16_t amount)
{
    return sparks && bfm_forest_strike_effects_queue_number(&sparks->impact.pool,
                                                            sparks->number_palette, point, amount);
}

void bfm_village_mine_corridor_sparks_free(BfmVillageMineCorridorSparks *sparks)
{
    free(sparks);
}

int bfm_village_mine_corridor_sparks_issue(BfmVillageMineCorridorSparks *sparks,
    unsigned type, unsigned variant, const int16_t point[3], const int16_t normal[3],
    int actor_only, const int32_t eye[3])
{
    if (!sparks || !point || !normal) return 0;
    if (type == 6 && variant == 0)
        return bfm_woods_charged_impact_terrain(&sparks->impact, point, normal, actor_only);
    if (type != 11 || (variant != 0 && variant != 1 && variant != 2 && variant != 7) || !eye)
        return 0;
    /* Each queued strip snapshots its tilt when its own ray hits. */
    sparks->impact.art.tilt = s16le(sparks->tilts + 2 * variant);
    return bfm_woods_charged_impact_issue(&sparks->impact, point, normal, eye);
}

/* The last strip initialized sets the shared rotation. The subsequent sprite
 * pass writes each attached strip's origin in slot order, so the highest
 * surviving slot supplies the translation. Child effects use their own root. */
static void prepare_strip_display(BfmVillageMineCorridorSparks *sparks)
{
    BfmForestTransform *display = &sparks->strip_transform;
    for (unsigned i = 0; i < BFM_FOREST_STRIKE_SLOTS; ++i) {
        BfmForestStrikeEffect *slot = &sparks->impact.pool.slots[i];
        if (slot->kind != BFM_STRIKE_STRIP) continue;
        BfmForestImpact *strip = &slot->impact;
        if (slot->fresh)
            memcpy(display->rotation, strip->strip_rotation, sizeof display->rotation);
        else if (strip->cell + 1 >= strip->strip.count)
            continue;
        memcpy(display->translation, strip->origin, sizeof display->translation);
        strip->strip_transform = display;
    }
}

int bfm_village_mine_corridor_sparks_step(BfmVillageMineCorridorSparks *sparks,
    BfmGameplayRun *run, const BfmBedroomView *view)
{
    if (!sparks || !run || !view) return 0;
    prepare_strip_display(sparks);
    if (!bfm_woods_charged_impact_step(&sparks->impact, run, view)) return 0;
    /* A type 9 child orients on its first slot visit, one field before it
     * draws. The mine uses the normalized direction from the hit to the eye. */
    for (unsigned i = 0; i < BFM_FOREST_STRIKE_SLOTS; ++i) {
        BfmForestStrikeEffect *slot = &sparks->impact.pool.slots[i];
        if (slot->kind != BFM_STRIKE_SPARK) continue;
        BfmForestSpark *child = &slot->spark.motion;
        if (!child->alive || child->age) continue;
        BfmForestTransform facing;
        bfm_forest_glow_facing(view->eye, slot->spark.origin, 0, &facing);
        for (unsigned row = 0; row < 3; ++row) {
            child->billboard[row][0] = facing.rotation[row][0];
            child->billboard[row][1] = facing.rotation[row][1];
        }
    }
    return 1;
}

int bfm_village_mine_corridor_sparks_add(const BfmVillageMineCorridorSparks *sparks,
    BfmBedroomFigure *figure, const BfmBedroomView *view)
{
    return sparks && bfm_woods_charged_impact_add(&sparks->impact, figure, view);
}
