/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MISTERIA_HURT_H
#define BFM_VILLAGE_MISTERIA_HURT_H

#include "woods_player_hit.h"
#include "bedroom_figure.h"

typedef struct BfmMisteriaHurt BfmMisteriaHurt;
typedef struct {
    BfmWoodsPlayerHitFrame reaction;
    int check_defeat;
    int guard_motion;
    unsigned guard_yaw;
} BfmMisteriaHurtFrame;

/* All incoming damage in SC03/111 shares one receiver per room. */
BfmMisteriaHurt *bfm_misteria_hurt_open(const MusashiDiscMedia *disc,
                                        const uint8_t *scene, size_t bytes);
void bfm_misteria_hurt_free(BfmMisteriaHurt *hurt);
/* A scripted room field or the outgoing Retry world still advances its
 * visible digit actors. Use this in place of a running player update. */
void bfm_misteria_hurt_advance_effects(BfmMisteriaHurt *hurt);
/* After movement only when the shared player actually started a jump. */
void bfm_misteria_hurt_jump_started(BfmMisteriaHurt *hurt);
/* The player entered the no-stock collapse. A stocked S-Revive instead
 * restores the player and resumes this same field's ordinary receiver. */
void bfm_misteria_hurt_begin_collapse(BfmMisteriaHurt *hurt);
/* Occupied actor slots post after the player update. Later slots overwrite the
 * preceding post. Zero flags clear it when a higher-priority field takes over. */
void bfm_misteria_hurt_queue(void *hurt, unsigned flags, unsigned power, unsigned yaw);
/* Once per running player field, before ordinary movement. The room supplies
 * the previous action, true guard stance and ordinary contact readiness.
 * A defeat request returns before the mailbox and field clocks are serviced.
 * After a stocked revival, repeat this step with the restored state and the
 * original cleared local input. Otherwise the room begins its collapse. */
int bfm_misteria_hurt_step(BfmMisteriaHurt *hurt, BfmGameplayRun *run,
    const BfmWoodsPlayerHitInput *input, uint32_t scene_state, BfmMisteriaHurtFrame *frame);
/* Supply the pad heading of the view submitted before this player update.
 * During a moving block, apply guard_yaw and reaction.recoil_x/z together
 * before testing support. The ordinary step uses a fixed camera heading. */
int bfm_misteria_hurt_step_view(BfmMisteriaHurt *hurt, BfmGameplayRun *run,
    const BfmWoodsPlayerHitInput *input, uint32_t scene_state, unsigned pad_yaw,
    BfmMisteriaHurtFrame *frame);
/* After resolving a locked hurt/guard movement, report the actual terrain or
 * moving-platform contact in the same field. */
void bfm_misteria_hurt_contact(BfmMisteriaHurt *hurt, BfmGameplayRun *run,
    uint32_t player_flags, BfmWoodsPlayerHitContact contact, BfmMisteriaHurtFrame *frame);
/* Call on the first sinking update, with the latched foot from WATER_HIT.
 * On the dry return, call after servicing that field's receiver. */
int bfm_misteria_hurt_water_entry(BfmMisteriaHurt *hurt, BfmGameplayRun *run,
                                  const int16_t foot[3], uint32_t player_flags);
BfmWoodsWaterLanding bfm_misteria_hurt_water_return(BfmMisteriaHurt *hurt, BfmGameplayRun *run);
int bfm_misteria_hurt_draw(const BfmMisteriaHurt *hurt, BfmBedroomFigure *figure,
                          const BfmBedroomView *view);

#endif
