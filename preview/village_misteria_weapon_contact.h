/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MISTERIA_WEAPON_CONTACT_H
#define BFM_VILLAGE_MISTERIA_WEAPON_CONTACT_H

#include "village_ground.h"
#include "village_mine_3047_orbits.h"
#include "woods_caster_melee.h"
#include "village_misteria_swimmers.h"

/* The room owns audio and visible effects. Gameplay still resolves the
 * contacts and swing latch when either optional sink is absent. */
typedef struct {
    void *context;
    void (*sound)(void *context, unsigned command);
    void (*effect)(void *context, unsigned type, unsigned variant, const int16_t point[3],
                   const int16_t normal[3], int actor_only);
} BfmMisteriaWeaponEvents;

typedef struct {
    uint16_t surface_sound[8];
    uint8_t strike_variant[6], deck_surface, hard_sound_played;
    /* Each accepted hit replaces its parent's critical bit. Consume the bit
     * when that parent's pending hit is serviced, after its ordinary number. */
    uint8_t critical_pending;
} BfmMisteriaWeaponContact;

int bfm_misteria_weapon_contact_load(BfmMisteriaWeaponContact *contact,
    const uint8_t *scene, size_t bytes);

/* Resolve the ordinary weapon frame against the last completed room field.
 * Returns nonzero when a sentry accepted a strike and the combo can continue.
 * The sentry emits its own damage number when it services the pending hit. */
int bfm_misteria_weapon_contact_step(BfmMisteriaWeaponContact *contact,
    const BfmVillageGround *ground, const BfmMine3047Orbits *orbits, BfmMisteriaSwimmers *swimmers,
    unsigned hero_yaw, const BfmWoodsCasterMeleeFrame *swing, const BfmMisteriaWeaponEvents *events);

#endif
