/* SPDX-License-Identifier: MIT */
#include "village_misteria_ripples.h"
#include "woods_fusion_art.h"

#include <math.h>

enum { LIFE = 16, SECTORS = 12, ONE = 4096 };

int bfm_misteria_ripples_emit(BfmMisteriaRipples *rings, const BfmVillageGround *ground,
                              const int16_t origin[3], unsigned variant)
{
    if (!rings || !ground || !origin || variant >= 4) return 0;
    int16_t end[3] = {origin[0], (int16_t)(origin[1] + 128), origin[2]};
    uint16_t material = 0;
    bfm_village_ground_support_probe(ground, 1, origin, end, &material);
    if (!(material & 255)) return 0;
    for (unsigned i = 0; i < sizeof rings->slot / sizeof rings->slot[0]; ++i) {
        if (rings->slot[i].active) continue;
        rings->slot[i] = (BfmMisteriaRipple){.center = {origin[0], end[1], origin[2]},
            .active = 1, .fresh = 1, .remaining = LIFE, .variant = (uint8_t)variant};
        return 1;
    }
    return 0;
}

void bfm_misteria_ripples_step(BfmMisteriaRipples *rings)
{
    if (!rings) return;
    for (unsigned i = 0; i < sizeof rings->slot / sizeof rings->slot[0]; ++i) {
        BfmMisteriaRipple *r = &rings->slot[i];
        if (!r->active) continue;
        if (r->fresh) r->fresh = 0;
        else if (r->remaining) --r->remaining;
        else {
            r->active = 0;
            continue;
        }
        /* The display objects reference four shared color records. The last
         * serviced slot of each variant sets its color for the entire field. */
        rings->light[r->variant] = r->remaining;
    }
}

static void circle(int16_t rim[SECTORS][3])
{
    /* One integer quadrant is reflected to make the four joins symmetric. */
    for (unsigned i = 0; i <= SECTORS / 4; ++i) {
        double a = i * 341 * (6.28318530717958647693 / ONE);
        rim[i][0] = (int16_t)(lround(ONE * sin(a)) / 32);
        rim[i][1] = (int16_t)(lround(ONE * cos(a)) / 32);
    }
    for (unsigned i = 4; i <= 6; ++i) {
        rim[i][0] = rim[6-i][0];
        rim[i][1] = -rim[6-i][1];
    }
    for (unsigned i = 7; i < SECTORS; ++i) {
        rim[i][0] = -rim[SECTORS-i][0];
        rim[i][1] = rim[SECTORS-i][1];
    }
}

static int inset(int delta)
{
    int product = delta * 3276;
    return product / ONE - (product % ONE < 0);
}

static int draw_ring(const BfmMisteriaRipple *r, unsigned light,
                     const int16_t rim[SECTORS][3], const BfmForestCamera *eye,
                     BfmBedroomFigure *figure, const BfmBedroomView *view)
{
    int scale = (LIFE - r->remaining) * 256;
    BfmForestTransform model = {.rotation = {{scale,0,0},{0,0,-ONE},{0,scale,0}},
                                .translation = {r->center[0],r->center[1],r->center[2]}};
    BfmForestCamera composed;
    if (!bfm_forest_effect_camera(eye, &model, &composed)) return 0;
    BfmBedroomView local = {.focal = composed.projection};
    for (unsigned i = 0; i < 3; ++i) {
        local.translation[i] = composed.translation[i];
        for (unsigned j = 0; j < 3; ++j) local.axes[i][j] = composed.rotation[i][j];
    }

    int center[3];
    if (!bfm_bedroom_project_packet(&local, (const int16_t[3]){0}, center)) return 1;
    unsigned depth = (unsigned)center[2] / 4 + 1;
    if (depth >= 4096) return 1;

    BfmForestRasterVertex outer[SECTORS], inner[SECTORS];
    uint32_t rim_rgb = 4 * light * UINT32_C(0x020101);
    uint32_t inside_rgb = (255 * light / LIFE) * UINT32_C(0x010101);
    for (unsigned i = 0; i < SECTORS; ++i) {
        int vertex[3];
        bfm_bedroom_project(&local, rim[i], vertex);
        outer[i] = (BfmForestRasterVertex){.x = vertex[0], .y = vertex[1], .rgb = rim_rgb};
        inner[i] = (BfmForestRasterVertex){.x = center[0] + inset(vertex[0]-center[0]),
            .y = center[1] + inset(vertex[1]-center[1]), .rgb = inside_rgb};
    }
    BfmForestDustCard cards[SECTORS];
    for (unsigned i = 0; i < SECTORS; ++i) {
        unsigned next = (i+1) % SECTORS;
        cards[i] = (BfmForestDustCard){.bucket = depth,
            .material = {.count = 4, .page = 32, .translucent = 1},
            .vertices = {outer[i], outer[next], inner[i], inner[next]}};
    }
    return bfm_bedroom_figure_add_fusion(figure, view, NULL, cards, SECTORS);
}

int bfm_misteria_ripples_draw(const BfmMisteriaRipples *rings, BfmBedroomFigure *figure,
                              const BfmBedroomView *view)
{
    if (!rings || !figure || !view) return 0;
    BfmForestCamera eye;
    if (!bfm_woods_effect_camera(view, &eye)) return 0;
    int16_t rim[SECTORS][3] = {{0}};
    circle(rim);
    for (unsigned i = 0; i < sizeof rings->slot / sizeof rings->slot[0]; ++i) {
        const BfmMisteriaRipple *r = &rings->slot[i];
        if (r->active && !r->fresh && r->remaining < LIFE &&
            !draw_ring(r, rings->light[r->variant], rim, &eye, figure, view)) return 0;
    }
    return 1;
}
