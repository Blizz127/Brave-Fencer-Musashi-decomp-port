/* SPDX-License-Identifier: MIT */
#include "village_mine_misteria_award.h"
#include "field_waypoint.h"
#include "forest_lift.h"
#include "woods_twinpeak_stride.h"
#include "../pc_port/forest_player_bytes.h"

#include <stdlib.h>
#include <string.h>

enum PickupPhase {
    IDLE, QUEUE_TURN, FACE_FLOWER, QUEUE_PICKUP, CHECK_BAG, WAIT_BAG, CHECK_APPROACH, FACE_CAMERA,
    SHOW_FLOWER, LOWER_FLOWER, RESTORE_HEADING, OPEN_FAREWELL, FAREWELL, END_SCRIPT
};

struct BfmMineMisteriaAward {
    const uint8_t *page[4];
    size_t length[4];
    int16_t flower[3];
    unsigned item, heading;
    int mandatory, present_flower;
    unsigned hold_fields;
    enum PickupPhase phase;
    BfmMisteriaInteraction interaction;
    int body_ended;
};

static const uint8_t *mounted(const uint8_t *scene, size_t bytes, uint32_t address, size_t length)
{
    const uint32_t base = UINT32_C(0x80128158);
    if (address < base || address - base > bytes || length > bytes - (address - base)) return NULL;
    return scene + (address - base);
}

BfmMineMisteriaAward *bfm_mine_misteria_award_open(const uint8_t *scene, size_t bytes)
{
    if (!scene) return NULL;
    const uint8_t *flower = mounted(scene, bytes, UINT32_C(0x80188fa4), 20);
    const uint8_t *bloom = mounted(scene, bytes, UINT32_C(0x80188ab8), 64);
    const uint8_t *closed = mounted(scene, bytes, UINT32_C(0x80188af8), 24);
    if (!flower || u16le(flower+6) != 398 || !bloom || !closed ||
        u32le(bloom+16) != 59 || u32le(bloom+48) != 1 || u32le(closed+8) != 1) return NULL;
    const uint8_t *item = mounted(scene, bytes, u32le(bloom+20), 28);
    if (!item) return NULL;
    unsigned presentation = u16le(item);
    int reward = s16le(item+4);
    /* This room uses the overhead presentation with no walk to a pickup point. */
    enum { LAST_BAG_ITEM = 110 };
    if ((presentation & 255u) != 0 || s16le(item+22) != 0 ||
        reward <= 0 || reward > LAST_BAG_ITEM) return NULL;

    /* Each complete text stream ends before the following mounted page. Its
     * voice and portrait commands can contain zero-valued operands. */
    uint32_t notice = u32le(item+24), farewell = u32le(bloom+52), wait = u32le(closed+12);
    uint32_t end = UINT32_C(0x80188d78);
    if (farewell >= wait || wait >= end || !mounted(scene, bytes, farewell, end-farewell))
        return NULL;
    if (notice && (notice >= farewell || !mounted(scene, bytes, notice, farewell-notice)))
        return NULL;
    BfmMineMisteriaAward *a = calloc(1, sizeof *a);
    if (!a) return NULL;
    if (notice) {
        a->page[BFM_MISTERIA_FOUND] = mounted(scene, bytes, notice, farewell-notice);
        a->length[BFM_MISTERIA_FOUND] = farewell-notice;
    }
    a->page[BFM_MISTERIA_MAYOR] = mounted(scene, bytes, farewell, wait-farewell);
    a->length[BFM_MISTERIA_MAYOR] = wait-farewell;
    a->page[BFM_MISTERIA_NOT_BLOSSOMED] = mounted(scene, bytes, wait, end-wait);
    a->length[BFM_MISTERIA_NOT_BLOSSOMED] = end-wait;
    for (unsigned i = 0; i < 3; ++i) a->flower[i] = s16le(flower+2*i);
    a->item = (unsigned)reward;
    a->mandatory = (presentation & 0x8000u) != 0;
    uint32_t actor_class = u32le(item+8);
    a->present_flower = actor_class && actor_class == u16le(flower+6) &&
                        s16le(item+12) == s16le(flower+8);
    return a;
}

void bfm_mine_misteria_award_free(BfmMineMisteriaAward *a)
{
    free(a);
}

int bfm_mine_misteria_award_active(const BfmMineMisteriaAward *a)
{
    return a && a->phase != IDLE;
}

static int open_page(const BfmMineMisteriaAward *a, BfmMisteriaPage page, BfmSaveRecord *save,
                     BfmMisteriaAwardFrame *frame)
{
    frame->page = page;
    frame->opened = bfm_field_message_borrow_flags(a->page[page], a->length[page], save->flags);
    return frame->opened != NULL;
}

int bfm_mine_misteria_award_begin(BfmMineMisteriaAward *a, BfmMisteriaInteraction interaction,
    BfmSaveRecord *save, BfmMisteriaAwardFrame *frame)
{
    if (!a || a->phase != IDLE || !save || !frame ||
        (interaction != BFM_MISTERIA_CLOSED && interaction != BFM_MISTERIA_FLOWERING)) return 0;
    *frame = (BfmMisteriaAwardFrame){0};
    if (interaction == BFM_MISTERIA_CLOSED && !open_page(a,BFM_MISTERIA_NOT_BLOSSOMED,save,frame))
        return 0;
    a->interaction = interaction;
    a->phase = QUEUE_TURN;
    a->body_ended = 0;
    return 1;
}

static int turn_to(BfmBedroomRoot *root, int x, int z)
{
    return bfm_twinpeak_turn(root, bfm_waypoint_heading(root->xyz[0]-x,root->xyz[2]-z));
}

static int carry(const BfmVillagePlayer *player, const BfmSaveRecord *save, int16_t xyz[3])
{
    BfmForestTransform model;
    unsigned scale = save->progress[0x23] & 0x80 ? BFM_HERO_MINI_SCALE : BFM_HERO_NORMAL_SCALE;
    const uint8_t *pose = player->pose.pose;
    if (!pose || !bfm_bedroom_figure_attachment_root(&player->root, player->pose.pitch,
                                                      scale, NULL, &model)) return 0;
    int16_t offset[3];
    for (unsigned i=0; i<3; ++i) offset[i] = pose[i] < 128 ? pose[i] : (int)pose[i] - 256;
    bfm_forest_lift_world(&model, offset, xyz);
    return 1;
}

static int receive_item(BfmSaveRecord *save, BfmGameplayRun *run, unsigned item)
{
    int slot = bfm_save_inventory_space(save);
    if (slot < 0 || !bfm_save_add_item(save,item)) return 0;
    if (run) {
        run->banks.variables[47+slot] = save->variables[47+slot];
        memcpy(run->banks.variables+20+2*slot, save->variables+20+2*slot, 2);
    }
    return 1;
}

int bfm_mine_misteria_award_step(BfmMineMisteriaAward *a, BfmVillageMotion *motion,
    const BfmBedroomView *view, int page_closed, int inventory_closed, BfmSaveRecord *save,
    BfmGameplayRun *run, BfmMisteriaAwardFrame *frame)
{
    if (!a || !motion || !view || !save || !frame || a->phase == IDLE) return 0;
    const BfmVillagePlayer *player = bfm_village_motion_player(motion);
    if (!player) return 0;
    *frame = (BfmMisteriaAwardFrame){0};
    BfmBedroomRoot root = player->root;
    root.locomotion_edge = BFM_TRAVEL_NONE;
    const uint32_t raise = UINT32_C(0x800d5da8), lower = UINT32_C(0x800d5dc0);
    uint32_t body = 0;
    int ended = a->body_ended;
    switch (a->phase) {
    case QUEUE_TURN:
        a->phase = FACE_FLOWER;
        break;
    case FACE_FLOWER:
        if (turn_to(&root, a->flower[0], a->flower[2]) &&
            a->interaction == BFM_MISTERIA_FLOWERING) {
            a->heading = root.yaw;
            a->phase = QUEUE_PICKUP;
        }
        break;
    case QUEUE_PICKUP:
        a->phase = CHECK_BAG;
        break;
    case CHECK_BAG:
        if (bfm_save_inventory_space(save) < 0) {
            if (a->mandatory) {
                frame->request_inventory = 1;
                a->phase = WAIT_BAG;
            } else a->phase = OPEN_FAREWELL;
        } else a->phase = CHECK_APPROACH;
        break;
    case WAIT_BAG:
        if (!inventory_closed) return 1;
        if (bfm_save_inventory_space(save) < 0) {
            frame->request_inventory = 1;
            return 1;
        }
        /* The player had already finished checking the bag when the menu
         * took over. Its first resumed field handles the zero approach. */
        a->phase = FACE_CAMERA;
        break;
    case CHECK_APPROACH:
        a->phase = FACE_CAMERA;
        break;
    case FACE_CAMERA:
        if (turn_to(&root, (int16_t)view->eye[0], (int16_t)view->eye[2])) {
            frame->sound = 2115;
            if (a->page[BFM_MISTERIA_FOUND]) frame->page = BFM_MISTERIA_FOUND;
            a->hold_fields = 33;
            body = raise;
            a->phase = SHOW_FLOWER;
        }
        break;
    case SHOW_FLOWER:
        /* The carried actor samples the raised pose before today's body
         * update. The last such sample is on the notice's closing field. */
        if (a->present_flower) {
            if (!carry(player,save,frame->carried_xyz)) return 0;
            frame->attach = 1;
        }
        if (!a->page[BFM_MISTERIA_FOUND]) page_closed = --a->hold_fields == 0;
        body = page_closed ? lower : raise;
        if (page_closed) a->phase = LOWER_FLOWER;
        break;
    case LOWER_FLOWER:
        body = lower;
        if (a->body_ended) {
            if (!receive_item(save,run,a->item)) return 0;
            frame->harvest = 1;
            a->phase = RESTORE_HEADING;
        }
        break;
    case RESTORE_HEADING:
        body = lower;
        if (!bfm_twinpeak_turn(&root,a->heading)) break;
        /* fall through */
    case OPEN_FAREWELL:
        a->phase = FAREWELL;
        frame->page = BFM_MISTERIA_MAYOR;
        break;
    case FAREWELL:
        if (page_closed) a->phase = END_SCRIPT;
        break;
    case END_SCRIPT:
        if (a->interaction == BFM_MISTERIA_CLOSED) turn_to(&root,a->flower[0],a->flower[2]);
        if (!bfm_village_motion_staged(motion,&root) || !bfm_village_motion_release_staged_field(motion))
            return 0;
        if (a->interaction == BFM_MISTERIA_FLOWERING) {
            save->progress[8] = 230;
            memset(save->progress+9, 0, 3);
            if (run && run->has_player) memcpy(run->player.record+8, save->progress+8, 4);
        }
        a->phase = IDLE;
        frame->finish = 1;
        return 1;
    default:
        return 0;
    }
    if (body) {
        if (!bfm_village_motion_staged_program(motion,&root,body,&ended)) return 0;
    } else if (!bfm_village_motion_staged(motion,&root)) return 0;
    a->body_ended = ended;
    /* The closed-flower script can finish its spoken page before its turn
     * has settled. The actor then releases the partly turned player. */
    if (a->interaction == BFM_MISTERIA_CLOSED && page_closed) a->phase = END_SCRIPT;
    if (frame->page && !open_page(a,frame->page,save,frame)) return 0;
    return 1;
}
