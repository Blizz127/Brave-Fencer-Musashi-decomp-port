/* SPDX-License-Identifier: MIT */
#include "village_misteria_swimmers.h"
#include "field_waypoint.h"
#include <string.h>
#include "village_misteria_swimmer_art.h"
#include "../pc_port/forest_player_bytes.h"

static const uint32_t scene_base = UINT32_C(0x80128158);

static const uint8_t *mounted(const uint8_t *scene, size_t bytes, uint32_t address, size_t count)
{
    if (address < scene_base || count > bytes || address - scene_base > bytes - count)
        return NULL;
    return scene + (address - scene_base);
}

int bfm_misteria_swimmers_enter_option(BfmMisteriaSwimmers *actors, const uint8_t *scene,
    size_t bytes, unsigned hp_option)
{
    if (!actors || !scene) return 0;
    const uint8_t *room = mounted(scene, bytes, UINT32_C(0x80188ba8), 0xbc);
    if (!room) return 0;
    uint32_t start = u32le(room + 0xb4), end = u32le(room + 0xb8);
    if (end <= start || (end - start) % 20) return 0;
    const uint8_t *rows = mounted(scene, bytes, start, end - start);
    if (!rows) return 0;

    BfmMisteriaSwimmers result = {0};
    const uint8_t *profile = mounted(scene, bytes, UINT32_C(0x801b1bc4), 26);
    if (!profile || (u16le(profile + 2) & 0x8100u) != 0x8000u) return 0;
    const uint8_t *shape = mounted(scene, bytes, u32le(profile + 8), 16);
    if (!shape || u32le(shape) != 0) return 0;
    for (unsigned axis = 0; axis < 3; ++axis) {
        result.body.low[axis] = s16le(shape + 4 + 4 * axis);
        result.body.high[axis] = s16le(shape + 6 + 4 * axis);
        if (result.body.low[axis] > result.body.high[axis]) return 0;
    }
    for (unsigned sound = 0; sound < 3; ++sound)
        result.cut_sounds[sound] = u16le(profile + 20 + 2 * sound);
    unsigned hp = u16le(profile);
    if (!hp_option) hp = 3 * hp / 2;
    unsigned count = 0;
    for (size_t i = 0; i < end - start; i += 20) {
        const uint8_t *row = rows + i;
        if (!u16le(row + 6)) break;
        if (u16le(row + 6) != 490 || u16le(row + 8) != 7) continue;
        if (count == BFM_MISTERIA_SWIMMER_COUNT || u16le(row + 14) != count)
            return 0;
        BfmMisteriaSwimmer *actor = &result.actor[count++];
        for (unsigned axis = 0; axis < 3; ++axis) actor->xyz[axis] = s16le(row + 2 * axis);
        actor->home_y = actor->xyz[1];
        actor->yaw = s16le(row + 12);
        actor->hp = hp;
    }
    if (count != BFM_MISTERIA_SWIMMER_COUNT) return 0;
    *actors = result;
    return 1;
}

int bfm_misteria_swimmers_enter(BfmMisteriaSwimmers *actors, const uint8_t *scene, size_t bytes)
{
    return bfm_misteria_swimmers_enter_option(actors, scene, bytes, 0);
}

unsigned bfm_misteria_swimmer_blade_sound(const BfmMisteriaSwimmers *actors, unsigned event)
{
    if (!actors) return 0;
    switch (event) {
    case 1: case 2: case 18: case 19: return actors->cut_sounds[0];
    case 3: return actors->cut_sounds[1];
    case 4: return actors->cut_sounds[2];
    default: return 0;
    }
}

int bfm_misteria_swimmer_blade(BfmMisteriaSwimmers *actors, unsigned row,
    unsigned event, unsigned strength, unsigned hero_yaw, const int16_t from[3],
    int16_t to[3], int16_t normal[3])
{
    if (!actors || row >= BFM_MISTERIA_SWIMMER_COUNT || !from || !to ||
        !((event >= 1 && event <= 4) || event == 18 || event == 19)) return 0;
    BfmMisteriaSwimmer *actor = &actors->actor[row];
    if (actor->last_cut == event || (actor->reaction.phase != BFM_SWIMMER_NORMAL &&
                                    actor->reaction.phase != BFM_SWIMMER_HURT)) return 0;
    BfmForestTransform model;
    int16_t center[3];
    /* Shared hit actions update the drawn position but retain the last
     * ordinary matrix translation for the box and the first child. */
    const int16_t *origin = actor->hold_origin ? actor->held_root : actor->xyz;
    bfm_misteria_swimmer_transform(origin, actor->pitch, actor->yaw, &model);
    if (!bfm_forest_guard_contact_point(&actors->body, &model, from, to, center, to, normal))
        return 0;
    actor->cut_pending = 1;
    actor->cut_power = (uint16_t)strength;
    memcpy(actor->cut_point, to, sizeof actor->cut_point);
    actor->cut_yaw = hero_yaw;
    actor->last_cut = event;
    return 1;
}

int bfm_misteria_swimmer_retired(const BfmMisteriaSwimmers *actors, unsigned row)
{
    return actors && row < BFM_MISTERIA_SWIMMER_COUNT &&
           actors->actor[row].reaction.phase == BFM_SWIMMER_RETIRED;
}

void bfm_misteria_swimmer_pose(const BfmMisteriaSwimmers *actors, unsigned row,
                               BfmMisteriaSwimmerRoot *pose)
{
    if (!actors || row >= BFM_MISTERIA_SWIMMER_COUNT || !pose) return;
    const BfmMisteriaSwimmer *actor = &actors->actor[row];
    *pose = (BfmMisteriaSwimmerRoot){.pitch=actor->pitch, .heading=actor->yaw,
        .held=actor->hold_origin, .held_pose=actor->hold_pose,
        .hidden=actor->reaction.hidden, .held_pose_age=actor->held_pose_age,
        .retired=bfm_misteria_swimmer_retired(actors, row)};
    memcpy(pose->position, actor->xyz, sizeof pose->position);
    memcpy(pose->held_origin, actor->held_root, sizeof pose->held_origin);
}

static int can_acquire(const BfmMisteriaSwimmer *actor, const int16_t player[3])
{
    if (!player) return 0;
    int64_t distance = 0;
    for (unsigned axis = 0; axis < 3; ++axis) {
        int delta = player[axis] - actor->xyz[axis];
        distance += (int64_t)delta * delta;
    }
    return distance < 1024 * 1024;
}

static void face_player(BfmMisteriaSwimmer *actor, const int16_t player[3])
{
    int dx = player[0] - actor->xyz[0], dz = player[2] - actor->xyz[2];
    int yaw = (bfm_waypoint_heading(-dz, dx) - 1024) & 4095;
    double angle = yaw * 0.0015339807878856412;
    int along = (int)((dx * lround(4096 * sin(angle)) + dz * lround(4096 * cos(angle))) >> 12);
    int pitch = bfm_waypoint_heading(player[1] - actor->xyz[1], -along);
    actor->yaw = (int16_t)yaw;
    actor->pitch = (int16_t)(pitch > 2048 ? pitch - 4096 : pitch);
}

BfmMisteriaSwimmerEvents bfm_misteria_swimmers_step_field(BfmMisteriaSwimmers *actors,
    const int16_t player_root[3], const int16_t published_player[3], const BfmVillageGround *ground)
{
    BfmMisteriaSwimmerEvents events = {0};
    if (!actors || !player_root) return events;
    ++actors->age;
    for (unsigned i = 0; i < BFM_MISTERIA_SWIMMER_COUNT; ++i) {
        BfmMisteriaSwimmer *actor = &actors->actor[i];
        if (actor->cut_pending) {
            actor->cut_pending = 0;
            if (!actor->hold_origin) {
                memcpy(actor->held_root, actor->xyz, sizeof actor->held_root);
                actor->hold_origin = 1;
            }
            if (!actor->hold_pose) {
                actor->held_pose_age = actors->age - 1;
                actor->hold_pose = 1;
            }
            actor->hp -= (int)actor->cut_power;
            if (actor->cut_power) events.damage_mask |= 1u << i;
            if (actor->hp > 0) {
                events.hurt_sound_mask |= 1u << i;
            } else {
                /* The generic throw phase receives the marked damage once more. */
                actor->hp -= (int)actor->cut_power;
                events.lethal_mask |= 1u << i;
            }
            bfm_misteria_swimmer_react(&actor->reaction, actor->xyz, actor->cut_yaw, actor->hp);
        }
        if (actor->reaction.phase != BFM_SWIMMER_NORMAL) {
            if (bfm_misteria_swimmer_reaction_step(&actor->reaction, ground, actor->xyz,
                                                   &actor->pitch, &actor->yaw))
                events.splash_mask |= 1u << i;
            if (actor->reaction.dust) events.dust_mask |= 1u << i;
            if (actor->reaction.land_death) events.land_death_mask |= 1u << i;
            if (actor->reaction.drop) events.drop_mask |= 1u << i;
            if (actor->reaction.phase == BFM_SWIMMER_NORMAL) {
                actor->phase = BFM_MISTERIA_SWIMMER_SINKING;
                actor->last_cut = 0;
            }
            continue;
        }
        actor->hold_origin = 0;
        if (actor->phase == BFM_MISTERIA_SWIMMER_SUBMERGED) {
            if (actor->delay) --actor->delay;
            else if (can_acquire(actor, published_player)) actor->phase = BFM_MISTERIA_SWIMMER_RISING;
            continue;
        }
        if (actor->phase == BFM_MISTERIA_SWIMMER_RISING) {
            face_player(actor, player_root);
            actor->xyz[1] -= 8;
            if (actor->home_y - actor->xyz[1] > 128) {
                actor->phase = BFM_MISTERIA_SWIMMER_AIMED;
                actor->delay = 12;
            }
        } else if (actor->phase == BFM_MISTERIA_SWIMMER_AIMED) {
            --actor->delay;
            if (actor->delay == 6) events.fire_mask |= 1u << i;
            if (!actor->delay) actor->phase = BFM_MISTERIA_SWIMMER_SINKING;
        } else {
            actor->xyz[1] += 8;
            if (actor->xyz[1] >= actor->home_y) {
                actor->phase = BFM_MISTERIA_SWIMMER_SUBMERGED;
                actor->delay = 30;
            }
        }
        ++actor->water_age;
        if (!(actor->water_age & 7)) events.ripple_mask |= 1u << i;
    }
    return events;
}

BfmMisteriaSwimmerEvents bfm_misteria_swimmers_step(BfmMisteriaSwimmers *actors,
    const int16_t player_root[3], const int16_t published_player[3])
{
    return bfm_misteria_swimmers_step_field(actors, player_root, published_player, NULL);
}
