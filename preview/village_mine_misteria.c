/* SPDX-License-Identifier: MIT */
#include "village_mine_misteria.h"
#include "../pc_port/forest_player_bytes.h"

#include <math.h>
#include <stdlib.h>

static const uint32_t base = UINT32_C(0x80128158);

struct BfmMineMisteria {
    MusashiForestPlayerMesh *petals, *stem;
    BfmForestPose pose;
    BfmForestTransform flower_root, stem_root;
    int16_t xyz[3], scale[3];
    unsigned age, heading;
    int requested, speaking, harvested;
};

static const uint8_t *mounted(const uint8_t *scene, size_t bytes, uint32_t address, size_t count)
{
    if (address < base || address - base > bytes || count > bytes - (address - base))
        return NULL;
    return scene + (address - base);
}

BfmMineMisteria *bfm_mine_misteria_open(const uint8_t *scene, size_t bytes)
{
    if (!scene) return NULL;
    const uint8_t *room = mounted(scene, bytes, UINT32_C(0x80188ba8), 0xbc);
    const uint8_t *profile = mounted(scene, bytes, UINT32_C(0x80188a68), 12);
    if (!room || !profile) return NULL;
    uint32_t first = u32le(room + 0xb4), end = u32le(room + 0xb8);
    if (end <= first || (end-first) % 20) return NULL;
    const uint8_t *rows = mounted(scene, bytes, first, end-first);
    if (!rows) return NULL;
    const uint8_t *flower = NULL;
    for (size_t i = 0; i < end - first; i += 20) {
        const uint8_t *row = rows + i;
        if (!u16le(row+6)) break;
        if (u16le(row+6) == 398) {
            if (flower) return NULL;
            flower = row;
        }
    }
    if (!flower) return NULL;

    BfmMineMisteria *plant = calloc(1, sizeof *plant);
    if (!plant) return NULL;
    unsigned petals = 0, stem = 0;
    plant->petals = musashi_forest_player_mesh_from_table(scene, bytes, base, u32le(profile+4), &petals);
    plant->stem = musashi_forest_player_mesh_from_table(scene, bytes, base, UINT32_C(0x801b0d1c), &stem);
    if (!plant->petals || !plant->stem || petals != 1 || stem != 1) {
        bfm_mine_misteria_free(plant);
        return NULL;
    }
    for (unsigned i = 0; i < 3; ++i) {
        plant->xyz[i] = s16le(flower + 2*i);
        plant->scale[i] = 4096;
    }
    plant->heading = u16le(flower+12) & 4095;
    bfm_forest_actor_root(0, (int16_t[3]){0}, &plant->pose.local[0]);
    bfm_forest_actor_root(plant->heading, plant->xyz, &plant->flower_root);
    bfm_forest_actor_root(2048, plant->xyz, &plant->stem_root);
    plant->stem_root.translation[0] += 8;
    plant->stem_root.translation[1] += 136;
    plant->stem_root.translation[2] += 8;
    return plant;
}

void bfm_mine_misteria_free(BfmMineMisteria *plant)
{
    if (!plant) return;
    musashi_forest_player_mesh_free(plant->petals);
    musashi_forest_player_mesh_free(plant->stem);
    free(plant);
}

int bfm_mine_misteria_examine(BfmMineMisteria *plant, const int16_t player[3], unsigned story)
{
    if (!plant || !player || story >= 230 || plant->requested || plant->speaking ||
        plant->harvested) return 0;
    int64_t distance = 0;
    for (unsigned i = 0; i < 3; ++i) {
        int32_t d = (int32_t)player[i] - plant->xyz[i];
        distance += (int64_t)d * d;
    }
    if (distance > 288 * 288) return 0;
    plant->requested = 1;
    return 1;
}

BfmMisteriaInteraction bfm_mine_misteria_step(BfmMineMisteria *plant, unsigned hour,
                                              unsigned story)
{
    if (!plant) return BFM_MISTERIA_IDLE;
    if (story >= 230) plant->harvested = 1;
    if (plant->harvested) return BFM_MISTERIA_IDLE;
    if (hour >= 3 && hour < 7) {
        if (plant->age < 32) ++plant->age;
    } else if (plant->age) {
        --plant->age;
    }
    int phase = (int)plant->age * 64 - 1024;
    int wave = (int)lround(4096.0 * sin(phase * 0.0015339807878856412));
    int amplitude = 4096 + 640 * (int)plant->age;
    plant->scale[0] = plant->scale[2] = (int16_t)(4096 + ((wave * amplitude) >> 14));
    plant->scale[1] = (int16_t)(4096 - (wave >> 2));
    if (!plant->requested) return BFM_MISTERIA_IDLE;
    plant->requested = 0;
    plant->speaking = 1;
    return plant->age == 32 ? BFM_MISTERIA_FLOWERING : BFM_MISTERIA_CLOSED;
}

void bfm_mine_misteria_attach(BfmMineMisteria *plant, const int16_t hand[3])
{
    if (plant && hand && !plant->harvested)
        for (unsigned i = 0; i < 3; ++i) plant->flower_root.translation[i] = hand[i];
}

void bfm_mine_misteria_harvest(BfmMineMisteria *plant)
{
    if (plant) plant->harvested = 1;
}

void bfm_mine_misteria_finish(BfmMineMisteria *plant)
{
    if (plant) plant->speaking = 0;
}

int bfm_mine_misteria_draw(void *context, BfmBedroomFigure *figure, const BfmBedroomView *view)
{
    const BfmMineMisteria *plant = context;
    if (!plant || !figure || !view) return 0;
    BfmForestActor actor = {.mesh=plant->petals, .pose=&plant->pose, .visible_parts=1};
    if (!plant->harvested) {
        BfmForestTransform root = plant->flower_root;
        for (unsigned row = 0; row < 3; ++row)
            for (unsigned col = 0; col < 3; ++col)
                root.rotation[row][col] = (int16_t)((root.rotation[row][col] * plant->scale[col]) >> 12);
        actor.root = &root;
        if (!bfm_bedroom_figure_add_actor(figure, view, &actor, NULL, NULL, 0)) return 0;
    }
    actor.root = &plant->stem_root;
    actor.mesh = plant->stem;
    return bfm_bedroom_figure_add_actor(figure, view, &actor, NULL, NULL, 0);
}
