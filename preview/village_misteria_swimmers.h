/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MISTERIA_SWIMMERS_H
#define BFM_VILLAGE_MISTERIA_SWIMMERS_H

#include "forest_guard_contact.h"
#include "village_misteria_swimmer_reaction.h"

#include <stddef.h>
#include <stdint.h>

typedef struct BfmMisteriaSwimmerRoot BfmMisteriaSwimmerRoot;

enum { BFM_MISTERIA_SWIMMER_COUNT = 3 };
typedef enum {
    BFM_MISTERIA_SWIMMER_SUBMERGED, BFM_MISTERIA_SWIMMER_RISING,
    BFM_MISTERIA_SWIMMER_AIMED, BFM_MISTERIA_SWIMMER_SINKING
} BfmMisteriaSwimmerPhase;

typedef struct {
    int16_t xyz[3], home_y;
    int16_t pitch, yaw;
    BfmMisteriaSwimmerPhase phase;
    unsigned delay, water_age;
    int hp;
    unsigned last_cut, cut_power, cut_yaw;
    int16_t cut_point[3], held_root[3];
    unsigned held_pose_age;
    int hold_origin, hold_pose;
    BfmMisteriaSwimmerReaction reaction;
    int cut_pending;
} BfmMisteriaSwimmer;

typedef struct {
    BfmMisteriaSwimmer actor[BFM_MISTERIA_SWIMMER_COUNT];
    unsigned age;
    BfmForestGuardBox body;
    uint16_t cut_sounds[3];
} BfmMisteriaSwimmers;

typedef struct {
    unsigned fire_mask, ripple_mask;
    unsigned damage_mask, lethal_mask, hurt_sound_mask, splash_mask;
    unsigned dust_mask, land_death_mask, drop_mask;
} BfmMisteriaSwimmerEvents;

/* Initialize the three fixed placements in 3047 together at room construction. */
int bfm_misteria_swimmers_enter(BfmMisteriaSwimmers *actors, const uint8_t *scene, size_t bytes);

/* The saved difficulty option chooses the mounted base HP or its 3/2 scaling. */
int bfm_misteria_swimmers_enter_option(BfmMisteriaSwimmers *actors, const uint8_t *scene,
    size_t bytes, unsigned hp_option);

/* Query rows in occupied-slot order, using the last completed pose. A physical
 * hit shortens the already wall-clipped segment for the remaining targets. */
int bfm_misteria_swimmer_blade(BfmMisteriaSwimmers *actors, unsigned row,
    unsigned event, unsigned strength, unsigned hero_yaw, const int16_t from[3],
    int16_t to[3], int16_t normal[3]);
unsigned bfm_misteria_swimmer_blade_sound(const BfmMisteriaSwimmers *actors, unsigned event);

/* Presentation has distinct body and link origins during a reaction. */
void bfm_misteria_swimmer_pose(const BfmMisteriaSwimmers *actors, unsigned row,
                               BfmMisteriaSwimmerRoot *pose);

int bfm_misteria_swimmer_retired(const BfmMisteriaSwimmers *actors, unsigned row);

/* Use the mounted ground during blade reactions. On a damage bit, read that
 * parent's cut power and cut point for the damage number, twice on a lethal
 * bit. Hurt and land-death sounds project the held root. The water splash
 * uses the current root plus 48 on Y. The dry drop requests an actor spawn. */
BfmMisteriaSwimmerEvents bfm_misteria_swimmers_step_field(BfmMisteriaSwimmers *actors,
    const int16_t player_root[3], const int16_t published_player[3], const BfmVillageGround *ground);

/* Supply the actual root for aiming and the published hero point for acquisition.
 * Pass NULL for the published point when the hero masks target acquisition.
 * A fire bit requests one projectile using that row's current transform.
 * A ripple bit requests the original terrain-water test at that row. */
BfmMisteriaSwimmerEvents bfm_misteria_swimmers_step(BfmMisteriaSwimmers *actors,
    const int16_t player_root[3], const int16_t published_player[3]);
#endif
