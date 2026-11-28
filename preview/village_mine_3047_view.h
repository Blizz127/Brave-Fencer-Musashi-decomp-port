/* SPDX-License-Identifier: MIT */
#ifndef BFM_VILLAGE_MINE_3047_VIEW_H
#define BFM_VILLAGE_MINE_3047_VIEW_H

#include "village_mine_view.h"

typedef struct {
    BfmVillageMineView *view;
    uint16_t (*tiles)[1024];
    const uint8_t *transfers, *quarter_wave;
    int zoom_radius[2], radius, pitch, tracked_y;
    unsigned tracking, zoom, texture_delay, texture_phase;
} BfmVillageMine3047View;

/* The view borrows the scene and texture pages until closed. */
int bfm_village_mine_3047_view_open(BfmVillageMine3047View *room, const MusashiDiscMedia *disc,
    const uint8_t *scene, size_t bytes, uint16_t tiles[512][1024]);
void bfm_village_mine_3047_view_close(BfmVillageMine3047View *room);
/* Seed the view at the entrance. Follow once per camera field using the player's
 * position before the moving platforms apply their carry. Bits 0 and 1 are
 * fresh shoulder presses. */
void bfm_village_mine_3047_view_follow(BfmVillageMine3047View *room, const int16_t foot[3],
    unsigned shoulders_pressed);
void bfm_village_mine_3047_view_tick_tiles(BfmVillageMine3047View *room);

#endif
