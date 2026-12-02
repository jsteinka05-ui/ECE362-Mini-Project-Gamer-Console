#include "cup_pong_render.h"
#include "basketball_sprite.h"
#include "lcd.h"

#include <math.h>
#include <stdlib.h>

rect_t cup_pong_arrow_bounds(void) {
    if (!display.show_arrow) return empty;
    float left = display.arrow.tip.x, right = left, top = display.arrow.tip.y, bottom = top;
    const point_t points[] = {display.arrow.tail, display.arrow.left, display.arrow.right};
    for (unsigned i = 0; i < sizeof(points) / sizeof(points[0]); ++i) {
        left = fminf(left, points[i].x);
        right = fmaxf(right, points[i].x);
        top = fminf(top, points[i].y);
        bottom = fmaxf(bottom, points[i].y);
    }
    return (rect_t){(int)floorf(left) - 3, (int)floorf(top) - 3,
                    (int)ceilf(right) + 3, (int)ceilf(bottom) + 3};
}

typedef struct {
    point_t start, vector;
    float inverse_length_squared;
} arrow_segment_t;

static arrow_segment_t arrow_segment(point_t start, point_t end) {
    point_t vector = {end.x - start.x, end.y - start.y};
    return (arrow_segment_t){start, vector, 1.0f / (vector.x * vector.x + vector.y * vector.y)};
}

static float segment_distance_squared(arrow_segment_t segment, float x, float y) {
    float dx = x - segment.start.x, dy = y - segment.start.y;
    float along = (dx * segment.vector.x + dy * segment.vector.y) * segment.inverse_length_squared;
    along = fmaxf(0.0f, fminf(along, 1.0f));
    dx -= segment.vector.x * along;
    dy -= segment.vector.y * along;
    return dx * dx + dy * dy;
}

static unsigned arrow_coverage(float distance_squared, float inside, float outside) {
    if (distance_squared >= outside) return 0;
    if (distance_squared <= inside) return 255;
    return (unsigned)((outside - distance_squared) * 255.0f / (outside - inside));
}

static void paint_arrow(uint16_t *tile, rect_t dirty, rect_t window) {
    const arrow_segment_t shaft = arrow_segment(display.arrow.tail, display.arrow.tip);
    const arrow_segment_t left = arrow_segment(display.arrow.left, display.arrow.tip);
    const arrow_segment_t right = arrow_segment(display.arrow.right, display.arrow.tip);
    const int stride = window.x1 - window.x0 + 1;
    for (int y = dirty.y0; y <= dirty.y1; ++y) {
        for (int x = dirty.x0; x <= dirty.x1; ++x) {
            float distance = segment_distance_squared(shaft, x, y);
            distance = fminf(distance, segment_distance_squared(left, x, y));
            distance = fminf(distance, segment_distance_squared(right, x, y));
            uint16_t *pixel = &tile[(y - window.y0) * stride + x - window.x0];
            *pixel = cup_pong_blend565(*pixel, INK, arrow_coverage(distance, 2.56f, 6.76f));
            *pixel = cup_pong_blend565(*pixel, GOLD, arrow_coverage(distance, 0.36f, 2.56f));
        }
    }
}

static rect_t ball_bounds(ball_t b) {
    if (!b.radius) return empty;
    return (rect_t){(b.x - b.radius) / SUBPIXEL - 1, (b.y - b.radius) / SUBPIXEL - 1,
                    (b.x + b.radius) / SUBPIXEL + 1, (b.y + b.radius) / SUBPIXEL + 1};
}

static rect_t shadow_bounds(ball_t b) {
    int r = b.shadow_radius;
    if (!r) return empty;
    return (rect_t){(b.shadow_x - r) / SUBPIXEL - 1, (b.shadow_y - r / 2) / SUBPIXEL - 1,
                    (b.shadow_x + r) / SUBPIXEL + 1, (b.shadow_y + r / 2) / SUBPIXEL + 1};
}

rect_t cup_pong_lifted_cup_bounds(cup_t cup) {
    return (rect_t){cup.x - cup.radius, cup.y - CUP_SPRITE_TOP,
                    cup.x + cup.radius, cup.y + CUP_SPRITE_BOTTOM};
}

void cup_pong_clear_result_sprites(rect_t panel) {
    rect_t previous_arrow = cup_pong_arrow_bounds();
    ball_t previous_ball = display.ball;
    display.show_arrow = false;
    display.ball = (ball_t){0};
    rect_t sprites[] = {ball_bounds(previous_ball), shadow_bounds(previous_ball), previous_arrow};
    for (unsigned i = 0; i < sizeof(sprites) / sizeof(sprites[0]); ++i) {
        if (area(sprites[i]) > area(intersection(sprites[i], panel))) cup_pong_present(sprites[i]);
    }
}

static void paint_lifted_cup(uint16_t *tile, rect_t window) {
    rect_t bounds = intersection(window, cup_pong_lifted_cup_bounds(display.lifted_cup));
    int stride = window.x1 - window.x0 + 1;
    for (int y = bounds.y0; y <= bounds.y1; ++y) {
        const cup_sprite_pixel_t *row = cup_sprite_row(display.lifted_cup.radius, y - display.lifted_cup.y);
        for (int x = bounds.x0; x <= bounds.x1; ++x) {
            const cup_sprite_pixel_t *p = &row[x - display.lifted_cup.x + CUP_SPRITE_LEFT];
            uint16_t *dst = &tile[(y - window.y0) * stride + x - window.x0];
            if (p->coverage) *dst = cup_pong_blend565(*dst, p->colors[display.blue_rack], p->coverage);
        }
    }
}

rect_t cup_pong_lifted_shadow_bounds(cup_t cup) {
    const cup_t start = cups[display.hit_cup];
    int x = cup.x - (start.y - cup.y) * 2 / 3 - 6;
    int y = start.y + start.radius * 2;
    return (rect_t){x - 12, y - 5, x + 12, y + 5};
}

static void paint_lifted_shadow(uint16_t *tile, rect_t window) {
    rect_t shadow = cup_pong_lifted_shadow_bounds(display.lifted_cup);
    rect_t bounds = intersection(window, shadow);
    int cx = (shadow.x0 + shadow.x1) / 2;
    int cy = (shadow.y0 + shadow.y1) / 2;
    int stride = window.x1 - window.x0 + 1;
    for (int y = bounds.y0; y <= bounds.y1; ++y) {
        for (int x = bounds.x0; x <= bounds.x1; ++x) {
            if (cup_pong_cup_in_front(x, y) || abs(x - BALL_X) * 256 >= cup_pong_table_half_width(y)) continue;
            int dx = x - cx, dy = y - cy;
            int coverage = 3600 - 25 * dx * dx - 144 * dy * dy;
            if (coverage <= 0) continue;
            uint16_t *dst = &tile[(y - window.y0) * stride + x - window.x0];
            *dst = cup_pong_blend565(*dst, display.theme->shadow, (unsigned)coverage * 92 / 3600);
        }
    }
}

static void paint_ball_disc(uint16_t *tile, rect_t r, rect_t bounds, int cx, int cy,
                            int radius, bool shadow) {
    r = intersection(r, bounds);
    int inner = max_int(0, radius - SUBPIXEL / 2);
    int outer = radius + SUBPIXEL / 2;
    int inner_sq = inner * inner, outer_sq = outer * outer;
    int stride = bounds.x1 - bounds.x0 + 1;
    bool basketball = !shadow && display.theme->basketball;
    int spin_cos = 512, spin_sin = 0;
    if (basketball) {
        float angle = display.ball.spin_phase * (6.283185307f / BASKETBALL_SPIN_PHASES);
        spin_cos = (int)lroundf(cosf(angle) * 512);
        spin_sin = (int)lroundf(sinf(angle) * 512);
    }
    for (int y = r.y0; y <= r.y1; ++y) {
        int dy = (y * SUBPIXEL - cy) * (shadow ? 2 : 1);
        for (int x = r.x0; x <= r.x1; ++x) {
            int dx = x * SUBPIXEL - cx;
            int d = dx * dx + dy * dy;
            if (d >= outer_sq) continue;
            unsigned alpha = d <= inner_sq ? 255 : (outer_sq - d) * 255 / (outer_sq - inner_sq);
            uint16_t *dst = &tile[(y - bounds.y0) * stride + x - bounds.x0];
            if (shadow) {
                if (!cup_pong_cup_in_front(x, y)) *dst = cup_pong_blend565(*dst, display.theme->shadow, alpha / 2);
            } else {
                if (display.ball.depth_coverage && cup_pong_cup_in_front(x, y)) {
                    alpha = alpha * (255 - display.ball.depth_coverage) / 255;
                }
                unsigned shade = (unsigned)clamp(224 - (dx + dy) * 53 / radius, 105, 255);
                uint16_t color = cup_pong_blend565(RGB(156, 172, 164), WHITE, shade);
                if (basketball) {
                    color = basketball_sprite_color(dx, dy, radius, spin_cos, spin_sin);
                }
                *dst = cup_pong_blend565(*dst, color, alpha * display.ball.opacity / 255);
            }
        }
    }
}

void cup_pong_paint_overlays(uint16_t *tile, rect_t r) {
    rect_t aim = intersection(r, cup_pong_arrow_bounds());
    if (area(aim)) paint_arrow(tile, aim, r);

    if (area(intersection(r, shadow_bounds(display.ball)))) {
        paint_ball_disc(tile, shadow_bounds(display.ball), r, display.ball.shadow_x, display.ball.shadow_y,
                        display.ball.shadow_radius, true);
    }
    if (area(intersection(r, ball_bounds(display.ball)))) {
        paint_ball_disc(tile, ball_bounds(display.ball), r, display.ball.x, display.ball.y, display.ball.radius, false);
    }
    if (display.cup_lifting) {
        paint_lifted_shadow(tile, r);
        paint_lifted_cup(tile, r);
    }
}

void cup_pong_move_ball(ball_t next) {
    if (display.ball.x == next.x && display.ball.y == next.y && display.ball.radius == next.radius &&
        display.ball.shadow_x == next.shadow_x && display.ball.shadow_y == next.shadow_y &&
        display.ball.shadow_radius == next.shadow_radius && display.ball.opacity == next.opacity &&
        display.ball.depth_coverage == next.depth_coverage && display.ball.spin_phase == next.spin_phase) return;
    rect_t prev_ball = ball_bounds(display.ball), prev_shadow = shadow_bounds(display.ball);
    display.ball = next;
    rect_t next_ball = ball_bounds(display.ball), next_shadow = shadow_bounds(display.ball);
    rect_t ball_dirty = motion_bounds(prev_ball, next_ball);
    // Erase and draw each sprite in one patch when its motion fits.
    if (area(ball_dirty) <= PATCH_PIXELS) {
        cup_pong_present_with_shadow(ball_dirty, prev_shadow, next_shadow);
    } else {
        cup_pong_present_pair(prev_ball, next_ball);
        cup_pong_present_pair(prev_shadow, next_shadow);
    }
}

arrow_t cup_pong_make_arrow(void) {
    float dx = display.aim_x - BALL_X, dy = display.aim_y - BALL_Y;
    float length = sqrtf(dx * dx + dy * dy);
    dx /= length;
    dy /= length;
    float reach = 14.0f + 1.15f * (16.0f + (CUP_PONG_AIM_Y - display.aim_y) * 0.25f);
    point_t tip = {BALL_X + reach * dx, BALL_Y + reach * dy};
    point_t head = {tip.x - 7.0f * dx, tip.y - 7.0f * dy};
    return (arrow_t){{BALL_X + 14.0f * dx, BALL_Y + 14.0f * dy}, tip,
                     {head.x + 5.0f * dy, head.y - 5.0f * dx},
                     {head.x - 5.0f * dy, head.y + 5.0f * dx}};
}
