#include "game_settings.h"
#include "cup_pong.h"
#include "eeprom.h"

#include <string.h>

#define SETTINGS_BASE 0x0040u
#define SLOT_SIZE 32u
#define SLOT_COUNT 2u
#define CHECKSUM_OFFSET 28u
#define FORMAT_VERSION 1u

_Static_assert(SLOT_SIZE == EEPROM_PAGE_SIZE, "Each settings copy must occupy its own page");
_Static_assert(SETTINGS_BASE >= 2u * EEPROM_PAGE_SIZE, "Reserve the existing high-score pages");
_Static_assert(SETTINGS_BASE + SLOT_COUNT * SLOT_SIZE <= EEPROM_SIZE, "Settings must fit in the EEPROM");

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

static bool decode(const uint8_t *bytes, game_settings_t *settings, uint32_t *generation) {
    if (memcmp(bytes, "CPST", 4) || bytes[4] != FORMAT_VERSION || bytes[5] > 1 ||
        bytes[6] >= CUP_PONG_THEME_COUNT || bytes[7] ||
        read_u32(bytes + CHECKSUM_OFFSET) != checksum(bytes)) return false;
    for (unsigned i = 12; i < CHECKSUM_OFFSET; ++i) {
        if (bytes[i]) return false;
    }
    *settings = (game_settings_t){.theme = bytes[6], .muted = bytes[5] != 0};
    *generation = read_u32(bytes + 8);
    return true;
}

static void encode(uint8_t *bytes, const game_settings_t *settings, uint32_t generation) {
    memset(bytes, 0, SLOT_SIZE);
    memcpy(bytes, "CPST", 4);
    bytes[4] = FORMAT_VERSION;
    bytes[5] = settings->muted;
    bytes[6] = (uint8_t)settings->theme;
    write_u32(bytes + 8, generation);
    write_u32(bytes + CHECKSUM_OFFSET, checksum(bytes));
}

static bool read_settings(game_settings_t *settings, int *active_slot, uint32_t *generation) {
    *settings = (game_settings_t){0};
    *active_slot = -1;
    *generation = 0;
    for (unsigned slot = 0; slot < SLOT_COUNT; ++slot) {
        uint8_t bytes[SLOT_SIZE];
        game_settings_t candidate;
        uint32_t next;
        if (!eeprom_read(SETTINGS_BASE + slot * SLOT_SIZE, bytes, sizeof(bytes))) return false;
        if (!decode(bytes, &candidate, &next)) continue;
        bool newer = next != *generation && (uint32_t)(next - *generation) < UINT32_C(0x80000000);
        if (*active_slot < 0 || newer) {
            *settings = candidate;
            *active_slot = (int)slot;
            *generation = next;
        }
    }
    return true;
}

bool game_settings_load(game_settings_t *settings) {
    *settings = (game_settings_t){0};
    if (!eeprom_init()) return false;
    int active_slot;
    uint32_t generation;
    return read_settings(settings, &active_slot, &generation);
}

bool game_settings_save(const game_settings_t *settings) {
    if (settings->theme >= CUP_PONG_THEME_COUNT || !eeprom_init()) return false;
    game_settings_t stored;
    int active_slot;
    uint32_t generation;
    if (!read_settings(&stored, &active_slot, &generation)) return false;
    if (active_slot >= 0 && stored.theme == settings->theme && stored.muted == settings->muted) return true;

    uint8_t bytes[SLOT_SIZE], verified[SLOT_SIZE];
    unsigned target = active_slot == 0 ? 1u : 0u;
    uint16_t address = (uint16_t)(SETTINGS_BASE + target * SLOT_SIZE);
    encode(bytes, settings, generation + 1u);
    return eeprom_write(address, bytes, sizeof(bytes)) &&
           eeprom_read(address, verified, sizeof(verified)) &&
           memcmp(bytes, verified, sizeof(bytes)) == 0;
}
