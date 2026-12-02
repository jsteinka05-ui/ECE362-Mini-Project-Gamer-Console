#include "cup_pong_render.h"
#include "pico/stdlib.h"

#include <math.h>
#include <string.h>

#define TURN_FRAMES 34

typedef struct {
    float side_x, side_y, front_x, front_y;
    float tilt, height, distance, pan, horizon, focal;
} turn_camera_t;

typedef struct { float x, y, depth, scale; } turn_point_t;

// World units are shared by the table corners and the two mirrored racks.
static turn_point_t turn_project(turn_camera_t camera, float x, float y, float z) {
    float front = x * camera.front_x + y * camera.front_y;
    float side = x * camera.side_x + y * camera.side_y;
    float depth = camera.distance + front - z * camera.tilt * 0.45f;
    float scale = camera.focal / depth;
    return (turn_point_t){BALL_X + camera.pan + side * scale,
                          camera.horizon - (camera.height + front * camera.tilt + z) * scale,
                          depth, scale};
}

static void turn_quad(const turn_point_t corners[4], uint16_t color, bool scan_columns) {
    enum { EDGE_SCALE = 256 };
    // Step the edges once per scanline, keeping the fractional pixel coverage.
    static int first_edge[SCREEN_HEIGHT], last_edge[SCREEN_HEIGHT];
    int scan_count = scan_columns ? SCREEN_WIDTH : SCREEN_HEIGHT;
    int span_limit = (scan_columns ? SCREEN_HEIGHT : SCREEN_WIDTH) * EDGE_SCALE;
    int first_scan = scan_count, last_scan = 0;
    for (int scan = 0; scan < scan_count; ++scan) {
        first_edge[scan] = INT32_MAX;
        last_edge[scan] = INT32_MIN;
    }
    for (unsigned i = 0; i < 4; ++i) {
        turn_point_t a = corners[i], b = corners[(i + 1) % 4];
        point_t start = scan_columns ? (point_t){a.y, a.x} : (point_t){a.x, a.y};
        point_t finish = scan_columns ? (point_t){b.y, b.x} : (point_t){b.x, b.y};
        if (start.y > finish.y) {
            point_t swap = start;
            start = finish;
            finish = swap;
        }
        int first = clamp((int)ceilf(start.y - 0.5f), 0, scan_count);
        int end = clamp((int)ceilf(finish.y - 0.5f), 0, scan_count);
        if (first >= end) continue;
        first_scan = min_int(first_scan, first);
        last_scan = max_int(last_scan, end);
        float dx = finish.x - start.x, dy = finish.y - start.y;
        int step = end - first > 1 ? (int)lroundf(dx * EDGE_SCALE / dy) : 0;
        int edge = (int)lroundf((start.x + dx * ((first + 0.5f - start.y) / dy)) * EDGE_SCALE);
        for (int scan = first; scan < end; ++scan, edge += step) {
            first_edge[scan] = min_int(first_edge[scan], edge);
            last_edge[scan] = max_int(last_edge[scan], edge);
        }
    }
    for (int scan = first_scan; scan < last_scan; ++scan) {
        int first = clamp(first_edge[scan], 0, span_limit);
        int end = clamp(last_edge[scan], 0, span_limit);
        if (first >= end) continue;
        if (scan_columns) {
            for (int row = first / EDGE_SCALE; row <= (end - 1) / EDGE_SCALE; ++row) {
                int coverage = min_int(end, (row + 1) * EDGE_SCALE) - max_int(first, row * EDGE_SCALE);
                uint16_t *pixel = &cup_pong_background[row * SCREEN_WIDTH + scan];
                *pixel = cup_pong_blend565(*pixel, color, coverage * 255 / EDGE_SCALE);
            }
        } else {
            cup_pong_blend_span(screen, first, end, scan, color, 255);
        }
    }
}

static void turn_table(turn_camera_t camera) {
    cup_pong_paint_floor(screen);

    const turn_point_t outside[] = {turn_project(camera, -49, -96, 0), turn_project(camera, 49, -96, 0),
                                    turn_project(camera, 49, 96, 0), turn_project(camera, -49, 96, 0)};
    turn_quad(outside, display.theme->line, false);
    const turn_point_t inside[] = {turn_project(camera, -48, -94.4f, 0), turn_project(camera, 48, -94.4f, 0),
                                   turn_project(camera, 48, 94.4f, 0), turn_project(camera, -48, 94.4f, 0)};
    turn_quad(inside, display.table_rows[(TABLE_BOTTOM - TABLE_TOP) / 2], false);
    const turn_point_t line[] = {turn_project(camera, -0.46f, -94.4f, 0), turn_project(camera, 0.46f, -94.4f, 0),
                                 turn_project(camera, 0.46f, 94.4f, 0), turn_project(camera, -0.46f, 94.4f, 0)};
    // Scan the thin center line along its length so it stays continuous in the side view.
    bool scan_columns = fabsf(line[2].x - line[0].x) > fabsf(line[2].y - line[0].y);
    turn_quad(line, display.theme->line, scan_columns);
}

typedef struct { turn_point_t base, rim; int radius, height; bool blue; } turn_cup_t;

enum { TEXEL_SHIFT = 4, TEXEL_SIZE = 1 << TEXEL_SHIFT };

static uint16_t turn_cup_pixel(uint16_t bg, const cup_sprite_pixel_t *upper,
                               const cup_sprite_pixel_t *lower, unsigned u, unsigned v, bool blue) {
    const cup_sprite_pixel_t *pixels[] = {upper, upper + 1, lower, lower + 1};
    const unsigned weights[] = {(TEXEL_SIZE - u) * (TEXEL_SIZE - v), u * (TEXEL_SIZE - v),
                                (TEXEL_SIZE - u) * v, u * v};
    // Weight the color by coverage so transparent texels do not darken the rim.
    unsigned alpha = 0, red = 0, green = 0, blue_channel = 0;
    for (unsigned i = 0; i < 4; ++i) {
        unsigned weight = weights[i] * pixels[i]->coverage;
        uint16_t color = pixels[i]->colors[blue];
        alpha += weight;
        red += weight * (color >> 11);
        green += weight * ((color >> 5) & 63);
        blue_channel += weight * (color & 31);
    }
    if (!alpha) return bg;
    const unsigned full_coverage = 255 * TEXEL_SIZE * TEXEL_SIZE;
    unsigned remaining = full_coverage - alpha;
    red += remaining * (bg >> 11);
    green += remaining * ((bg >> 5) & 63);
    blue_channel += remaining * (bg & 31);
    return (uint16_t)(((red + full_coverage / 2) / full_coverage) << 11 |
                      ((green + full_coverage / 2) / full_coverage) << 5 |
                      (blue_channel + full_coverage / 2) / full_coverage);
}

static void turn_cup(turn_cup_t cup) {
    enum { AXIS_SCALE = 256 };
    int height = max_int(cup.height, 6);
    int radius = clamp(cup.radius, 2, SCREEN_WIDTH / 2);
    int rim_x = (int)lroundf(cup.rim.x * AXIS_SCALE);
    int rim_y = (int)lroundf(cup.rim.y * AXIS_SCALE);
    int lean = (int)lroundf(cup.base.x * AXIS_SCALE) - rim_x;
    int top = (int)floorf(cup.rim.y - (float)(height * CUP_SPRITE_TOP) / CUP_SPRITE_BOTTOM);
    int bottom = (int)ceilf(cup.rim.y + height);
    int stride = CUP_SPRITE_MAX_RADIUS * TEXEL_SIZE * AXIS_SCALE / radius;
    int origin = CUP_SPRITE_LEFT * TEXEL_SIZE * AXIS_SCALE;
    int limit = (CUP_SPRITE_WIDTH - 1) * TEXEL_SIZE - 1;
    for (int y = max_int(0, top); y <= min_int(SCREEN_HEIGHT - 1, bottom); ++y) {
        int relative_y = y * AXIS_SCALE - rim_y;
        int tex_y = relative_y * CUP_SPRITE_BOTTOM * TEXEL_SIZE / (height * AXIS_SCALE);
        tex_y = clamp(tex_y + CUP_SPRITE_TOP * TEXEL_SIZE, 0,
                      (CUP_SPRITE_TOP + CUP_SPRITE_BOTTOM) * TEXEL_SIZE - 1);
        int source_y = (tex_y >> TEXEL_SHIFT) - CUP_SPRITE_TOP;
        const cup_sprite_pixel_t *upper = cup_sprite_row(CUP_SPRITE_MAX_RADIUS, source_y);
        const cup_sprite_pixel_t *lower = cup_sprite_row(CUP_SPRITE_MAX_RADIUS, source_y + 1);
        int x_center = rim_x + lean * max_int(0, relative_y) / (height * AXIS_SCALE);
        int start = max_int(0, x_center / AXIS_SCALE - radius);
        int end = min_int(SCREEN_WIDTH - 1, x_center / AXIS_SCALE + radius + 1);
        int tex_x = origin + (start * AXIS_SCALE - x_center) * stride / AXIS_SCALE;
        for (int x = start; x <= end; ++x, tex_x += stride) {
            int sx = clamp(tex_x / AXIS_SCALE, 0, limit);
            int index = sx >> TEXEL_SHIFT;
            uint16_t *pixel = &cup_pong_background[y * SCREEN_WIDTH + x];
            *pixel = turn_cup_pixel(*pixel, upper + index, lower + index,
                                    sx & (TEXEL_SIZE - 1), tex_y & (TEXEL_SIZE - 1), cup.blue);
        }
    }
}

static void turn_racks(turn_camera_t camera, unsigned far_rack, unsigned near_rack, bool far_blue) {
    turn_cup_t visible[2 * TOTAL_CUPS];
    int count = 0;
    for (int end = 0; end < 2; ++end) {
        unsigned mask = end ? near_rack : far_rack;
        float side = end ? -1.0f : 1.0f;
        for (int i = 0; i < TOTAL_CUPS; ++i) {
            if (!(mask & (1u << i))) continue;
            float x = side * (cups[i].x - BALL_X) * 0.47f;
            float y = side * (88.0f - (cups[i].y - 51) * 0.57f);
            turn_point_t base = turn_project(camera, x, y, 0);
            turn_point_t rim = turn_project(camera, x, y, 13.3f);
            turn_cup_t cup = {base, rim, (int)lroundf(rim.scale * 6.1f),
                              (int)lroundf(base.y - rim.y), end ? !far_blue : far_blue};
            int j = count++;
            while (j > 0 && visible[j - 1].base.depth < base.depth) {
                visible[j] = visible[j - 1];
                --j;
            }
            visible[j] = cup;
        }
    }
    for (int i = 0; i < count; ++i) turn_cup(visible[i]);
}

static float smoothstep(float t) {
    t = fminf(1.0f, fmaxf(0.0f, t));
    return t * t * (3.0f - 2.0f * t);
}

static turn_camera_t turn_camera(unsigned frame) {
    float t = (float)frame / TURN_FRAMES;
    const float pi = 3.14159265f;
    float angle = pi * smoothstep((t - 0.16f) / 0.68f);
    // Pull back before rotating, hold the wide view, then approach the new end.
    // A smaller moving surface cuts SPI traffic without removing camera frames.
    float pullback = fminf(smoothstep(t / 0.18f), smoothstep((1.0f - t) / 0.18f));
    float sine = sinf(angle), cosine = cosf(angle);
    const turn_camera_t camera = {
        .side_x = cosine, .side_y = -sine, .front_x = sine, .front_y = cosine,
        .tilt = 0.55f + 0.30f * pullback, .height = -108.0f + 161.0f * pullback,
        .distance = 125.0f + 200.0f * pullback, .pan = 12.0f * sine,
        .horizon = -68.0f + 245.0f * pullback, .focal = 440.0f - 205.0f * pullback
    };
    return camera;
}

void cup_pong_display_switch_side(unsigned next_rack, bool blue) {
    if (display.theme->basketball) {
        // Compose the new end offscreen, flash it gently, then show its exact
        // colors. Both full-resolution transfers finish before reusing a buffer.
        display.rack = next_rack & FULL_RACK;
        display.blue_rack = blue;
        display.ball = (ball_t){0};
        display.show_arrow = false;
        display.cup_lifting = false;
        display.meter_visible = false;
        cup_pong_paint_table(screen);
        memcpy(cup_pong_scratch, cup_pong_background, sizeof(cup_pong_scratch));
        for (unsigned i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; ++i) {
            cup_pong_background[i] = cup_pong_blend565(cup_pong_background[i], CREAM, 56);
        }
        cup_pong_show_scene();
        sleep_until(from_us_since_boot(time_us_64() + 40000u));
        memcpy(cup_pong_background, cup_pong_scratch, sizeof(cup_pong_scratch));
        cup_pong_show_scene();
        return;
    }
    for (unsigned frame = 1; frame <= TURN_FRAMES; ++frame) {
        turn_camera_t camera = turn_camera(frame);
        turn_table(camera);
        turn_racks(camera, display.rack, next_rack, display.blue_rack);
        cup_pong_present_turn_frame(frame == 1);
    }

    display.rack = next_rack & FULL_RACK;
    display.blue_rack = blue;
    cup_pong_paint_table(screen);
    cup_pong_present_turn_frame(false);
}
