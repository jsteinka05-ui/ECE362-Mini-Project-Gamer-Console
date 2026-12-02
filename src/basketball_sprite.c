#include "basketball_sprite.h"
#include "cup_pong_render.h"

#include <math.h>

uint16_t basketball_sprite_color(int dx, int dy, int radius, int spin_cos, int spin_sin) {
    const float inverse_radius = 1.0f / radius;
    const float cosine = spin_cos / 512.0f, sine = spin_sin / 512.0f;
    const float offset = SUBPIXEL * 0.25f;
    float seam_sum = 0, light_sum = 0;
    unsigned samples = 0;
    // Four surface samples smooth the thin seams as the ball moves subpixel by
    // subpixel. Only this small disc is shaded; the table stays in its cache.
    for (unsigned i = 0; i < 4; ++i) {
        float x = (dx + (i & 1 ? offset : -offset)) * inverse_radius;
        float y = (dy + (i & 2 ? offset : -offset)) * inverse_radius;
        float squared = x * x + y * y;
        if (squared > 1.0f) continue;
        float z = sqrtf(1.0f - squared);

        // Inverse rotation around the horizontal axis projects backspin over a
        // sphere: the nearest surface moves downward as the top turns back.
        float texture_y = y * cosine - z * sine;
        float texture_z = y * sine + z * cosine;
        float seam = fminf(fabsf(x), fabsf(texture_y));
        seam = fminf(seam, fabsf(0.8f * x - 0.6f * texture_z));
        seam = fminf(seam, fabsf(0.8f * x + 0.6f * texture_z));
        seam_sum += fmaxf(0.0f, fminf(1.0f, (0.080f - seam) / 0.050f));

        // The light remains fixed while the seams rotate over the surface.
        float diffuse = fmaxf(0.0f, -0.30f * x - 0.40f * y + 0.866f * z);
        light_sum += 0.28f + 0.72f * diffuse;
        ++samples;
    }
    if (!samples) return RGB(144, 66, 20);
    unsigned light = (unsigned)clamp((int)(light_sum * 255.0f / samples), 0, 255);
    unsigned seam_alpha = (unsigned)clamp((int)(seam_sum * 255.0f / samples), 0, 255);
    uint16_t leather = cup_pong_blend565(RGB(100, 39, 12), RGB(249, 155, 52), light);
    return cup_pong_blend565(leather, RGB(39, 24, 14), seam_alpha);
}
