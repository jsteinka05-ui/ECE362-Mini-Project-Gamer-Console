#ifndef CUP_PONG_RENDER_H
#define CUP_PONG_RENDER_H

#include "cup_pong_display.h"
#include "cup_pong_shot.h"
#include "cup_sprite.h"

#define RGB(r, g, b) (((r) >> 3) << 11 | ((g) >> 2) << 5 | ((b) >> 3))
#define RGB_HEX(color) RGB(((color) >> 16) & 255, ((color) >> 8) & 255, (color) & 255)
#define INK       RGB(17, 30, 29)
#define PANEL     RGB(28, 47, 44)
#define MUTED     RGB(156, 183, 167)
#define CREAM     RGB(249, 241, 217)
#define GOLD      RGB(255, 210, 100)

#define BALL_X CUP_PONG_AIM_X
#define BALL_Y 282
#define BALL_RADIUS 7
#define PATCH_PIXELS (56 * 56)
#define TABLE_TOP 55
#define FAR_MISS_DEPTH (TABLE_TOP - BALL_RADIUS)
#define TABLE_BOTTOM (SCREEN_HEIGHT - 1)
#define TABLE_FAR_HALF 95
#define TABLE_SIDE_RUN 25
#define TABLE_SIDE_RISE 127
#define RACK_BOTTOM (CUP_PONG_AIM_Y + CUP_SPRITE_BOTTOM)
#define ANIMATION_HZ CUP_PONG_SHOT_HZ
#define TURN_PATCH_WIDTH 60
#define TURN_PATCH_HEIGHT 9
#define SUBPIXEL CUP_PONG_SHOT_SUBPIXEL

typedef struct { float x, y; } point_t;
typedef struct { int x0, y0, x1, y1; } rect_t;
typedef cup_pong_cup_t cup_t;

typedef struct {
    // Ball coordinates and radius are in sixteenths of a pixel.
    int x, y, radius;
    int shadow_x, shadow_y, shadow_radius;
    unsigned opacity;
    unsigned depth_coverage;
    unsigned spin_phase;  // Backspin phase; advances with shot frames, not position.
} ball_t;

typedef struct {
    point_t tail, tip, left, right;
} arrow_t;

typedef struct {
    const char *name;
    uint16_t floor[4], seam, joint;
    uint16_t table_far, table_near, line, shadow;
    cup_sprite_palette_t cups[2];
    bool basketball;
} theme_t;

typedef struct {
    unsigned rack;
    bool blue_rack;
    float aim_x, aim_y;
    int power;
    bool show_arrow;
    arrow_t arrow;
    ball_t ball;
    int hit_cup;
    bool cup_lifting;
    cup_t lifted_cup;
    bool meter_visible;
    unsigned displayed_seconds, displayed_score;
    const theme_t *theme;
    bool cups_ready;
    uint16_t table_rows[SCREEN_HEIGHT - TABLE_TOP];
} cup_pong_render_state_t;

static const rect_t screen = {0, 0, SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1};
static const rect_t empty = {0, 0, -1, -1};

// Internal to the rendering modules. Only this renderer owns framebuffers.
extern cup_pong_render_state_t display;
extern uint16_t cup_pong_background[SCREEN_WIDTH * SCREEN_HEIGHT];
extern uint16_t cup_pong_scratch[SCREEN_WIDTH * SCREEN_HEIGHT];
extern const cup_t cups[TOTAL_CUPS];
extern const cup_pong_shot_geometry_t shot_geometry;

static inline int min_int(int a, int b) { return a < b ? a : b; }
static inline int max_int(int a, int b) { return a > b ? a : b; }
static inline int clamp(int n, int lo, int hi) { return min_int(max_int(n, lo), hi); }

static inline rect_t intersection(rect_t a, rect_t b) {
    return (rect_t){max_int(a.x0, b.x0), max_int(a.y0, b.y0),
                    min_int(a.x1, b.x1), min_int(a.y1, b.y1)};
}

static inline int area(rect_t r) {
    return max_int(0, r.x1 - r.x0 + 1) * max_int(0, r.y1 - r.y0 + 1);
}

static inline rect_t enclosing(rect_t a, rect_t b) {
    return (rect_t){min_int(a.x0, b.x0), min_int(a.y0, b.y0),
                    max_int(a.x1, b.x1), max_int(a.y1, b.y1)};
}

static inline rect_t motion_bounds(rect_t old, rect_t next) {
    old = intersection(old, screen);
    next = intersection(next, screen);
    if (!area(old)) return next;
    if (!area(next)) return old;
    return enclosing(old, next);
}

static inline rect_t cup_pong_cup_bounds(cup_t cup) {
    return (rect_t){cup.x - CUP_SPRITE_LEFT, cup.y - CUP_SPRITE_TOP,
                    cup.x + CUP_SPRITE_RIGHT, cup.y + CUP_SPRITE_BOTTOM};
}

// Keep per-pixel blending available for inlining in every rendering module.
static inline uint16_t cup_pong_blend565(uint16_t bg, uint16_t fg, unsigned alpha) {
    if (!alpha) return bg;
    if (alpha == 255) return fg;
    const unsigned inverse = 255 - alpha;
    unsigned r = (((bg >> 11) * inverse + (fg >> 11) * alpha) + 127) / 255;
    unsigned g = ((((bg >> 5) & 63) * inverse + ((fg >> 5) & 63) * alpha) + 127) / 255;
    unsigned b = (((bg & 31) * inverse + (fg & 31) * alpha) + 127) / 255;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static inline int cup_pong_table_half_width(int y) {
    int depth = clamp(y, TABLE_TOP, TABLE_BOTTOM) - TABLE_TOP;
    return TABLE_FAR_HALF * 256 + depth * TABLE_SIDE_RUN * 256 / TABLE_SIDE_RISE;
}

void cup_pong_bg_span(rect_t clip, int x0, int x1, int y, uint16_t color);
void cup_pong_bg_fill(rect_t r, uint16_t color);
void cup_pong_bg_text(int x, int y, const char *text, int scale, uint16_t color);
void cup_pong_bg_center(int y, const char *text, int scale, uint16_t color);
bool cup_pong_cup_in_front(int x, int y);
void cup_pong_blend_span(rect_t clip, int first, int end, int y, uint16_t color, unsigned opacity);
void cup_pong_paint_cup(rect_t clip, cup_t cup, bool shadow_only);
void cup_pong_prepare_theme(void);
void cup_pong_set_theme(unsigned selected);
void cup_pong_paint_floor(rect_t clip);
void cup_pong_paint_empty_table(rect_t clip);
void cup_pong_paint_purdue_table(rect_t clip);
void cup_pong_paint_purdue_preview(rect_t clip);
void cup_pong_paint_rack(rect_t clip, const cup_t *positions, int count, unsigned mask);
void cup_pong_paint_table(rect_t clip);
void cup_pong_present_region(rect_t dirty, bool overlays);
void cup_pong_present(rect_t dirty);
void cup_pong_present_pair(rect_t a, rect_t b);
void cup_pong_present_with_shadow(rect_t sprite, rect_t old_shadow, rect_t next_shadow);
void cup_pong_show_scene(void);
rect_t cup_pong_arrow_bounds(void);
rect_t cup_pong_lifted_cup_bounds(cup_t cup);
rect_t cup_pong_lifted_shadow_bounds(cup_t cup);
void cup_pong_move_ball(ball_t next);
arrow_t cup_pong_make_arrow(void);
void cup_pong_clear_result_sprites(rect_t panel);
void cup_pong_paint_overlays(uint16_t *tile, rect_t region);
void cup_pong_present_turn_frame(bool first_frame);

#endif
