/* SPDX-License-Identifier: MIT */
#include "village_misteria_hurt.h"
#include "forest_motion.h"
#include "woods_fusion_art.h"
#include <stdlib.h>

struct BfmMisteriaHurt {
    BfmWoodsPlayerHit *receiver;
    unsigned pending_flags, power, yaw;
    unsigned guard_view_offset;
    int32_t guard_step_x, guard_step_z, guard_local_x, guard_local_z;
    int in_water;
    uint8_t credit_palette;
    const BfmForestDamageDigits *shot_digits;
    BfmForestDamageDigits water_digits, shot_credit, water_credit;
};

BfmMisteriaHurt *bfm_misteria_hurt_open(const MusashiDiscMedia *disc,
                                        const uint8_t *scene, size_t bytes)
{
    const size_t palettes = UINT32_C(0x80187a84) - UINT32_C(0x80128158);
    if (!disc || !scene || bytes < palettes + 5) return NULL;
    BfmMisteriaHurt *hurt = calloc(1, sizeof *hurt);
    if (!hurt) return NULL;
    hurt->receiver = bfm_woods_player_hit_open_palette(disc, scene[palettes + 1]);
    if (!hurt->receiver) {
        free(hurt);
        return NULL;
    }
    hurt->credit_palette = scene[palettes + 4];
    return hurt;
}

void bfm_misteria_hurt_free(BfmMisteriaHurt *hurt)
{
    if (!hurt) return;
    bfm_woods_player_hit_free(hurt->receiver);
    free(hurt);
}

void bfm_misteria_hurt_jump_started(BfmMisteriaHurt *hurt)
{
    if (hurt) bfm_woods_player_hit_jump_started(hurt->receiver);
}

void bfm_misteria_hurt_begin_collapse(BfmMisteriaHurt *hurt)
{
    if (!hurt) return;
    hurt->pending_flags = 0;
    bfm_woods_player_hit_blink(hurt->receiver, 0);
}

static void advance_extra_digits(BfmMisteriaHurt *hurt)
{
    bfm_forest_damage_digits_advance(&hurt->water_digits);
    bfm_forest_damage_digits_advance(&hurt->shot_credit);
    bfm_forest_damage_digits_advance(&hurt->water_credit);
}

void bfm_misteria_hurt_advance_effects(BfmMisteriaHurt *hurt)
{
    if (!hurt) return;
    bfm_woods_player_hit_advance_digits(hurt->receiver);
    advance_extra_digits(hurt);
}

void bfm_misteria_hurt_queue(void *context, unsigned flags, unsigned power, unsigned yaw)
{
    BfmMisteriaHurt *hurt = context;
    if (!hurt) return;
    hurt->pending_flags = flags;
    hurt->power = power;
    hurt->yaw = yaw;
}

static void credit_hit(const BfmMisteriaHurt *hurt, BfmGameplayRun *run,
                       const int16_t foot[3], BfmForestDamageDigits *digits)
{
    if (run->player.record[0x49] != 20) return;
    BfmForestStatusValues status = bfm_forest_status_values(&run->player);
    unsigned bp = (unsigned)status.bp + 10;
    if (bp > status.max_bp) bp = status.max_bp;
    run->player.record[0x40] = (uint8_t)bp;
    run->player.record[0x41] = (uint8_t)(bp >> 8);
    bfm_forest_damage_digits_start_data(digits, &hurt->credit_palette, foot, 10);
    digits->bp_credit = 1;
}

static int guard_motion(BfmMisteriaHurt *hurt, const BfmWoodsPlayerHitInput *input,
                        unsigned pad_yaw, BfmMisteriaHurtFrame *frame)
{
    /* The shared guard controller decides admission, cancellation and duration. */
    if (!frame->reaction.recoil_x && !frame->reaction.recoil_z) return 1;
    ForestPlayerState velocity = {0};
    if (frame->reaction.guard_started) {
        unsigned local_yaw = (input->attacker_yaw - input->root->yaw) & 4095u;
        hurt->guard_view_offset = (input->root->yaw - pad_yaw) & 4095u;
        /* The initial local velocity is -6 units, slowing by half a unit each
         * update. These axial Q16 speeds are exact multiples of the Q12 basis. */
        velocity.field_2c.word = 32768;
        if (!bfm_forest_level_velocity(&velocity, 0, local_yaw, 0)) return 0;
        hurt->guard_step_x = (int32_t)velocity.velocity[0];
        hurt->guard_step_z = (int32_t)velocity.velocity[2];
        hurt->guard_local_x = -12 * hurt->guard_step_x;
        hurt->guard_local_z = -12 * hurt->guard_step_z;
    }
    hurt->guard_local_x += hurt->guard_step_x;
    hurt->guard_local_z += hurt->guard_step_z;
    velocity.field_24.word = hurt->guard_local_x;
    velocity.field_2c.word = hurt->guard_local_z;
    frame->guard_yaw = (hurt->guard_view_offset + pad_yaw) & 4095u;
    if (!bfm_forest_level_velocity(&velocity, 0, frame->guard_yaw, 0)) return 0;
    frame->guard_motion = 1;
    frame->reaction.recoil_x = (int32_t)velocity.velocity[0];
    frame->reaction.recoil_z = (int32_t)velocity.velocity[2];
    return 1;
}

int bfm_misteria_hurt_step_view(BfmMisteriaHurt *hurt, BfmGameplayRun *run,
    const BfmWoodsPlayerHitInput *input, uint32_t scene_state, unsigned pad_yaw,
    BfmMisteriaHurtFrame *frame)
{
    if (!hurt || !run || !run->has_player || !input || !input->root || !frame) return 0;
    *frame = (BfmMisteriaHurtFrame){0};
    BfmWoodsPlayerHitInput in = *input;
    in.hit_flags = hurt->pending_flags;
    in.power = hurt->power;
    in.attacker_yaw = hurt->yaw;
    in.receives_damage = in.receives_damage && !(scene_state & UINT32_C(0x80ffffff));
    frame->check_defeat = bfm_woods_player_hit_can_check_defeat(run, &in);
    if (frame->check_defeat) return 1;
    hurt->pending_flags = 0;
    advance_extra_digits(hurt);
    if (!bfm_woods_player_hit_step(hurt->receiver, run, &in, &frame->reaction)) return 0;
    hurt->shot_digits = frame->reaction.digits;
    if (frame->reaction.hurt_started) credit_hit(hurt, run, in.root->xyz, &hurt->shot_credit);
    return guard_motion(hurt, &in, pad_yaw, frame);
}

int bfm_misteria_hurt_step(BfmMisteriaHurt *hurt, BfmGameplayRun *run,
    const BfmWoodsPlayerHitInput *input, uint32_t scene_state, BfmMisteriaHurtFrame *frame)
{
    return bfm_misteria_hurt_step_view(hurt, run, input, scene_state, 0, frame);
}

void bfm_misteria_hurt_contact(BfmMisteriaHurt *hurt, BfmGameplayRun *run,
    uint32_t flags, BfmWoodsPlayerHitContact contact, BfmMisteriaHurtFrame *frame)
{
    if (!hurt || !run || !frame) return;
    bfm_woods_player_hit_guard_contact(hurt->receiver, contact, &frame->reaction);
    bfm_woods_player_hit_hurt_contact(hurt->receiver, run, flags, contact, &frame->reaction);
}

int bfm_misteria_hurt_water_entry(BfmMisteriaHurt *hurt, BfmGameplayRun *run,
                                  const int16_t foot[3], uint32_t player_flags)
{
    if (!hurt || !run || !run->has_player || !foot) return 0;
    hurt->pending_flags = 0;
    if (hurt->in_water) return 1;
    if (!bfm_woods_player_hit_water_entry(hurt->receiver, run, foot, player_flags,
                                          &hurt->water_digits)) return 0;
    credit_hit(hurt, run, foot, &hurt->water_credit);
    hurt->in_water = 1;
    return 1;
}

BfmWoodsWaterLanding bfm_misteria_hurt_water_return(BfmMisteriaHurt *hurt, BfmGameplayRun *run)
{
    if (!hurt || !run || !run->has_player || !hurt->in_water) return BFM_WOODS_WATER_NO_LANDING;
    hurt->pending_flags = 0;
    hurt->in_water = 0;
    return bfm_woods_player_hit_water_return(hurt->receiver, run);
}

int bfm_misteria_hurt_draw(const BfmMisteriaHurt *hurt, BfmBedroomFigure *figure,
                          const BfmBedroomView *view)
{
    return hurt && bfm_woods_fusion_art_append(figure, view, NULL, NULL, hurt->shot_digits) &&
        bfm_woods_fusion_art_append(figure, view, NULL, NULL, &hurt->shot_credit) &&
        bfm_woods_fusion_art_append(figure, view, NULL, NULL, &hurt->water_digits) &&
        bfm_woods_fusion_art_append(figure, view, NULL, NULL, &hurt->water_credit);
}
