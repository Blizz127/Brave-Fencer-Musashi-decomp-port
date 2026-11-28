/* SPDX-License-Identifier: MIT */
#include "village_mine_3047_view.h"
#include "field_waypoint.h"
#include "../pc_port/forest_player_bytes.h"

#include <math.h>
#include <string.h>

enum { TEXTURES = 7, PHASES = 8, TRANSFER_BYTES = 12 };

int bfm_village_mine_3047_view_open(BfmVillageMine3047View *room, const MusashiDiscMedia *disc,
    const uint8_t *scene, size_t bytes, uint16_t tiles[512][1024])
{
    const uint32_t base = UINT32_C(0x80128158), header = UINT32_C(0x80188ba8);
    const size_t binding = UINT32_C(0x801848d4) - base, zoom = UINT32_C(0x80188a54) - base;
    const size_t animation = UINT32_C(0x801b1114) - base, wave = UINT32_C(0x801b13b4) - base;
    if (!room || !disc || !scene || !tiles || bytes < wave + 2 * 1024 ||
        u32le(scene + binding) != header) return 0;

    BfmVillageMine3047View next = {.tiles = tiles, .transfers = scene + animation,
        .quarter_wave = scene + wave, .texture_delay = 1, .pitch = 910};
    for (unsigned i = 0; i < TEXTURES * PHASES; ++i) {
        const uint8_t *row = next.transfers + i * TRANSFER_BYTES;
        unsigned width = u16le(row + 4), height = u16le(row + 6);
        if (!width || !height || u16le(row) + width > 1024 || u16le(row + 8) + width > 1024 ||
            u16le(row + 2) + height > 512 || u16le(row + 10) + height > 512) return 0;
    }
    for (unsigned i = 0; i < 2; ++i) {
        next.zoom_radius[i] = s16le(scene + zoom + 2 * i);
        if (next.zoom_radius[i] <= 0) return 0;
    }
    next.radius = next.zoom_radius[0];
    next.view = bfm_village_mine_view_open_field(disc, scene, bytes, header,
                                                 UINT32_C(0x8018674c), 111, tiles);
    if (!next.view) return 0;
    *room = next;
    return 1;
}

void bfm_village_mine_3047_view_close(BfmVillageMine3047View *room)
{
    if (room) {
        bfm_village_mine_view_free(room->view);
        *room = (BfmVillageMine3047View){0};
    }
}

static int approach(int from, int to)
{
    int delta = to - from;
    int step = delta / 4;
    return from + (step || !delta ? step : delta < 0 ? -1 : 1);
}

static int wave_sample(const uint8_t *wave, unsigned angle)
{
    unsigned phase = angle & 1023u;
    if (angle & 1024u) phase = 1023u - phase;
    int value = s16le(wave + 2 * phase);
    return angle & 2048u ? -value : value;
}

static int product(int a, int b)
{
    int value = a * b;
    return value / 32768 - (value % 32768 < 0);
}

/* The chamber uses the same base-four distance precision along a single axis
 * as on diagonals. Keep the high mantissa before taking the square root. */
static unsigned radial_distance(int x, int z)
{
    unsigned squared = (unsigned)(x * x) + (unsigned)(z * z);
    unsigned shift = 0;
    while ((squared >> shift) > 255u) shift += 2;
    return (unsigned)sqrt((double)((squared >> shift) << shift));
}

void bfm_village_mine_3047_view_follow(BfmVillageMine3047View *room, const int16_t foot[3],
    unsigned shoulders_pressed)
{
    if (!room || !room->view || !foot) return;
    if (shoulders_pressed & 3u) room->zoom ^= 1u;
    room->radius = approach(room->radius, room->zoom_radius[room->zoom]);
    room->tracked_y = room->tracking ? approach(room->tracked_y, foot[1]) : foot[1];
    room->tracking = 1;
    int x = foot[0], z = foot[2] < -1568 ? -1568 : foot[2];
    unsigned radial = radial_distance(x, z);
    int goal = radial > 1568 ? 910 : 227 + (int)(683 * radial / 1568);
    room->pitch = approach(room->pitch, goal);

    BfmVillageCamera camera = {.focal = 400, .radius = room->radius,
        .yaw = bfm_waypoint_heading(x, z), .following = 1};
    camera.target[0] = x;
    camera.target[1] = (room->tracked_y < -818 ? -818 : room->tracked_y) - 80;
    camera.target[2] = z;

    const uint8_t *wave = room->quarter_wave;
    int sp = wave_sample(wave, room->pitch), cp = wave_sample(wave, room->pitch + 1024);
    int sy = wave_sample(wave, camera.yaw), cy = wave_sample(wave, camera.yaw + 1024);
    int unit = wave_sample(wave, 1024);
    int arm[3] = {product(product(cp, unit), sy), -product(sp, unit), product(cp, cy)};
    for (unsigned axis = 0; axis < 3; ++axis)
        camera.eye[axis] = camera.target[axis] + product(arm[axis], room->radius);
    bfm_village_mine_view_set_camera(room->view, &camera);
}

void bfm_village_mine_3047_view_tick_tiles(BfmVillageMine3047View *room)
{
    if (!room || !room->view) return;
    if (room->texture_delay) {
        --room->texture_delay;
        return;
    }
    for (unsigned i = 0; i < TEXTURES; ++i) {
        const uint8_t *row = room->transfers + (i * PHASES + room->texture_phase) * TRANSFER_BYTES;
        unsigned x = u16le(row), y = u16le(row + 2), width = u16le(row + 4), height = u16le(row + 6);
        unsigned dest_x = u16le(row + 8), dest_y = u16le(row + 10);
        for (unsigned line = 0; line < height; ++line)
            memmove(&room->tiles[dest_y + line][dest_x], &room->tiles[y + line][x], width * sizeof(uint16_t));
    }
    room->texture_phase = (room->texture_phase + 1) % PHASES;
    room->texture_delay = 3;
}
