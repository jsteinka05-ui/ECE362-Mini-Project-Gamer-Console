#include "purdue_court.h"
#include "cup_pong_render.h"

uint16_t purdue_court_sample(int u, int v) {
    u = clamp(u, 0, (PURDUE_COURT_WIDTH - 1) << 8);
    v = clamp(v, 0, (PURDUE_COURT_HEIGHT - 1) << 8);
    unsigned x = (unsigned)u >> 8, y = (unsigned)v >> 8;
    unsigned next_x = min_int(x + 1, PURDUE_COURT_WIDTH - 1);
    unsigned next_y = min_int(y + 1, PURDUE_COURT_HEIGHT - 1);
    unsigned fx = ((unsigned)u >> 4) & 15, fy = ((unsigned)v >> 4) & 15;
    const uint16_t colors[] = {
        purdue_court_palette[purdue_court_texels[y][x]],
        purdue_court_palette[purdue_court_texels[y][next_x]],
        purdue_court_palette[purdue_court_texels[next_y][x]],
        purdue_court_palette[purdue_court_texels[next_y][next_x]]
    };
    const unsigned weights[] = {(16 - fx) * (16 - fy), fx * (16 - fy), (16 - fx) * fy, fx * fy};
    unsigned red = 128, green = 128, blue = 128;
    for (unsigned i = 0; i < 4; ++i) {
        red += (colors[i] >> 11) * weights[i];
        green += ((colors[i] >> 5) & 63) * weights[i];
        blue += (colors[i] & 31) * weights[i];
    }
    return (uint16_t)((red >> 8) << 11 | (green >> 8) << 5 | (blue >> 8));
}

static void paint_court(rect_t clip, int top, int bottom, bool reverse) {
    clip = intersection(clip, screen);
    for (int y = max_int(clip.y0, top); y <= min_int(clip.y1, bottom); ++y) {
        int half = cup_pong_table_half_width(y);
        int left = BALL_X * 256 - half, right = BALL_X * 256 + half;
        int first = max_int(clip.x0, max_int(left, 0) / 256);
        int last = min_int(clip.x1, (right - 1) / 256);
        // Calculate texture steps once per row. The pixel loop is integer-only.
        int step = (int)(((PURDUE_COURT_WIDTH - 1u) << 24) / (unsigned)(right - left));
        int u = (int)((int64_t)(first * 256 + 128 - left) * step / 256);
        int v = (y - top) * (PURDUE_COURT_HEIGHT - 1) * 256 / (bottom - top);
        if (reverse) v = ((PURDUE_COURT_HEIGHT - 1) << 8) - v;
        for (int x = first; x <= last; ++x, u += step) {
            int coverage = min_int(right, (x + 1) * 256) - max_int(left, x * 256);
            uint16_t *pixel = &cup_pong_background[y * SCREEN_WIDTH + x];
            int sample_u = reverse ? ((PURDUE_COURT_WIDTH - 1) << 8) - (u >> 8) : u >> 8;
            *pixel = cup_pong_blend565(*pixel, purdue_court_sample(sample_u, v), coverage * 255 / 256);
        }
    }
}

void cup_pong_paint_purdue_table(rect_t clip) {
    paint_court(clip, TABLE_TOP, TABLE_BOTTOM, display.blue_rack);
}

void cup_pong_paint_purdue_preview(rect_t clip) {
    paint_court(clip, clip.y0, clip.y1, false);
}
