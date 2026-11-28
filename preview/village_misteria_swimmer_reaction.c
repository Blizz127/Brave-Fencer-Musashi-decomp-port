/* SPDX-License-Identifier: MIT */
#include "village_misteria_swimmer_reaction.h"
#include "forest_pose.h"
#include "village_ground.h"

#include <string.h>

enum { ONE = 65536, GRAVITY = 98304, BODY_OFFSET = 48 };
enum { LAUNCH, BOUNCE, SKID, INCLINE, FALL, BLINK };

static int16_t whole(int32_t value)
{
    return (int16_t)(value / ONE - (value % ONE < 0));
}

static void project_root(BfmMisteriaSwimmerReaction *r, int16_t xyz[3], const int16_t point[3])
{
    for (unsigned i = 0; i < 3; ++i) {
        xyz[i] = point[i];
        r->position[i] = point[i] * ONE + (uint16_t)r->position[i];
    }
}

void bfm_misteria_swimmer_react(BfmMisteriaSwimmerReaction *r, const int16_t xyz[3],
                                unsigned hit_yaw, int health_after_hit)
{
    if (!r || !xyz || (r->phase != BFM_SWIMMER_NORMAL && r->phase != BFM_SWIMMER_HURT))
        return;
    if (r->phase == BFM_SWIMMER_NORMAL)
        for (unsigned i = 0; i < 3; ++i) r->position[i] = xyz[i] * ONE;

    r->facing = (uint16_t)((hit_yaw + 2048) & 4095);
    r->phase = health_after_hit > 0 ? BFM_SWIMMER_HURT : BFM_SWIMMER_THROWN;
    r->timer = r->phase == BFM_SWIMMER_HURT ? 16 : 0;
    r->flight = LAUNCH;
    r->grounded = r->hidden = 0;
    r->dust = r->land_death = r->drop = 0;
    memset(r->velocity, 0, sizeof r->velocity);
    if (r->phase == BFM_SWIMMER_THROWN) {
        BfmForestTransform facing;
        bfm_forest_actor_root(r->facing, xyz, &facing);
        r->velocity[0] = 200 * facing.rotation[0][2];
        r->velocity[1] = -20 * ONE;
        r->velocity[2] = 200 * facing.rotation[2][2];
    }
}

static void advance(BfmMisteriaSwimmerReaction *r, int16_t xyz[3])
{
    r->velocity[1] += GRAVITY;
    for (unsigned i = 0; i < 3; ++i) {
        r->position[i] += r->velocity[i];
        xyz[i] = whole(r->position[i]);
    }
}

static unsigned travel(BfmMisteriaSwimmerReaction *r, const BfmVillageGround *ground,
                       int16_t xyz[3], unsigned mode, int offset)
{
    int16_t from[3], to[3];
    memcpy(from, xyz, sizeof from);
    advance(r, to);
    from[1] += offset;
    to[1] += offset;
    uint16_t material = 0;
    unsigned contact = mode == 17 ? bfm_village_ground_rock_probe(ground, 1, from, to, &material)
                                  : bfm_village_ground_support_probe(ground, mode, from, to, &material);
    if (mode == 0 && contact) {
        int16_t below[3];
        memcpy(below, to, sizeof below);
        uint16_t under = 0;
        unsigned support = bfm_village_ground_support_probe(ground, 2, to, below, &under);
        if (support & 0x6000) {
            to[1] = below[1];
            contact = (contact & 0x8000) | (support & ~0x8000u);
        } else {
            contact = 0;
        }
    }
    if (mode == 0 && !contact) material = 0;
    to[1] -= offset;
    project_root(r, xyz, to);
    if (contact & 0x6000) r->velocity[1] = 0;
    return contact | (material & 255);
}

static int splash(BfmMisteriaSwimmerReaction *r)
{
    r->phase = BFM_SWIMMER_DROWNING;
    r->timer = 30;
    r->velocity[0] = r->velocity[2] = 0;
    return 1;
}

static int terrain_defeat(BfmMisteriaSwimmerReaction *r, unsigned contact)
{
    switch (contact & 255) {
    case 2: case 27:
        return splash(r);
    case 26: case 28:
        r->phase = BFM_SWIMMER_RETIRED;
        break;
    }
    return 0;
}

static void fit_body(const BfmVillageGround *ground, BfmMisteriaSwimmerReaction *r,
                     int16_t xyz[3])
{
    int16_t upper[3] = {xyz[0], (int16_t)(xyz[1] + BODY_OFFSET), xyz[2]};
    uint16_t material = 0;
    bfm_village_ground_support_probe(ground, 1, xyz, upper, &material);
    upper[1] -= BODY_OFFSET;
    project_root(r, xyz, upper);
}

static int thrown_step(BfmMisteriaSwimmerReaction *r, const BfmVillageGround *ground,
                       int16_t xyz[3])
{
    if (r->flight == BLINK) {
        r->hidden ^= 1;
        if (!--r->timer) {
            r->phase = BFM_SWIMMER_RETIRED;
            r->drop = 1;
        }
        return 0;
    }
    if (xyz[1] >= 16) {
        r->phase = BFM_SWIMMER_RETIRED;
        return 0;
    }
    if (r->flight == FALL) {
        if (!--r->timer) {
            r->phase = BFM_SWIMMER_RETIRED;
            return 0;
        }
        unsigned contact = travel(r, ground, xyz, 17, 0);
        /* All three mounted swimmers finish this off-edge fall in the water
         * or below the room. A lethal throw never resumes the firing action. */
        return terrain_defeat(r, contact);
    }

    unsigned contact;
    if (r->flight == LAUNCH || r->flight == BOUNCE) {
        if (++r->timer > 60) {
            r->flight = FALL;
            r->timer = 60;
            return 0;
        }
        if (r->flight == LAUNCH && r->timer == 1) fit_body(ground, r, xyz);
        int32_t fall_speed = r->velocity[1];
        contact = travel(r, ground, xyz, 17, BODY_OFFSET);
        if (contact & 0x8000) r->velocity[0] = r->velocity[2] = 0;
        if (!(contact & 0x4000)) {
            if (contact & 0x2000) {
                int soaked = terrain_defeat(r, contact);
                if (r->phase != BFM_SWIMMER_THROWN) return soaked;
            }
            if (contact & (0x2000 | 0x8000)) {
                if (contact & 0x2000) {
                    r->dust = 1;
                    r->velocity[1] = r->flight == LAUNCH ? -13 * ONE : -fall_speed / 3;
                }
                r->flight = r->flight == LAUNCH ? BOUNCE : SKID;
                r->timer = 0;
            }
            return 0;
        }
        r->flight = INCLINE;
        memset(r->velocity, 0, sizeof r->velocity);
        return 0;
    }

    if (r->flight == SKID) {
        r->velocity[0] = r->velocity[0] * 15 / 16;
        r->velocity[2] = r->velocity[2] * 15 / 16;
    }
    contact = travel(r, ground, xyz, r->flight == SKID && !r->grounded ? 17 : 0, 0);
    if (contact & 0x8000) r->velocity[0] = r->velocity[2] = 0;
    if (r->flight == SKID && !r->grounded && (contact & 0x4000)) {
        r->flight = INCLINE;
        memset(r->velocity, 0, sizeof r->velocity);
        return 0;
    }
    if ((contact & 0x2000) || (r->flight == SKID && r->grounded)) {
        int soaked = terrain_defeat(r, contact);
        if (r->phase != BFM_SWIMMER_THROWN) return soaked;
        if (r->flight == SKID) r->grounded = 1;
    }
    r->dust = (r->timer & 3) == 3;
    if (r->flight == INCLINE && (contact & 0x2000)) {
        r->dust = 0;
        r->land_death = 1;
        r->flight = BLINK;
        r->timer = 30;
    } else if ((r->flight == INCLINE && ++r->timer > 60) ||
               (r->flight == SKID && r->grounded && !(contact & 0x6000))) {
        r->flight = FALL;
        r->timer = 60;
    } else if (r->flight == SKID && ++r->timer > 16) {
        r->flight = contact & 0x6000 ? BLINK : FALL;
        r->land_death = r->flight == BLINK;
        r->timer = r->flight == BLINK ? 30 : 60;
    }
    return 0;
}

int bfm_misteria_swimmer_reaction_step(BfmMisteriaSwimmerReaction *r,
    const BfmVillageGround *ground, int16_t xyz[3], int16_t *pitch, int16_t *yaw)
{
    if (!r || !ground || !xyz || !pitch || !yaw) return 0;
    r->dust = r->land_death = r->drop = 0;
    if (r->phase == BFM_SWIMMER_NORMAL || r->phase == BFM_SWIMMER_RETIRED) return 0;
    *pitch = 0;
    *yaw = (int16_t)r->facing;
    switch (r->phase) {
    case BFM_SWIMMER_HURT:
        if ((travel(r, ground, xyz, 1, 0) & 255) == 2) return splash(r);
        if (!--r->timer) {
            int16_t above[3] = {xyz[0], (int16_t)(xyz[1] - 24), xyz[2]};
            int16_t bottom[3] = {xyz[0], xyz[1], xyz[2]};
            uint16_t material = 0;
            bfm_village_ground_support_probe(ground, 1, above, bottom, &material);
            xyz[1] = (int16_t)(bottom[1] - 16);
            r->position[1] = xyz[1] * ONE + (uint16_t)r->position[1];
            memset(r->velocity, 0, sizeof r->velocity);
            r->phase = BFM_SWIMMER_NORMAL;
        }
        return 0;
    case BFM_SWIMMER_THROWN:
        return thrown_step(r, ground, xyz);
    case BFM_SWIMMER_DROWNING:
        advance(r, xyz);
        if (!--r->timer) r->phase = BFM_SWIMMER_RETIRED;
        return 0;
    default:
        return 0;
    }
}
