/* SPDX-License-Identifier: MIT */
#include "village_mine_3047_glow.h"
#include "../pc_port/forest_player_bytes.h"

int bfm_mine_3047_glow_open(BfmMine3047Glow *glow, const uint8_t *scene, size_t bytes,
    unsigned field_mode)
{
    const uint32_t base = UINT32_C(0x80128158), header = UINT32_C(0x80188ba8);
    const size_t binding = UINT32_C(0x801848d4) - base;
    const uint32_t row = UINT32_C(0x80188f90);
    if (!glow || !scene || bytes < row - base + 20 || u32le(scene + binding) != header ||
        u32le(scene + (header - base) + 0xb4) != row - 20 ||
        u32le(scene + (header - base) + 0xb8) <= row || u16le(scene + (row - base) + 6) != 803)
        return 0;
    const uint8_t *place = scene + (row - base);
    *glow = (BfmMine3047Glow){
        .root = {s16le(place), s16le(place + 2), s16le(place + 4)},
        .anchors = scene + (UINT32_C(0x80188b78) - base),
        .layers = scene + (UINT32_C(0x80188b88) - base),
        .initialized = field_mode != 3
    };
    return 1;
}

void bfm_mine_3047_glow_step(BfmMine3047Glow *glow, unsigned field_mode)
{
    if (!glow || !glow->anchors) return;
    glow->submitting = field_mode != 3 && glow->initialized;
    if (field_mode != 3) glow->initialized = 1;
}

static void anchor_pixels(const BfmMine3047Glow *glow, const BfmBedroomView *view, int points[2][3])
{
    BfmBedroomView local = *view;
    for (unsigned axis = 0; axis < 3; ++axis) {
        int64_t dot = 0;
        for (unsigned i = 0; i < 3; ++i) dot += (int64_t)view->axes[axis][i] * glow->root[i];
        local.translation[axis] += (int)(dot / 4096 - (dot % 4096 < 0));
    }
    for (unsigned i = 0; i < 2; ++i) {
        const uint8_t *row = glow->anchors + 8 * i;
        const int16_t vertex[3] = {s16le(row), s16le(row + 2), s16le(row + 4)};
        /* Even an overflowing projection supplies its saturated screen coordinates. */
        bfm_bedroom_project(&local, vertex, points[i]);
    }
}

int bfm_mine_3047_glow_draw(void *context, BfmBedroomFigure *figure, const BfmBedroomView *view)
{
    const BfmMine3047Glow *glow = context;
    if (!glow || !glow->anchors || !figure || !view) return 0;
    if (!glow->submitting) return 1;
    int points[2][3];
    anchor_pixels(glow, view, points);
    BfmForestDustCard cards[8];
    unsigned count = 0;
    for (unsigned i = 0; i < 4; ++i) {
        const uint8_t *row = glow->layers + 8 * i;
        int top_width = s16le(row), base_width = s16le(row + 2);
        int middle_y = points[1][1] + s16le(row + 4);
        int edge_y = points[1][1] + s16le(row + 6);
        for (int side = 1; side >= -1; side -= 2) {
            int top = side * top_width, base = side * base_width;
            cards[count++] = (BfmForestDustCard){
                .bucket = 3,
                .material = {.count = 4, .textured = 1, .translucent = 1, .page = 0x3c, .clut = 0x4c56},
                .vertices = {
                    {points[1][0], middle_y, 65, 255, 0x100101},
                    {points[0][0], points[0][1], 33, 0, 0x406040},
                    {points[1][0] + base, edge_y, (uint8_t)(65 + base), 255, 0},
                    {points[0][0] + top, points[0][1], (uint8_t)(65 + top), 0, 0x101010}
                }
            };
        }
    }
    return bfm_bedroom_figure_add_fusion(figure, view, NULL, cards, count);
}
