/* SPDX-License-Identifier: MIT */
#include "village_mine_3047.h"
#include "village_mine_3047_glow.h"
#include "village_mine_3047_orbits.h"
#include "village_mine_3047_view.h"
#include "village_mine_corridor_sparks.h"
#include "village_misteria_sentries.h"
#include "village_misteria_water.h"
#include "village_misteria_weapon.h"
#include "village_misteria_weapon_contact.h"
#include "woods_fusion_art.h"
#include "../pc_port/forest_player_bytes.h"

#include <stdlib.h>
#include <string.h>

struct BfmVillageMine3047 {
    BfmVillageMine3047View camera;
    BfmVillageMotion *motion;
    BfmSaveRecord *save;
    const uint8_t *main;
    size_t main_bytes;
    BfmMine3047Orbits *orbits;
    BfmMisteriaEncounters *encounters;
    BfmVillageMineLakeFields *crystals;
    BfmMine3047Glow glow;
    BfmMisteriaSentries *sentries;
    BfmMisteriaHurt *hurt;
    BfmMisteriaWater *water;
    BfmMisteriaWeapon *weapon;
    BfmMisteriaWeaponContact contact;
    BfmVillageMineCorridorSparks *sparks;
    BfmMisteriaLife *life;
    BfmMisteriaHurtFrame hit;
    BfmMisteriaWaterFrame splash;
    int first_field, submerged, charge_sampled;
    unsigned charge_tick;
};

void bfm_mine_3047_free(BfmVillageMine3047 *garden)
{
    if (!garden) return;
    if (garden->motion) {
        bfm_village_motion_mine_orbit_chest(garden->motion, NULL);
        bfm_village_motion_mine_lake_fields(garden->motion, NULL, 0);
        bfm_village_motion_mine_orbits_begin_field(garden->motion, NULL);
    }
    bfm_misteria_life_free(garden->life);
    bfm_village_mine_corridor_sparks_free(garden->sparks);
    bfm_misteria_weapon_free(garden->weapon);
    bfm_misteria_water_free(garden->water);
    bfm_misteria_hurt_free(garden->hurt);
    bfm_misteria_sentries_free(garden->sentries);
    bfm_village_mine_lake_fields_free(garden->crystals);
    bfm_misteria_encounters_free(garden->encounters);
    bfm_mine_3047_orbits_free(garden->orbits);
    bfm_village_mine_3047_view_close(&garden->camera);
    free(garden);
}

BfmVillageMine3047 *bfm_mine_3047_open(const MusashiDiscMedia *disc,
    const uint8_t *scene, size_t bytes, const uint8_t *main, size_t main_bytes,
    uint16_t tiles[512][1024], BfmVillageMotion *motion, BfmSaveRecord *save,
    const unsigned *age)
{
    const BfmVillagePlayer *player = bfm_village_motion_player(motion);
    if (!player || !player->pose.pose || !save || !age) return NULL;
    BfmVillageMine3047 *garden = calloc(1, sizeof *garden);
    if (!garden) return NULL;
    garden->motion = motion;
    garden->save = save;
    garden->main = main;
    garden->main_bytes = main_bytes;
    garden->orbits = bfm_mine_3047_orbits_open(scene, bytes);
    garden->encounters = bfm_misteria_encounters_open(scene, bytes, main, main_bytes, motion, save);
    garden->crystals = bfm_village_misteria_crystals_open(scene, bytes, save->variables);
    garden->sentries = bfm_misteria_sentries_open_option(scene, bytes, save->progress[0x36]);
    garden->hurt = bfm_misteria_hurt_open(disc, scene, bytes);
    garden->water = bfm_misteria_water_open(garden->hurt, scene, bytes);
    garden->weapon = bfm_misteria_weapon_open(disc, scene, bytes, main, main_bytes);
    garden->sparks = bfm_village_mine_corridor_sparks_open_misteria(scene, bytes);
    if (!garden->weapon || !garden->sparks ||
        !bfm_misteria_weapon_contact_load(&garden->contact, scene, bytes) ||
        !garden->orbits || !garden->encounters || !garden->crystals || !garden->sentries ||
        !garden->water || !bfm_mine_3047_glow_open(&garden->glow, scene, bytes, 0) ||
        !bfm_village_mine_3047_view_open(&garden->camera, disc, scene, bytes, tiles)) goto fail;
    BfmVillageFieldDefeat actor = {
        .field = bfm_village_mine_view_field(garden->camera.view), .motion = motion,
        .save = save, .main = main, .main_bytes = main_bytes, .tiles = tiles, .age = age
    };
    garden->life = bfm_misteria_life_open(disc, scene, bytes, motion, save, &actor);
    if (!garden->life) goto fail;
    bfm_village_mine_3047_view_follow(&garden->camera, player->root.xyz, 0);
    bfm_village_motion_mine_orbits_begin_field(motion, garden->orbits);
    bfm_village_motion_mine_orbit_chest(motion, bfm_misteria_encounters_chest(garden->encounters));
    garden->first_field = 1;
    return garden;
fail:
    bfm_mine_3047_free(garden);
    return NULL;
}

BfmVillageMineView *bfm_mine_3047_view(BfmVillageMine3047 *garden)
{
    return garden ? garden->camera.view : NULL;
}

BfmMisteriaEncounters *bfm_mine_3047_encounters(BfmVillageMine3047 *garden)
{
    return garden ? garden->encounters : NULL;
}

BfmMisteriaLife *bfm_mine_3047_life(const BfmVillageMine3047 *garden)
{
    return garden ? garden->life : NULL;
}

int bfm_mine_3047_defeated(const BfmVillageMine3047 *garden)
{
    return garden && garden->hit.check_defeat;
}

BfmMisteriaLifeResult bfm_mine_3047_resolve(BfmVillageMine3047 *garden, BfmGameplayRun *run,
    int item_blocked, BfmForestMessage **notice)
{
    if (!bfm_mine_3047_defeated(garden)) return BFM_MISTERIA_LIFE_ERROR;
    BfmMisteriaLifeResult result = bfm_misteria_life_resolve(garden->life, run,
        bfm_village_mine_view_camera(garden->camera.view), item_blocked, notice);
    if (result == BFM_MISTERIA_LIFE_ERROR) return result;
    garden->hit = (BfmMisteriaHurtFrame){0};
    bfm_misteria_hurt_queue(garden->hurt, 0, 0, 0);
    if (result == BFM_MISTERIA_RETRY) bfm_misteria_hurt_begin_collapse(garden->hurt);
    return result;
}

static int step_reaction(BfmVillageMine3047 *garden, BfmGameplayRun *run,
    const BfmWoodsPlayerHitInput *input, unsigned yaw, int shoulder_held)
{
    if (garden->submerged) bfm_misteria_hurt_queue(garden->hurt, 0, 0, 0);
    if (!bfm_misteria_hurt_step_view(garden->hurt, run, input, 0, yaw, &garden->hit))
        return 0;
    BfmWoodsPlayerHitFrame *frame = &garden->hit.reaction;
    if (!frame->movement_locked) return 1;
    BfmWoodsMotionContact floor;
    int guarding = frame->guard_started || input->player_action == 27;
    if (garden->hit.guard_motion) {
        if (!bfm_village_motion_mine_orbit_recoil(garden->motion, garden->hit.guard_yaw,
                frame->recoil_x, frame->recoil_z, &floor)) return 0;
    } else {
        BfmWoodsReactionMotion move = guarding ? BFM_WOODS_GUARD_RECOIL :
            frame->hurt_started ? BFM_WOODS_HURT_START : BFM_WOODS_HURT_HOLD;
        if (!bfm_village_motion_woods_reaction(garden->motion, NULL, move,
                frame->recoil_x, frame->recoil_z, &floor)) return 0;
    }
    BfmWoodsPlayerHitContact contact = BFM_WOODS_HIT_SAME_SUPPORT;
    if (floor.lost_support) contact = BFM_WOODS_HIT_LOST_SUPPORT;
    else if (floor.slope & 0x4000) contact = BFM_WOODS_HIT_SURFACE_REACTION;
    else if (floor.landed) contact = BFM_WOODS_HIT_LANDED;
    bfm_misteria_hurt_contact(garden->hurt, run, input->player_flags, contact, &garden->hit);
    if (frame->pose) {
        int ok = frame->hurt_started ? bfm_village_motion_mine_orbit_start_hurt_face(garden->motion, 22) :
                                       bfm_village_motion_combat_face(garden->motion, 22);
        if (!ok) return 0;
    }
    int released = guarding && frame->recovered && !shoulder_held && !frame->guard_cancel &&
                   !frame->resume_fall && !frame->surface_reaction && !frame->solid_actor_reaction;
    if (released || (!guarding && (frame->recovered || frame->zero_hp)))
        return bfm_village_motion_woods_finish_hurt(garden->motion, bfm_field_tired_stance(run->player.record));
    return 1;
}

typedef struct {
    BfmVillageMine3047 *garden;
    BfmMineLakeSound emit;
    void *context;
    int ok;
} GardenStrike;

static void strike_sound(void *context, unsigned command)
{
    GardenStrike *strike = context;
    if (strike->emit) strike->emit(strike->context, command, 0);
}

static void strike_effect(void *context, unsigned type, unsigned variant,
    const int16_t point[3], const int16_t normal[3], int actor_only)
{
    GardenStrike *strike = context;
    BfmVillageMine3047 *garden = strike->garden;
    const BfmVillageCamera *camera = bfm_village_mine_view_camera(garden->camera.view);
    if (!bfm_village_mine_corridor_sparks_issue(garden->sparks, type, variant,
            point, normal, actor_only, camera->eye)) strike->ok = 0;
}

int bfm_mine_3047_player(BfmVillageMine3047 *garden, BfmGameplayRun *run,
    BfmFieldInput input, unsigned tick, int allow_examine, BfmMineLakeSound emit, void *context)
{
    if (!garden || !run || !run->has_player) return 0;
    BfmVillageMotion *motion = garden->motion;
    BfmSaveRecord *save = garden->save;
    const BfmVillagePlayer *player = bfm_village_motion_player(motion);
    const BfmBedroomView *view = bfm_village_mine_view_projection(garden->camera.view);
    unsigned yaw = bfm_village_mine_view_pad_yaw(garden->camera.view);
    bfm_village_motion_mine_lake_fields(motion, garden->crystals, tick);
    bfm_village_motion_mine_orbits_begin_view(motion, garden->orbits, yaw);
    int talking = bfm_misteria_encounters_talking(garden->encounters);
    unsigned action = bfm_misteria_weapon_action(garden->weapon, motion);
    if (!talking) {
        memcpy(run->player.record, save->progress, sizeof run->player.record);
        /* A stocked revival dispatches again on this same field. */
        if (!garden->charge_sampled || garden->charge_tick != tick) {
            bfm_misteria_weapon_begin_field(garden->weapon, run, save, input);
            garden->charge_sampled = 1;
            garden->charge_tick = tick;
        }
        unsigned flags = (save->progress[0x23] & 0x80) ? 0x400u : 0;
        if (save->progress[0x49] == 16 && u32le(save->progress + 0x50)) flags |= 0x800u;
        BfmWoodsPlayerHitInput hit = {
            .root = &player->root, .player_action = action, .player_flags = flags,
            .guard_ready = bfm_misteria_weapon_guard_ready(garden->weapon),
            .protected_action = !player->controlled, .airborne = !bfm_village_motion_grounded(motion),
            .receives_damage = player->controlled && !garden->submerged,
            .square_pressed = input.square_pressed, .triangle_pressed = input.triangle_pressed
        };
        if (!step_reaction(garden, run, &hit, yaw, input.shoulder_held)) return 0;
        memcpy(save->progress, run->player.record, sizeof run->player.record);
        if (garden->hit.check_defeat) return 1;
        if (garden->hit.reaction.sound && emit) emit(context, garden->hit.reaction.sound, 0);
    }
    BfmForestTransform hero;
    int claimed = 0;
    int examine = allow_examine && !garden->hit.reaction.movement_locked &&
                  action <= 1 && !(save->progress[0x23] & 0x80);
    if (!bfm_bedroom_figure_actor_root(&player->root, player->pose.pitch, &hero) ||
        !bfm_misteria_encounters_before_player(garden->encounters, run, input, view,
            examine, &hero, player->root.xyz, &claimed)) return 0;
    BfmMisteriaWeaponResult weapon = BFM_MISTERIA_WEAPON_FREE;
    if (!talking) {
        weapon = bfm_misteria_weapon_step(garden->weapon, motion, run, save, input,
                                          yaw, claimed, &garden->hit.reaction);
        if (weapon == BFM_MISTERIA_WEAPON_ERROR) return 0;
    }
    if (claimed) {
        BfmMineOrbitTargetPhase phase = talking ? BFM_MINE_ORBIT_TARGET_SCRIPT_HELD :
                                                   BFM_MINE_ORBIT_TARGET_SCRIPT_START;
        bfm_village_motion_mine_orbit_publish_target(motion, save, phase, 0, NULL);
        if (talking) bfm_misteria_water_advance_effects(garden->water);
        return 1;
    }
    const BfmMineCorridorBladeFrame *blade = bfm_misteria_weapon_frame(garden->weapon);
    if (blade->swing.sound && emit) emit(context, blade->swing.sound, 0);
    GardenStrike strike = {garden, emit, context, 1};
    const BfmMisteriaWeaponEvents events = {&strike, strike_sound, strike_effect};
    if (bfm_misteria_weapon_contact_step(&garden->contact, bfm_village_motion_ground(motion),
            garden->orbits, bfm_misteria_sentries_actors(garden->sentries),
            player->root.yaw, &blade->swing, &events))
        bfm_misteria_weapon_connected(garden->weapon);
    if (!strike.ok) return 0;
    if (weapon == BFM_MISTERIA_WEAPON_CLAIMED || garden->hit.reaction.movement_locked) {
        /* A continuing strike reveals the hero to the sentries. The start,
         * including a chained new swing, and the terminal key clear that bit. */
        int reveal = !garden->hit.reaction.movement_locked && (action == 5 || action == 6) &&
                     blade->swing.action == action && !blade->swing.sound;
        bfm_village_motion_mine_orbit_publish_target(motion, save, BFM_MINE_ORBIT_TARGET_ORDINARY,
                                                     reveal, NULL);
    } else if (!bfm_village_motion_step_mine_orbit(motion, input, yaw, save, run)) return 0;
    if (player->events & BFM_VILLAGE_JUMP_STARTED) bfm_misteria_hurt_jump_started(garden->hurt);
    unsigned sound = bfm_village_motion_mine_lake_take_sound(motion);
    if (sound && emit) emit(context, sound, 0);
    if (!bfm_misteria_water_step(garden->water, player,
            bfm_village_mine_view_camera(garden->camera.view), save, run, &garden->splash)) return 0;
    if (player->events & BFM_VILLAGE_WATER_HIT) garden->submerged = 1;
    if (player->events & BFM_VILLAGE_WATER_RETURN) garden->submerged = 0;
    if (garden->splash.sound && emit) emit(context, garden->splash.sound, 0);
    return 1;
}

static int sentry_feedback(BfmVillageMine3047 *garden, const BfmBedroomView *view,
    BfmMineLakeSound emit, void *context)
{
    const BfmMisteriaSwimmerEvents *events = bfm_misteria_sentries_events(garden->sentries);
    const BfmMisteriaSwimmers *parents = bfm_misteria_sentries_actors(garden->sentries);
    for (unsigned i = 0; i < BFM_MISTERIA_SWIMMER_COUNT; ++i) {
        const BfmMisteriaSwimmer *actor = &parents->actor[i];
        unsigned bit = 1u << i;
        if ((events->damage_mask & bit) &&
            !bfm_village_mine_corridor_sparks_number(garden->sparks, actor->cut_point, actor->cut_power))
            return 0;
        if ((events->lethal_mask & bit) &&
            !bfm_village_mine_corridor_sparks_number(garden->sparks, actor->cut_point, actor->cut_power))
            return 0;
        if ((events->damage_mask | events->lethal_mask) & bit)
            garden->contact.critical_pending &= ~bit;
        if (emit && ((events->hurt_sound_mask | events->land_death_mask) & bit)) {
            int screen[3];
            if (bfm_bedroom_project_packet(view, actor->held_root, screen) &&
                screen[0] >= -39 && screen[0] <= 359 && screen[1] >= -49 && screen[1] <= 289) {
                if (events->hurt_sound_mask & bit) emit(context, 0x8c6, 0);
                if (events->land_death_mask & bit) emit(context, 0x8c7, 0);
            }
        }
        if (emit && (events->splash_mask & bit)) emit(context, 0x531, 0);
    }
    return 1;
}

int bfm_mine_3047_actors_sounding(BfmVillageMine3047 *garden, BfmGameplayRun *run,
    BfmFieldInput input, unsigned tick, unsigned voice_status, int passive,
    BfmMineLakeSound emit, void *context)
{
    if (!garden || !run) return 0;
    if (passive) bfm_misteria_water_advance_effects(garden->water);
    if (garden->first_field) {
        if (!bfm_misteria_sentries_begin(garden->sentries, run)) return 0;
        bfm_village_mine_3047_view_tick_tiles(&garden->camera);
        garden->first_field = 0;
        return 1;
    }
    BfmVillageMotion *motion = garden->motion;
    const BfmVillagePlayer *player = bfm_village_motion_player(motion);
    bfm_village_mine_3047_view_follow(&garden->camera, player->root.xyz, input.camera_pressed);
    bfm_mine_3047_glow_step(&garden->glow, 0);
    if (!bfm_misteria_encounters_after_player(garden->encounters, run, input, voice_status) ||
        !bfm_village_motion_mine_orbits_turn(motion)) return 0;
    int16_t foot[3];
    const int16_t *target = bfm_village_motion_mine_orbit_target(motion, foot);
    const BfmVillageGround *ground = bfm_village_motion_ground(motion);
    const BfmBedroomView *view = bfm_village_mine_view_projection(garden->camera.view);
    if (!bfm_misteria_sentries_parents(garden->sentries, run, ground, foot, target) ||
        !sentry_feedback(garden, view, emit, context)) return 0;
    bfm_village_mine_lake_fields_step(garden->crystals, run, player->root.xyz, tick);
    const BfmVillageCamera *camera = bfm_village_mine_view_camera(garden->camera.view);
    if (!bfm_misteria_sentries_children(garden->sentries, run, ground, player->root.xyz,
            camera->eye, bfm_misteria_hurt_queue, garden->hurt)) return 0;
    bfm_village_mine_3047_view_tick_tiles(&garden->camera);
    return bfm_village_mine_corridor_sparks_step(garden->sparks, run, view);
}

int bfm_mine_3047_actors(BfmVillageMine3047 *garden, BfmGameplayRun *run,
    BfmFieldInput input, unsigned tick, unsigned voice_status, int passive)
{
    return bfm_mine_3047_actors_sounding(garden, run, input, tick, voice_status,
                                         passive, NULL, NULL);
}

int bfm_mine_3047_body(const BfmVillageMine3047 *garden, BfmBedroomPose *pose, unsigned *visible)
{
    if (!garden || !pose || !visible) return 0;
    if (!bfm_misteria_weapon_body(garden->weapon, garden->main, garden->main_bytes, pose))
        return 0;
    const BfmWoodsPlayerHitFrame *hit = &garden->hit.reaction;
    if (hit->pose && !bfm_woods_fusion_art_pose(garden->main, garden->main_bytes,
            hit->pose, *visible, pose->hide_fusion, pose)) return 0;
    if (garden->splash.hide_body || hit->hide_body) *visible = 0;
    return 1;
}

int bfm_mine_3047_draw_actors(void *context, BfmBedroomFigure *figure, const BfmBedroomView *view)
{
    BfmVillageMine3047 *garden = context;
    return garden && bfm_mine_3047_glow_draw(&garden->glow, figure, view) &&
           bfm_misteria_encounters_draw(garden->encounters, figure, view) &&
           bfm_mine_3047_orbits_draw(garden->orbits, figure, view) &&
           bfm_village_mine_lake_fields_draw(garden->crystals, figure, view) &&
           (garden->first_field || bfm_misteria_sentries_draw(garden->sentries, figure, view)) &&
           bfm_misteria_water_draw(garden->water, figure, view) &&
           bfm_village_mine_corridor_sparks_add(garden->sparks, figure, view) &&
           bfm_misteria_hurt_draw(garden->hurt, figure, view);
}
