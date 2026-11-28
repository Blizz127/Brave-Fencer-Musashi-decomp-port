/* SPDX-License-Identifier: MIT */
#include "village_misteria_weapon.h"
#include "woods_fusion.h"
#include <stdlib.h>

struct BfmMisteriaWeapon {
    BfmMineCorridorBlade *blade;
    BfmMineCorridorBladeFrame frame;
    BfmFieldRest rest;
    unsigned action, guard_offset;
    BfmFieldInput guard_direction;
};

BfmMisteriaWeapon *bfm_misteria_weapon_open(const MusashiDiscMedia *disc,
    const uint8_t *scene, size_t bytes, const uint8_t *main, size_t main_bytes)
{
    BfmMisteriaWeapon *w = calloc(1, sizeof *w);
    if (w) {
        w->blade = bfm_misteria_blade_open(disc, scene, bytes, main, main_bytes);
        if (!w->blade) {
            free(w);
            return NULL;
        }
    }
    return w;
}

void bfm_misteria_weapon_free(BfmMisteriaWeapon *w)
{
    if (w) bfm_mine_corridor_blade_free(w->blade);
    free(w);
}

int bfm_misteria_weapon_guard_ready(const BfmMisteriaWeapon *w)
{
    return w && bfm_mine_corridor_blade_guard_ready(w->blade);
}

unsigned bfm_misteria_weapon_action(const BfmMisteriaWeapon *w, const BfmVillageMotion *motion)
{
    return w && w->action ? w->action : bfm_village_motion_mine_orbit_action(motion);
}

void bfm_misteria_weapon_begin_field(const BfmMisteriaWeapon *w, BfmGameplayRun *run,
                                     BfmSaveRecord *save, BfmFieldInput input)
{
    if (!w || !run || !run->has_player || !save) return;
    bfm_woods_fusion_sample_charge(run, bfm_misteria_weapon_guard_ready(w) ||
                                   w->rest.pose == BFM_FIELD_REST_CHARGE, input.shoulder_held);
    save->progress[0x47] = run->player.record[0x47];
}

static BfmMisteriaWeaponResult rest_motion(BfmMisteriaWeapon *w, BfmVillageMotion *motion,
    BfmGameplayRun *run, BfmSaveRecord *save, BfmFieldInput input)
{
    /* The sampler already advanced a continuing held charge before damage. */
    if (w->rest.pose != BFM_FIELD_REST_CHARGE || !input.shoulder_held)
        bfm_field_rest_input(&w->rest, save, input);
    if (!bfm_village_motion_mine_rest(motion, &w->rest)) return BFM_MISTERIA_WEAPON_ERROR;
    w->action = w->rest.pose == BFM_FIELD_REST_CHARGE ? 28u :
                bfm_field_rest_sleeping(&w->rest) ? 29u : 0u;
    run->player.record[0x47] = save->progress[0x47];
    return BFM_MISTERIA_WEAPON_CLAIMED;
}

BfmMisteriaWeaponResult bfm_misteria_weapon_step(BfmMisteriaWeapon *w, BfmVillageMotion *motion,
    BfmGameplayRun *run, BfmSaveRecord *save, BfmFieldInput input, int pad_yaw, int claimed,
    const BfmWoodsPlayerHitFrame *hit)
{
    const BfmVillagePlayer *p = bfm_village_motion_player(motion);
    if (!w || !p || !run || !run->has_player || !save) return BFM_MISTERIA_WEAPON_ERROR;
    int locked = hit && hit->movement_locked;
    int recoil = locked && (hit->guard_started || w->action == 27);
    BfmMineBladeSlot slot = bfm_village_motion_mine_blade_slot(motion);
    unsigned flags = save->progress[0x23] & 0x80 ? 0x400u : 0u;
    int was_resting = w->rest.pose != BFM_FIELD_REST_FREE;
    int was_guarding = bfm_misteria_weapon_guard_ready(w);
    if (recoil && !claimed && !hit->resume_fall && !hit->surface_reaction && !hit->solid_actor_reaction) {
        /* The rebound keeps playing the established guard body. Its own
           controller reads the physical shoulder again when the timer ends. */
        if (hit->guard_cancel) {
            bfm_mine_corridor_blade_leave_guard(w->blade);
            input.square_pressed = hit->guard_cancel == BFM_WOODS_HIT_FUSION_ATTACK;
            input.triangle_pressed = hit->guard_cancel == BFM_WOODS_HIT_LUMINA_ATTACK;
            if (hit->guard_cancel == BFM_WOODS_HIT_CHARGED_ATTACK) {
                w->frame = (BfmMineCorridorBladeFrame){0};
                w->action = 0;
                return BFM_MISTERIA_WEAPON_CHARGED_COUNTER;
            }
            input.cross_pressed = input.select_pressed = 0;
        } else if (!hit->recovered || input.shoulder_held) {
            BfmFieldInput pose = hit->recovered ? (BfmFieldInput){0} : w->guard_direction;
            pose.shoulder_held = 1;
            if (!bfm_mine_corridor_blade_step(w->blade, run, &p->root, pose, flags,
                                              BFM_MINE_BLADE_STANDING, &w->frame))
                return BFM_MISTERIA_WEAPON_ERROR;
            if (hit->recovered) {
                w->guard_direction = (BfmFieldInput){0};
                w->guard_offset = (p->root.yaw - (unsigned)pad_yaw) & 4095;
            }
            w->action = hit->recovered ? 17 : 27;
            return bfm_village_motion_combat_face(motion, 17) ?
                BFM_MISTERIA_WEAPON_CLAIMED : BFM_MISTERIA_WEAPON_ERROR;
        } else {
            bfm_mine_corridor_blade_leave_guard(w->blade);
            w->frame = (BfmMineCorridorBladeFrame){0};
            w->action = 0;
            return BFM_MISTERIA_WEAPON_CLAIMED;
        }
    } else if (locked || claimed) {
        slot = BFM_MINE_BLADE_BLOCKED;
    }
    if (input.select_pressed && slot && !(flags & 0x400) && !w->frame.swing.action &&
        !was_resting && !was_guarding) {
        bfm_field_rest_input(&w->rest, save, (BfmFieldInput){.select_pressed = 1});
        run->player.record[0x48] = save->progress[0x48];
    }
    input.select_pressed = 0;
    if (!bfm_mine_corridor_blade_step(w->blade, run, &p->root, input, flags,
                                      was_resting ? BFM_MINE_BLADE_BLOCKED : slot, &w->frame))
        return BFM_MISTERIA_WEAPON_ERROR;
    save->progress[0x47] = run->player.record[0x47];
    w->action = 0;
    if (!slot || (flags & 0x400)) {
        w->rest = (BfmFieldRest){0};
        return claimed || locked ? BFM_MISTERIA_WEAPON_CLAIMED : BFM_MISTERIA_WEAPON_FREE;
    }
    if (was_resting || w->frame.action == BFM_MINE_BLADE_REST)
        return rest_motion(w, motion, run, save, input);
    int yaw = w->frame.redirect_yaw;
    if (yaw >= 0) yaw = (pad_yaw + yaw) & 4095;
    switch (w->frame.action) {
    case BFM_MINE_BLADE_GUARD:
    case BFM_MINE_BLADE_STRAFE:
        /* Standing and strafing keep the facing offset captured on guard
           entry. The previous field's platform turn already reached the root. */
        if (!was_guarding) w->guard_offset = (p->root.yaw - (unsigned)pad_yaw) & 4095;
        yaw = (w->guard_offset + (unsigned)pad_yaw) & 4095;
        w->guard_direction = w->frame.action == BFM_MINE_BLADE_STRAFE ?
            (BfmFieldInput){.charge_direction = bfm_field_charge_direction(input)} : (BfmFieldInput){0};
        w->guard_direction.charge_direction.sampled = 1;
        w->action = 17;
        if (w->frame.action == BFM_MINE_BLADE_STRAFE) {
            int32_t dx, dz;
            BfmWoodsMotionContact contact;
            if (!bfm_mine_corridor_blade_strafe(input, pad_yaw, (unsigned)yaw, &dx, &dz) ||
                !bfm_village_motion_mine_orbit_recoil(motion, (unsigned)yaw, dx, dz, &contact)) return BFM_MISTERIA_WEAPON_ERROR;
            if (contact.lost_support || (contact.slope & 0x4000)) {
                bfm_mine_corridor_blade_leave_guard(w->blade);
                w->action = 0;
                w->frame = (BfmMineCorridorBladeFrame){0};
            } else if (!bfm_village_motion_combat_face(motion, 17)) {
                return BFM_MISTERIA_WEAPON_ERROR;
            }
            return BFM_MISTERIA_WEAPON_CLAIMED;
        }
        break;
    case BFM_MINE_BLADE_SWING:
        w->action = w->frame.swing.action;
        break;
    case BFM_MINE_BLADE_RELEASE:
        break;
    case BFM_MINE_BLADE_CHARGED_FUSION:
    case BFM_MINE_BLADE_SCROLL:
    case BFM_MINE_BLADE_TECHNIQUE:
        return BFM_MISTERIA_WEAPON_SPECIAL;
    default:
        return BFM_MISTERIA_WEAPON_FREE;
    }
    if (!locked) {
        if (!bfm_village_motion_mine_blade_hold(motion, w->frame.action == BFM_MINE_BLADE_RELEASE, yaw))
            return BFM_MISTERIA_WEAPON_ERROR;
    }
    if (w->frame.action != BFM_MINE_BLADE_RELEASE) {
        unsigned face = w->frame.action == BFM_MINE_BLADE_GUARD ? 17u : 21u;
        int ok = locked ? bfm_village_motion_combat_face(motion, face) :
                          bfm_village_motion_combat_face_after_step(motion, face);
        if (!ok) return BFM_MISTERIA_WEAPON_ERROR;
    }
    return BFM_MISTERIA_WEAPON_CLAIMED;
}

const BfmMineCorridorBladeFrame *bfm_misteria_weapon_frame(const BfmMisteriaWeapon *w)
{
    return w ? &w->frame : NULL;
}

void bfm_misteria_weapon_connected(BfmMisteriaWeapon *w)
{
    if (w) bfm_mine_corridor_blade_connected(w->blade);
}

int bfm_misteria_weapon_body(const BfmMisteriaWeapon *w, const uint8_t *main, size_t bytes,
                             BfmBedroomPose *pose)
{
    return w && bfm_mine_corridor_blade_body(&w->frame, main, bytes, pose);
}
