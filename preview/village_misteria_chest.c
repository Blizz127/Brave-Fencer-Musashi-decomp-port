/* SPDX-License-Identifier: MIT */
#include "village_misteria_chest.h"
#include "field_waypoint.h"
#include "woods_twinpeak_stride.h"
#include "../pc_port/forest_player_bytes.h"

#include <stdlib.h>
#include <string.h>

enum { CASE, LID, PARTS, KEYS = 32 };
enum LidMotion { REST, OPENING, CLOSING };
static const uint32_t scene_base = UINT32_C(0x80128158);

typedef struct {
    const uint8_t *message;
    size_t bytes;
    unsigned item;
} ChestOffer;

typedef struct {
    ChestOffer offers[2];
    const uint8_t *refusal, *collection, *figure;
    size_t refusal_bytes;
    unsigned once_flag, open_fields, close_fields;
} ChestProgram;

typedef enum {
    CHEST_INACTIVE, CHEST_OPEN_DELAY, CHEST_AWARD_QUEUED, CHEST_PLAYER_WORKING,
    CHEST_REFUSAL_SHOWING, CHEST_CLOSE_DELAY, CHEST_FINISH_NEXT_FIELD
} ChestTapePhase;

typedef enum {
    CHEST_NO_EVENT, CHEST_OPEN_LID, CHEST_START_PLAYER, CHEST_OPEN_REFUSAL,
    CHEST_CLOSE_LID, CHEST_FINISHED
} ChestTapeEvent;

typedef struct {
    ChestTapePhase phase;
    unsigned remaining;
    ChestOffer offer;
} ChestTape;

typedef struct {
    MusashiForestPlayerMesh *mesh;
    BfmForestGuardBox box;
    BfmForestTransform root;
} ChestPart;

typedef enum {
    CHEST_AWARD_IDLE, CHEST_AWARD_CHECK_BAG, CHEST_AWARD_CHECK_OFFSET,
    CHEST_AWARD_FACE_CAMERA, CHEST_AWARD_NOTICE, CHEST_AWARD_LOWER,
    CHEST_AWARD_RESTORE_YAW
} ChestAwardPhase;

typedef struct {
    ChestAwardPhase phase;
    unsigned item, original_yaw;
    int lower_ended;
} BfmMisteriaChestAward;

typedef struct {
    unsigned sound;
    unsigned open_page;
    unsigned credited;
    unsigned status; /* 1 returns the opened chest, 2 asks it to close. */
} BfmMisteriaChestAwardEvent;

struct BfmMisteriaChest {
    BfmMisteriaChestAward award;
    unsigned player_result;
    ChestPart parts[PARTS];
    ChestProgram program;
    ChestTape tape;
    BfmSaveRecord *save;
    const uint8_t *closed_pose, *open_pose, *opening[KEYS], *closing[KEYS], *tips;
    const uint8_t *lid_pose;
    unsigned yaw, lid_field;
    enum LidMotion lid_motion;
    int sealed, lid_solid, accepted;
};

/* The room director installs this after its own field, using its selected
 * item and the current player facing. */
static int chest_award_start(BfmMisteriaChestAward *award, unsigned item,
                             const BfmVillageMotion *motion)
{
    const BfmVillagePlayer *player = bfm_village_motion_player(motion);
    if (!award || !player || award->phase != CHEST_AWARD_IDLE ||
        (item != 45 && item != 46)) return 0;
    *award = (BfmMisteriaChestAward){.phase=CHEST_AWARD_CHECK_BAG, .item=item,
                                     .original_yaw=player->root.yaw};
    return 1;
}

/* Consume one hero field. Ownership of the actual notice and its dismissal
 * remains with the room. The chest's own tape handles refusal or success. */
static int chest_award_step(BfmMisteriaChestAward *award, BfmVillageMotion *motion,
                            const int32_t eye[3], int page_closed,
                            BfmSaveRecord *save, BfmGameplayRun *run,
                            BfmMisteriaChestAwardEvent *event)
{
    if (!award || !motion || !eye || !save || !event) return 0;
    *event = (BfmMisteriaChestAwardEvent){0};
    BfmBedroomRoot foot = bfm_village_motion_player(motion)->root;
    foot.locomotion_edge = BFM_TRAVEL_NONE;
    int ended = 0;
    switch (award->phase) {
    case CHEST_AWARD_CHECK_BAG:
        if (!bfm_village_motion_step_field(motion,0,0,0,run)) return 0;
        if (bfm_save_inventory_space(save) < 0) {
            award->phase = CHEST_AWARD_IDLE;
            event->status = 2;
        } else {
            award->phase = CHEST_AWARD_CHECK_OFFSET;
        }
        return 1;

    case CHEST_AWARD_CHECK_OFFSET:
        /* This pickup has no walk-to offset or attached item model. */
        if (!bfm_village_motion_step_field(motion,0,0,0,run)) return 0;
        award->phase = CHEST_AWARD_FACE_CAMERA;
        return 1;

    case CHEST_AWARD_FACE_CAMERA: {
        int heading = bfm_waypoint_heading(foot.xyz[0] - (int16_t)eye[0],
                                           foot.xyz[2] - (int16_t)eye[2]);
        if (!bfm_twinpeak_turn(&foot,(unsigned)heading))
            return bfm_village_motion_staged(motion,&foot);
        if (!bfm_village_motion_staged_program(motion,&foot,UINT32_C(0x800d5da8),&ended))
            return 0;
        event->sound = 0x843;
        event->open_page = 1;
        award->phase = CHEST_AWARD_NOTICE;
        return 1;
    }

    case CHEST_AWARD_NOTICE:
        if (!page_closed)
            return bfm_village_motion_staged_program(motion,&foot,UINT32_C(0x800d5da8),&ended);
        if (!bfm_village_motion_staged_program(motion,&foot,UINT32_C(0x800d5dc0),&ended))
            return 0;
        award->lower_ended = ended;
        award->phase = CHEST_AWARD_LOWER;
        return 1;

    case CHEST_AWARD_LOWER: {
        /* The action samples the previous field's body marker. */
        int may_credit = award->lower_ended;
        if (!bfm_village_motion_staged_program(motion,&foot,UINT32_C(0x800d5dc0),&ended))
            return 0;
        award->lower_ended = ended;
        if (!may_credit) return 1;
        if (!bfm_village_motion_finish_staged_program(motion)) return 0;
        int slot = bfm_save_inventory_space(save);
        if (slot < 0 || !bfm_save_add_item(save,award->item)) return 0;
        if (run) {
            run->banks.variables[47+slot] = save->variables[47+slot];
            memcpy(run->banks.variables+20+2*slot,save->variables+20+2*slot,2);
        }
        event->credited = 1;
        award->phase = CHEST_AWARD_RESTORE_YAW;
        return 1;
    }

    case CHEST_AWARD_RESTORE_YAW: {
        int aligned = bfm_twinpeak_turn(&foot,award->original_yaw);
        if (!bfm_village_motion_staged(motion,&foot)) return 0;
        if (aligned) {
            award->phase = CHEST_AWARD_IDLE;
            event->status = 1;
        }
        return 1;
    }

    default:
        return 0;
    }
}

static const uint8_t *chest_span(const uint8_t *payload, size_t bytes, uint32_t base,
                                 uint32_t address, size_t count)
{
    if (!payload || address < base || count > bytes || address - base > bytes - count)
        return NULL;
    return payload + (address - base);
}

static int chest_has_flag(const BfmSaveRecord *save, unsigned flag)
{
    return (save->flags[flag / 8] & (1u << (flag % 8))) != 0;
}

static int chest_program_mount(ChestProgram *program, const uint8_t *scene, size_t scene_bytes,
                               const uint8_t *main, size_t main_bytes,
                               uint32_t descriptor_address)
{
    const uint32_t scene_base = UINT32_C(0x80128158), main_base = UINT32_C(0x800cedf8);
    const uint8_t *desc = chest_span(scene,scene_bytes,scene_base,descriptor_address,16);
    const uint8_t *tape = chest_span(scene,scene_bytes,scene_base,UINT32_C(0x801b63c8),80);
    const uint8_t *flags = chest_span(scene,scene_bytes,scene_base,UINT32_C(0x801b61d0),38*4);
    const uint8_t *figure = chest_span(main,main_bytes,main_base,UINT32_C(0x8010f59c),3);
    if (!desc || !tape || !flags || !figure || u16le(desc+8) || u16le(desc+10) >= 38 ||
        u16le(desc+12) >= 33 || u32le(tape+8) != 15 || u32le(tape+64) != 15)
        return 0;

    ChestProgram mounted = { .collection = flags, .figure = figure,
                             .open_fields = u32le(tape+12), .close_fields = u32le(tape+68),
                             .refusal_bytes = 130 };
    mounted.refusal = chest_span(main,main_bytes,main_base,u32le(tape+52),mounted.refusal_bytes);
    if (!mounted.refusal || mounted.refusal[0] != 5 || mounted.refusal[mounted.refusal_bytes-1] ||
        !mounted.open_fields || !mounted.close_fields) return 0;
    for (unsigned i = 0; i < 38; ++i)
        if (u32le(flags+4*i) >= sizeof(((BfmSaveRecord *)0)->flags)*8) return 0;
    mounted.once_flag = u32le(flags+4*u16le(desc+10));
    for (unsigned i = 0; i < 2; ++i) {
        uint32_t catalog = i ? UINT32_C(0x801b6318) : UINT32_C(0x801b6294);
        const uint8_t *item = chest_span(scene,scene_bytes,scene_base,catalog+4*u16le(desc+12),4);
        size_t n = i ? 164u : 61u;
        const uint8_t *page = chest_span(scene,scene_bytes,scene_base,u32le(desc+4*i),n);
        if (!item || !page || !u32le(item) || u32le(item)>110 || page[0]!=5 || page[n-1])
            return 0;
        mounted.offers[i] = (ChestOffer){ .message = page, .bytes = n, .item = u32le(item) };
    }
    *program = mounted;
    return 1;
}

static ChestTapeEvent chest_tape_begin(ChestTape *tape, const ChestProgram *program,
                                       const BfmSaveRecord *save)
{
    if (tape->phase != CHEST_INACTIVE || chest_has_flag(save,program->once_flag))
        return CHEST_NO_EVENT;
    *tape = (ChestTape){ .phase = CHEST_OPEN_DELAY, .remaining = program->open_fields,
                         .offer = program->offers[chest_has_flag(save,0x1d)] };
    return CHEST_OPEN_LID;
}

/* The collection service marks the Mom Minku figure for sale once all 38
 * treasure flags are present. Preserve the player's adjusted shop price on reentry. */
static void chest_collection_finish(const ChestProgram *p, BfmSaveRecord *save, BfmGameplayRun *run)
{
    const unsigned offer = 0x26, variable = 0x62 + offer, price = 2*(offer-1);
    if (save->variables[variable]&0x80u) return;
    for (unsigned i = 0; i < 38; ++i)
        if (!chest_has_flag(save,u32le(p->collection+4*i))) return;
    save->variables[variable] = p->figure[2] | 0x80u;
    save->figure_prices[price] = p->figure[0];
    save->figure_prices[price+1] = p->figure[1];
    if (run) {
        run->banks.variables[variable] = save->variables[variable];
        run->banks.figure_prices[price] = save->figure_prices[price];
        run->banks.figure_prices[price+1] = save->figure_prices[price+1];
    }
}

/* Service once per real room update after the hero/window. Zero means the hero
 * is still busy. Only its terminal results 1 (accepted) and 2 (full) ordinarily
 * release the queue. A newly opened message starts consuming input next field. */
static ChestTapeEvent chest_tape_step(ChestTape *tape, const ChestProgram *program,
                                     BfmSaveRecord *save, BfmGameplayRun *run,
                                     unsigned player_result, int refusal_closed)
{
    switch (tape->phase) {
    case CHEST_INACTIVE:
        break;
    case CHEST_OPEN_DELAY:
        if (!--tape->remaining) tape->phase = CHEST_AWARD_QUEUED;
        break;
    case CHEST_AWARD_QUEUED:
        tape->phase = CHEST_PLAYER_WORKING;
        return CHEST_START_PLAYER;
    case CHEST_PLAYER_WORKING:
        if (!player_result) break;
        if (player_result == 1) {
            unsigned flag = program->once_flag;
            uint8_t mask = (uint8_t)(1u << (flag % 8));
            save->flags[flag/8] |= mask;
            if (run) run->story_flags[flag/8] |= mask;
            tape->phase = CHEST_FINISH_NEXT_FIELD;
        } else {
            tape->phase = CHEST_REFUSAL_SHOWING;
            return CHEST_OPEN_REFUSAL;
        }
        break;
    case CHEST_REFUSAL_SHOWING:
        if (refusal_closed) {
            tape->phase = CHEST_CLOSE_DELAY;
            tape->remaining = program->close_fields;
            return CHEST_CLOSE_LID;
        }
        break;
    case CHEST_CLOSE_DELAY:
        if (!--tape->remaining) tape->phase = CHEST_FINISH_NEXT_FIELD;
        break;
    case CHEST_FINISH_NEXT_FIELD:
        if (chest_has_flag(save,program->once_flag)) chest_collection_finish(program,save,run);
        tape->phase = CHEST_INACTIVE;
        return CHEST_FINISHED;
    }
    return CHEST_NO_EVENT;
}

static const uint8_t *mounted(const uint8_t *scene, size_t bytes, uint32_t address, size_t length)
{
    return chest_span(scene,bytes,scene_base,address,length);
}

static const uint8_t *key(const uint8_t *scene, size_t bytes, const uint8_t *entry)
{
    uint32_t address = u32le(entry);
    return address >> 24 == 0x81 && u32le(entry + 4) == 1 ?
        mounted(scene, bytes, address & ~UINT32_C(0x01000000), 8) : NULL;
}

static int clip(const uint8_t *scene, size_t bytes, uint32_t address,
                const uint8_t **frames, unsigned count, unsigned ending)
{
    const uint8_t *rows = mounted(scene, bytes, address, 8 * (count + 1));
    if (!rows || u32le(rows + 8 * count) || u32le(rows + 8 * count + 4) != ending) return 0;
    for (unsigned i = 0; i < count; ++i) {
        frames[i] = key(scene, bytes, rows + 8*i);
        if (!frames[i]) return 0;
    }
    return 1;
}

static int load_part(ChestPart *part, const uint8_t *scene, size_t bytes, uint32_t address)
{
    const uint8_t *profile = mounted(scene, bytes, address, 52);
    if (!profile || u16le(profile) != 10 || !(u16le(profile+2) & 0x0800)) return 0;
    const uint8_t *shape = mounted(scene, bytes, u32le(profile+8), 16);
    if (!shape || u32le(shape)) return 0;
    for (unsigned i = 0; i < 3; ++i) {
        part->box.low[i] = s16le(shape + 4*i + 4);
        part->box.high[i] = s16le(shape + 4*i + 6);
        if (part->box.low[i] > part->box.high[i]) return 0;
    }
    unsigned parts = 0;
    part->mesh = musashi_forest_player_mesh_from_table(scene, bytes, scene_base,
                                                        u32le(profile+4), &parts);
    return part->mesh && parts == 1;
}

BfmMisteriaChest *bfm_misteria_chest_open(const uint8_t *scene, size_t bytes,
                                           const uint8_t *main, size_t main_bytes, BfmSaveRecord *save)
{
    const uint32_t header = UINT32_C(0x80188ba8);
    const uint8_t *binding = mounted(scene, bytes, UINT32_C(0x801848d4), 4);
    const uint8_t *room = mounted(scene, bytes, header, 0xbc);
    if (!binding || !room || !save || u32le(binding) != header) return NULL;
    uint32_t first = u32le(room+0xb4), end = u32le(room+0xb8);
    if (end <= first || (end-first)%20) return NULL;
    const uint8_t *row = mounted(scene, bytes, first, end-first);
    if (!row) return NULL;
    size_t off = 0;
    while (off < end-first && u16le(row+off+6) && u16le(row+off+6) != 142) off += 20;
    if (off == end-first || u16le(row+off+6) != 142) return NULL;
    row += off;
    BfmMisteriaChest *chest = calloc(1, sizeof *chest);
    if (!chest) return NULL;
    chest->save = save;
    if (!chest_program_mount(&chest->program,scene,bytes,main,main_bytes,u32le(row+16))) goto fail;
    if (!load_part(&chest->parts[CASE],scene,bytes,UINT32_C(0x801b6168)) ||
        !load_part(&chest->parts[LID],scene,bytes,UINT32_C(0x801b619c)) ||
        !clip(scene,bytes,UINT32_C(0x801b6940),&chest->closed_pose,1,0xffff) ||
        !clip(scene,bytes,UINT32_C(0x801b6b60),&chest->open_pose,1,0xfffe) ||
        !clip(scene,bytes,UINT32_C(0x801b6950),chest->opening,KEYS,0xfffe) ||
        !clip(scene,bytes,UINT32_C(0x801b6a58),chest->closing,KEYS,0xfffe)) goto fail;
    chest->tips = mounted(scene,bytes,UINT32_C(0x801b6490),16);
    if (!chest->tips) goto fail;
    int16_t xyz[3] = {s16le(row),s16le(row+2),s16le(row+4)};
    chest->yaw = u16le(row+12) & 4095u;
    bfm_forest_actor_root(chest->yaw,xyz,&chest->parts[CASE].root);
    bfm_forest_actor_root(chest->yaw+2048,xyz,&chest->parts[LID].root);
    chest->sealed = chest->lid_solid = !chest_has_flag(save,chest->program.once_flag);
    chest->lid_pose = chest->sealed ? chest->closed_pose : chest->open_pose;
    return chest;
fail:
    bfm_misteria_chest_free(chest);
    return NULL;
}

void bfm_misteria_chest_free(BfmMisteriaChest *chest)
{
    if (chest) {
        for (unsigned i = 0; i < PARTS; ++i) musashi_forest_player_mesh_free(chest->parts[i].mesh);
        free(chest);
    }
}

int bfm_misteria_chest_draw(void *context, BfmBedroomFigure *figure, const BfmBedroomView *view)
{
    const BfmMisteriaChest *chest = context;
    if (!chest || !figure || !view) return 0;
    /* Both model culls project the world placement, before the lid joint. */
    const int32_t *xyz = chest->parts[CASE].root.translation;
    int16_t center[3] = {(int16_t)xyz[0], (int16_t)xyz[1], (int16_t)xyz[2]};
    int projected[3];
    if (!bfm_bedroom_project_packet(view,center,projected) || projected[0] <= 160-200 ||
        projected[0] > 160+200 || projected[1] <= 120-200 || projected[1] > 120+200)
        return 1;
    BfmForestPose pose = {0};
    bfm_forest_actor_root(0,(const int16_t[3]){0},&pose.local[0]);
    for (unsigned i = 0; i < PARTS; ++i) {
        if (i == LID && !bfm_forest_actor_pose_decode(chest->lid_pose,8,1,&pose)) return 0;
        BfmForestActor actor = {.root=&chest->parts[i].root, .mesh=chest->parts[i].mesh,
                                .pose=&pose, .visible_parts=1};
        if (!bfm_bedroom_figure_add_actor(figure,view,&actor,NULL,NULL,0)) return 0;
    }
    return 1;
}

int bfm_misteria_chest_shape(const BfmMisteriaChest *chest, unsigned part,
                             const BfmForestGuardBox **box, const BfmForestTransform **root)
{
    if (!chest || !box || !root || part >= PARTS || (part == LID && !chest->lid_solid)) return 0;
    *box = &chest->parts[part].box;
    *root = &chest->parts[part].root;
    return 1;
}

/* Keep the resolved point for the second chest part, then begin the
 * next pass at the player foot after its separation impulse. */
static int chest_body_pass(const BfmForestGuardBox *box, const BfmForestTransform *body,
    const int16_t previous[3], int16_t trial[3], int16_t proposed[3], unsigned field_tick, int airborne)
{
    if (!box || !body || !previous || !trial || !proposed) return 0;
    int16_t start[3] = {previous[0], (int16_t)(previous[1] - 16), previous[2]};
    unsigned quarter = (field_tick >> 5) & 3;
    int push_x = quarter < 2 ? 7 : 8, push_z = quarter == 2 ? 7 : 8;
    int16_t end[3] = {trial[0], (int16_t)(trial[1] - 16), trial[2]};
    int16_t center[3], normal[3], resolved[3];
    if (!bfm_forest_guard_contact_point(box, body, start, end, center, resolved, normal))
        return 0;
    int entered = bfm_forest_body_slide_on_entry(box, body, start, end, resolved);
    trial[0] = resolved[0];
    trial[1] = (int16_t)(resolved[1] + 16);
    trial[2] = resolved[2];
    if (entered) {
        proposed[0] = resolved[0];
        proposed[1] = (int16_t)(resolved[1] + 16);
        proposed[2] = resolved[2];
    }
    if (!entered || normal[1] < -2048 || normal[1] > 2048) {
        const int16_t *side = entered || airborne ? resolved : start;
        proposed[0] = (int16_t)(resolved[0] + (center[0] >= side[0] ? -push_x : push_x));
        proposed[2] = (int16_t)(resolved[2] + (center[2] >= side[2] ? -push_z : push_z));
    }
    return 1;
}

int bfm_misteria_chest_body_except(const BfmMisteriaChest *chest, const int16_t previous[3],
                                  int16_t foot[3], unsigned tick, int airborne, int skipped_part)
{
    if (!chest || !previous || !foot) return 0;
    unsigned contacts = 0;
    for (unsigned pass = 0; pass < (airborne ? 1u : 2u); ++pass) {
        int16_t trial[3] = {foot[0], foot[1], foot[2]};
        for (unsigned i = 0; i < PARTS; ++i) {
            const BfmForestGuardBox *box;
            const BfmForestTransform *root;
            if ((int)i != skipped_part && bfm_misteria_chest_shape(chest,i,&box,&root))
                contacts |= chest_body_pass(box,root,previous,trial,foot,tick,airborne);
        }
    }
    return contacts != 0;
}

int bfm_misteria_chest_body(const BfmMisteriaChest *chest, const int16_t previous[3],
                            int16_t foot[3], unsigned tick, int airborne)
{
    return bfm_misteria_chest_body_except(chest,previous,foot,tick,airborne,-1);
}

static void world_point(const BfmForestTransform *model, const uint8_t *point, int16_t out[3])
{
    for (unsigned i = 0; i < 3; ++i) {
        int64_t dot = 0;
        for (unsigned j = 0; j < 3; ++j) dot += (int64_t)model->rotation[i][j] * s16le(point + 2*j);
        out[i] = (int16_t)(model->translation[i] + dot/4096 - (dot%4096 < 0));
    }
}

int bfm_misteria_chest_use(BfmMisteriaChest *chest, const BfmForestTransform *hero,
                          const int16_t foot[3], int square_pressed)
{
    if (!chest || !hero || !foot || !square_pressed || !chest->sealed || chest->accepted) return 0;
    const ChestPart *body = &chest->parts[CASE];
    int16_t from[3], to[3], center[3];
    world_point(hero,chest->tips,from);
    world_point(hero,chest->tips+8,to);
    if (!bfm_forest_guard_contact(&body->box,&body->root,from,to,center)) return 0;
    int dx = body->root.translation[0]-foot[0], dz = body->root.translation[2]-foot[2];
    unsigned delta = (bfm_waypoint_heading(dx,dz) - chest->yaw) & 4095u;
    if (delta >= 768 && delta <= 4096-768) return 0;
    chest->accepted = 1;
    return 1;
}

static void move_lid(BfmMisteriaChest *chest, enum LidMotion motion)
{
    chest->lid_motion = motion;
    chest->lid_field = 0;
    chest->lid_solid = motion == CLOSING;
}

static void step_lid(BfmMisteriaChest *chest)
{
    if (chest->lid_motion == REST) return;
    if (chest->lid_field == KEYS) {
        chest->lid_pose = chest->lid_motion == OPENING ? chest->open_pose : chest->closed_pose;
        chest->lid_motion = REST;
        return;
    }
    const uint8_t **clip = chest->lid_motion == OPENING ? chest->opening : chest->closing;
    chest->lid_pose = clip[chest->lid_field++];
}

int bfm_misteria_chest_active(const BfmMisteriaChest *chest)
{
    return chest && chest->accepted;
}

int bfm_misteria_chest_player(BfmMisteriaChest *chest, BfmVillageMotion *motion,
                              const BfmBedroomView *view, int page_closed, BfmGameplayRun *run,
                              BfmMisteriaChestFrame *frame)
{
    if (!chest || !motion || !view || !frame || !chest->accepted) return 0;
    *frame = (BfmMisteriaChestFrame){0};
    if (chest->award.phase == CHEST_AWARD_IDLE) {
        return bfm_village_motion_step_field(motion,0,0,0,run);
    }
    BfmMisteriaChestAwardEvent event;
    if (!chest_award_step(&chest->award,motion,view->eye,page_closed,chest->save,run,&event))
        return 0;
    chest->player_result = event.status;
    frame->sound = event.sound;
    if (event.open_page) {
        const ChestOffer *offer = &chest->tape.offer;
        frame->opened = bfm_field_message_borrow_flags(offer->message,offer->bytes,chest->save->flags);
        if (!frame->opened) return 0;
    }
    return 1;
}

int bfm_misteria_chest_actors(BfmMisteriaChest *chest, BfmVillageMotion *motion,
                              int page_closed, BfmGameplayRun *run, BfmMisteriaChestFrame *frame)
{
    if (!chest || !motion || !frame) return 0;
    *frame = (BfmMisteriaChestFrame){0};
    if (!chest->accepted) return 1;
    ChestTapeEvent event = chest->tape.phase == CHEST_INACTIVE ?
        chest_tape_begin(&chest->tape,&chest->program,chest->save) :
        chest_tape_step(&chest->tape,&chest->program,chest->save,run,chest->player_result,page_closed);
    chest->player_result = 0;
    switch (event) {
    case CHEST_OPEN_LID:
        move_lid(chest,OPENING);
        frame->sound = 0x5bf;
        break;
    case CHEST_START_PLAYER:
        if (!chest_award_start(&chest->award,chest->tape.offer.item,motion)) return 0;
        break;
    case CHEST_OPEN_REFUSAL:
        frame->opened = bfm_field_message_borrow_flags(chest->program.refusal,
                                                      chest->program.refusal_bytes,chest->save->flags);
        if (!frame->opened) return 0;
        break;
    case CHEST_CLOSE_LID:
        move_lid(chest,CLOSING);
        break;
    case CHEST_FINISHED:
        if (!bfm_village_motion_release_staged_field(motion)) return 0;
        chest->accepted = 0;
        chest->sealed = !chest_has_flag(chest->save,chest->program.once_flag);
        break;
    case CHEST_NO_EVENT:
        break;
    }
    step_lid(chest);
    return 1;
}
