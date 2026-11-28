/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MISTERIA_SWIMMER_ART_H
#define BFM_VILLAGE_MISTERIA_SWIMMER_ART_H

#include "bedroom_figure.h"
#include "gameplay_run.h"
#include "village_ground.h"

typedef struct BfmMisteriaSwimmerArt BfmMisteriaSwimmerArt;
typedef struct BfmMisteriaSwimmerRoot {
    int16_t position[3];
    int16_t pitch, heading;
    int held, held_pose, hidden, retired;
    int16_t held_origin[3];
    unsigned held_pose_age;
} BfmMisteriaSwimmerRoot;

/* The three placed swimmers share this mounted SC03/111 model and clip.
 * Keep the room data alive until the art is freed. */
BfmMisteriaSwimmerArt *bfm_misteria_swimmer_art_open(const uint8_t *scene, size_t bytes);
void bfm_misteria_swimmer_art_free(BfmMisteriaSwimmerArt *art);

/* Shared completed model basis for drawing and finite blade contact. */
void bfm_misteria_swimmer_transform(const int16_t position[3], int pitch, int heading,
                                    BfmForestTransform *out);

/* Use the parent's submitted field root and raw signed pose angles (4096 units per turn).
 * Age zero selects the constructor's first animation pose. */
int bfm_misteria_swimmer_art_draw_parent(const BfmMisteriaSwimmerArt *art,
    BfmBedroomFigure *figure, const BfmBedroomView *view, const int16_t position[3],
    int pitch, int heading, unsigned age);

/* Parents follow the three mounted placement rows in order. Begin once on
 * field zero and step after the parents on each following actor update. */
void bfm_misteria_swimmer_art_begin_links(BfmMisteriaSwimmerArt *art, BfmGameplayRun *run,
                                        const BfmMisteriaSwimmerRoot parents[3]);
/* New trailing links may enter the actor queue on either side of the
 * room's crystal actors. Prepare immediately before their update. */
void bfm_misteria_swimmer_art_prepare_link_step(BfmMisteriaSwimmerArt *art, BfmGameplayRun *run);
void bfm_misteria_swimmer_art_step_links(BfmMisteriaSwimmerArt *art, BfmGameplayRun *run,
    const BfmVillageGround *ground, const BfmMisteriaSwimmerRoot parents[3]);
int bfm_misteria_swimmer_art_draw(const BfmMisteriaSwimmerArt *art, BfmBedroomFigure *figure,
    const BfmBedroomView *view, const BfmMisteriaSwimmerRoot parents[3], unsigned age);
#endif
