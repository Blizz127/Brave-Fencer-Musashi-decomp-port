/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MISTERIA_SWIMMER_REACTION_H
#define BFM_VILLAGE_MISTERIA_SWIMMER_REACTION_H

#include <stdint.h>

typedef struct BfmVillageGround BfmVillageGround;

typedef enum {
    BFM_SWIMMER_NORMAL,
    BFM_SWIMMER_HURT,
    BFM_SWIMMER_THROWN,
    BFM_SWIMMER_DROWNING,
    BFM_SWIMMER_RETIRED
} BfmMisteriaSwimmerReactionPhase;

typedef struct {
    BfmMisteriaSwimmerReactionPhase phase;
    int32_t position[3], velocity[3];
    uint16_t facing;
    unsigned timer;
    unsigned char flight, grounded, hidden;
    /* Single-field event flags. hidden applies to the parent and its six links. */
    unsigned char dust, land_death, drop;
} BfmMisteriaSwimmerReaction;

/* Called for the occupied parent after a blade has marked it. The attacker's
 * submitted model heading determines its facing, independently of blade travel. */
void bfm_misteria_swimmer_react(BfmMisteriaSwimmerReaction *reaction,
    const int16_t xyz[3], unsigned hit_yaw, int health_after_hit);

/* Replaces the ordinary action on each active reaction field, including the
 * first. Returns one on water entry, the edge for the original splash and sound.
 * On HURT -> NORMAL, resume the parent's ordinary sinking action. */
int bfm_misteria_swimmer_reaction_step(BfmMisteriaSwimmerReaction *reaction,
    const BfmVillageGround *ground, int16_t xyz[3], int16_t *pitch, int16_t *yaw);
#endif
