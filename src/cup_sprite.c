#include "cup_sprite.h"
#include "cup_sprite_data.h"

static cup_sprite_pixel_t sprites[CUP_SPRITE_RADIUS_COUNT][CUP_SPRITE_HEIGHT][CUP_SPRITE_WIDTH];

static uint16_t pack(unsigned red, unsigned green, unsigned blue) {
    const unsigned full = 255 * 255;
    unsigned r = (red * 31 + full / 2) / full;
    unsigned g = (green * 63 + full / 2) / full;
    unsigned b = (blue * 31 + full / 2) / full;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static unsigned lit_channel(cup_sprite_light_t shade, unsigned channel, const cup_sprite_palette_t *palette) {
    unsigned shift = 16 - 8 * channel;
    return shade.rim[channel] * 255u + shade.dark * ((palette->dark >> shift) & 255) +
           shade.light * ((palette->light >> shift) & 255) + shade.bottom * ((palette->bottom >> shift) & 255);
}

void cup_sprite_init(const cup_sprite_palette_t palettes[2]) {
    for (unsigned radius = 0; radius < CUP_SPRITE_RADIUS_COUNT; ++radius) {
        for (int y = 0; y < CUP_SPRITE_HEIGHT; ++y) {
            for (int x = 0; x < CUP_SPRITE_WIDTH; ++x) {
                cup_sprite_pixel_t *pixel = &sprites[radius][y][x];
                cup_sprite_light_t light = cup_sprite_samples[radius][y][x];
                pixel->coverage = light.coverage;
                pixel->shadow = light.shadow;
                if (!pixel->coverage) continue;
                for (unsigned team = 0; team < 2; ++team) {
                    pixel->colors[team] = pack(
                        lit_channel(light, 0, &palettes[team]),
                        lit_channel(light, 1, &palettes[team]),
                        lit_channel(light, 2, &palettes[team]));
                }
            }
        }
    }
}

const cup_sprite_pixel_t *cup_sprite_row(int radius, int y) {
    return sprites[radius - CUP_SPRITE_MIN_RADIUS][y + CUP_SPRITE_TOP];
}
