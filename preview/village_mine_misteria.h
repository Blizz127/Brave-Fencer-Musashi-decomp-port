/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MINE_MISTERIA_H
#define BFM_VILLAGE_MINE_MISTERIA_H
#include "bedroom_figure.h"

typedef struct BfmMineMisteria BfmMineMisteria;
typedef enum {
    BFM_MISTERIA_IDLE, BFM_MISTERIA_CLOSED, BFM_MISTERIA_FLOWERING
} BfmMisteriaInteraction;

/* Holds the two mounted models for the plant on the middle island of 3047. */
BfmMineMisteria *bfm_mine_misteria_open(const uint8_t *scene, size_t bytes);
void bfm_mine_misteria_free(BfmMineMisteria *plant);
/* The ordinary player action dispatcher checks its own interruption and movement
 * state first. Query on a fresh Square before the room actors advance. */
int bfm_mine_misteria_examine(BfmMineMisteria *plant, const int16_t player[3],
                              unsigned story);
/* Advance once per room field, including while a message is displayed.
 * Reports the mounted script selected on the first update after an accepted examine. */
BfmMisteriaInteraction bfm_mine_misteria_step(BfmMineMisteria *plant, unsigned hour,
                                              unsigned story);
/* Move the petals onto the staged player hand during the item notice. The
 * rooted companion, original heading and time-dependent scale stay in place. */
void bfm_mine_misteria_attach(BfmMineMisteria *plant, const int16_t hand[3]);
void bfm_mine_misteria_harvest(BfmMineMisteria *plant);
void bfm_mine_misteria_finish(BfmMineMisteria *plant);
int bfm_mine_misteria_draw(void *plant, BfmBedroomFigure *figure, const BfmBedroomView *view);
#endif
