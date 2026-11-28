/* SPDX-License-Identifier: MIT */
#include "village_misteria_water.h"
#include "forest_water_effect.h"
#include "woods_water_effect.h"
#include "../pc_port/forest_player_bytes.h"

#include <stdlib.h>
#include <string.h>

struct BfmMisteriaWater {
    BfmMisteriaHurt *hurt;
    BfmForestWaterEffect splash;
    int16_t contact[3];
};

BfmMisteriaWater *bfm_misteria_water_open(BfmMisteriaHurt *hurt, const uint8_t *scene, size_t bytes)
{
    const size_t cells = 0x80188604u - 0x80128158u;
    const size_t effects = 0x80188ba8u - 0x80128158u + 0x5c;
    if (!hurt || !scene || bytes < effects + 4 || u32le(scene + effects) != UINT32_C(0x801ac6bc))
        return NULL;
    BfmMisteriaWater *water = calloc(1, sizeof *water);
    if (!water) return NULL;
    water->hurt = hurt;
    if (!bfm_forest_water_effect_load_cells(&water->splash, scene + cells, bytes - cells)) {
        free(water);
        return NULL;
    }
    water->splash.mine_field = 1;
    return water;
}

void bfm_misteria_water_free(BfmMisteriaWater *water)
{
    free(water);
}

void bfm_misteria_water_advance_effects(BfmMisteriaWater *water)
{
    if (!water) return;
    bfm_forest_water_effect_tick(&water->splash);
    bfm_misteria_hurt_advance_effects(water->hurt);
}

int bfm_misteria_water_step(BfmMisteriaWater *water, const BfmVillagePlayer *player,
    const BfmVillageCamera *presented, BfmSaveRecord *save, BfmGameplayRun *run,
    BfmMisteriaWaterFrame *frame)
{
    if (!water || !player || !presented || !save || !run || !run->has_player || !frame) return 0;
    *frame = (BfmMisteriaWaterFrame){.hide_body = player->water_hidden != 0};
    /* The normal player receiver has already advanced its damage numbers. */
    bfm_forest_water_effect_tick(&water->splash);
    if (player->events & BFM_VILLAGE_WATER_HIT)
        memcpy(water->contact, player->root.xyz, sizeof water->contact);
    if (player->events & BFM_VILLAGE_WATER_SPLASH) {
        const uint8_t *p = run->player.record;
        uint32_t flags = p[0x49] == 16 && u32le(p + 0x50) ? UINT32_C(0x800) : 0;
        if (!bfm_misteria_hurt_water_entry(water->hurt, run, water->contact, flags) ||
            !bfm_forest_water_effect_begin_mine(&water->splash, water->contact, player->root.xyz,
                                                presented->eye, run)) return 0;
        memcpy(save->progress + 0x40, run->player.record + 0x40, 2);
        frame->rumble_program = UINT32_C(0x80062c04);
        frame->sound = 0x441;
    }
    if (player->events & BFM_VILLAGE_WATER_RETURN) {
        BfmWoodsWaterLanding result = bfm_misteria_hurt_water_return(water->hurt, run);
        if (result == BFM_WOODS_WATER_NO_LANDING) return 0;
        memcpy(save->progress + 0x3c, run->player.record + 0x3c, 2);
        frame->zero_hp = result == BFM_WOODS_WATER_ZERO_HP;
    }
    return 1;
}

int bfm_misteria_water_draw(const BfmMisteriaWater *water, BfmBedroomFigure *figure,
                            const BfmBedroomView *view)
{
    return water && bfm_woods_water_effect_append(&water->splash, figure, view);
}
