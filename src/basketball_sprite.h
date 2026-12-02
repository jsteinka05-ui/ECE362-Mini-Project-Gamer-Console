#ifndef BASKETBALL_SPRITE_H
#define BASKETBALL_SPRITE_H

#include <stdint.h>

#define BASKETBALL_SPIN_PHASES 4096u
#define BASKETBALL_SPIN_FRAMES 48u

// Subpixel disc coordinates, with sine/cosine scaled by 512.
uint16_t basketball_sprite_color(int dx, int dy, int radius, int spin_cos, int spin_sin);

#endif
