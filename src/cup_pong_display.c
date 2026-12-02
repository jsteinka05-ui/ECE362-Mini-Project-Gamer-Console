#include "cup_pong_render.h"
#include "basketball_sprite.h"
#include "lcd.h"
#include "lcd_dma.h"
#include "pico/stdlib.h"

#include <stdlib.h>
#include <string.h>

#define SINK_FRAMES 5
#define MISS_FADE_FRAMES 7
#define SCORE_PAUSE_FRAMES 16
#define CUP_LIFT_HEIGHT 33
#define CUP_LIFT_FRAMES 13
#define CUP_SETTLE_FRAMES 7
#define CUP_HOLD_FRAMES 8
#define CUP_PULL_FRAMES 13
#define CUP_EXIT_FRAMES 11
#define CUP_ANIMATION_FRAMES (CUP_LIFT_FRAMES + CUP_SETTLE_FRAMES + CUP_HOLD_FRAMES + CUP_PULL_FRAMES + CUP_EXIT_FRAMES)
#define RERACK_FRAMES 18
#define RERACK_MAX_CUPS 6

static cup_pong_shot_t shot;
static unsigned last_frame;
static unsigned miss_fade_start;
static uint64_t launch_us;
static const rect_t meter = {55, 299, 185, 310};

static void paint_meter(int first, int last) {
    const int start = meter.x0 + 2, end = meter.x1 - 2;
    int cursor = start + display.power * (end - start) / 100;
    rect_t clip = {first, meter.y0, last, meter.y1};
    cup_pong_bg_fill(clip, INK);
    for (int x = max_int(first, start); x <= min_int(last, end); ++x) {
        int percent = (x - start) * 100 / (end - start);
        uint16_t color = RGB(125, 138, 122);
        if (percent >= 45 && percent <= 55) color = RGB(102, 186, 127);
        for (int y = meter.y0 + 3; y <= meter.y0 + 7; ++y) {
            cup_pong_bg_span(clip, x, x, y, color);
        }
    }
    for (int y = meter.y0 + 1; y < meter.y1; ++y) {
        cup_pong_bg_span(clip, cursor - 1, cursor + 1, y, GOLD);
    }
}

void cup_pong_display_init(void) {
    cup_pong_prepare_theme();
    display.show_arrow = false;
    display.ball = (ball_t){0};
    display.cup_lifting = false;
    display.rack = FULL_RACK;
    display.blue_rack = false;
    display.aim_x = CUP_PONG_AIM_X;
    display.aim_y = CUP_PONG_AIM_Y;
    display.power = 0;
    display.meter_visible = false;
    display.displayed_seconds = display.displayed_score = (unsigned)-1;
    cup_pong_paint_table(screen);
    cup_pong_show_scene();
}

void cup_pong_display_set_rack(unsigned mask, bool blue) {
    mask &= FULL_RACK;
    if (display.rack == mask && display.blue_rack == blue) return;
    bool court_flipped = display.theme->basketball && display.blue_rack != blue;
    display.rack = mask;
    display.blue_rack = blue;
    rect_t rack_region = cup_pong_cup_bounds(cups[0]);
    for (int i = 1; i < TOTAL_CUPS; ++i) {
        rack_region = enclosing(rack_region, cup_pong_cup_bounds(cups[i]));
    }
    if (court_flipped) rack_region = screen;
    cup_pong_paint_table(rack_region);
    cup_pong_present(rack_region);
}

static int rack_slot_count(unsigned mask, int slots[TOTAL_CUPS]) {
    int count = 0;
    for (int i = 0; i < TOTAL_CUPS; ++i) {
        if (mask & (1u << i)) slots[count++] = i;
    }
    return count;
}

void cup_pong_display_slide_rack(unsigned mask) {
    if (mask == display.rack) return;
    int sources[TOTAL_CUPS], targets[TOTAL_CUPS];
    int count = rack_slot_count(display.rack & ~mask, sources);
    int target_count = rack_slot_count(mask & ~display.rack, targets);
    if (count != target_count || count > RERACK_MAX_CUPS) {
        cup_pong_display_set_rack(mask, display.blue_rack);
        return;
    }

    // Match the open slots with the shortest combined travel. Cups already
    // sitting in the new formation keep their positions.
    int cost[1 << RERACK_MAX_CUPS] = {0};
    uint8_t route[1 << RERACK_MAX_CUPS];
    int full = (1 << count) - 1;
    for (int used = full - 1; used >= 0; --used) {
        int i = __builtin_popcount((unsigned)used);
        cost[used] = INT32_MAX;
        for (int next = 0; next < count; ++next) {
            int bit = 1 << next;
            if (used & bit) continue;
            int dx = cups[sources[i]].x - cups[targets[next]].x;
            int dy = cups[sources[i]].y - cups[targets[next]].y;
            int distance = dx * dx + 4 * dy * dy + cost[used | bit];
            if (distance < cost[used]) {
                cost[used] = distance;
                route[used] = next;
            }
        }
    }

    cup_t destinations[RERACK_MAX_CUPS];
    for (int i = 0, used = 0; i < count; ++i) {
        int next = route[used];
        destinations[i] = cups[targets[next]];
        used |= 1 << next;
    }
    rect_t prior = empty;
    for (int i = 0; i < count; ++i) prior = motion_bounds(prior, cup_pong_cup_bounds(cups[sources[i]]));

    uint64_t start = time_us_64();
    for (int frame = 1; frame <= RERACK_FRAMES; ++frame) {
        cup_t positions[TOTAL_CUPS];
        int n = 0;
        for (int i = 0; i < TOTAL_CUPS; ++i) {
            if ((mask & display.rack) & (1u << i)) positions[n++] = cups[i];
        }
        int ease = frame * frame * (3 * RERACK_FRAMES - 2 * frame);
        const int total = RERACK_FRAMES * RERACK_FRAMES * RERACK_FRAMES;
        rect_t bounds = empty;
        for (int i = 0; i < count; ++i) {
            cup_t from = cups[sources[i]], to = destinations[i];
            cup_t moving = {from.x + (to.x - from.x) * ease / total,
                            from.y + (to.y - from.y) * ease / total,
                            ease * 2 < total ? from.radius : to.radius};
            positions[n++] = moving;
            bounds = motion_bounds(bounds, cup_pong_cup_bounds(moving));
        }
        for (int i = 1; i < n; ++i) {
            cup_t moving = positions[i];
            int j = i;
            while (j > 0 && positions[j - 1].y < moving.y) {
                positions[j] = positions[j - 1];
                --j;
            }
            positions[j] = moving;
        }
        rect_t dirty = motion_bounds(prior, bounds);
        if (frame == RERACK_FRAMES) {
            display.rack = mask;
            cup_pong_paint_table(dirty);
        } else {
            cup_pong_paint_rack(dirty, positions, n, (1u << n) - 1);
        }
        cup_pong_present(dirty);
        lcd_dma_wait();
        uint64_t deadline = start + (unsigned)frame * 1000000u / ANIMATION_HZ;
        if (time_us_64() < deadline) sleep_until(from_us_since_boot(deadline));
        prior = bounds;
    }
}

unsigned cup_pong_display_rack(void) { return display.rack; }

void cup_pong_display_prepare_shot(void) {
    cup_pong_move_ball((ball_t){BALL_X * SUBPIXEL, BALL_Y * SUBPIXEL, BALL_RADIUS * SUBPIXEL,
                       (BALL_X + 2) * SUBPIXEL, (BALL_Y + 5) * SUBPIXEL,
                       (BALL_RADIUS - 1) * SUBPIXEL, 255, 0, 0});
}

void cup_pong_display_start_power(void) {
    cup_pong_display_aim(display.aim_x, display.aim_y, true);
    display.power = 0;
    display.meter_visible = true;
    paint_meter(meter.x0, meter.x1);
    cup_pong_present(meter);
}

void cup_pong_display_aim(float x, float y, bool active) {
    if (x == display.aim_x && y == display.aim_y && display.show_arrow == active) return;
    rect_t previous = cup_pong_arrow_bounds();
    display.aim_x = x;
    display.aim_y = y;
    display.show_arrow = active;
    display.arrow = cup_pong_make_arrow();
    cup_pong_present_pair(previous, cup_pong_arrow_bounds());
}

void cup_pong_display_set_power(int level) {
    if (!display.meter_visible || level == display.power) return;
    const int start = meter.x0 + 2, width = meter.x1 - 2 - start;
    int previous = start + display.power * width / 100;
    display.power = level;
    int cursor = start + display.power * width / 100;
    rect_t old_bounds = {previous - 1, meter.y0 + 1, previous + 1, meter.y1 - 1};
    rect_t new_bounds = {cursor - 1, meter.y0 + 1, cursor + 1, meter.y1 - 1};
    paint_meter(old_bounds.x0, old_bounds.x1);
    paint_meter(new_bounds.x0, new_bounds.x1);
    cup_pong_present_pair(old_bounds, new_bounds);
}

static int visible_ball_y(int y) {
    // Smoothly compress the top of a tall arc to keep the entire disc on the LCD.
    const int top = (BALL_RADIUS + 1) * SUBPIXEL;
    const int room = 15 * SUBPIXEL;
    const int knee = top + room;
    return y >= knee ? y : top + room * room / (room + knee - y);
}

static ball_t show_shot_frame(cup_pong_shot_frame_t frame, unsigned elapsed_frames) {
    int shadow = 0;
    if (frame.flags & SHOT_TABLE_SHADOW) {
        // Keep the ball's diameter fixed. Only its shadow fades at the far edge.
        int fade = clamp(frame.ground_y - TABLE_TOP * SUBPIXEL, 0, 22 * SUBPIXEL);
        shadow = (BALL_RADIUS - 1) * fade / 22;
    }
    unsigned spin = display.theme->basketball ?
        (elapsed_frames % BASKETBALL_SPIN_FRAMES) * BASKETBALL_SPIN_PHASES / BASKETBALL_SPIN_FRAMES : 0;
    return (ball_t){frame.x, visible_ball_y(frame.y),
                    frame.flags & SHOT_VISIBLE ? BALL_RADIUS * SUBPIXEL : 0,
                    frame.shadow_x, frame.ground_y, shadow, 255, 0, spin};
}

static unsigned far_miss_fade_start(void) {
    // Some long rebounds return to the table. Keep them visible for the whole shot.
    unsigned fade = shot.last_frame;
    for (unsigned i = 1; i < shot.last_frame; ++i) {
        cup_pong_shot_frame_t frame = shot.frames[i];
        if (frame.ground_y >= TABLE_TOP * SUBPIXEL) fade = shot.last_frame;
        if (fade != shot.last_frame) continue;
        if (!(frame.flags & SHOT_BELOW_TABLE) || frame.ground_y >= FAR_MISS_DEPTH * SUBPIXEL) continue;
        int y = frame.y / SUBPIXEL;
        if (y + BALL_RADIUS >= TABLE_TOP && abs(frame.x / SUBPIXEL - BALL_X) * 256 < cup_pong_table_half_width(y)) fade = i;
    }
    return fade;
}

static ball_t sinking_ball(cup_pong_shot_frame_t entry, unsigned frame) {
    cup_t cup = cups[display.hit_cup];
    ball_t next = show_shot_frame(entry, shot.score_frame + frame);
    float t = (float)frame / SINK_FRAMES;
    next.x += (int)((cup.x * SUBPIXEL - next.x) * t);
    next.y += (int)((cup.y * SUBPIXEL - next.y) * t) + (int)(t * BALL_RADIUS * SUBPIXEL);
    next.opacity = 255 * (SINK_FRAMES - frame) / SINK_FRAMES;
    next.shadow_radius = 0;
    return next;
}

static int16_t between_samples(int16_t from, int16_t to, int offset, int span) {
    return from + (to - from) * offset / span;
}

static void pace_long_shot(cup_pong_shot_t *path) {
    enum { TICKS_PER_FRAME = 256 };
    // Without a contact, the sample before the final erase is the end of flight.
    unsigned end = path->first_contact_frame ? path->first_contact_frame : path->last_frame - 1;
    if (end < 2) return;

    int apex = path->frames[0].y;
    for (unsigned i = 1; i <= end; ++i) apex = min_int(apex, path->frames[i].y);
    // The tallest arcs spend the most time in the compressed part of the view.
    int saving = clamp((16 * SUBPIXEL - apex) * TICKS_PER_FRAME / (86 * SUBPIXEL),
                       0, TICKS_PER_FRAME * 2 / 5);
    if (!saving) return;

    uint16_t sample_time[CUP_PONG_SHOT_MAX_FRAMES + 1];
    sample_time[0] = 0;
    for (unsigned i = 1; i <= end; ++i) {
        int y = (path->frames[i - 1].y + path->frames[i].y) / 2;
        int u = clamp((58 * SUBPIXEL - y) * TICKS_PER_FRAME / (54 * SUBPIXEL), 0, TICKS_PER_FRAME);
        int weight = u * u * (3 * TICKS_PER_FRAME - 2 * u) / (TICKS_PER_FRAME * TICKS_PER_FRAME);
        sample_time[i] = sample_time[i - 1] + TICKS_PER_FRAME - saving * weight / TICKS_PER_FRAME;
    }
    unsigned paced_end = (sample_time[end] + TICKS_PER_FRAME / 2) / TICKS_PER_FRAME;
    unsigned removed = end - paced_end;
    if (!removed) return;

    // Resample the same arc at 60 Hz. Keep the contact and all subsequent samples intact.
    unsigned next = 1;
    cup_pong_shot_frame_t from = path->frames[0], to = path->frames[next];
    for (unsigned i = 1; i < paced_end; ++i) {
        // Rounding the total duration shifts each sample by at most half a frame.
        unsigned t = (i * sample_time[end] + paced_end / 2) / paced_end;
        while (sample_time[next] < t) {
            from = to;
            to = path->frames[++next];
        }
        int offset = t - sample_time[next - 1];
        int span = sample_time[next] - sample_time[next - 1];
        path->frames[i] = (cup_pong_shot_frame_t){
            between_samples(from.x, to.x, offset, span),
            between_samples(from.y, to.y, offset, span),
            between_samples(from.ground_y, to.ground_y, offset, span),
            between_samples(from.shadow_x, to.shadow_x, offset, span),
            offset * 2 >= span ? to.flags : from.flags
        };
    }
    memmove(path->frames + paced_end, path->frames + end,
            (path->last_frame - end + 1) * sizeof(path->frames[0]));
    path->last_frame -= removed;
    if (path->first_contact_frame) path->first_contact_frame -= removed;
    if (path->scored_cup >= 0) path->score_frame -= removed;
}

void cup_pong_display_launch(void) {
    rect_t previous = cup_pong_arrow_bounds();
    display.show_arrow = false;
    cup_pong_present(previous);

    display.meter_visible = false;
    cup_pong_paint_table(meter);
    cup_pong_present(meter);

    cup_pong_compute_shot(&shot, &shot_geometry, display.rack, display.aim_x, display.aim_y, display.power);
    pace_long_shot(&shot);
    display.hit_cup = shot.scored_cup;
    if (display.hit_cup < 0) miss_fade_start = far_miss_fade_start();
    display.cup_lifting = false;
    last_frame = 0;
    launch_us = time_us_64();
}

uint64_t cup_pong_display_next_frame_us(void) {
    return launch_us + ((last_frame + 1) * 1000000u + ANIMATION_HZ - 1) / ANIMATION_HZ;
}

void cup_pong_display_delay_shot(uint64_t delay_us) {
    launch_us += delay_us;
}

static cup_t lift_position(cup_t start, unsigned frame) {
    const int settle_height = CUP_LIFT_HEIGHT - 9;
    const int pull_distance = 21;
    if (frame <= CUP_LIFT_FRAMES) {
        // Ease into the measured peak before dropping a little and holding.
        int left = CUP_LIFT_FRAMES - (int)frame;
        start.y -= CUP_LIFT_HEIGHT - CUP_LIFT_HEIGHT * left * left * left /
                   (CUP_LIFT_FRAMES * CUP_LIFT_FRAMES * CUP_LIFT_FRAMES);
        return start;
    }
    frame -= CUP_LIFT_FRAMES;
    if (frame <= CUP_SETTLE_FRAMES) {
        int t = (int)frame;
        start.y -= CUP_LIFT_HEIGHT - 9 * t * t * (3 * CUP_SETTLE_FRAMES - 2 * t) /
                   (CUP_SETTLE_FRAMES * CUP_SETTLE_FRAMES * CUP_SETTLE_FRAMES);
        return start;
    }
    start.y -= settle_height;
    int slide = (int)frame - CUP_SETTLE_FRAMES - CUP_HOLD_FRAMES;
    if (slide <= 0) return start;
    if (slide <= CUP_PULL_FRAMES) {
        start.x -= pull_distance * slide * slide * (3 * CUP_PULL_FRAMES - 2 * slide) /
                   (CUP_PULL_FRAMES * CUP_PULL_FRAMES * CUP_PULL_FRAMES);
        return start;
    }
    start.x -= pull_distance;
    slide -= CUP_PULL_FRAMES;
    int distance = SCREEN_WIDTH + start.radius + 1 - start.x;
    // A short acceleration out of the pullback leads into a quick right exit.
    int eased = slide * slide * (2 * CUP_EXIT_FRAMES - slide);
    start.x += distance * eased / (CUP_EXIT_FRAMES * CUP_EXIT_FRAMES * CUP_EXIT_FRAMES);
    start.y -= slide / 3;
    return start;
}

static cup_pong_shot_result_t animate_scored_cup(unsigned frame) {
    unsigned lift_frame = frame - shot.score_frame - SINK_FRAMES - SCORE_PAUSE_FRAMES;
    cup_t start = cups[display.hit_cup];
    bool new_lift = (display.rack & (1u << display.hit_cup)) != 0;
    rect_t old = display.cup_lifting ? cup_pong_lifted_cup_bounds(display.lifted_cup) : empty;
    rect_t old_shadow = display.cup_lifting ? cup_pong_lifted_shadow_bounds(display.lifted_cup) : empty;
    display.cup_lifting = lift_frame < CUP_ANIMATION_FRAMES;
    if (display.cup_lifting) display.lifted_cup = lift_position(start, lift_frame);
    rect_t next = display.cup_lifting ? cup_pong_lifted_cup_bounds(display.lifted_cup) : empty;
    rect_t moved = motion_bounds(old, next);
    rect_t next_shadow = display.cup_lifting ? cup_pong_lifted_shadow_bounds(display.lifted_cup) : empty;
    if (new_lift) {
        display.rack &= ~(1u << display.hit_cup);
        rect_t rack_patch = cup_pong_cup_bounds(start);
        cup_pong_paint_table(rack_patch);
        moved = motion_bounds(rack_patch, moved);
    }
    cup_pong_present_with_shadow(moved, old_shadow, next_shadow);
    return display.cup_lifting ? CUP_PONG_IN_FLIGHT : CUP_PONG_HIT;
}

cup_pong_shot_result_t cup_pong_display_advance_shot(void) {
    unsigned frame = (unsigned)((time_us_64() - launch_us) * ANIMATION_HZ / 1000000u);
    if (frame == last_frame) return CUP_PONG_IN_FLIGHT;
    unsigned previous = last_frame;
    last_frame = frame;

    if (display.hit_cup < 0) {
        unsigned end = min_int(shot.last_frame, miss_fade_start + MISS_FADE_FRAMES);
        if (frame >= end) {
            cup_pong_move_ball((ball_t){0});
            return CUP_PONG_MISS;
        }
        ball_t next = show_shot_frame(shot.frames[frame], frame);
        // Once an overshoot starts to fade, it can't reappear on the next bounce.
        if (frame >= miss_fade_start) {
            next.opacity = 255 * (end - frame) / (end - miss_fade_start);
            // Let the rack gradually cover the ball where their silhouettes overlap.
            int depth = FAR_MISS_DEPTH * SUBPIXEL - next.shadow_y;
            next.depth_coverage = clamp(depth * 255 / (12 * SUBPIXEL), 0, 255);
            next.shadow_radius = 0;
        }
        cup_pong_move_ball(next);
        return CUP_PONG_IN_FLIGHT;
    }

    if (frame < shot.score_frame) {
        cup_pong_move_ball(show_shot_frame(shot.frames[frame], frame));
    } else if (frame < shot.score_frame + SINK_FRAMES) {
        cup_pong_move_ball(sinking_ball(shot.frames[shot.score_frame], frame - shot.score_frame));
    } else {
        cup_pong_move_ball((ball_t){0});
    }
    if (previous < shot.score_frame && frame >= shot.score_frame) {
        return CUP_PONG_SCORED;
    }
    if (frame >= shot.score_frame + SINK_FRAMES + SCORE_PAUSE_FRAMES)
        return animate_scored_cup(frame);
    return CUP_PONG_IN_FLIGHT;
}
