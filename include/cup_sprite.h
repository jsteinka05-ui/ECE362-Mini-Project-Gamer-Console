#ifndef CUP_SPRITE_H
#define CUP_SPRITE_H

#include <stdint.h>

#define CUP_SPRITE_MIN_RADIUS 12
#define CUP_SPRITE_MAX_RADIUS 15
#define CUP_SPRITE_LEFT 35
#define CUP_SPRITE_RIGHT 15
#define CUP_SPRITE_TOP 10
#define CUP_SPRITE_BOTTOM 35
#define CUP_SPRITE_RADIUS_COUNT (CUP_SPRITE_MAX_RADIUS - CUP_SPRITE_MIN_RADIUS + 1)
#define CUP_SPRITE_HEIGHT (CUP_SPRITE_TOP + CUP_SPRITE_BOTTOM + 1)
#define CUP_SPRITE_WIDTH (CUP_SPRITE_LEFT + CUP_SPRITE_RIGHT + 1)

typedef struct {
    uint16_t colors[2];
    uint8_t coverage, shadow;
} cup_sprite_pixel_t;

typedef struct {
    // RGB888 colors from the shaded wall to the highlight and the base.
    uint32_t dark, light, bottom;
} cup_sprite_palette_t;

// Apply both team palettes to the immutable cup shape and lighting in flash.
void cup_sprite_init(const cup_sprite_palette_t palettes[2]);
const cup_sprite_pixel_t *cup_sprite_row(int radius, int y);

#endif
