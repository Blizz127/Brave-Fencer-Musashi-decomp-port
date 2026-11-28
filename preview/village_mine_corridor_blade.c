/* SPDX-License-Identifier: MIT */
#include "village_mine_corridor_blade.h"
#include "field_waypoint.h"
#include "forest_cast.h"
#include "forest_motion.h"
#include "woods_fusion_art.h"
#include "woods_twinpeak_player_blade.h"
#include "../pc_port/forest_player_bytes.h"
#include <stdlib.h>

typedef int MeleeStep(BfmWoodsCasterMelee *, BfmGameplayRun *, const BfmBedroomRoot *,
                      const BfmWoodsCasterMeleeInput *, BfmWoodsCasterMeleeFrame *);

struct BfmMineCorridorBlade {
    BfmWoodsCasterMelee *melee;
    MeleeStep *step;
    BfmForestCast cast;
    int swinging;
};

static BfmMineCorridorBlade *open_blade(BfmWoodsCasterMelee *melee, const MusashiDiscMedia *disc,
                                      const uint8_t *scene, size_t bytes, uint32_t descriptor,
                                      MeleeStep *step)
{
    const size_t bank = descriptor - UINT32_C(0x80128158) + 0x4c;
    if (!melee) return NULL;
    BfmMineCorridorBlade *blade = calloc(1, sizeof *blade);
    if (!blade || !scene || bytes < bank + 4 ||
        !bfm_forest_cast_load(&blade->cast, disc, u32le(scene + bank))) {
        bfm_woods_caster_melee_free(melee);
        free(blade);
        return NULL;
    }
    blade->melee = melee;
    blade->step = step;
    return blade;
}

BfmMineCorridorBlade *bfm_mine_corridor_blade_open(const MusashiDiscMedia *disc,
    const uint8_t *scene, size_t bytes, const uint8_t *main, size_t main_bytes)
{
    return open_blade(bfm_mine_corridor_melee_open(disc, scene, bytes, main, main_bytes),
                      disc, scene, bytes, UINT32_C(0x80184870), bfm_woods_caster_melee_step);
}

BfmMineCorridorBlade *bfm_misteria_blade_open(const MusashiDiscMedia *disc,
    const uint8_t *scene, size_t bytes, const uint8_t *main, size_t main_bytes)
{
    /* The garden and lake both draw the joint packet selected this field. */
    return open_blade(bfm_misteria_melee_open(disc, scene, bytes, main, main_bytes),
                      disc, scene, bytes, UINT32_C(0x80188ba8), bfm_mine_lake_melee_step);
}

void bfm_mine_corridor_blade_free(BfmMineCorridorBlade *blade)
{
    if (blade) bfm_woods_caster_melee_free(blade->melee);
    free(blade);
}

int bfm_mine_corridor_blade_guard_ready(const BfmMineCorridorBlade *blade)
{
    return blade && blade->cast.action == BFM_CAST_STANCE;
}

void bfm_mine_corridor_blade_leave_guard(BfmMineCorridorBlade *blade)
{
    if (blade) blade->cast.action = BFM_CAST_GROUND;
}

void bfm_mine_corridor_blade_connected(BfmMineCorridorBlade *blade)
{
    if (blade) bfm_woods_caster_melee_connected(blade->melee);
}

int bfm_mine_corridor_blade_step(BfmMineCorridorBlade *blade, BfmGameplayRun *run,
    const BfmBedroomRoot *root, BfmFieldInput input, uint32_t actor_flags, BfmMineBladeSlot slot,
    BfmMineCorridorBladeFrame *frame)
{
    if (!blade || !run || !root || !frame) return 0;
    *frame = (BfmMineCorridorBladeFrame){.redirect_yaw=-1};
    int was_guarding = bfm_mine_corridor_blade_guard_ready(blade);
    int available = slot != BFM_MINE_BLADE_BLOCKED && run->has_player && !(actor_flags & 0x400);
    int can_guard = available && !(actor_flags & 4);
    BfmChargeDirection stick = bfm_field_charge_direction(input);
    int moving = stick.x || stick.y;
    uint8_t *charge = &run->player.record[0x47];
    unsigned orb = run->player.record[0x48];

    if (available && was_guarding) {
        if (!input.shoulder_held) {
            frame->action = BFM_MINE_BLADE_RELEASE;
        } else if (*charge == 128 && input.triangle_pressed && (orb & 0x7f)) {
            frame->action = BFM_MINE_BLADE_SCROLL;
        } else if (can_guard && *charge == 128 && input.square_pressed) {
            frame->action = BFM_MINE_BLADE_CHARGED_FUSION;
        } else if (input.cross_pressed && bfm_gameplay_story_flag(run, 30)) {
            frame->action = BFM_MINE_BLADE_TECHNIQUE;
        }
    }
    if (frame->action != BFM_MINE_BLADE_FREE) {
        if (frame->action == BFM_MINE_BLADE_SCROLL) {
            /* An occupied spell slot can decline without leaving action 17. */
            frame->guard_pose = blade->cast.pose;
        } else {
            bfm_mine_corridor_blade_leave_guard(blade);
        }
        if (frame->action == BFM_MINE_BLADE_RELEASE) *charge = 0;
        return 1;
    }

    /* Standing checks Cross before the swords. Walking checks sword and
       shoulder first. A swing already in progress owns its recovery cancel. */
    int was_swinging = blade->swinging;
    int grounded_jump = !was_guarding && !was_swinging && input.cross_pressed &&
                        slot == BFM_MINE_BLADE_STANDING;
    BfmWoodsCasterMeleeInput sword = {
        .permitted=available && !grounded_jump,
        .square_edge=input.square_pressed, .triangle_edge=input.triangle_pressed,
        .moving=moving && !input.shoulder_held, .jump_edge=input.cross_pressed, .actor_flags=actor_flags
    };
    if (!blade->step(blade->melee, run, root, &sword, &frame->swing)) return 0;
    blade->swinging = frame->swing.action != 0;
    if (blade->swinging) {
        frame->action = BFM_MINE_BLADE_SWING;
        /* A fresh repeat or connected combo may aim from the physical stick.
           No new facing is sampled on the uninterrupted blade fields. */
        if (was_swinging && frame->swing.sound && moving)
            frame->redirect_yaw = bfm_waypoint_heading(-stick.x, stick.y);
    }
    if (was_swinging || blade->swinging || grounded_jump || !can_guard || !input.shoulder_held) {
        blade->cast.action = BFM_CAST_GROUND;
        if (was_guarding) *charge = 0;
        return 1;
    }
    if (orb & 0x80) {
        blade->cast.action = BFM_CAST_GROUND;
        frame->action = BFM_MINE_BLADE_REST;
        return 1;
    }

    /* Entry installs the standing program; translation and the strafe program
       are selected by the established guard on later directional fields. */
    int strafe = was_guarding && moving;
    if (bfm_forest_cast_after_charge(&blade->cast, &run->player, 1, 0, strafe, 0) !=
        BFM_CAST_STANCE) return 0;
    frame->guard_pose = blade->cast.pose;
    frame->action = strafe ? BFM_MINE_BLADE_STRAFE : BFM_MINE_BLADE_GUARD;
    return 1;
}

int bfm_mine_corridor_blade_strafe(BfmFieldInput input, int camera_yaw,
    unsigned player_yaw, int32_t *dx, int32_t *dz)
{
    if (!dx || !dz) return 0;
    BfmChargeDirection stick = bfm_field_charge_direction(input);
    if (!stick.x && !stick.y) {
        *dx = 0;
        *dz = 0;
        return 1;
    }
    int heading = camera_yaw + bfm_waypoint_heading(-stick.x, stick.y);
    double angle = ((heading - (int)player_yaw) & 4095) * 0.0015339807878856412;
    /* The stick's relative turn supplies the local velocity before the model
       rotates it back to world space. Preserve both fixed-point roundings. */
    ForestPlayerState move = {0};
    move.field_24.word = -64 * (int32_t)lround(sin(angle) * 4096);
    move.field_2c.word = -64 * (int32_t)lround(cos(angle) * 4096);
    if (!bfm_forest_level_velocity(&move, 0, (int16_t)player_yaw, 0)) return 0;
    *dx = (int32_t)move.velocity[0];
    *dz = (int32_t)move.velocity[2];
    return 1;
}

int bfm_mine_corridor_blade_body(const BfmMineCorridorBladeFrame *frame,
    const uint8_t *main, size_t main_bytes, BfmBedroomPose *body)
{
    if (!frame || !body) return 0;
    if (frame->guard_pose)
        return bfm_woods_fusion_art_pose(main, main_bytes, frame->guard_pose,
                                        (uint32_t)body->show_weapon << 22, body->hide_fusion, body);
    return bfm_twinpeak_player_blade_pose(&frame->swing, main, main_bytes, body);
}
