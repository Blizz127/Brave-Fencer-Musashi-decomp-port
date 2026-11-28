/* SPDX-License-Identifier: MIT */
#include "bedroom_record.h"
#include <stdlib.h>
#include <string.h>

enum { SECTOR = 2048, MAIN_BYTES_LIMIT = 1024 * 1024 };

static uint32_t word(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
           (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int descriptor(const MusashiDiscMedia *disc, const char *name, unsigned member,
                      size_t *start, size_t *length)
{
    uint8_t row[8], count[4];
    size_t total;
    if (!musashi_disc_media_read_root_range(disc, name, 0, count, sizeof count, &total) ||
        member >= word(count) ||
        !musashi_disc_media_read_root_range(disc, name, 8u + 8u * member, row, sizeof row, &total))
        return 0;
    uint32_t sector = word(row);
    if (sector == 0 || sector > total / SECTOR) return 0;
    *start = (size_t)sector * SECTOR;
    *length = word(row + 4);
    return *length && *length <= total - *start;
}

/* In MAIN members 10 and 12 the sparse tile upload precedes the resident
 * data block. PAC block lengths include their header and are sector-aligned
 * on disc; the payload length in the header is unrounded. */
static int payload(const MusashiDiscMedia *disc, const char *archive, unsigned member, unsigned type,
                   size_t *position, size_t *bytes)
{
    size_t start, left, total;
    if (!descriptor(disc, archive, member, &start, &left)) return 0;
    while (left >= SECTOR) {
        uint8_t header[16];
        if (!musashi_disc_media_read_root_range(disc, archive, start, header,
                                                 sizeof header, &total) ||
            memcmp(header, "PAC", 4)) return 0;
        uint32_t length = word(header + 12);
        if (length < SECTOR || length > left) return 0;
        if (word(header + 4) == type) {
            if (length == SECTOR) return 0;
            *position = start + SECTOR;
            *bytes = length - SECTOR;
            return *bytes <= MAIN_BYTES_LIMIT;
        }
        size_t sectors = (length - 1u) / SECTOR + 1u;
        if (sectors > left / SECTOR) return 0;
        start += sectors * SECTOR;
        left -= sectors * SECTOR;
    }
    return 0;
}

static uint8_t *read_payload(const MusashiDiscMedia *disc, const char *archive, unsigned member, unsigned type, size_t *size)
{
    size_t start, length, total;
    *size = 0;
    if (!payload(disc, archive, member, type, &start, &length)) return NULL;
    uint8_t *data = malloc(length);
    if (!data || !musashi_disc_media_read_root_range(disc, archive, start, data, length, &total)) {
        free(data);
        return NULL;
    }
    *size = length;
    return data;
}

uint8_t *bfm_bedroom_player_data(const MusashiDiscMedia *disc, size_t *size)
{
    return read_payload(disc, "MAIN.CD", 10, 0x101, size);
}

uint8_t *bfm_archive_effect_data(const MusashiDiscMedia *disc, const char *archive,
                                 unsigned member, size_t *size)
{
    return read_payload(disc, archive, member, 0x107, size);
}

uint8_t *bfm_bedroom_effect_data(const MusashiDiscMedia *disc, unsigned member, size_t *size)
{
    return bfm_archive_effect_data(disc, "SC01.CD", member, size);
}

uint8_t *bfm_village_field_data(const MusashiDiscMedia *disc, unsigned member, size_t *size)
{
    return read_payload(disc, "SC03.CD", member, 1, size);
}

/* Village porch events are resident members separate from the field mesh. */
uint8_t *bfm_village_event_data(const MusashiDiscMedia *disc, unsigned member, size_t *size)
{
    return read_payload(disc, "SC03.CD", member, 0x101, size);
}

int bfm_bedroom_entry(const MusashiDiscMedia *disc, const BfmSaveRecord *record,
                      BfmBedroomEntry *out)
{
    /* Continue selects a resident destination when the save has no explicit
     * transfer. The first castle wake and the inn exterior use separate rows. */
    enum { EARLY_DESTINATION = 0x58664, INN_DESTINATION = 0x586f4, EARLY_RESOURCE_ROW = 55 };
    size_t start, length, total;
    uint8_t room[36], group_counts[8], scene_row[8];
    if (!disc || !record || !out) return 0;
    uint32_t story = word(record->progress + 8);
    int inn = bfm_story_returns_to_grillin_inn(story);
    if (story != 2 && !inn) return 0;
    /* The illness exterior occupies the next complete station record in MAIN. */
    size_t offset = EARLY_DESTINATION;
    if (inn)
        offset = INN_DESTINATION + (story >= 200 ? sizeof room : 0);
    if (!payload(disc, "MAIN.CD", 12, 0x101, &start, &length) ||
        length < offset + sizeof room ||
        !musashi_disc_media_read_root_range(disc, "MAIN.CD", start + offset,
                                             room, sizeof room, &total)) return 0;
    if (inn) {
        if (memcmp(record->destination, (uint8_t[36]){0}, sizeof record->destination) ||
            word(room) != (story >= 200 ? 0x000a1052u : 0x000a1010u)) return 0;
        BfmBedroomEntry next = {.state = *record};
        if (!bfm_castle_room_entry(disc, room, &next)) return 0;
        *out = next;
        return 1;
    }
    if (word(room) != 0x3001 ||
        !musashi_disc_media_read_root_range(disc, "MAIN.CD", 0, group_counts, 4, &total) ||
        !musashi_disc_media_read_root_range(disc, "SC01.CD", 0, group_counts + 4, 4, &total))
        return 0;
    unsigned first = word(group_counts), count = word(group_counts + 4);
    if (first > EARLY_RESOURCE_ROW || EARLY_RESOURCE_ROW - first >= count) return 0;
    unsigned member = EARLY_RESOURCE_ROW - first;
    if (member != 6 || !descriptor(disc, "SC01.CD", member, &start, &length) ||
        !musashi_disc_media_read_root_range(disc, "LIST.CD", 16u + 8u * EARLY_RESOURCE_ROW, scene_row,
                                             sizeof scene_row, &total) ||
        word(scene_row) != start / SECTOR || word(scene_row + 4) != length) return 0;
    out->state = *record;
    memcpy(out->state.destination, room, sizeof room);
    out->scene_member = member;
    return 1;
}

static int mounted_room_member(const MusashiDiscMedia *disc, unsigned group,
                               unsigned member, unsigned resource)
{
    /* LIST contains the member rows for each archive in sequence, with a
     * one-row header per archive. Validate its global and local indexes. */
    static const char *const groups[] = {"MAIN.CD", "SC01.CD", "SC02.CD", "SC03.CD"};
    unsigned preceding = 0;
    uint8_t row[8], count[4];
    size_t total, start, length;
    for (unsigned i = 0; i < group; ++i) {
        if (!musashi_disc_media_read_root_range(disc, groups[i], 0, count, sizeof count, &total) ||
            word(count) > resource - preceding) return 0;
        preceding += word(count);
    }
    if (resource - preceding != member ||
        !descriptor(disc, groups[group], member, &start, &length) ||
        !musashi_disc_media_read_root_range(disc, "LIST.CD", 8 * (resource + group + 1),
                                            row, sizeof row, &total) ||
        word(row) != start / SECTOR || word(row + 4) != length) return 0;
    return 1;
}

static int supported_field_member(const MusashiDiscMedia *disc, uint32_t target, unsigned *result)
{
    unsigned member, resource, group;
    switch (target) {
    case 0x3002: member = 8; resource = 57; group = 1; break;
    case 0x04003000: case 0x43000: member = 4; resource = 53; group = 1; break;
    case 0x3003: member = 9; resource = 58; group = 1; break;
    case 0x3004: member = 74; resource = 123; group = 1; break;
    case 0x02003043: case 0x00013043: member = 107; resource = 285; group = 3; break;
    case 0x00003045: case 0x00013045: case 0x00ff3045: member = 109; resource = 287; group = 3; break;
    case 0x00003044: case 0x00013044: member = 108; resource = 286; group = 3; break;
    case 0x00003046: case 0x00013046: member = 110; resource = 288; group = 3; break;
    case 0x00003047: member = 111; resource = 289; group = 3; break;
    case 0x000f1052:
    case 0x000a1052: member = 124; resource = 302; group = 3; break;
    case 0x00031010: case 0x00041010: case 0x00051010: case 0x00061010:
    case 0x000a1010: case 0x02011010: member = 1; resource = 179; group = 3; break;
    case 0x02003014: case 0x02013014: case 0x23014: member = 6; resource = 184; group = 3; break;
    case 0x301b: case 0x21301b: member = 7; resource = 185; group = 3; break;
    case 0x00013026: case 0x00ff3026: member = 11; resource = 146; group = 2; break;
    case 0x302b: member = 31; resource = 209; group = 3; break;
    case 0x00013025: case 0x00033025: case 0x02003025: member = 29; resource = 207; group = 3; break;
    case 0x51011: case 0x02011011: case 0x00021011: member = 2; resource = 180; group = 3; break;
    default: return 0;
    }
    if (!mounted_room_member(disc, group, member, resource)) return 0;
    *result = member;
    return 1;
}

int bfm_woods_restart_entry(const MusashiDiscMedia *disc, const BfmSaveRecord *record,
                            BfmBedroomEntry *out)
{
    if (!disc || !record || !out) return 0;
    uint32_t target = word(record->destination);
    unsigned member;
    if (target == 0x3012u || target == 0x3054u) {
        member = target == 0x3012u ? 3u : 126u;
        if (!mounted_room_member(disc, 3, member, 178u + member)) return 0;
    } else if (!supported_field_member(disc, target, &member)) {
        return 0;
    }
    out->state = *record;
    out->scene_member = member;
    return 1;
}

int bfm_castle_room_entry(const MusashiDiscMedia *disc, const uint8_t *transfer, BfmBedroomEntry *entry)
{
    if (!disc || !transfer || !entry) return 0;
    uint32_t target = word(transfer);
    unsigned member;
    if (!supported_field_member(disc, target, &member)) return 0;
    memcpy(entry->state.destination, transfer, sizeof(entry->state.destination));
    if (target == 0x3002u) entry->state.progress[8] = 2;
    /* The field player's room initialization enables world time from story ten. */
    if (word(entry->state.progress + 8) >= 10)
        entry->state.flags[127 / 8] |= 1u << (127 % 8);
    entry->scene_member = member;
    return 1;
}
