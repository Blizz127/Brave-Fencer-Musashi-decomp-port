/* SPDX-License-Identifier: MIT */
#include "village_misteria_projectiles.h"
#include "forest_guard_contact.h"
#include "field_waypoint.h"
#include "woods_fusion_art.h"
#include "village_misteria_sprite.h"
#include "../pc_port/forest_player_bytes.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { ACTOR_SLOTS = 96, TRAIL_SLOTS = 128, FLIGHT_FIELDS = 300 };
typedef struct {
    int32_t position[3], velocity[3];
    int16_t root[3];
    uint16_t remaining, yaw;
} MineShot;

typedef struct {
    int16_t root[3];
    int8_t age;
} MineTrail;

struct BfmMisteriaProjectiles {
    MineTrail trail[TRAIL_SLOTS];
    int32_t eye[3];
    int has_eye;
    MineShot shot[ACTOR_SLOTS];
    BfmForestGuardBox body;
    int16_t endpoints[2][3];
    BfmMisteriaSprite sprite;
};

BfmMisteriaProjectiles *bfm_misteria_projectiles_open(const uint8_t *scene, size_t bytes)
{
    const size_t body = 0x801862d0u - 0x80128158u;
    const size_t rays = 0x801b1c88u - 0x80128158u;
    if (!scene || bytes < rays + 16 || u32le(scene + body)) return NULL;
    BfmMisteriaProjectiles *shots = calloc(1, sizeof *shots);
    if (!shots) return NULL;
    for (unsigned k = 0; k < 3; ++k) {
        shots->body.low[k] = s16le(scene + body + 4 + 4*k);
        shots->body.high[k] = s16le(scene + body + 6 + 4*k);
        if (shots->body.low[k] > shots->body.high[k]) goto fail;
        for (unsigned end = 0; end < 2; ++end)
            shots->endpoints[end][k] = s16le(scene + rays + 8*end + 2*k);
    }
    if (bfm_misteria_sprite_frame(&shots->sprite, scene, bytes, UINT32_C(0x801b1c54)))
        return shots;
fail:
    free(shots);
    return NULL;
}

void bfm_misteria_projectiles_free(BfmMisteriaProjectiles *shots)
{
    free(shots);
}

static int wave(unsigned angle)
{
    return (int)lround(4096 * sin((angle & 4095u) * (6.28318530717958647693 / 4096)));
}

static int floor_div(int32_t value, int divisor)
{
    return value / divisor - (value % divisor < 0);
}

int bfm_misteria_projectiles_launch(BfmMisteriaProjectiles *shots, const int16_t xyz[3],
                                    unsigned pitch, unsigned yaw)
{
    if (!shots || !xyz) return 0;
    for (unsigned i = 0; i < ACTOR_SLOTS; ++i) {
        MineShot *shot = &shots->shot[i];
        if (shot->remaining) continue;
        int horizontal = wave(pitch + 1024);
        shot->velocity[0] = -floor_div(wave(yaw) * horizontal, 8) * 2 / 3;
        shot->velocity[1] = wave(pitch) * 1024 / 3;
        shot->velocity[2] = -floor_div(wave(yaw + 1024) * horizontal, 8) * 2 / 3;
        shot->remaining = FLIGHT_FIELDS;
        shot->yaw = (uint16_t)(yaw & 4095u);
        for (unsigned k = 0; k < 3; ++k) {
            shot->position[k] = (int32_t)xyz[k] * 65536;
            shot->root[k] = xyz[k];
        }
        return 1;
    }
    return 0;
}

static int body_contact(const BfmMisteriaProjectiles *shots, const int16_t from[3],
                        const BfmForestTransform *target)
{
    int16_t ray[2][3], center[3];
    /* The billboard publishes its translation and retains its identity basis.
     * Heading controls flight; the small body segment stays on the world Z axis. */
    for (unsigned end = 0; end < 2; ++end)
        for (unsigned k = 0; k < 3; ++k)
            ray[end][k] = (int16_t)(from[k] + shots->endpoints[end][k]);
    return bfm_forest_guard_contact(&shots->body, target, ray[0], ray[1], center);
}

static void emit_trail(BfmMisteriaProjectiles *shots, const int16_t xyz[3])
{
    for (unsigned i = 0; i < TRAIL_SLOTS; ++i) {
        MineTrail *trail = &shots->trail[i];
        if (trail->age) continue;
        memcpy(trail->root, xyz, sizeof trail->root);
        trail->age = -1;
        return;
    }
}

void bfm_misteria_projectiles_step(BfmMisteriaProjectiles *shots, const BfmVillageGround *ground,
                                   const int16_t model_foot[3], const int32_t eye[3],
                                   BfmMisteriaProjectileHit hit,
                                   void *context)
{
    if (!shots || !ground) return;
    BfmForestTransform target = {.rotation = {{4096,0,0},{0,4096,0},{0,0,4096}}};
    if (model_foot)
        for (unsigned k = 0; k < 3; ++k) target.translation[k] = model_foot[k];
    for (unsigned i = 0; i < ACTOR_SLOTS; ++i) {
        MineShot *shot = &shots->shot[i];
        if (!shot->remaining) continue;
        int16_t to[3];
        for (unsigned k = 0; k < 3; ++k) {
            shot->position[k] = (int32_t)((uint32_t)shot->position[k] + (uint32_t)shot->velocity[k]);
            to[k] = (int16_t)floor_div(shot->position[k], 65536);
        }
        uint16_t material = 0;
        unsigned surface = bfm_village_ground_rock_probe(ground, 1, shot->root, to, &material);
        if (surface || (material & 255u)) {
            shot->remaining = 0;
            continue;
        }
        if (model_foot && body_contact(shots, shot->root, &target)) {
            if (hit) hit(context, 1, 15, shot->yaw);
            shot->remaining = 0;
            continue;
        }
        --shot->remaining;
        memcpy(shot->root, to, sizeof shot->root);
        if (shot->remaining) emit_trail(shots, to);
    }
    /* Actor emissions precede the field's effect-pool service. */
    for (unsigned i = 0; i < TRAIL_SLOTS; ++i) {
        MineTrail *trail = &shots->trail[i];
        if (trail->age < 0) trail->age = 1;
        else if (trail->age == 8) trail->age = 0;
        else if (trail->age) ++trail->age;
    }
    shots->has_eye = eye != NULL;
    if (eye) memcpy(shots->eye, eye, sizeof shots->eye);
}

static int floor_q12(int product)
{
    return floor_div(product,4096);
}

/* The render object's signed angle selects the positive-angle table with a
 * reflected sine. Packed object rotation and the field's scalar sine have
 * different quarter-wave endpoints. */
static void trail_packed_pair(int angle, int *sine, int *cosine)
{
    static const int16_t zero[3] = {0};
    BfmForestTransform axis;
    bfm_forest_actor_root((unsigned)abs(angle), zero, &axis);
    *sine = angle < 0 ? -axis.rotation[0][2] : axis.rotation[0][2];
    *cosine = axis.rotation[0][0];
}

static void trail_facing(const int16_t position[3], const int32_t eye[3],
                         int scale, BfmForestTransform *model)
{
    int dx = (int16_t)eye[0] - position[0];
    int dy = (int16_t)eye[1] - position[1];
    int dz = (int16_t)eye[2] - position[2];
    int yaw = (bfm_waypoint_heading(-dz, dx) - 1024) & 4095;
    int aligned = floor_q12(dz * wave(yaw + 1024) + dx * wave(yaw));
    int pitch = bfm_waypoint_heading(dy, -aligned);
    if (dy < 0) pitch = -((4096 - pitch) & 4095);
    int sx, cx, sy, cy;
    trail_packed_pair(pitch, &sx, &cx);
    trail_packed_pair(yaw, &sy, &cy);
    /* The local XY plane is turned about Y, then X. The zero Z scale makes
     * the third matrix column unnecessary. Integer rotation precedes scaling. */
    *model = (BfmForestTransform){
        .rotation = {{floor_q12(cy * scale), 0, 0},
            {floor_q12(-floor_q12(-sy * sx) * scale), floor_q12(cx * scale), 0},
            {floor_q12(floor_q12(-sy * cx) * scale), floor_q12(sx * scale), 0}},
        .translation = {position[0], position[1], position[2]}
    };
}

static unsigned trail_cards(const int16_t position[3],
    const int32_t update_eye[3], unsigned service, const BfmForestCamera *camera,
    unsigned slot, BfmForestDustCard cards[6])
{
    if (!position || !update_eye || !camera || !cards || service < 2 || service > 8)
        return 0;
    BfmForestTransform model;
    BfmForestCamera local;
    trail_facing(position, update_eye, wave(1024 - 128 * ((int)service - 1)), &model);
    if (!bfm_forest_effect_camera(camera, &model, &local)) return 0;
    int16_t rim[12][3] = {{0}};
    for (int i = 0; i <= 3; ++i) {
        int phase = i * (4096 / 12);
        rim[i][0] = (int16_t)floor_q12(32 * wave(phase));
        rim[i][1] = (int16_t)floor_q12(32 * wave(1024 + phase));
    }
    for (int i = 4; i <= 6; ++i) {
        rim[i][0] = rim[6-i][0];
        rim[i][1] = (int16_t)-rim[6-i][1];
    }
    for (int i = 7; i < 12; ++i) {
        rim[i][0] = (int16_t)-rim[12-i][0];
        rim[i][1] = rim[12-i][1];
    }
    const int16_t zero[4][3] = {{0}};
    BfmForestDustCard center = {0};
    if (!bfm_forest_project_effect_quad(&local, zero, &center) || ++center.bucket >= 4096)
        return 0;
    for (unsigned i = 0; i < 6; ++i) {
        int16_t quad[4][3] = {{0}};
        memcpy(quad[0], rim[2*i], sizeof quad[0]);
        memcpy(quad[1], rim[2*i+1], sizeof quad[1]);
        memcpy(quad[3], rim[(2*i+2)%12], sizeof quad[3]);
        BfmForestDustCard card = {0};
        if (!bfm_forest_project_effect_quad(&local, quad, &card)) return 0;
        card.bucket = center.bucket;
        card.slot = slot;
        card.material = (BfmForestRasterMaterial){.page=1u<<5,.count=4,.translucent=1};
        card.vertices[2].rgb = 255;
        cards[i] = card;
    }
    return 6;
}

int bfm_misteria_projectiles_draw(const BfmMisteriaProjectiles *shots, BfmBedroomFigure *figure,
                                  const BfmBedroomView *view)
{
    if (!shots || !figure || !view) return 0;
    for (unsigned i = 0; i < ACTOR_SLOTS; ++i) {
        const MineShot *shot = &shots->shot[i];
        int center[3];
        if (shot->remaining && bfm_bedroom_project_packet(view, shot->root, center) &&
            !bfm_misteria_sprite_draw(&shots->sprite, figure, view, shot->root)) return 0;
    }
    if (shots->has_eye) {
        BfmForestCamera camera;
        if (!bfm_woods_effect_camera(view, &camera)) return 0;
        for (unsigned i = 0; i < TRAIL_SLOTS; ++i) {
            const MineTrail *trail = &shots->trail[i];
            if (trail->age < 2) continue;
            BfmForestDustCard cards[6];
            unsigned count = trail_cards(trail->root, shots->eye, (unsigned)trail->age,
                                         &camera, i, cards);
            if (count && !bfm_bedroom_figure_add_fusion(figure, view, NULL, cards, count)) return 0;
        }
    }
    return 1;
}
