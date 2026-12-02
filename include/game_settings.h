#ifndef GAME_SETTINGS_H
#define GAME_SETTINGS_H

#include <stdbool.h>

typedef struct {
    unsigned theme;
    bool muted;
} game_settings_t;

// A blank or invalid store uses Classic with sound on. A false return reports
// an I2C failure; any valid copy already found is still returned.
bool game_settings_load(game_settings_t *settings);

// Save only changed settings, using the alternate page and readback verification.
// These pages are separate from the existing high-score records.
bool game_settings_save(const game_settings_t *settings);

#endif
