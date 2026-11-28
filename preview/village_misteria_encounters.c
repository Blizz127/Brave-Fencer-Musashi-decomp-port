/* SPDX-License-Identifier: MIT */
#include "village_misteria_encounters.h"
#include "../pc_port/forest_player_bytes.h"

#include <stdlib.h>

enum BagState { BAG_INACTIVE, BAG_REQUEST, BAG_OPENED, BAG_CLOSED };

struct BfmMisteriaEncounters {
    BfmMineMisteria *flower;
    BfmMineMisteriaAward *award;
    BfmMisteriaChest *chest;
    BfmForestMessage *page;
    BfmMisteriaEncounterEvents events;
    BfmVillageMotion *motion;
    BfmSaveRecord *save;
    enum BagState bag;
    int page_new, page_closed;
};

BfmMisteriaEncounters *bfm_misteria_encounters_open(const uint8_t *scene, size_t bytes,
    const uint8_t *main, size_t main_bytes, BfmVillageMotion *motion, BfmSaveRecord *save)
{
    if (!scene || !main || !motion || !bfm_village_motion_player(motion) || !save) return NULL;
    BfmMisteriaEncounters *e = calloc(1, sizeof *e);
    if (!e) return NULL;
    e->motion = motion;
    e->save = save;
    e->flower = bfm_mine_misteria_open(scene, bytes);
    e->award = bfm_mine_misteria_award_open(scene, bytes);
    e->chest = bfm_misteria_chest_open(scene, bytes, main, main_bytes, save);
    if (!e->flower || !e->award || !e->chest) {
        bfm_misteria_encounters_free(e);
        return NULL;
    }
    return e;
}

void bfm_misteria_encounters_free(BfmMisteriaEncounters *e)
{
    if (!e) return;
    bfm_forest_message_free(e->page);
    bfm_misteria_chest_free(e->chest);
    bfm_mine_misteria_award_free(e->award);
    bfm_mine_misteria_free(e->flower);
    free(e);
}

const BfmMisteriaChest *bfm_misteria_encounters_chest(const BfmMisteriaEncounters *e)
{
    return e ? e->chest : NULL;
}

static void emit_sound(BfmMisteriaEncounters *e, unsigned sound)
{
    if (sound && e->events.sound) e->events.second_sound = sound;
    else if (sound) e->events.sound = sound;
}

static int accept_page(BfmMisteriaEncounters *e, BfmForestMessage *page)
{
    if (!page) return 1;
    if (e->page) {
        bfm_forest_message_free(page);
        return 0;
    }
    e->page = page;
    e->page_new = 1;
    return 1;
}

static int accept_award(BfmMisteriaEncounters *e, const BfmMisteriaAwardFrame *frame)
{
    if (!accept_page(e,frame->opened)) return 0;
    emit_sound(e,frame->sound);
    if (frame->attach) bfm_mine_misteria_attach(e->flower,frame->carried_xyz);
    if (frame->harvest) bfm_mine_misteria_harvest(e->flower);
    if (frame->finish) bfm_mine_misteria_finish(e->flower);
    if (frame->request_inventory) e->bag = BAG_REQUEST;
    return 1;
}

int bfm_misteria_encounters_before_player(BfmMisteriaEncounters *e,
    BfmGameplayRun *run, BfmFieldInput input, const BfmBedroomView *view,
    int allow_examine, const BfmForestTransform *published_model,
    const int16_t published_foot[3], int *claimed)
{
    if (!e || !view || !claimed) return 0;
    *claimed = 0;
    e->events = (BfmMisteriaEncounterEvents){0};
    if (e->bag == BAG_REQUEST || e->bag == BAG_OPENED) {
        *claimed = 1;
        return 1;
    }
    if (bfm_mine_misteria_award_active(e->award)) {
        BfmMisteriaAwardFrame frame = {0};
        *claimed = 1;
        if (!bfm_mine_misteria_award_step(e->award,e->motion,view,e->page_closed,
                                          e->bag == BAG_CLOSED,e->save,run,&frame)) return 0;
        e->bag = BAG_INACTIVE;
        return accept_award(e,&frame);
    }
    if (bfm_misteria_chest_active(e->chest)) {
        BfmMisteriaChestFrame frame;
        *claimed = 1;
        if (!bfm_misteria_chest_player(e->chest,e->motion,view,e->page_closed,run,&frame))
            return 0;
        emit_sound(e,frame.sound);
        return accept_page(e,frame.opened);
    }
    if (allow_examine && input.square_pressed && bfm_village_motion_can_examine(e->motion)) {
        const BfmVillagePlayer *player = bfm_village_motion_player(e->motion);
        if (bfm_mine_misteria_examine(e->flower,player->root.xyz,u32le(e->save->progress+8)) ||
            bfm_misteria_chest_use(e->chest,published_model,published_foot,1)) {
            *claimed = 1;
            return bfm_village_motion_examine_tick(e->motion,run);
        }
    }
    return 1;
}

int bfm_misteria_encounters_after_player(BfmMisteriaEncounters *e, BfmGameplayRun *run,
                                        BfmFieldInput input, unsigned voice_status)
{
    if (!e) return 0;
    if (e->bag == BAG_OPENED) return 1;
    BfmMisteriaInteraction interaction = bfm_mine_misteria_step(e->flower,
        e->save->progress[0x39],u32le(e->save->progress+8));
    if (interaction != BFM_MISTERIA_IDLE) {
        BfmMisteriaAwardFrame frame = {0};
        if (!bfm_mine_misteria_award_begin(e->award,interaction,e->save,&frame) ||
            !accept_award(e,&frame)) return 0;
    }
    BfmMisteriaChestFrame chest;
    if (!bfm_misteria_chest_actors(e->chest,e->motion,e->page_closed,run,&chest)) return 0;
    emit_sound(e,chest.sound);
    if (!accept_page(e,chest.opened)) return 0;
    e->page_closed = 0;
    if (e->page_new) {
        e->page_new = 0;
    } else if (e->page) {
        const BfmForestMessageFrame *frame = bfm_field_message_tick(e->page,voice_status,
            input.cross_pressed || input.triangle_pressed || input.circle_pressed,
            input.circle_pressed);
        if (!frame) return 0;
        e->events.voice_events = frame->events & (BFM_FOREST_VOICE_REQUEST | BFM_FOREST_VOICE_STOP);
        e->events.voice_bank = frame->voice_bank;
        e->events.voice_cue = frame->voice_cue;
        if (frame->events & BFM_FOREST_MESSAGE_CLOSED) {
            bfm_forest_message_free(e->page);
            e->page = NULL;
            e->page_closed = 1;
        }
    }
    return 1;
}

int bfm_misteria_encounters_draw(const BfmMisteriaEncounters *e, BfmBedroomFigure *figure,
                                const BfmBedroomView *view)
{
    return e && bfm_mine_misteria_draw(e->flower,figure,view) &&
           bfm_misteria_chest_draw(e->chest,figure,view);
}

int bfm_misteria_encounters_talking(const BfmMisteriaEncounters *e)
{
    return e && (bfm_mine_misteria_award_active(e->award) || bfm_misteria_chest_active(e->chest));
}

const BfmForestMessageFrame *bfm_misteria_encounters_page(const BfmMisteriaEncounters *e)
{
    return e && e->page ? bfm_forest_message_frame(e->page) : NULL;
}

BfmMisteriaEncounterEvents bfm_misteria_encounters_take_events(BfmMisteriaEncounters *e)
{
    BfmMisteriaEncounterEvents events = {0};
    if (e) {
        events = e->events;
        e->events = (BfmMisteriaEncounterEvents){0};
    }
    return events;
}

int bfm_misteria_encounters_take_inventory_request(BfmMisteriaEncounters *e)
{
    if (!e || e->bag != BAG_REQUEST) return 0;
    e->bag = BAG_OPENED;
    return 1;
}

int bfm_misteria_encounters_inventory_closed(BfmMisteriaEncounters *e)
{
    if (!e || e->bag != BAG_OPENED) return 0;
    e->bag = BAG_CLOSED;
    return 1;
}
