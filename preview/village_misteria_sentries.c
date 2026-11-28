/* SPDX-License-Identifier: MIT */
#include "village_misteria_sentries.h"
#include "village_misteria_ripples.h"
#include "village_misteria_swimmer_art.h"
#include "village_misteria_swimmers.h"

#include <stdlib.h>

struct BfmMisteriaSentries {
    BfmMisteriaSwimmers parents;
    BfmMisteriaSwimmerEvents events;
    BfmMisteriaSwimmerRoot poses[BFM_MISTERIA_SWIMMER_COUNT];
    BfmMisteriaSwimmerArt *art;
    BfmMisteriaProjectiles *projectiles;
    BfmMisteriaRipples ripples;
    int initialized;
};

static void update_poses(BfmMisteriaSentries *sentries)
{
    for (unsigned i = 0; i < BFM_MISTERIA_SWIMMER_COUNT; ++i)
        bfm_misteria_swimmer_pose(&sentries->parents, i, &sentries->poses[i]);
}

BfmMisteriaSentries *bfm_misteria_sentries_open(const uint8_t *scene, size_t bytes)
{
    return bfm_misteria_sentries_open_option(scene, bytes, 0);
}

BfmMisteriaSentries *bfm_misteria_sentries_open_option(const uint8_t *scene, size_t bytes,
    unsigned hp_option)
{
    BfmMisteriaSentries *sentries = calloc(1, sizeof *sentries);
    if (!sentries) return NULL;
    if (!bfm_misteria_swimmers_enter_option(&sentries->parents, scene, bytes, hp_option)) goto fail;
    sentries->art = bfm_misteria_swimmer_art_open(scene, bytes);
    sentries->projectiles = bfm_misteria_projectiles_open(scene, bytes);
    if (!sentries->art || !sentries->projectiles) goto fail;
    update_poses(sentries);
    return sentries;
fail:
    bfm_misteria_sentries_free(sentries);
    return NULL;
}

void bfm_misteria_sentries_free(BfmMisteriaSentries *sentries)
{
    if (!sentries) return;
    bfm_misteria_projectiles_free(sentries->projectiles);
    bfm_misteria_swimmer_art_free(sentries->art);
    free(sentries);
}

int bfm_misteria_sentries_begin(BfmMisteriaSentries *sentries, BfmGameplayRun *run)
{
    if (!sentries || !run) return 0;
    if (!sentries->initialized) {
        bfm_misteria_swimmer_art_begin_links(sentries->art, run, sentries->poses);
        sentries->initialized = 1;
    }
    return 1;
}

int bfm_misteria_sentries_parents(BfmMisteriaSentries *sentries, BfmGameplayRun *run,
    const BfmVillageGround *ground, const int16_t raw_foot[3], const int16_t *published_target)
{
    if (!sentries || !sentries->initialized || !ground || !raw_foot) return 0;
    sentries->events = bfm_misteria_swimmers_step_field(&sentries->parents, raw_foot,
                                                         published_target, ground);
    update_poses(sentries);
    for (unsigned i = 0; i < BFM_MISTERIA_SWIMMER_COUNT; ++i) {
        const BfmMisteriaSwimmer *parent = &sentries->parents.actor[i];
        unsigned bit = 1u << i;
        if ((sentries->events.fire_mask & bit) &&
            !bfm_misteria_projectiles_launch(sentries->projectiles, parent->xyz,
                                              parent->pitch, parent->yaw))
            return 0;
        if (sentries->events.ripple_mask & bit)
            bfm_misteria_ripples_emit(&sentries->ripples, ground, parent->xyz,
                                       (parent->water_age >> 3) & 3);
    }
    bfm_misteria_swimmer_art_prepare_link_step(sentries->art, run);
    return 1;
}

int bfm_misteria_sentries_children(BfmMisteriaSentries *sentries, BfmGameplayRun *run,
    const BfmVillageGround *ground, const int16_t model_foot[3], const int32_t eye[3],
    BfmMisteriaProjectileHit post_hit, void *hit_context)
{
    if (!sentries || !sentries->initialized || !ground || !model_foot || !eye || !post_hit)
        return 0;
    bfm_misteria_swimmer_art_step_links(sentries->art, run, ground, sentries->poses);
    bfm_misteria_projectiles_step(sentries->projectiles, ground, model_foot, eye,
                                   post_hit, hit_context);
    bfm_misteria_ripples_step(&sentries->ripples);
    return 1;
}

BfmMisteriaSwimmers *bfm_misteria_sentries_actors(BfmMisteriaSentries *sentries)
{
    return sentries ? &sentries->parents : NULL;
}

const BfmMisteriaSwimmerEvents *bfm_misteria_sentries_events(const BfmMisteriaSentries *sentries)
{
    return sentries ? &sentries->events : NULL;
}

int bfm_misteria_sentries_draw(const BfmMisteriaSentries *sentries,
    BfmBedroomFigure *figure, const BfmBedroomView *view)
{
    if (!sentries || !figure || !view) return 0;
    if (sentries->initialized &&
        !bfm_misteria_swimmer_art_draw(sentries->art, figure, view,
                                       sentries->poses, sentries->parents.age))
        return 0;
    return bfm_misteria_ripples_draw(&sentries->ripples, figure, view) &&
           bfm_misteria_projectiles_draw(sentries->projectiles, figure, view);
}
