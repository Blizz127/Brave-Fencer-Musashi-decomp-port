/* SPDX-License-Identifier: MIT */
#include "village_mine_3047_orbits.h"
#include "../pc_port/forest_player_bytes.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static const uint32_t scene_base = UINT32_C(0x80128158), room_address = UINT32_C(0x80188ba8);

typedef struct {
    int16_t yaw, turn, radius;
    BfmForestTransform root;
    BfmBedroomRoot shadow;
} Platform;

struct BfmMine3047Orbits {
    const uint8_t *scene, *shadow_texture;
    size_t bytes;
    MusashiForestPlayerMesh *mesh;
    BfmForestGuardBox box;
    BfmForestPose pose;
    Platform platforms[BFM_MINE_3047_PLATFORMS];
    int at_birth;
};

static const uint8_t *mounted(const uint8_t *scene, size_t bytes, uint32_t address, size_t count)
{
    if (!scene || address < scene_base || count > bytes || address - scene_base > bytes - count)
        return NULL;
    return scene + (address - scene_base);
}

static int load_placements(BfmMine3047Orbits *orbits, const uint8_t *room)
{
    uint32_t begin = u32le(room + 0xb4), end = u32le(room + 0xb8);
    if (end <= begin || (end - begin) % 20) return 0;
    const uint8_t *rows = mounted(orbits->scene, orbits->bytes, begin, end - begin);
    if (!rows) return 0;
    unsigned count = 0;
    for (size_t offset = 0; offset < end - begin; offset += 20) {
        const uint8_t *row = rows + offset;
        unsigned kind = u16le(row + 6);
        if (!kind) return count == BFM_MINE_3047_PLATFORMS;
        if (kind != 487) continue;
        uint32_t radius = u32le(row + 16);
        if (count >= BFM_MINE_3047_PLATFORMS || u16le(row + 8) || !radius || radius > INT16_MAX)
            return 0;
        Platform *platform = &orbits->platforms[count++];
        platform->radius = (int16_t)radius;
        platform->yaw = (int16_t)(u16le(row + 12) & 4095);
        platform->turn = s16le(row + 14);
        for (unsigned i = 0; i < 3; ++i) platform->shadow.xyz[i] = s16le(row + 2*i);
        bfm_forest_actor_root(platform->yaw, platform->shadow.xyz, &platform->root);
    }
    return 0;
}

BfmMine3047Orbits *bfm_mine_3047_orbits_open(const uint8_t *scene, size_t bytes)
{
    const uint8_t *binding = mounted(scene, bytes, UINT32_C(0x801848d4), 4);
    const uint8_t *room = mounted(scene, bytes, room_address, 0xbc);
    const uint8_t *profile = mounted(scene, bytes, UINT32_C(0x80188b2c), 12);
    const uint8_t *texture = mounted(scene, bytes, UINT32_C(0x80186238), 12);
    if (!binding || u32le(binding) != room_address || !room || !profile || !texture)
        return NULL;
    const uint8_t *box = mounted(scene, bytes, u32le(profile + 8), 16);
    if (!box || u32le(box)) return NULL;
    BfmMine3047Orbits *orbits = calloc(1, sizeof *orbits);
    if (!orbits) return NULL;
    orbits->scene = scene;
    orbits->bytes = bytes;
    orbits->at_birth = 1;
    orbits->shadow_texture = texture;
    for (unsigned i = 0; i < 3; ++i) {
        orbits->box.low[i] = s16le(box + 4 + 4*i);
        orbits->box.high[i] = s16le(box + 6 + 4*i);
        if (orbits->box.high[i] <= orbits->box.low[i]) goto fail;
    }
    unsigned parts = 0;
    orbits->mesh = musashi_forest_player_mesh_from_table(scene, bytes, scene_base, u32le(profile + 4), &parts);
    if (!orbits->mesh || parts != 1 || !load_placements(orbits, room)) goto fail;
    bfm_forest_actor_root(0, (const int16_t[3]){0}, &orbits->pose.local[0]);
    return orbits;
fail:
    bfm_mine_3047_orbits_free(orbits);
    return NULL;
}

void bfm_mine_3047_orbits_free(BfmMine3047Orbits *orbits)
{
    if (orbits) {
        musashi_forest_player_mesh_free(orbits->mesh);
        free(orbits);
    }
}

const BfmForestTransform *bfm_mine_3047_orbits_shape(const BfmMine3047Orbits *orbits,
    unsigned slot, const BfmForestGuardBox **box)
{
    if (!orbits || slot >= BFM_MINE_3047_PLATFORMS) return NULL;
    if (box) *box = &orbits->box;
    return &orbits->platforms[slot].root;
}

BfmMineBasketContact bfm_mine_3047_orbits_probe(const BfmMine3047Orbits *orbits,
    const int16_t previous[3], const int16_t candidate[3], const int16_t last_supported[3],
    int *rider, int16_t foot[3])
{
    if (!candidate || !foot || !rider) return BFM_MINE_BASKET_MISS;
    int held = *rider;
    *rider = -1;
    memmove(foot, candidate, 3 * sizeof *foot);
    if (!orbits || !previous || held < -1 || held >= BFM_MINE_3047_PLATFORMS ||
        (held >= 0 && !last_supported)) return BFM_MINE_BASKET_MISS;
    int begin = held >= 0 ? held : 0;
    int end = held >= 0 ? held + 1 : BFM_MINE_3047_PLATFORMS;
    for (int i = begin; i < end; ++i) {
        const BfmForestTransform *root = &orbits->platforms[i].root;
        if (candidate[1] > root->translation[1]) continue;
        BfmMineBasketContact hit = bfm_mine_basket_probe(&orbits->box, root, previous,
            candidate, held >= 0 ? last_supported : NULL, foot);
        if (hit != BFM_MINE_BASKET_MISS) {
            if (hit != BFM_MINE_BASKET_TOUCH) *rider = i;
            return hit;
        }
    }
    return BFM_MINE_BASKET_MISS;
}

void bfm_mine_3047_orbits_shadow(const BfmMine3047Orbits *orbits, const int16_t foot[3],
    BfmBedroomRoot *shadow)
{
    if (!orbits || !foot || !shadow) return;
    int16_t begin[3] = {foot[0], foot[1] - 16, foot[2]};
    int16_t end[3] = {foot[0], foot[1] + 752, foot[2]};
    for (unsigned i = 0; i < BFM_MINE_3047_PLATFORMS; ++i) {
        int16_t center[3], hit[3], normal[3];
        if (!bfm_forest_guard_contact_point(&orbits->box, &orbits->platforms[i].root,
                                            begin, end, center, hit, normal)) continue;
        if (shadow->shadow_visible && hit[1] >= shadow->shadow_xyz[1]) continue;
        memcpy(shadow->shadow_xyz, hit, sizeof hit);
        memcpy(shadow->shadow_normal, normal, sizeof normal);
        shadow->shadow_visible = 1;
    }
}

static int orbit_sine(unsigned angle)
{
    return (int)lround(4096.0 * sin((angle & 4095u) * 0.0015339807878856412));
}

/* The level platform carries both fractional horizontal coordinates across
 * the previous and next integer model pivots. The two Q12 rotations round
 * separately. Its top stays level and retains the foot's current height. */
static void carry(const BfmForestTransform *from, const BfmForestTransform *to, int32_t foot[3])
{
    int32_t dx = foot[0] - from->translation[0] * 65536;
    int32_t dz = foot[2] - from->translation[2] * 65536;
    int32_t x = (int32_t)(((int64_t)from->rotation[0][0]*dx + (int64_t)from->rotation[2][0]*dz) >> 12);
    int32_t z = (int32_t)(((int64_t)from->rotation[0][2]*dx + (int64_t)from->rotation[2][2]*dz) >> 12);
    foot[0] = to->translation[0] * 65536 +
        (int32_t)(((int64_t)to->rotation[0][0]*x + (int64_t)to->rotation[0][2]*z) >> 12);
    foot[2] = to->translation[2] * 65536 +
        (int32_t)(((int64_t)to->rotation[2][0]*x + (int64_t)to->rotation[2][2]*z) >> 12);
}

int bfm_mine_3047_orbits_step(BfmMine3047Orbits *orbits, int rider, int32_t foot_q16[3])
{
    if (!orbits) return 0;
    orbits->at_birth = 0;
    int yaw_delta = 0;
    for (int i = 0; i < BFM_MINE_3047_PLATFORMS; ++i) {
        Platform *platform = &orbits->platforms[i];
        BfmForestTransform before = platform->root;
        platform->yaw = (int16_t)((platform->yaw + platform->turn) & 4095);
        platform->shadow.xyz[0] = (int16_t)((orbit_sine(platform->yaw) * platform->radius) >> 12);
        platform->shadow.xyz[2] = (int16_t)((orbit_sine(platform->yaw + 1024) * platform->radius) >> 12);
        bfm_forest_actor_root(platform->yaw, platform->shadow.xyz, &platform->root);
        bfm_bedroom_travel_air_shadow(orbits->scene, orbits->bytes, room_address, &platform->shadow);
        /* This shadow stays horizontal even over a sloping surface. The
         * common floor sprite basis for an upward normal includes a half
         * turn; cancel it to keep the mounted sprite aligned to the model. */
        platform->shadow.yaw = (uint16_t)((platform->yaw + 2048) & 4095);
        platform->shadow.shadow_normal[0] = platform->shadow.shadow_normal[2] = 0;
        platform->shadow.shadow_normal[1] = -4096;
        if (i == rider && foot_q16) {
            carry(&before, &platform->root, foot_q16);
            yaw_delta = platform->turn;
        }
    }
    return yaw_delta;
}

int bfm_mine_3047_orbits_draw(void *context, BfmBedroomFigure *figure, const BfmBedroomView *view)
{
    const BfmMine3047Orbits *orbits = context;
    if (!orbits || !figure || !view) return 0;
    for (int i = 0; i < BFM_MINE_3047_PLATFORMS; ++i) {
        const Platform *platform = &orbits->platforms[i];
        BfmForestActor actor = {.mesh=orbits->mesh, .pose=&orbits->pose, .root=&platform->root, .visible_parts=1};
        if (!bfm_bedroom_figure_add_actor(figure, view, &actor, NULL, NULL, 0)) return 0;
        if (!bfm_bedroom_figure_add_floor_shadow(figure, view, &platform->shadow,
            orbits->shadow_texture, 16384, orbits->at_birth)) return 0;
    }
    return 1;
}
