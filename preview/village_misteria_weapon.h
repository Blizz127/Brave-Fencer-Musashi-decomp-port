/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MISTERIA_WEAPON_H
#define BFM_VILLAGE_MISTERIA_WEAPON_H

#include "village_arrival_motion.h"
#include "village_mine_corridor_blade.h"
#include "woods_player_hit.h"

typedef struct BfmMisteriaWeapon BfmMisteriaWeapon;
typedef enum {
    BFM_MISTERIA_WEAPON_ERROR = -1, BFM_MISTERIA_WEAPON_FREE,
    BFM_MISTERIA_WEAPON_CLAIMED, BFM_MISTERIA_WEAPON_SPECIAL, BFM_MISTERIA_WEAPON_CHARGED_COUNTER
} BfmMisteriaWeaponResult;

BfmMisteriaWeapon *bfm_misteria_weapon_open(const MusashiDiscMedia *disc,
    const uint8_t *scene, size_t bytes, const uint8_t *main, size_t main_bytes);
void bfm_misteria_weapon_free(BfmMisteriaWeapon *weapon);
/* Sample the previous completed field after loading the live player record,
   once before the incoming hit. A stocked zero-HP retry reuses that sample. */
int bfm_misteria_weapon_guard_ready(const BfmMisteriaWeapon *weapon);
unsigned bfm_misteria_weapon_action(const BfmMisteriaWeapon *weapon, const BfmVillageMotion *motion);
void bfm_misteria_weapon_begin_field(const BfmMisteriaWeapon *weapon, BfmGameplayRun *run,
                                     BfmSaveRecord *save, BfmFieldInput input);
/* Call after the hit receiver. claimed covers a room script or an accepted
   interaction. A locked reaction has already serviced motion. FREE leaves
   movement to the garden. SPECIAL exposes the selected request in frame.
   CHARGED_COUNTER is action 19 from an incoming rebound. */
BfmMisteriaWeaponResult bfm_misteria_weapon_step(BfmMisteriaWeapon *weapon, BfmVillageMotion *motion,
    BfmGameplayRun *run, BfmSaveRecord *save, BfmFieldInput input, int pad_yaw, int claimed,
    const BfmWoodsPlayerHitFrame *reaction);
const BfmMineCorridorBladeFrame *bfm_misteria_weapon_frame(const BfmMisteriaWeapon *weapon);
/* Confirm only a real damageable actor after testing the frame's segments. */
void bfm_misteria_weapon_connected(BfmMisteriaWeapon *weapon);
int bfm_misteria_weapon_body(const BfmMisteriaWeapon *weapon, const uint8_t *main,
                             size_t bytes, BfmBedroomPose *pose);

#endif
