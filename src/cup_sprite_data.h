#ifndef CUP_SPRITE_DATA_H
#define CUP_SPRITE_DATA_H

#include "cup_sprite.h"

typedef struct {
    uint8_t rim[3];
    uint8_t dark, light, bottom;
    uint8_t coverage, shadow;
} cup_sprite_light_t;

// Read-only flash data, including the antialiased silhouette and cast shadow.
extern const cup_sprite_light_t cup_sprite_samples[CUP_SPRITE_RADIUS_COUNT]
                                                  [CUP_SPRITE_HEIGHT][CUP_SPRITE_WIDTH];

#endif
