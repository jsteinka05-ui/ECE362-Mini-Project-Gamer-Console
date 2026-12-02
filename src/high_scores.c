#include "high_scores.h"
#include "eeprom.h"

#include <string.h>

#define SLOT_SIZE 32
#define SLOT_COUNT 2
#define CHECKSUM_OFFSET 28
#define FORMAT_VERSION 1

_Static_assert(SLOT_SIZE == EEPROM_PAGE_SIZE, "Each record copy must occupy its own EEPROM page");

static uint32_t read_u32(const uint8_t *bytes) {
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 |
           (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static void write_u32(uint8_t *bytes, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) bytes[i] = (uint8_t)(value >> (8 * i));
}

static uint32_t checksum(const uint8_t *bytes) {
    uint32_t crc = UINT32_MAX;
    for (unsigned i = 0; i < CHECKSUM_OFFSET; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            uint32_t mask = 0u - (crc & 1u);
            crc = (crc >> 1) ^ (UINT32_C(0xedb88320) & mask);
        }
    }
    return ~crc;
}

static bool valid_record(const high_score_record_t *record) {
    if (record->name[HIGH_SCORE_NAME_LENGTH]) return false;
    if (!record->score) return strcmp(record->name, "---") == 0;
    for (unsigned i = 0; i < HIGH_SCORE_NAME_LENGTH; ++i) {
        char letter = record->name[i];
        if (!((letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9'))) return false;
    }
    return true;
}

static void clear_records(high_scores_t *records) {
    *records = (high_scores_t){.endless = {.name = "---"}, .timed = {.name = "---"}};
}

static bool decode(const uint8_t *bytes, high_scores_t *records, uint32_t *generation) {
    if (memcmp(bytes, "CPHS", 4) || bytes[4] != FORMAT_VERSION || bytes[5] || bytes[6] || bytes[7] ||
        read_u32(bytes + CHECKSUM_OFFSET) != checksum(bytes)) return false;
    records->endless.score = read_u32(bytes + 12);
    memcpy(records->endless.name, bytes + 16, sizeof(records->endless.name));
    records->timed.score = read_u32(bytes + 20);
    memcpy(records->timed.name, bytes + 24, sizeof(records->timed.name));
    *generation = read_u32(bytes + 8);
    return valid_record(&records->endless) && valid_record(&records->timed);
}

static void encode(uint8_t *bytes, const high_scores_t *records, uint32_t generation) {
    memset(bytes, 0, SLOT_SIZE);
    memcpy(bytes, "CPHS", 4);
    bytes[4] = FORMAT_VERSION;
    write_u32(bytes + 8, generation);
    write_u32(bytes + 12, records->endless.score);
    memcpy(bytes + 16, records->endless.name, sizeof(records->endless.name));
    write_u32(bytes + 20, records->timed.score);
    memcpy(bytes + 24, records->timed.name, sizeof(records->timed.name));
    write_u32(bytes + CHECKSUM_OFFSET, checksum(bytes));
}

static bool read_records(high_scores_t *records, int *active_slot, uint32_t *generation) {
    clear_records(records);
    *active_slot = -1;
    *generation = 0;
    for (int slot = 0; slot < SLOT_COUNT; ++slot) {
        uint8_t bytes[SLOT_SIZE];
        high_scores_t candidate;
        uint32_t next;
        if (!eeprom_read(slot * SLOT_SIZE, bytes, sizeof(bytes))) return false;
        if (!decode(bytes, &candidate, &next)) continue;
        // Modular ordering also accepts the first generation after UINT32_MAX.
        bool newer = next != *generation && (uint32_t)(next - *generation) < UINT32_C(0x80000000);
        if (*active_slot < 0 || newer) {
            *records = candidate;
            *active_slot = slot;
            *generation = next;
        }
    }
    return true;
}

bool high_scores_load(high_scores_t *records) {
    clear_records(records);
    if (!eeprom_init()) return false;
    int active_slot;
    uint32_t generation;
    return read_records(records, &active_slot, &generation);
}

bool high_scores_save(high_scores_t *records) {
    if (!valid_record(&records->endless) || !valid_record(&records->timed) || !eeprom_init()) return false;
    high_scores_t stored;
    int active_slot;
    uint32_t generation;
    if (!read_records(&stored, &active_slot, &generation)) return false;
    // Keep either mode's best if storage recovers after an unavailable boot.
    if (stored.endless.score >= records->endless.score) records->endless = stored.endless;
    if (stored.timed.score >= records->timed.score) records->timed = stored.timed;
    if (stored.endless.score == records->endless.score && stored.timed.score == records->timed.score) return true;

    uint8_t bytes[SLOT_SIZE], verified[SLOT_SIZE];
    int target = active_slot == 0 ? 1 : 0;
    encode(bytes, records, generation + 1u);
    return eeprom_write(target * SLOT_SIZE, bytes, sizeof(bytes)) &&
           eeprom_read(target * SLOT_SIZE, verified, sizeof(verified)) &&
           memcmp(bytes, verified, sizeof(bytes)) == 0;
}
