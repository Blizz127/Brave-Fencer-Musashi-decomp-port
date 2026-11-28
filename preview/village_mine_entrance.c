/* SPDX-License-Identifier: MIT */
#include "village_mine_entrance.h"
#include "village_mine_props.h"
#include "village_mine_3047.h"
#include "village_misteria_encounters.h"
#include "village_misteria_life.h"
#include "field_forced_bag.h"
#include "forest_voice.h"
#include "village_mine_lake.h"
#include "village_mine_lake_hurt.h"
#include "village_mine_lake_rescue.h"
#include "woods_fusion_art.h"
#include "village_mine_corridor_408.h"
#include "village_switchback_props.h"
#include "village_mine_view.h"
#include "village_mine_shaft_view.h"
#include "village_mine_shaft_fan.h"
#include "woods_box_return.h"
#include "woods_3026_box_art.h"
#include "woods_3026_box_hit.h"
#include "bedroom_effects.h"
#include "field_rest.h"
#include "forest_message_art.h"
#include "scene_payload.h"
#include "village_clock.h"
#include "../pc_port/forest_player_bytes.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    BfmMineShaftFan *fan;
    BfmWoods3026BoxArt *art;
    BfmWoods3026BoxHit contact;
    BfmWoodsBoxRoute route;
    BfmWoodsBoxUse use;
    int cleanup;
} MineShaft;

struct BfmVillageMineEntrance {
    uint8_t *scene;
    BfmVillageMotion *motion;
    BfmVillageMineView *view;
    BfmVillageMineProps *props;
    BfmVillageSwitchbackProps *switchback;
    BfmVillageMineWheels *wheels;
    MineShaft *shaft;
    BfmVillageMineLake *lake;
    BfmVillageMine3047 *garden;
    const MusashiDiscMedia *disc;
    size_t scene_bytes;
    ForestVoice *garden_voice;
    unsigned voice_generation, stopped_generation;
    BfmFieldForcedBag garden_bag;
    BfmFieldItemMenuArt *garden_bag_art;
    int bag_serviced, voice_stopped;
    unsigned bag_score;
    BfmMineLakeRescue *rescue;
    BfmVillageFieldDefeat defeat;
    BfmMineLakeSound lake_sound;
    void *lake_sound_context;
    BfmMineShaftSound shaft_sound;
    void *shaft_sound_context;
    BfmMineWheelSound wheel_sound;
    void *wheel_sound_context;
    BfmMineLakeHurt *hurt; /* Borrowed from lake in 3046, owned here in 3044. */
    const uint8_t *main;
    size_t main_bytes;
    BfmSaveRecord *save;
    BfmForestMessage *window;
    BfmForestMessageArt *art;
    uint16_t (*tiles)[1024];
    unsigned age, orb;
    uint16_t room;
    int signs_unattended, departing;
};

const BfmVillagePlayer *bfm_village_mine_entrance_player(const BfmVillageMineEntrance *mine)
{
    return mine ? bfm_village_motion_player(mine->motion) : NULL;
}

int bfm_village_mine_entrance_rider(const BfmVillageMineEntrance *mine)
{
    return mine ? bfm_village_motion_mine_rider(mine->motion) : -1;
}

void bfm_village_mine_entrance_set_wheel_sound(BfmVillageMineEntrance *mine,
    BfmMineWheelSound callback, void *context)
{
    if (mine) {
        mine->wheel_sound = callback;
        mine->wheel_sound_context = context;
    }
}

void bfm_village_mine_entrance_set_shaft_sound(BfmVillageMineEntrance *mine,
    BfmMineShaftSound callback, void *context)
{
    if (mine) {
        mine->shaft_sound = callback;
        mine->shaft_sound_context = context;
    }
}

void bfm_village_mine_entrance_set_lake_sound(BfmVillageMineEntrance *mine,
    BfmMineLakeSound callback, void *context)
{
    if (mine) {
        mine->lake_sound = callback;
        mine->lake_sound_context = context;
    }
}

void bfm_village_mine_entrance_set_lake_exit(BfmVillageMineEntrance *mine, int enabled)
{
    if (mine && mine->shaft)
        bfm_village_motion_mine_shaft_lake_exit(mine->motion, enabled);
}

void bfm_village_mine_entrance_set_garden_exit(BfmVillageMineEntrance *mine, int enabled)
{
    if (mine && mine->lake)
        bfm_village_motion_mine_lake_garden_exit(mine->motion, enabled);
}

uint16_t bfm_village_mine_entrance_room(const BfmVillageMineEntrance *mine)
{
    return mine ? mine->room : 0;
}

const BfmVillageMotion *bfm_village_mine_entrance_departure(const BfmVillageMineEntrance *mine)
{
    return mine && bfm_village_motion_transfer(mine->motion) ? mine->motion : NULL;
}

void bfm_village_mine_entrance_free(BfmVillageMineEntrance *mine)
{
    if (!mine) return;
    bfm_forest_voice_free(mine->garden_voice);
    bfm_field_item_menu_art_free(mine->garden_bag_art);
    bfm_forest_message_free(mine->window);
    bfm_forest_message_art_free(mine->art);
    bfm_mine_lake_rescue_free(mine->rescue);
    if (mine->garden) bfm_mine_3047_free(mine->garden);
    else if (mine->lake) bfm_village_mine_lake_free(mine->lake);
    else {
        bfm_mine_lake_hurt_free(mine->hurt);
        bfm_village_mine_view_free(mine->view);
    }
    bfm_village_motion_free(mine->motion);
    bfm_village_mine_props_free(mine->props);
    bfm_village_switchback_props_free(mine->switchback);
    bfm_village_mine_wheels_free(mine->wheels);
    if (mine->shaft) {
        bfm_mine_shaft_fan_free(mine->shaft->fan);
        bfm_woods_3026_box_art_free(mine->shaft->art);
        free(mine->shaft);
    }
    free(mine->scene);
    free(mine);
}

static void rescue_camera(void *context, BfmVillageCamera *camera)
{
    BfmVillageMineEntrance *mine = context;
    bfm_mine_lake_rescue_camera(mine->rescue, camera);
}

static int draw_resident(void *context, BfmBedroomFigure *figure, const BfmBedroomView *view)
{
    const BfmVillageMineEntrance *mine = context;
    return bfm_mine_lake_rescue_add(mine->rescue, figure, view, mine->age);
}

BfmVillageMineEntrance *bfm_village_mine_entrance_open(const MusashiDiscMedia *disc,
    BfmBedroomEntry *entry, const uint8_t *main, size_t main_bytes, uint16_t tiles[512][1024])
{
    return bfm_village_mine_entrance_open_at(disc, entry, main, main_bytes, tiles, 0);
}

BfmVillageMineEntrance *bfm_village_mine_entrance_open_at(const MusashiDiscMedia *disc,
    BfmBedroomEntry *entry, const uint8_t *main, size_t main_bytes, uint16_t tiles[512][1024],
    unsigned world_tick)
{
    if (!disc || !entry || !main || !main_bytes || !tiles) return NULL;
    uint32_t station = u32le(entry->state.destination);
    int entrance = entry->scene_member == 107 &&
        (station == UINT32_C(0x02003043) || station == UINT32_C(0x00013043));
    int corridor = entry->scene_member == 108 &&
        (station == UINT32_C(0x00003044) || station == UINT32_C(0x00013044));
    int shaft = entry->scene_member == 109 &&
        (station == UINT32_C(0x00003045) || station == UINT32_C(0x00013045) ||
         station == UINT32_C(0x00ff3045));
    int lake = entry->scene_member == 110 &&
        (station == UINT32_C(0x00003046) || station == UINT32_C(0x00013046));
    int garden = entry->scene_member == 111 && station == UINT32_C(0x00003047);
    if (!entrance && !corridor && !shaft && !lake && !garden) return NULL;
    BfmVillageMineEntrance *mine = calloc(1, sizeof *mine);
    if (!mine) return NULL;
    size_t bytes;
    if (corridor || shaft || lake || garden)
        mine->scene = bfm_scene_unpack_pac0(disc, "SC03.CD", entry->scene_member,
            BFM_FIELD_SCENE_CAPACITY, BFM_FIELD_SCENE_CAPACITY, &bytes);
    else
        mine->scene = bfm_village_field_data(disc, entry->scene_member, &bytes);
    if (!mine->scene) goto fail;
    mine->room = (uint16_t)station;
    mine->save = &entry->state;
    mine->tiles = tiles;
    mine->orb = mine->save->progress[0x48];
    if (garden) {
        mine->age = world_tick;
        mine->motion = bfm_village_motion_mine_garden(mine->scene, bytes, main, main_bytes,
            entry->state.destination[2], disc);
        if (!mine->motion || !bfm_village_motion_mine_orb(mine->motion, mine->orb, tiles))
            goto fail;
        mine->disc = disc;
        mine->main = main;
        mine->main_bytes = main_bytes;
        mine->scene_bytes = bytes;
        mine->art = bfm_castle_message_art_load(disc, mine->scene, bytes, tiles, 0x5ce98);
        if (!mine->art) goto fail;
        mine->garden = bfm_mine_3047_open(disc, mine->scene, bytes, main, main_bytes,
            tiles, mine->motion, mine->save, &mine->age);
        if (!mine->garden) goto fail;
        mine->view = bfm_mine_3047_view(mine->garden);
        bfm_village_motion_woods_exit_script(mine->motion, 0);
        return mine;
    }
    if (lake) {
        mine->age = world_tick;
        mine->motion = bfm_village_motion_mine_lake(mine->scene, bytes, main, main_bytes,
            entry->state.destination[2], disc);
        const BfmVillagePlayer *p = bfm_village_mine_entrance_player(mine);
        if (!p || !p->pose.pose) goto fail;
        mine->lake = bfm_village_mine_lake_open(disc, mine->scene, bytes, main, main_bytes,
            tiles, mine->motion, mine->save);
        mine->view = bfm_village_mine_lake_view(mine->lake);
        mine->hurt = bfm_village_mine_lake_hurt(mine->lake);
        if (!mine->view || !bfm_village_motion_mine_orb(mine->motion, mine->orb, tiles)) goto fail;
        mine->art = bfm_mine_lake_message_art_load(disc, mine->scene, bytes, tiles);
        mine->rescue = bfm_mine_lake_rescue_open(mine->scene, bytes, main, main_bytes, mine->save);
        if (!mine->art || !mine->rescue) goto fail;
        bfm_village_mine_lake_rescue_hooks(mine->lake, mine, rescue_camera, draw_resident);
        bfm_village_motion_woods_exit_script(mine->motion, 0);
    } else if (corridor) {
        mine->age = world_tick;
        mine->motion = bfm_village_motion_switchback(mine->scene, bytes, main, main_bytes,
            entry->state.destination[2], disc);
        const BfmVillagePlayer *p = bfm_village_mine_entrance_player(mine);
        if (!p || !p->pose.pose) goto fail;
        mine->view = bfm_village_mine_corridor_view_open(disc, mine->scene, bytes, tiles);
        mine->switchback = bfm_village_switchback_props_open(mine->scene, bytes, p->root.xyz, world_tick);
        mine->main = main;
        mine->main_bytes = main_bytes;
        mine->hurt = bfm_switchback_hurt_open(disc, mine->scene, bytes, mine->motion, mine->save);
        mine->art = bfm_castle_message_art_load(disc, mine->scene, bytes, tiles, 0x59218);
        mine->wheels = bfm_village_mine_wheels_open(mine->scene, bytes);
        if (!mine->view || !mine->switchback || !mine->wheels || !mine->hurt || !mine->art ||
            !bfm_village_motion_mine_orb(mine->motion, mine->orb, tiles)) goto fail;
        bfm_village_motion_mine_begin_field(mine->motion, mine->wheels);
        bfm_village_motion_woods_exit_script(mine->motion, 0);
        bfm_village_mine_corridor_view_follow(mine->view, p->root.xyz, p->root.yaw, 1, 0);
    }
    if (lake || corridor) {
        mine->defeat = (BfmVillageFieldDefeat){
            .field = bfm_village_mine_view_field(mine->view), .motion = mine->motion,
            .save = mine->save, .main = main, .main_bytes = main_bytes,
            .tiles = tiles, .age = &mine->age, .world_cutoff = 19
        };
        return mine;
    }
    if (shaft) {
        mine->age = world_tick;
        mine->main = main;
        mine->main_bytes = main_bytes;
        mine->signs_unattended = 1;
        mine->shaft = calloc(1, sizeof *mine->shaft);
        if (!mine->shaft) goto fail;
        if (station == UINT32_C(0x00ff3045))
            mine->motion = bfm_village_motion_mine_shaft_saved(mine->scene, bytes, main,
                main_bytes, entry->state.destination, disc);
        else
            mine->motion = bfm_village_motion_mine_shaft(mine->scene, bytes, main, main_bytes,
                entry->state.destination[2], disc);
        const BfmVillagePlayer *p = bfm_village_mine_entrance_player(mine);
        if (!p || !p->pose.pose) goto fail;
        MineShaft *field = mine->shaft;
        mine->view = bfm_village_mine_shaft_view_open(disc, mine->scene, bytes, tiles);
        mine->props = bfm_village_mine_props_open_shaft(mine->scene, bytes);
        mine->art = bfm_castle_message_art_load(disc, mine->scene, bytes, tiles, 0x568c4);
        field->fan = bfm_mine_shaft_fan_open(mine->scene, bytes);
        field->art = bfm_woods_3026_box_art_load_shaft(mine->scene, bytes);
        if (!mine->view || !mine->props || !mine->art || !field->fan || !field->art ||
            !bfm_woods_box_route_open_shaft(&field->route, mine->scene, bytes) ||
            !bfm_woods_3026_box_hit_mount_shaft(mine->scene, bytes, &field->contact) ||
            !bfm_village_motion_mine_orb(mine->motion, mine->orb, tiles)) goto fail;
        bfm_village_motion_woods_exit_script(mine->motion, 0);
        bfm_village_motion_mine_props(mine->motion, mine->props, world_tick);
        bfm_village_mine_shaft_view_follow(mine->view, p->root.xyz);
        return mine;
    }
    /* This field program has an uncompressed room binding and a packed
     * group mesh. Its geometry and palette cannot be inherited from town. */
    const size_t room_pointer = UINT32_C(0x8018245c) - UINT32_C(0x80128158);
    if (bytes < room_pointer + 4 ||
        u32le(mine->scene + room_pointer) != UINT32_C(0x8018615c)) goto fail;
    unsigned story = u32le(mine->save->progress + 8);
    /* An optional moving resident can intercept a direction sign. Its live
     * position is needed to resolve a read on visits where it is present. */
    int resident_room = s16le(mine->save->variables + 10);
    mine->signs_unattended = story >= 471 || (!(resident_room & 0x100) && resident_room != 0x3043);
    mine->motion = bfm_village_motion_mine(mine->scene, bytes, main, main_bytes,
        entry->state.destination[2], story, disc);
    const BfmVillagePlayer *p = bfm_village_mine_entrance_player(mine);
    if (!p || !p->pose.pose) goto fail;
    mine->props = bfm_village_mine_props_open(mine->scene, bytes);
    mine->view = bfm_village_mine_view_open(disc, mine->scene, bytes, tiles);
    if (!mine->view || !mine->props) goto fail;
    mine->art = bfm_castle_message_art_load(disc, mine->scene, bytes, tiles, 0x5aa20);
    if (!mine->art || !bfm_village_motion_mine_orb(mine->motion, mine->orb, tiles)) goto fail;
    /* Contact selects the return row. Its station starts the outgoing tape
     * afterwards, independently of how long the host takes to prepare it. */
    bfm_village_motion_woods_exit_script(mine->motion, 0);
    bfm_village_motion_mine_props(mine->motion, mine->props, 0);
    bfm_village_mine_view_follow(mine->view, p->root.xyz, 1);
    return mine;
fail:
    bfm_village_mine_entrance_free(mine);
    return NULL;
}

BfmRetryScreen *bfm_village_mine_entrance_retry(const BfmVillageMineEntrance *mine)
{
    if (mine && mine->garden) return bfm_misteria_life_retry(bfm_mine_3047_life(mine->garden));
    return mine ? bfm_mine_lake_hurt_retry(mine->hurt) : NULL;
}

int bfm_village_mine_entrance_prepare_recovery(const BfmVillageMineEntrance *mine,
    const MusashiDiscMedia *disc, const BfmGameplayRun *run, BfmBedroomEntry *entry)
{
    BfmSaveRecord restored;
    if (!mine) return 0;
    int ready = mine->garden ?
        bfm_misteria_life_restore(bfm_mine_3047_life(mine->garden), run, &restored) :
        bfm_mine_lake_hurt_restore(mine->hurt, run, &restored);
    return ready && bfm_woods_restart_entry(disc, &restored, entry);
}

static int step_switchback_actors(BfmVillageMineEntrance *mine, BfmGameplayRun *run,
    unsigned actor_tick, int camera_pressed, int collapsing)
{
    const BfmVillagePlayer *p = bfm_village_mine_entrance_player(mine);
    int scripted = !p->controlled && !bfm_village_motion_ingress_clock_running(mine->motion);
    bfm_village_mine_corridor_view_follow(mine->view, p->root.xyz, p->root.yaw, 0, camera_pressed);
    int gain[BFM_MINE_WHEEL_COUNT];
    if (!bfm_village_motion_mine_turn_wheels(mine->motion, gain)) return 0;
    if (mine->wheel_sound) {
        for (unsigned i = 0; i < BFM_MINE_WHEEL_COUNT; ++i) {
            if (gain[i] > 0) mine->wheel_sound(mine->wheel_sound_context, 0x6dd, 0x1000u | (unsigned)gain[i], i);
            else if (gain[i] < 0) mine->wheel_sound(mine->wheel_sound_context, 4, 0x6dd, i);
        }
    }
    const int16_t *target = bfm_mine_lake_hurt_target(mine->hurt);
    BfmMineLungeHit incoming = {0};
    if (!bfm_village_switchback_props_step_target(mine->switchback, p->root.xyz,
            (scripted || collapsing) ? NULL : target, actor_tick, run, &incoming)) return 0;
    bfm_mine_lake_hurt_queue(mine->hurt, &incoming);
    return 1;
}

int bfm_village_mine_entrance_step_retry_world(BfmVillageMineEntrance *mine, BfmGameplayRun *run,
    unsigned actor_tick, BfmFieldInput input)
{
    BfmRetryScreen *retry = bfm_village_mine_entrance_retry(mine);
    if (!retry) return 0;
    mine->age = actor_tick;
    unsigned commands[2];
    unsigned count = bfm_retry_screen_body_commands(retry, commands);
    for (unsigned i = 0; (mine->lake || mine->garden) && mine->lake_sound && i < count; ++i)
        mine->lake_sound(mine->lake_sound_context, commands[i], 0);
    if (!bfm_retry_screen_keep_world(retry)) return 1;
    if (mine->switchback) {
        if (!step_switchback_actors(mine, run, actor_tick, input.camera_pressed, 1)) return 0;
    } else if (mine->garden) {
        if (!bfm_mine_3047_actors_sounding(mine->garden, run, input, actor_tick, 0, 1,
                mine->lake_sound, mine->lake_sound_context)) return 0;
    } else if (!bfm_village_mine_lake_actors(mine->lake, run, input.camera_pressed, actor_tick,
            mine->lake_sound, mine->lake_sound_context, 1)) return 0;
    const BfmVillageCamera *presented = bfm_village_mine_view_camera(mine->view);
    BfmForestCamera camera;
    if (!bfm_woods_effect_camera(bfm_village_mine_view_projection(mine->view), &camera)) return 0;
    if (mine->garden) {
        bfm_retry_screen_update_outgoing_view(retry, &camera, presented->target);
        return 1;
    }
    static const int16_t orbit_offset[3] = {0, -80, 0};
    bfm_retry_screen_update_field_orbit(retry, &camera, presented->radius, 227,
                                      mine->lake ? 2048 : presented->yaw, orbit_offset);
    return 1;
}

int bfm_village_mine_entrance_draw_retry(BfmVillageMineEntrance *mine, const BfmForestHud *hud,
    uint32_t pixels[240][320])
{
    BfmRetryScreen *retry = bfm_village_mine_entrance_retry(mine);
    if (!retry) return 0;
    if (bfm_retry_screen_keep_world(retry) && !bfm_village_mine_entrance_draw(mine, pixels)) return 0;
    return bfm_retry_screen_draw(retry, hud, mine->art, pixels);
}

static int step_shaft(BfmVillageMineEntrance *mine, BfmGameplayRun *run, BfmFieldInput input,
                      int pad_yaw, unsigned tick)
{
    MineShaft *shaft = mine->shaft;
    const BfmVillagePlayer *p = bfm_village_mine_entrance_player(mine);
    int16_t previous[3];
    memcpy(previous, p->root.xyz, sizeof previous);
    bfm_village_motion_mine_shaft_begin_field(mine->motion, shaft->fan, tick);
    if (shaft->cleanup) {
        shaft->cleanup = 0;
    } else {
        if (run && input.square_pressed && !mine->window && !shaft->use.route &&
            bfm_village_motion_can_examine(mine->motion)) {
            BfmForestTransform model;
            unsigned flags = mine->save->progress[0x23] & 0x80 ? 0x400u : 0;
            if (!bfm_bedroom_figure_actor_root(&p->root, p->pose.pitch, &model)) return 0;
            if (bfm_woods_3026_box_can_use(&shaft->contact, &input, &model, previous, flags, p->root.busy) &&
                !bfm_woods_box_use_begin(&shaft->use, &shaft->route, mine->main, mine->main_bytes)) return 0;
        }
        if (!shaft->use.route && !bfm_village_motion_step_mine_field(mine->motion, input.x, input.y,
            pad_yaw, input.cross_pressed, input.cross_held, run)) return 0;
    }
    BfmMineShaftFanFrame frame;
    if (!bfm_village_motion_mine_shaft_turn_fan(mine->motion, &frame)) return 0;
    if (mine->shaft_sound) {
        for (unsigned i = 0; i < frame.sound_count; ++i)
            mine->shaft_sound(mine->shaft_sound_context, frame.sound[i].command, frame.sound[i].value);
    }
    if (!bfm_village_motion_mine_shaft_box(mine->motion, &shaft->contact, tick, previous)) return 0;
    if (shaft->use.route) {
        unsigned cue;
        BfmForestMessage *page = NULL;
        if (!bfm_woods_box_use_step(&shaft->use, run, mine->save, &page, &cue)) return 0;
        if (page) mine->window = page;
        if (cue && mine->shaft_sound) mine->shaft_sound(mine->shaft_sound_context, cue, 0);
        shaft->cleanup = !shaft->use.route;
    }
    return 1;
}

static int step_rescue(BfmVillageMineEntrance *mine, BfmGameplayRun *run)
{
    BfmForestMessage *opened = NULL;
    BfmMineLakeRescueEvents cues = {0};
    const BfmVillageCamera *camera = bfm_village_mine_view_camera(mine->view);
    if (!bfm_village_mine_lake_player_claimed(mine->lake) &&
        !bfm_mine_lake_rescue_step(mine->rescue, run, mine->motion, camera,
            bfm_village_mine_view_projection(mine->view),
            bfm_village_mine_lake_rescue_player_ready(mine->lake), &opened, &cues))
        return 0;
    if (opened) {
        if (mine->window) {
            bfm_forest_message_free(opened);
            return 0;
        }
        mine->window = opened;
    }
    if (mine->lake_sound) {
        if (cues.player_sound) mine->lake_sound(mine->lake_sound_context, cues.player_sound, 0);
        if (cues.actor_sound) mine->lake_sound(mine->lake_sound_context, cues.actor_sound, 0);
    }
    const BfmVillageMineLakeFieldEvent *fields = bfm_village_mine_lake_rescue_events(mine->lake);
    for (unsigned i = 0; i < 2; ++i) {
        const BfmVillageMineLakeFieldEvent *field = &fields[i];
        if (!field->approach) continue;
        if (!bfm_mine_lake_rescue_begin(mine->rescue, run, field->resident_id, field->root,
                field->model, field->resource, field->resource_bytes, field->pose_tick, camera))
            return 0;
        bfm_village_mine_lake_rescue_claim_body(mine->lake, field->resident_id);
    }
    return 1;
}

int bfm_village_mine_bag_active(const BfmVillageMineEntrance *mine)
{
    return mine && mine->garden_bag.phase != BFM_BAG_IDLE;
}

int bfm_village_mine_bag_serviced(const BfmVillageMineEntrance *mine)
{
    return mine && mine->bag_serviced;
}

unsigned bfm_village_mine_take_bag_score(BfmVillageMineEntrance *mine)
{
    if (!mine) return 0;
    unsigned command = mine->bag_score;
    mine->bag_score = 0;
    return command;
}

ForestVoice *bfm_village_mine_voice(const BfmVillageMineEntrance *mine, unsigned *generation)
{
    if (generation) *generation = mine ? mine->voice_generation : 0;
    return mine ? mine->garden_voice : NULL;
}

int bfm_village_mine_take_voice_stop(BfmVillageMineEntrance *mine, unsigned *generation)
{
    if (!mine || !mine->voice_stopped || !generation) return 0;
    *generation = mine->stopped_generation;
    mine->voice_stopped = 0;
    return 1;
}

static int step_garden_bag(BfmVillageMineEntrance *mine, BfmFieldInput input, BfmGameplayRun *run)
{
    unsigned commands[2];
    if (mine->garden_bag.phase == BFM_BAG_OPEN && !mine->garden_bag.fields)
        mine->bag_score = BFM_ROOM_MENU_DUCK;
    int closed = bfm_field_forced_bag_step(&mine->garden_bag, input, mine->main,
        mine->main_bytes, mine->save, run, commands);
    if (mine->lake_sound)
        for (unsigned i = 0; i < 2; ++i)
            if (commands[i]) mine->lake_sound(mine->lake_sound_context, commands[i], 0);
    if (!closed) return 1;
    mine->bag_score = BFM_ROOM_MENU_RESTORE;
    return bfm_misteria_encounters_inventory_closed(bfm_mine_3047_encounters(mine->garden));
}

static int garden_encounter_events(BfmVillageMineEntrance *mine)
{
    BfmMisteriaEncounters *encounters = bfm_mine_3047_encounters(mine->garden);
    BfmMisteriaEncounterEvents events = bfm_misteria_encounters_take_events(encounters);
    if (mine->lake_sound) {
        if (events.sound) mine->lake_sound(mine->lake_sound_context, events.sound, 0);
        if (events.second_sound) mine->lake_sound(mine->lake_sound_context, events.second_sound, 0);
    }
    if (events.voice_events & BFM_FOREST_VOICE_STOP) {
        mine->stopped_generation = mine->voice_generation;
        mine->voice_stopped = 1;
        bfm_forest_voice_stop(mine->garden_voice);
    }
    if (events.voice_events & BFM_FOREST_VOICE_REQUEST) {
        if (!bfm_misteria_voice_request(&mine->garden_voice, mine->disc,
                events.voice_bank, events.voice_cue)) return 0;
        ++mine->voice_generation;
    }
    if (bfm_misteria_encounters_take_inventory_request(encounters)) {
        if (!mine->garden_bag_art)
            mine->garden_bag_art = bfm_field_item_menu_art_open(mine->disc, mine->scene,
                mine->scene_bytes, 0x5ce98, mine->main, mine->main_bytes, mine->tiles);
        if (!mine->garden_bag_art) return 0;
        bfm_field_forced_bag_begin(&mine->garden_bag);
    }
    return 1;
}

int bfm_village_mine_entrance_step(BfmVillageMineEntrance *mine, BfmGameplayRun *run,
                                   BfmFieldInput input, unsigned actor_tick)
{
    if (!mine) return 0;
    mine->bag_serviced = bfm_village_mine_bag_active(mine);
    if (mine->bag_serviced) return step_garden_bag(mine, input, run);
    if (mine->garden_voice) bfm_forest_voice_step(mine->garden_voice);
    const BfmVillagePlayer *p = bfm_village_mine_entrance_player(mine);
    BfmForestMessage *prior = mine->window;
    int using_box = mine->shaft && (mine->shaft->use.route || mine->shaft->cleanup);
    if (!using_box && !prior && mine->signs_unattended && input.square_pressed && bfm_village_motion_can_examine(mine->motion)) {
        int16_t point[3];
        mine->window = bfm_village_mine_props_read(mine->props, p->root.xyz, 1, NULL, point);
        if (mine->window && !bfm_village_motion_begin_read(mine->motion, point)) return 0;
    }
    int rescuing = mine->lake && (bfm_village_mine_lake_rescue_busy(mine->lake) ||
                                  bfm_mine_lake_rescue_busy(mine->rescue));
    int in_garden_event = mine->garden && bfm_misteria_encounters_talking(bfm_mine_3047_encounters(mine->garden));
    int clock_running = !using_box && !rescuing && !in_garden_event && !mine->window && (p->controlled || bfm_village_motion_ingress_clock_running(mine->motion)) &&
                        !bfm_village_motion_transfer(mine->motion) &&
                        (mine->save->flags[127 / 8] & (1u << (127 % 8)));
    bfm_village_motion_mine_props(mine->motion, mine->props, actor_tick);
    if (mine->wheels) bfm_village_motion_mine_begin_field(mine->motion, mine->wheels);
    int pad_yaw = bfm_village_mine_view_pad_yaw(mine->view);
    int locked = mine->switchback ? bfm_mine_lake_hurt_step(mine->hurt, run,
        prior ? (BfmFieldInput){0} : input, (unsigned)pad_yaw, actor_tick) : 0;
    if (locked < 0) return 0;
    if (mine->garden) {
        if (!bfm_mine_3047_player(mine->garden, run, prior ? (BfmFieldInput){0} : input,
                actor_tick, !prior, mine->lake_sound, mine->lake_sound_context)) return 0;
    } else if (mine->lake) {
        if (!bfm_village_mine_lake_player_scripted(mine->lake, run, input, pad_yaw, actor_tick,
                mine->lake_sound, mine->lake_sound_context, bfm_mine_lake_rescue_drives_player(mine->rescue)))
            return 0;
    } else if (mine->shaft) {
        if (!step_shaft(mine, run, mine->window ? (BfmFieldInput){0} : input, pad_yaw, actor_tick)) return 0;
    } else if (!locked && !(mine->switchback && prior) &&
        !bfm_village_motion_step_mine_field(mine->motion, input.x, input.y, pad_yaw,
            input.cross_pressed, input.cross_held, run)) return 0;
    if (mine->garden && bfm_mine_3047_defeated(mine->garden)) {
        BfmForestMessage *notice = NULL;
        BfmMisteriaLifeResult life = bfm_mine_3047_resolve(mine->garden, run, 0, &notice);
        if (life == BFM_MISTERIA_LIFE_ERROR) return 0;
        if (life == BFM_MISTERIA_RETRY)
            return bfm_village_mine_entrance_step_retry_world(mine, run, actor_tick, input);
        if (notice) mine->window = notice;
        if (!bfm_mine_3047_player(mine->garden, run, (BfmFieldInput){0}, actor_tick,
                0, mine->lake_sound, mine->lake_sound_context)) return 0;
    } else if (bfm_mine_lake_hurt_defeated(mine->hurt)) {
        BfmForestMessage *notice = NULL;
        BfmMineLakeLife life = bfm_mine_lake_hurt_resolve(mine->hurt, run, &mine->defeat,
            bfm_village_mine_view_camera(mine->view), 0, &notice);
        if (life == BFM_MINE_LAKE_LIFE_ERROR) return 0;
        if (life == BFM_MINE_LAKE_RETRY) {
            bfm_retry_screen_start_tumble(bfm_mine_lake_hurt_retry(mine->hurt));
            return bfm_village_mine_entrance_step_retry_world(mine, run, actor_tick, input);
        }
        if (notice) mine->window = notice;
    }
    if (clock_running) {
        bfm_village_clock_step(mine->save, 0);
        bfm_field_rest_stamina(mine->save, 0);
    }
    if (mine->garden) {
        if (!bfm_mine_3047_actors_sounding(mine->garden, run, input, actor_tick,
                bfm_forest_voice_status(mine->garden_voice), 0, mine->lake_sound,
                mine->lake_sound_context) || !garden_encounter_events(mine)) return 0;
    } else if (mine->switchback) {
        if (!step_switchback_actors(mine, run, actor_tick, input.camera_pressed, 0)) return 0;
    } else if (mine->lake) {
        if (!bfm_village_mine_lake_actors(mine->lake, run, input.camera_pressed,
                actor_tick, mine->lake_sound, mine->lake_sound_context, 0)) return 0;
        if (!step_rescue(mine, run)) return 0;
    } else if (mine->shaft) {
        bfm_village_mine_shaft_view_follow(mine->view, p->root.xyz);
    } else {
        bfm_village_mine_view_follow(mine->view, p->root.xyz, 0);
    }
    if (prior) {
        int box_page = mine->shaft && mine->shaft->use.wait_for_answer;
        if (box_page) {
            int direction = input.pressed_directions & 0x10 ? -1 : !!(input.pressed_directions & 0x40);
            if (bfm_field_message_choose(prior, direction, input.circle_pressed || input.triangle_pressed,
                                         input.cross_pressed) && mine->shaft_sound)
                mine->shaft_sound(mine->shaft_sound_context,
                    input.cross_pressed ? BFM_ROOM_ACCEPT_SOUND : BFM_ROOM_MOVE_SOUND, 0);
        }
        const BfmForestMessageFrame *frame = bfm_field_message_tick(prior, 0,
            input.cross_pressed, input.triangle_pressed);
        if (!frame || (frame->events & BFM_FOREST_VOICE_REQUEST)) return 0;
        if (frame->events & BFM_FOREST_MESSAGE_CLOSED) {
            if (box_page) bfm_woods_box_use_close(&mine->shaft->use, frame->choices ? frame->answer : 0);
            else if (mine->rescue && bfm_mine_lake_rescue_window(mine->rescue, NULL)) {
                if (!bfm_mine_lake_rescue_close(mine->rescue)) return 0;
            } else if (!mine->hurt && !mine->garden && !bfm_village_motion_end_read(mine->motion)) return 0;
            bfm_forest_message_free(prior);
            mine->window = NULL;
        }
    }
    if (mine->orb != mine->save->progress[0x48]) {
        mine->orb = mine->save->progress[0x48];
        if (!bfm_village_motion_mine_orb(mine->motion, mine->orb, mine->tiles)) return 0;
    }
    mine->age = actor_tick;
    return 1;
}

int bfm_village_mine_entrance_step_departure(BfmVillageMineEntrance *mine, BfmGameplayRun *run,
                                             unsigned actor_tick)
{
    if (!bfm_village_mine_entrance_departure(mine)) return 0;
    if (!mine->departing) {
        bfm_village_motion_woods_exit_script(mine->motion, 1);
        mine->departing = 1;
    }
    return bfm_village_mine_entrance_step(mine, run, (BfmFieldInput){0}, actor_tick);
}

unsigned bfm_village_mine_entrance_take_hit_sound(BfmVillageMineEntrance *mine)
{
    return mine && mine->switchback ? bfm_mine_lake_hurt_take_sound(mine->hurt) : 0;
}

static int draw_switchback(void *context, BfmBedroomFigure *figure, const BfmBedroomView *view)
{
    BfmVillageMineEntrance *mine = context;
    return bfm_village_mine_wheels_draw(mine->wheels, figure, view) &&
           bfm_village_switchback_props_draw(mine->switchback, figure, view) &&
           bfm_mine_lake_hurt_draw(mine->hurt, figure, view);
}

static int draw_shaft(void *context, BfmBedroomFigure *figure, const BfmBedroomView *view)
{
    BfmVillageMineEntrance *mine = context;
    return bfm_mine_shaft_fan_draw(mine->shaft->fan, figure, view) &&
           bfm_village_mine_props_draw(mine->props, figure, view) &&
           bfm_woods_3026_box_art_draw(mine->shaft->art, figure, view, mine->shaft->use.openness);
}

int bfm_village_mine_entrance_draw(BfmVillageMineEntrance *mine, uint32_t pixels[240][320])
{
    const BfmVillagePlayer *p = bfm_village_mine_entrance_player(mine);
    if (!p || !pixels || !bfm_village_motion_face(mine->motion, mine->tiles)) return 0;
    unsigned scale = mine->save->progress[0x23] & 0x80 ? BFM_HERO_MINI_SCALE : BFM_HERO_NORMAL_SCALE;
    if (mine->switchback) {
        BfmBedroomPose body = p->pose;
        unsigned visible = bfm_village_field_visible(&body, mine->save->flags);
        if (!bfm_mine_lake_hurt_body(mine->hurt, mine->main, mine->main_bytes, &body, &visible)) return 0;
        BfmBedroomRoot root = p->root;
        if (bfm_mine_lake_hurt_hides_shadow(mine->hurt)) root.shadow_visible = 0;
        return bfm_village_mine_view_draw_parts(mine->view, &root, &body, mine->save->flags,
            mine->age, visible, scale, pixels, draw_switchback, mine);
    }
    if (mine->garden) {
        BfmBedroomPose pose = p->pose;
        unsigned visible = bfm_village_field_visible(&pose, mine->save->flags);
        if (!bfm_mine_3047_body(mine->garden, &pose, &visible)) return 0;
        if (bfm_village_mine_entrance_retry(mine)) visible = 0;
        return bfm_village_mine_view_draw_parts(mine->view, &p->root, &pose, mine->save->flags,
            mine->age, visible, scale, pixels, bfm_mine_3047_draw_actors, mine->garden);
    }
    if (mine->lake)
        return bfm_village_mine_lake_draw(mine->lake, mine->age, scale, bfm_village_mine_entrance_retry(mine) != NULL, pixels);
    if (mine->shaft)
        return bfm_village_mine_view_draw(mine->view, &p->root, &p->pose, mine->save->flags,
            mine->age, scale, pixels, draw_shaft, mine);
    return bfm_village_mine_view_draw(mine->view, &p->root, &p->pose, mine->save->flags,
        mine->age, scale, pixels, bfm_village_mine_props_draw, mine->props);
}

const BfmForestMessageFrame *bfm_village_mine_entrance_page(const BfmVillageMineEntrance *mine)
{
    if (mine && mine->window) return bfm_forest_message_frame(mine->window);
    return mine && mine->garden ? bfm_misteria_encounters_page(bfm_mine_3047_encounters(mine->garden)) : NULL;
}

int bfm_village_mine_entrance_draw_window(const BfmVillageMineEntrance *mine, uint32_t pixels[240][320])
{
    if (!mine || !pixels) return 0;
    if (mine->bag_serviced)
        return bfm_field_forced_bag_draw(&mine->garden_bag, mine->garden_bag_art, mine->save, mine->tiles, pixels);
    const BfmForestMessageFrame *frame = bfm_village_mine_entrance_page(mine);
    if (!frame) return 1;
    const BfmBedroomRoot *speaker = NULL;
    if (mine->rescue && bfm_mine_lake_rescue_window(mine->rescue, &speaker) == BFM_LAKE_RESCUE_WINDOW_RESIDENT) {
        const BfmBedroomView *view = bfm_village_mine_view_projection(mine->view);
        int resident[3], hero[3];
        if (!speaker || !bfm_bedroom_project(view, speaker->xyz, resident) ||
            !bfm_bedroom_project(view, bfm_village_mine_entrance_player(mine)->root.xyz, hero)) return 0;
        return bfm_forest_message_art_draw_placed(mine->art, frame, (int16_t)(resident[0] - 160),
                                                 resident[0] >= hero[0], pixels);
    }
    return bfm_forest_message_art_draw_placed(mine->art, frame, 0, 0, pixels);
}
