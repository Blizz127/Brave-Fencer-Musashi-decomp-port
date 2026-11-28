/* SPDX-License-Identifier: MIT */
#include "village_misteria_sprite.h"

static const uint8_t *scene_record(const uint8_t *scene, size_t bytes, uint32_t address,
                                   size_t length)
{
    const uint32_t origin = UINT32_C(0x80128158);
    if (address < origin || length > bytes) return NULL;
    size_t offset = address - origin;
    return offset <= bytes - length ? scene + offset : NULL;
}

static unsigned halfword(const uint8_t *p)
{
    return (unsigned)p[0] | (unsigned)p[1] << 8;
}

static uint32_t word(const uint8_t *p)
{
    return halfword(p) | (uint32_t)halfword(p + 2) << 16;
}

static int16_t signed_halfword(const uint8_t *p)
{
    int n = (int)halfword(p);
    return (int16_t)(n <= INT16_MAX ? n : n - 65536);
}

int bfm_misteria_sprite_frame(BfmMisteriaSprite *sprite, const uint8_t *scene,
                              size_t bytes, uint32_t sequence)
{
    if (!sprite || !scene || (sequence & 3)) return 0;
    const uint8_t *entry = scene_record(scene, bytes, sequence, 8);
    if (!entry || word(entry + 4) != 0) return 0;

    uint32_t address = word(entry);
    const uint8_t *frame = scene_record(scene, bytes, address, 12);
    if (!frame || (address & 1) || frame[0] != 0xff || !frame[2] || !frame[3]) return 0;
    unsigned word_x = halfword(frame + 4), y = halfword(frame + 6);
    unsigned u = (word_x % 64) * 4, v = y % 256;
    if (word_x >= 1024 || y >= 512 || u + frame[2] > 255 || v + frame[3] > 255) return 0;

    unsigned palette = frame[1];
    unsigned palette_x = palette < 224 ? 352 : 256;
    *sprite = (BfmMisteriaSprite){
        .origin = {signed_halfword(frame + 8), signed_halfword(frame + 10)},
        .page = (uint16_t)(word_x / 64 | (y / 256) << 4),
        .clut = (uint16_t)(palette_x / 16 | (256 + palette) << 6),
        .u = (uint8_t)u, .v = (uint8_t)v, .width = frame[2], .height = frame[3]
    };
    return 1;
}

static int64_t floor_q12(int64_t value)
{
    return value / 4096 - (value % 4096 < 0);
}

int bfm_misteria_sprite_draw_shaded(const BfmMisteriaSprite *sprite, BfmBedroomFigure *figure,
    const BfmBedroomView *view, const int16_t xyz[3], unsigned x_scale, uint8_t shade)
{
    if (!sprite || !figure || !view || !xyz || x_scale > INT16_MAX ||
        view->focal <= 0 || view->focal > INT16_MAX) return 0;

    /* Project the center, the hotspot and the extent separately at one depth.
     * Combining them in world space would change the rounded screen edges. */
    int16_t points[4][3] = {{0}};
    for (unsigned row = 0; row < 3; ++row) {
        int64_t dot = 0;
        for (unsigned k = 0; k < 3; ++k) dot += (int64_t)view->axes[row][k] * xyz[k];
        int64_t position = view->translation[row] + floor_q12(dot);
        if (position < INT16_MIN || position > INT16_MAX) return 1;
        points[0][row] = (int16_t)position;
    }
    for (unsigned i = 1; i < 4; ++i) points[i][2] = points[0][2];
    int64_t left_offset = floor_q12((int64_t)sprite->origin[0] * x_scale);
    if (left_offset < INT16_MIN || left_offset > INT16_MAX) return 0;
    points[1][0] = (int16_t)left_offset;
    points[1][1] = sprite->origin[1];
    points[2][0] = (int16_t)floor_q12((int64_t)sprite->width * x_scale);
    points[2][1] = sprite->height;

    const BfmForestCamera plane = {
        .rotation = {{4096, 0, 0}, {0, 4096, 0}, {0, 0, 4096}},
        .projection = (uint16_t)view->focal
    };
    BfmForestDustCard card = {0};
    if (!bfm_forest_project_effect_quad(&plane, points, &card)) return 1;
    if (++card.bucket >= 4096) return 1;
    int x = card.vertices[0].x, y = card.vertices[0].y;
    if (x <= 160 - 200 || x > 160 + 200 || y <= 120 - 200 || y > 120 + 200) return 1;
    int left = x + card.vertices[1].x - card.vertices[3].x;
    int top = y + card.vertices[1].y - card.vertices[3].y;
    int width = card.vertices[2].x - card.vertices[3].x;
    int height = card.vertices[2].y - card.vertices[3].y;
    card.material = (BfmForestRasterMaterial){
        .count = 4, .textured = 1, .page = (uint16_t)(sprite->page | 0x20), .clut = sprite->clut
    };
    for (unsigned i = 0; i < 4; ++i) {
        unsigned right = i & 1, bottom = i >> 1;
        card.vertices[i] = (BfmForestRasterVertex){
            .x = left + (int)right * width, .y = top + (int)bottom * height,
            .u = (uint8_t)(sprite->u + right * sprite->width),
            .v = (uint8_t)(sprite->v + bottom * sprite->height),
            .rgb = (uint32_t)shade * UINT32_C(0x010101)
        };
    }
    return bfm_bedroom_figure_add_fusion(figure, view, NULL, &card, 1);
}

int bfm_misteria_sprite_draw(const BfmMisteriaSprite *sprite, BfmBedroomFigure *figure,
    const BfmBedroomView *view, const int16_t xyz[3])
{
    return bfm_misteria_sprite_draw_shaded(sprite, figure, view, xyz, 4096, 128);
}
