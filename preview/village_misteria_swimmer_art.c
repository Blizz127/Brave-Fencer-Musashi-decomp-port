/* SPDX-License-Identifier: MIT */
#include "village_misteria_swimmer_art.h"
#include "village_misteria_sprite.h"
#include "../pc_port/forest_player_bytes.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { PARTS = 2, FRAMES = 100, POSE_BYTES = PARTS * 8 };
static const uint32_t base = UINT32_C(0x80128158);

enum { SWIMMER_FAMILIES = 3, SWIMMER_LINKS = 6 };
typedef struct {
    int16_t position[3];
    int16_t pitch, heading, roll;
    uint16_t pitch_phase, roll_phase;
    uint8_t pitch_rate, roll_rate;
} SwimmerLink;

typedef struct {
    SwimmerLink links[SWIMMER_FAMILIES][SWIMMER_LINKS];
    unsigned count, seeded, sway;
    int tint;
} SwimmerLinks;

struct BfmMisteriaSwimmerArt {
    SwimmerLinks chain;
    BfmMisteriaSprite sprites[2];
    MusashiForestPlayerMesh *mesh;
    const uint8_t *poses[FRAMES];
};

static const uint8_t *mounted(const uint8_t *scene, size_t bytes, uint32_t address, size_t count)
{
    if (address < base || address - base > bytes || count > bytes - (address - base)) return NULL;
    return scene + (address - base);
}

BfmMisteriaSwimmerArt *bfm_misteria_swimmer_art_open(const uint8_t *scene, size_t bytes)
{
    if (!scene || bytes > BFM_FIELD_SCENE_CAPACITY) return NULL;
    const uint8_t *binding = mounted(scene, bytes, UINT32_C(0x801848d4), 4);
    const uint8_t *profile = mounted(scene, bytes, UINT32_C(0x801b1bc4), 12);
    const uint8_t *clip = mounted(scene, bytes, UINT32_C(0x801b2ff4), (FRAMES + 1) * 8);
    if (!binding || u32le(binding) != UINT32_C(0x80188ba8) || !profile || !clip ||
        u32le(clip + FRAMES * 8) || s16le(clip + FRAMES * 8 + 4) != -1) return NULL;

    BfmMisteriaSwimmerArt *art = calloc(1, sizeof *art);
    if (!art) return NULL;
    unsigned parts = 0;
    art->mesh = musashi_forest_player_mesh_from_table(scene, bytes, base, u32le(profile + 4), &parts);
    if (!art->mesh || parts != PARTS ||
        !bfm_misteria_sprite_frame(&art->sprites[0], scene, bytes, UINT32_C(0x801b1c04)) ||
        !bfm_misteria_sprite_frame(&art->sprites[1], scene, bytes, UINT32_C(0x801b1c30))) goto fail;
    for (unsigned i = 0; i < FRAMES; ++i) {
        const uint8_t *key = clip + 8 * i;
        uint32_t pose = u32le(key);
        if ((pose >> 24) != 0x81 || u32le(key + 4) != 1) goto fail;
        art->poses[i] = mounted(scene, bytes, pose & UINT32_C(0xf0ffffff), POSE_BYTES);
        if (!art->poses[i]) goto fail;
    }
    return art;
fail:
    bfm_misteria_swimmer_art_free(art);
    return NULL;
}

void bfm_misteria_swimmer_art_free(BfmMisteriaSwimmerArt *art)
{
    if (art) {
        musashi_forest_player_mesh_free(art->mesh);
        free(art);
    }
}

static int link_sine(int angle)
{
    const double radians = 6.28318530717958647693 / 4096;
    return (int)lround(4096 * sin((angle & 4095) * radians));
}

static int link_floor(int value, int divisor)
{
    return value / divisor - (value % divisor < 0);
}

static int link_product(int first, int second)
{
    return link_floor(first * second, 4096);
}

static void seed_link(SwimmerLink *link, BfmGameplayRun *run)
{
    link->pitch_rate = 32 + (bfm_gameplay_random(run) & 31);
    link->roll_rate = 32 + (bfm_gameplay_random(run) & 31);
    link->pitch_phase = bfm_gameplay_random(run) & 4095;
    link->roll_phase = bfm_gameplay_random(run) & 4095;
}

static void begin_links(SwimmerLinks *links, BfmGameplayRun *run,
                        const BfmMisteriaSwimmerRoot parents[SWIMMER_FAMILIES])
{
    *links = (SwimmerLinks){.count = 2, .seeded = 2};
    for (unsigned i = 0; i < SWIMMER_FAMILIES; ++i) {
        SwimmerLink *first = &links->links[i][0], *second = &links->links[i][1];
        memcpy(first->position, parents[i].position, sizeof first->position);
        first->position[2] += 12;
        memcpy(second->position, first->position, sizeof second->position);
        second->position[2] += 28;
        /* The second link's constructor finishes before the first resumes. */
        seed_link(second, run);
        seed_link(first, run);
    }
}

/* The model-rotation table mirrors its last quadrant sample at the axes.
 * It uses the absolute angle before reflecting signed rotations. */
static void link_axis(int angle, int *sine, int *cosine)
{
    BfmForestTransform turn;
    unsigned magnitude = angle < 0 ? 0u - (unsigned)angle : (unsigned)angle;
    bfm_forest_actor_root(magnitude, (const int16_t[3]){0}, &turn);
    *sine = angle < 0 ? -turn.rotation[0][2] : turn.rotation[0][2];
    *cosine = turn.rotation[0][0];
}

/* The anchor is the previous sprite's center, and the link extends along
 * its own rotated +Z axis. The links inherit the parent's unit scale.
 * Each component is rounded down before the next product. */
static void position_link(SwimmerLink *link, const int16_t anchor[3], int length)
{
    int sp, cp, sy, cy, sr, cr;
    link_axis(link->pitch, &sp, &cp);
    link_axis(link->heading, &sy, &cy);
    link_axis(link->roll, &sr, &cr);
    int across = link_product(sy, cp);
    int x = link_product(across, cr) + link_product(sp, sr);
    int y = link_product(across, sr) - link_product(sp, cr);
    int z = link_product(cp, cy);
    link->position[0] = (int16_t)(anchor[0] + link_product(x, length));
    link->position[1] = (int16_t)(anchor[1] + link_product(y, length));
    link->position[2] = (int16_t)(anchor[2] + link_product(z, length));
}

static void move_first_link(SwimmerLink *link, const BfmMisteriaSwimmerRoot *parent,
                            unsigned sway, const BfmVillageGround *ground)
{
    const int16_t *anchor = parent->held ? parent->held_origin : parent->position;
    int yaw = link->heading & 4095;
    int difference = (parent->heading & 4095) - yaw;
    if (difference > 2048) difference -= 4096;
    if (difference < -2048) difference += 4096;
    int turn = difference / 16;
    if (difference > 512) turn = difference - 512;
    if (difference < -512) turn = difference + 512;
    link->heading = (int16_t)(yaw + turn + link_floor(link_sine(sway), 64));
    position_link(link, anchor, 12);

    int16_t top[3], bottom[3];
    memcpy(top, link->position, sizeof top);
    memcpy(bottom, link->position, sizeof bottom);
    top[1] -= 64;
    bottom[1] += 16;
    uint16_t material = 0;
    unsigned contact = bfm_village_ground_support_probe(ground, 1, top, bottom, &material);
    unsigned surface = material & 255;
    if (surface == 2 || surface == 27) return;
    if (contact || surface) {
        int depth = link->position[1] - (bottom[1] - 16);
        if (depth > 4) {
            if (depth > 64) depth = 64;
            link->pitch = (int16_t)(link->pitch + 16 * depth);
            position_link(link, anchor, 12);
        }
    } else {
        int pitch = (link->pitch - 128) & 4095;
        if (pitch > 2048 && pitch < 3072) pitch = 3072;
        link->pitch = (int16_t)pitch;
    }
}

/* On the first active update the three heads allocate their next segments
 * before the room's sealed Bincho fields advance their light RNG. The later
 * three waves are allocated when the actor pass reaches the new slots. */
static void prepare_link_step(SwimmerLinks *links, BfmGameplayRun *run)
{
    if (links->seeded != 2) return;
    for (unsigned i = 0; i < SWIMMER_FAMILIES; ++i)
        seed_link(&links->links[i][2], run);
    links->seeded = 3;
}

static void step_links(SwimmerLinks *links, BfmGameplayRun *run, const BfmVillageGround *ground,
                       const BfmMisteriaSwimmerRoot parents[SWIMMER_FAMILIES])
{
    if (!links->count) return;
    prepare_link_step(links, run);
    /* The room allocates successive trailing links in waves across the
     * three placed families; this ordering advances the shared field RNG. */
    for (unsigned k = links->seeded; k < SWIMMER_LINKS; ++k)
        for (unsigned i = 0; i < SWIMMER_FAMILIES; ++i)
            seed_link(&links->links[i][k], run);
    links->count = links->seeded = SWIMMER_LINKS;
    links->sway = (links->sway + 64) & 4095;
    links->tint = 191 + link_floor(link_sine(links->sway), 64);
    for (unsigned i = 0; i < SWIMMER_FAMILIES; ++i) {
        if (parents[i].retired) continue;
        SwimmerLink *row = links->links[i];
        move_first_link(row, &parents[i], links->sway, ground);
        for (unsigned k = 1; k < SWIMMER_LINKS; ++k) {
            SwimmerLink *link = &row[k];
            link->pitch_phase = (link->pitch_phase + link->pitch_rate) & 4095;
            link->roll_phase = (link->roll_phase + link->roll_rate) & 4095;
            link->pitch = 3072 + link_floor(link_sine(link->pitch_phase + 1024), 64);
            link->roll = link_floor(link_sine(link->roll_phase + 1024), 64);
            position_link(link, row[k-1].position, 28);
        }
    }
}

/* A negative tint means the child has no colour-table override. */
static const int16_t *link_position(const SwimmerLinks *links, unsigned family, unsigned index,
                                    int *tint)
{
    if (family >= SWIMMER_FAMILIES || index >= links->count) return NULL;
    *tint = index ? -1 : links->tint;
    return links->links[family][index].position;
}

void bfm_misteria_swimmer_transform(const int16_t position[3], int pitch, int heading, BfmForestTransform *out)
{
    int sx, cx, sy, cy;
    link_axis(pitch, &sx, &cx);
    link_axis(heading, &sy, &cy);
    *out = (BfmForestTransform){
        .rotation={{cy, link_product(sx, sy), link_product(cx, sy)},
                   {0, cx, -sx},
                   {-sy, link_product(sx, cy), link_product(cx, cy)}},
        .translation={position[0], position[1], position[2]}
    };
}

int bfm_misteria_swimmer_art_draw_parent(const BfmMisteriaSwimmerArt *art,
    BfmBedroomFigure *figure, const BfmBedroomView *view, const int16_t position[3],
    int pitch, int heading, unsigned age)
{
    if (!art || !figure || !view || !position) return 0;
    BfmForestPose pose;
    if (!bfm_forest_actor_pose_decode(art->poses[age % FRAMES], POSE_BYTES, PARTS, &pose)) return 0;
    BfmForestTransform root;
    bfm_misteria_swimmer_transform(position, pitch, heading, &root);
    const BfmForestActor model = {.mesh=art->mesh, .root=&root, .pose=&pose, .visible_parts=3};
    return bfm_bedroom_figure_add_actor(figure, view, &model, NULL, NULL, 0);
}

void bfm_misteria_swimmer_art_begin_links(BfmMisteriaSwimmerArt *art, BfmGameplayRun *run,
                                        const BfmMisteriaSwimmerRoot parents[3])
{
    if (art && run && parents && !art->chain.count) begin_links(&art->chain, run, parents);
}

void bfm_misteria_swimmer_art_prepare_link_step(BfmMisteriaSwimmerArt *art, BfmGameplayRun *run)
{
    if (art && run) prepare_link_step(&art->chain, run);
}

void bfm_misteria_swimmer_art_step_links(BfmMisteriaSwimmerArt *art, BfmGameplayRun *run,
    const BfmVillageGround *ground, const BfmMisteriaSwimmerRoot parents[3])
{
    if (art && run && ground && parents) step_links(&art->chain, run, ground, parents);
}

static int draw_link(const BfmMisteriaSwimmerArt *art, BfmBedroomFigure *figure,
                     const BfmBedroomView *view, unsigned family, unsigned index)
{
    int tint;
    const int16_t *position = link_position(&art->chain, family, index, &tint);
    return position && bfm_misteria_sprite_draw_shaded(&art->sprites[index != 0], figure, view, position, 4096,
                                   (uint8_t)(tint < 0 ? 128 : tint));
}

int bfm_misteria_swimmer_art_draw(const BfmMisteriaSwimmerArt *art, BfmBedroomFigure *figure,
    const BfmBedroomView *view, const BfmMisteriaSwimmerRoot parents[3], unsigned age)
{
    if (!art || !figure || !view || !parents || art->chain.count < 2) return 0;
    /* The leading two sprites are born with each parent. Subsequent links
     * occupy successive groups of three display slots. */
    for (unsigned i = 0; i < SWIMMER_FAMILIES; ++i) {
        const BfmMisteriaSwimmerRoot *parent = &parents[i];
        if (parent->retired || parent->hidden) continue;
        unsigned pose_age = parent->held_pose ? parent->held_pose_age : age;
        if (!bfm_misteria_swimmer_art_draw_parent(art, figure, view, parent->position,
                                                  parent->pitch, parent->heading, pose_age)) return 0;
        if (!draw_link(art, figure, view, i, 0) || !draw_link(art, figure, view, i, 1)) return 0;
    }
    for (unsigned k = 2; k < art->chain.count; ++k)
        for (unsigned i = 0; i < SWIMMER_FAMILIES; ++i)
            if (!parents[i].retired && !parents[i].hidden && !draw_link(art, figure, view, i, k)) return 0;
    return 1;
}
