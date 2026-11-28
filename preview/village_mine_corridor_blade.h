/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MINE_CORRIDOR_BLADE_H
#define BFM_VILLAGE_MINE_CORRIDOR_BLADE_H

#include "bedroom_motion.h"
#include "field_input.h"
#include "woods_caster_melee.h"

typedef struct BfmMineCorridorBlade BfmMineCorridorBlade;

typedef enum {
    BFM_MINE_BLADE_BLOCKED, BFM_MINE_BLADE_STANDING, BFM_MINE_BLADE_WALKING
} BfmMineBladeSlot;

typedef enum {
    BFM_MINE_BLADE_FREE, BFM_MINE_BLADE_SWING, BFM_MINE_BLADE_GUARD,
    BFM_MINE_BLADE_STRAFE, BFM_MINE_BLADE_CHARGED_FUSION, BFM_MINE_BLADE_SCROLL,
    BFM_MINE_BLADE_REST, BFM_MINE_BLADE_TECHNIQUE, BFM_MINE_BLADE_RELEASE
} BfmMineBladeAction;

typedef struct {
    BfmMineBladeAction action;
    BfmWoodsCasterMeleeFrame swing;
    uint32_t guard_pose;
    int redirect_yaw; /* -1 retains facing, otherwise relative to the pad camera. */
} BfmMineCorridorBladeFrame;

BfmMineCorridorBlade *bfm_mine_corridor_blade_open(const MusashiDiscMedia *disc,
    const uint8_t *scene, size_t bytes, const uint8_t *main, size_t main_bytes);
/* Use the garden's mounted descriptor and attack rows with the ordinary
 * player guard and swing states. Guard readiness still precedes this tick. */
BfmMineCorridorBlade *bfm_misteria_blade_open(const MusashiDiscMedia *disc,
    const uint8_t *scene, size_t bytes, const uint8_t *main, size_t main_bytes);
void bfm_mine_corridor_blade_free(BfmMineCorridorBlade *blade);
/* Query before charge sampling and incoming damage, using the previous player
 * field. A fresh R1 alone cannot block a pending hit on that same field. */
int bfm_mine_corridor_blade_guard_ready(const BfmMineCorridorBlade *blade);
/* A successful scroll handoff or loss of support ends the old guard before
 * the next incoming-hit sample. A rejected scroll leaves the guard active. */
void bfm_mine_corridor_blade_leave_guard(BfmMineCorridorBlade *blade);

/* Feed the ordinary grounded player slot after earlier interactions, support,
 * injury and departure have had priority. The caller samples charge once, with
 * bfm_woods_fusion_sample_charge, before receiving hits. Actor flags include
 * miniaturization and whether the player is holding an object. A claimed field
 * (BLOCKED) cancels the ordinary action. Use the preceding walking action,
 * independent of the current stick, to resolve simultaneous edges. Suppress
 * guard entry while the player's special/flight timer owns the slot. CHARGED_FUSION, SCROLL, REST and
 * TECHNIQUE transfer control to those actions' owners; this sampler dispatches
 * no damage or item award. RELEASE consumes the ordinary guard's exit field. */
int bfm_mine_corridor_blade_step(BfmMineCorridorBlade *blade, BfmGameplayRun *run,
    const BfmBedroomRoot *root, BfmFieldInput input, uint32_t actor_flags, BfmMineBladeSlot slot,
    BfmMineCorridorBladeFrame *frame);
/* Confirm only a hit on an actual actor in the current swing. Terrain alone
 * does not enable the connected Fusion combo. */
void bfm_mine_corridor_blade_connected(BfmMineCorridorBlade *blade);
/* Fixed four-unit movement for a STRAFE field, in world-space Q16. Apply it
 * through the room's ordinary swept floor/actor support while retaining facing. */
int bfm_mine_corridor_blade_strafe(BfmFieldInput input, int camera_yaw,
    unsigned player_yaw, int32_t *dx, int32_t *dz);
int bfm_mine_corridor_blade_body(const BfmMineCorridorBladeFrame *frame,
    const uint8_t *main, size_t main_bytes, BfmBedroomPose *body);

#endif
