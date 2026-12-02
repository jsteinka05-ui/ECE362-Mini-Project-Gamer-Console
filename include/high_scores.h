#ifndef HIGH_SCORES_H
#define HIGH_SCORES_H

#include <stdbool.h>
#include <stdint.h>

#define HIGH_SCORE_NAME_LENGTH 3

typedef struct {
    uint32_t score;
    char name[HIGH_SCORE_NAME_LENGTH + 1];
} high_score_record_t;

typedef struct {
    high_score_record_t endless, timed;
} high_scores_t;

// Load valid records, or zero scores with "---" names on a blank EEPROM.
// A false result indicates an I2C failure. Available records are still returned.
bool high_scores_load(high_scores_t *records);

// Merge with the stored bests, write the alternate page, and verify the result.
// The caller retains the updated session records if a save fails.
bool high_scores_save(high_scores_t *records);

#endif
