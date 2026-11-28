/* SPDX-License-Identifier: MIT */
#include "village_misteria_weapon_contact.h"
#include "../pc_port/forest_player_bytes.h"

#include <string.h>

static const unsigned garden_strikes[] = {1, 2, 3, 4, 18, 19};

int bfm_misteria_weapon_contact_load(BfmMisteriaWeaponContact *contact,
    const uint8_t *scene, size_t bytes)
{
    const uint32_t base = UINT32_C(0x80128158), room = UINT32_C(0x80188ba8);
    if (!contact || !scene || bytes < room - base + 0xb4 ||
        u32le(scene + (UINT32_C(0x801848d4) - base)) != room) return 0;

    BfmMisteriaWeaponContact loaded = {0};
    const uint8_t *moves = scene + (UINT32_C(0x801867e0) - base);
    const uint8_t *sounds = scene + (UINT32_C(0x80186bf4) - base);
    const uint8_t *materials = scene + (room - base) + 0xac;
    for (unsigned i = 0; i < 8; ++i)
        loaded.surface_sound[i] = u16le(sounds + 2*i);
    /* All six platform constructors publish material 2. The first matching
     * room category supplies the hard cue, defaulting to category zero. */
    for (unsigned i = 0; i < 8; ++i) {
        if (materials[i] == 2) {
            loaded.deck_surface = (uint8_t)i;
            break;
        }
    }
    for (unsigned i = 0; i < sizeof garden_strikes / sizeof *garden_strikes; ++i) {
        const uint8_t *move = moves + 20*(i < 4 ? i : i+6);
        if (u32le(move) != garden_strikes[i] || move[8] != 11 || move[10] ||
            (move[9] != 0 && move[9] != 1 && move[9] != 2 && move[9] != 7)) return 0;
        loaded.strike_variant[i] = move[9];
    }
    *contact = loaded;
    return 1;
}

typedef struct {
    int16_t point[3], hard_normal[3], damage_normal[3];
    unsigned surface;
    int terrain, deck, sentry;
} GardenBladeRay;

static void resolve_ray(BfmMisteriaWeaponContact *contact, GardenBladeRay *ray, const BfmVillageGround *ground,
    const BfmMine3047Orbits *orbits, BfmMisteriaSwimmers *swimmers,
    unsigned yaw, const BfmWoodsCasterMeleeFrame *swing, unsigned index)
{
    uint16_t material = 0;
    memcpy(ray->point, swing->to[index], sizeof ray->point);
    ray->terrain = bfm_village_ground_blade(ground, swing->from, ray->point,
                                             ray->hard_normal, &material);
    ray->surface = material >> 13;
    for (unsigned i = 0; i < BFM_MINE_3047_PLATFORMS; ++i) {
        const BfmForestGuardBox *box;
        const BfmForestTransform *root = bfm_mine_3047_orbits_shape(orbits, i, &box);
        int16_t center[3];
        if (root && bfm_forest_guard_contact_point(box, root, swing->from, ray->point,
                                                   center, ray->point, ray->hard_normal)) {
            ray->deck = 1;
            ray->surface = contact->deck_surface;
        }
    }
    for (unsigned i = 0; i < BFM_MISTERIA_SWIMMER_COUNT; ++i) {
        if (bfm_misteria_swimmer_blade(swimmers, i, swing->event, swing->strength, yaw,
                                       swing->from, ray->point, ray->damage_normal)) {
            ray->sentry = 1;
            unsigned bit = 1u << i;
            if (swing->critical) contact->critical_pending |= bit;
            else contact->critical_pending &= ~bit;
        }
    }
}

int bfm_misteria_weapon_contact_step(BfmMisteriaWeaponContact *contact,
    const BfmVillageGround *ground, const BfmMine3047Orbits *orbits, BfmMisteriaSwimmers *swimmers,
    unsigned hero_yaw, const BfmWoodsCasterMeleeFrame *swing, const BfmMisteriaWeaponEvents *events)
{
    if (!contact || !swing || (swing->action != 5 && swing->action != 6)) return 0;
    if (swing->sound) contact->hard_sound_played = 0;
    if (!swing->rays || swing->rays > 3) return 0;
    unsigned move = 0;
    while (move < sizeof garden_strikes / sizeof *garden_strikes &&
           garden_strikes[move] != swing->event) ++move;
    if (move == sizeof garden_strikes / sizeof *garden_strikes) return 0;

    GardenBladeRay rays[3] = {0};
    int connected = 0;
    for (unsigned i = 0; i < swing->rays; ++i) {
        resolve_ray(contact, &rays[i], ground, orbits, swimmers, hero_yaw, swing, i);
        connected |= rays[i].sentry;
    }
    for (unsigned i = 0; i < swing->rays; ++i) {
        const GardenBladeRay *ray = &rays[i];
        if (ray->sentry) {
            if (events && events->effect)
                events->effect(events->context, 11, contact->strike_variant[move],
                               ray->point, ray->damage_normal, 0);
        } else if (ray->terrain || ray->deck) {
            if (!contact->hard_sound_played) {
                contact->hard_sound_played = 1;
                if (events && events->sound)
                    events->sound(events->context, contact->surface_sound[ray->surface]);
            }
            if (events && events->effect)
                events->effect(events->context, 6, 0, ray->point, ray->hard_normal,
                               ray->deck && !ray->terrain);
        }
    }
    if (connected && events && events->sound) {
        unsigned cue = bfm_misteria_swimmer_blade_sound(swimmers, swing->event);
        if (cue) {
            for (unsigned i = 0; i < swing->rays; ++i)
                if (rays[i].sentry) events->sound(events->context, cue);
        }
    }
    return connected;
}
