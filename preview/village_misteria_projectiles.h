/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MISTERIA_PROJECTILES_H
#define BFM_VILLAGE_MISTERIA_PROJECTILES_H

#include "bedroom_figure.h"
#include "village_ground.h"

typedef struct BfmMisteriaProjectiles BfmMisteriaProjectiles;
typedef void (*BfmMisteriaProjectileHit)(void *context, unsigned flags, unsigned power, unsigned yaw);

BfmMisteriaProjectiles *bfm_misteria_projectiles_open(const uint8_t *scene, size_t bytes);
void bfm_misteria_projectiles_free(BfmMisteriaProjectiles *shots);

/* A newly fired shot is serviced in the same field, after its parent. */
int bfm_misteria_projectiles_launch(BfmMisteriaProjectiles *shots, const int16_t xyz[3],
                                    unsigned pitch, unsigned yaw);
void bfm_misteria_projectiles_step(BfmMisteriaProjectiles *shots, const BfmVillageGround *ground,
                                   const int16_t model_foot[3], const int32_t eye[3],
                                   BfmMisteriaProjectileHit hit,
                                   void *context);
int bfm_misteria_projectiles_draw(const BfmMisteriaProjectiles *shots, BfmBedroomFigure *figure,
                                  const BfmBedroomView *view);

#endif
