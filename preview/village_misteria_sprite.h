/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MISTERIA_SPRITE_H
#define BFM_VILLAGE_MISTERIA_SPRITE_H

#include "bedroom_figure.h"

typedef struct BfmMisteriaSprite {
    int16_t origin[2];
    uint16_t page, clut;
    uint8_t u, v, width, height;
} BfmMisteriaSprite;

/* Read a direct, single-frame sequence at its mounted scene address.
 * The caller's previous frame survives a failed read. */
int bfm_misteria_sprite_frame(BfmMisteriaSprite *sprite, const uint8_t *scene,
                              size_t bytes, uint32_t sequence);

/* Horizontal scale is Q12. A culled sprite succeeds without submitting a quad. */
int bfm_misteria_sprite_draw_shaded(const BfmMisteriaSprite *sprite, BfmBedroomFigure *figure,
    const BfmBedroomView *view, const int16_t xyz[3], unsigned x_scale, uint8_t shade);
int bfm_misteria_sprite_draw(const BfmMisteriaSprite *sprite, BfmBedroomFigure *figure,
    const BfmBedroomView *view, const int16_t xyz[3]);

#endif
