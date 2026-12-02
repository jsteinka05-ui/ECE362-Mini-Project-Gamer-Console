// Generate src/cup_sprite_data.c with a host C compiler.
// Link the host math library when required by the compiler.
// This preserves the approved supersampled cup geometry independently of theme colors.
#include "cup_sprite.h"

#include <stdio.h>
#include <math.h>

#define SUBPIXELS 4
#define SAMPLE_COUNT (SUBPIXELS * SUBPIXELS)

typedef struct { float r, g, b; } color_t;

typedef struct {
    uint8_t rim[3];
    uint8_t dark, light, bottom;
} cup_lighting_t;

static cup_sprite_pixel_t sprites[CUP_SPRITE_RADIUS_COUNT][CUP_SPRITE_HEIGHT][CUP_SPRITE_WIDTH];
static cup_lighting_t lighting[CUP_SPRITE_RADIUS_COUNT][CUP_SPRITE_HEIGHT][CUP_SPRITE_WIDTH];

static float clamp_unit(float n) {
    return fminf(1.0f, fmaxf(0.0f, n));
}

static color_t mix(color_t a, color_t b, float t) {
    return (color_t){a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

static void add(color_t *sum, color_t color) {
    sum->r += color.r;
    sum->g += color.g;
    sum->b += color.b;
}

static float ellipse_distance_squared(float x, float y, float rx, float ry) {
    float u = x / rx, v = y / ry;
    return u * u + v * v;
}

static float soft_shadow(float distance_squared, float inner, float outer) {
    float t = clamp_unit((distance_squared - inner) / (outer - inner));
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

// Sample the approved 30-pixel rim, tapered wall, and left-cast shadow.
typedef struct {
    color_t rim;
    float dark, light, bottom, shadow;
    unsigned covered;
} sample_sum_t;

static void sample_sprite(float x, float y, sample_sum_t *sum) {
    float cast = 0.39f * soft_shadow(ellipse_distance_squared(x + 13, y - 21, 20.2f, 11.2f),
                                     0.44f, 1.25f);
    float contact = 0.52f * soft_shadow(ellipse_distance_squared(x + 1.1f, y - 30.3f, 12.1f, 4.8f),
                                        0.16f, 1.21f);
    sum->shadow += 1.0f - (1.0f - cast) * (1.0f - contact);

    if (ellipse_distance_squared(x, y, 15, 9.4f) <= 1.0f) {
        float u = x / 13.92f, v = y / 8.43f;
        color_t color;
        if (u * u + v * v <= 1.0f) {
            float shade = clamp_unit(0.52f + 0.52f * u + 0.24f * v);
            shade *= 0.72f + 0.28f * shade;
            color = mix((color_t){255, 251, 243}, (color_t){129, 119, 114}, shade);
        } else {
            color = mix((color_t){248, 242, 228}, (color_t){255, 255, 247},
                        0.55f * clamp_unit(0.5f - 0.5f * u - 0.24f * v));
        }
        add(&sum->rim, color);
        ++sum->covered;
        return;
    }

    if (y < 0 || y > 34.6f) return;
    float t = clamp_unit(y / 30.8f);
    float center = -1.2f * t;
    float half_width = 15.0f - 5.9f * t;
    if (y > 30.8f) {
        float v = (y - 30.8f) / 3.8f;
        half_width = 9.1f * sqrtf(fmaxf(0.0f, 1.0f - v * v));
    }
    if (half_width <= 0 || fabsf(x - center) > half_width) return;

    float cross = (x - center) / half_width;
    float light = clamp_unit(1.0f - fabsf(cross + 0.48f) * 0.83f);
    light *= 0.62f + 0.38f * light;
    float bottom = fmaxf(0.0f, t - 0.18f) * 0.20f;
    sum->dark += (1.0f - light) * (1.0f - bottom);
    sum->light += light * (1.0f - bottom);
    sum->bottom += bottom;
    ++sum->covered;
}

static void prepare_lighting(void) {
    for (int radius = CUP_SPRITE_MIN_RADIUS; radius <= CUP_SPRITE_MAX_RADIUS; ++radius) {
        float scale = (float)CUP_SPRITE_MAX_RADIUS / radius;
        for (int y = -CUP_SPRITE_TOP; y <= CUP_SPRITE_BOTTOM; ++y) {
            for (int x = -CUP_SPRITE_LEFT; x <= CUP_SPRITE_RIGHT; ++x) {
                sample_sum_t sum = {0};
                for (int sy = 0; sy < SUBPIXELS; ++sy) {
                    for (int sx = 0; sx < SUBPIXELS; ++sx) {
                        float fx = (x + (sx + 0.5f) / SUBPIXELS - 0.5f) * scale;
                        float fy = (y + (sy + 0.5f) / SUBPIXELS - 0.5f) * scale;
                        sample_sprite(fx, fy, &sum);
                    }
                }
                cup_sprite_pixel_t *p = &sprites[radius - CUP_SPRITE_MIN_RADIUS]
                                               [y + CUP_SPRITE_TOP][x + CUP_SPRITE_LEFT];
                p->shadow = (uint8_t)(255.0f * sum.shadow / SAMPLE_COUNT + 0.5f);
                p->coverage = (uint8_t)((sum.covered * 255 + SAMPLE_COUNT / 2) / SAMPLE_COUNT);
                if (sum.covered) {
                    const float weight = 255.0f / sum.covered;
                    lighting[radius - CUP_SPRITE_MIN_RADIUS][y + CUP_SPRITE_TOP][x + CUP_SPRITE_LEFT] = (cup_lighting_t){
                        {(uint8_t)(sum.rim.r / sum.covered + 0.5f),
                         (uint8_t)(sum.rim.g / sum.covered + 0.5f),
                         (uint8_t)(sum.rim.b / sum.covered + 0.5f)},
                        (uint8_t)(sum.dark * weight + 0.5f), (uint8_t)(sum.light * weight + 0.5f),
                        (uint8_t)(sum.bottom * weight + 0.5f)
                    };
                }
            }
        }
    }
}

int main(void) {
    prepare_lighting();
    puts("// Generated by tools/generate_cup_sprite.c. Edit the generator to change the cup shape.");
    puts("#include \"cup_sprite_data.h\"");
    puts("");
    puts("const cup_sprite_light_t cup_sprite_samples[CUP_SPRITE_RADIUS_COUNT][CUP_SPRITE_HEIGHT][CUP_SPRITE_WIDTH] = {");
    for (int radius = 0; radius < CUP_SPRITE_RADIUS_COUNT; ++radius) {
        printf("    // Rim radius %d pixels. Indices are radius, row, and column.\n", radius + CUP_SPRITE_MIN_RADIUS);
        for (int y = 0; y < CUP_SPRITE_HEIGHT; ++y) {
            for (int x = 0; x < CUP_SPRITE_WIDTH; ++x) {
                cup_sprite_pixel_t pixel = sprites[radius][y][x];
                if (!pixel.coverage && !pixel.shadow) continue;
                cup_lighting_t light = lighting[radius][y][x];
                printf("    [%d][%d][%d] = {{%u, %u, %u}, %u, %u, %u, %u, %u},\n",
                       radius, y, x, light.rim[0], light.rim[1], light.rim[2],
                       light.dark, light.light, light.bottom, pixel.coverage, pixel.shadow);
            }
        }
    }
    puts("};");
    return 0;
}
