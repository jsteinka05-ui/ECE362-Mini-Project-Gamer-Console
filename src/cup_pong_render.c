#include "cup_pong_render.h"
#include "lcd.h"
#include "lcd_dma.h"

#include <string.h>

_Static_assert(SCREEN_WIDTH == LCD_W && SCREEN_HEIGHT == LCD_H, "Renderer and LCD dimensions must match");

const cup_t cups[TOTAL_CUPS] = {
    {CUP_PONG_AIM_X, CUP_PONG_AIM_Y, 14},
    {105, 77, 14}, {135, 77, 14},
    {91, 64, 13}, {120, 64, 13}, {149, 64, 13},
    {78, 51, 13}, {106, 51, 13}, {134, 51, 13}, {162, 51, 13}
};

const cup_pong_shot_geometry_t shot_geometry = {
    BALL_X, BALL_Y, SCREEN_WIDTH, SCREEN_HEIGHT, TABLE_TOP,
    TABLE_FAR_HALF, TABLE_SIDE_RUN, TABLE_SIDE_RISE, cups
};

uint16_t cup_pong_background[SCREEN_WIDTH * SCREEN_HEIGHT];
// Reused for camera-frame differences, Options previews, and pause restoration.
uint16_t cup_pong_scratch[SCREEN_WIDTH * SCREEN_HEIGHT];
static uint16_t tiles[2][PATCH_PIXELS];
static unsigned tile_index;
static uint8_t cup_foreground[(RACK_BOTTOM + 1) * SCREEN_WIDTH / 8];

_Static_assert(SCREEN_WIDTH % 8 == 0, "Cup coverage rows must contain whole bytes");

static const theme_t themes[CUP_PONG_THEME_COUNT] = {
    {
        .name = "CLASSIC",
        .floor = {RGB_HEX(0x674430), RGB_HEX(0x714C35), RGB_HEX(0x795239), RGB_HEX(0x6C4731)},
        .seam = RGB_HEX(0x4D3226), .joint = RGB_HEX(0x56372A),
        .table_far = RGB_HEX(0x109655), .table_near = RGB_HEX(0x18A35E),
        .line = CREAM, .shadow = RGB_HEX(0x0D3023),
        .cups = {{0x6C101F, 0xF54445, 0x861824}, {0x102167, 0x457FF1, 0x182C80}}
    },
    {
        .name = "PURDUE",
        .floor = {RGB_HEX(0x18191B), RGB_HEX(0x1C1D1F), RGB_HEX(0x202124), RGB_HEX(0x1A1B1E)},
        .seam = RGB_HEX(0x101113), .joint = RGB_HEX(0x27282A),
        .table_far = RGB_HEX(0xD8B77D), .table_near = RGB_HEX(0xE7C58E),
        .line = RGB_HEX(0xCEB888), .shadow = RGB_HEX(0x332716),
        .cups = {{0x090A0D, 0x555963, 0x111317}, {0x73602D, 0xE8CE8F, 0x8E7235}},
        .basketball = true
    }
};
cup_pong_render_state_t display = {
    .aim_x = CUP_PONG_AIM_X, .aim_y = CUP_PONG_AIM_Y, .theme = &themes[0],
};

void cup_pong_bg_span(rect_t clip, int x0, int x1, int y, uint16_t color) {
    if (y < clip.y0 || y > clip.y1) return;
    int end = min_int(x1, clip.x1);
    for (int x = max_int(x0, clip.x0); x <= end; ++x) {
        cup_pong_background[y * SCREEN_WIDTH + x] = color;
    }
}

void cup_pong_bg_fill(rect_t r, uint16_t color) {
    r = intersection(r, screen);
    for (int y = r.y0; y <= r.y1; ++y) {
        cup_pong_bg_span(r, r.x0, r.x1, y, color);
    }
}

void cup_pong_bg_text(int x, int y, const char *text, int scale, uint16_t color) {
    for (; *text; ++text, x += 8 * scale) {
        for (int row = 0; row < 16; ++row) {
            unsigned pixels = lcd_glyph_row_8x16(*text, row);
            for (int col = 0; pixels; ++col, pixels >>= 1) {
                if (pixels & 1) {
                    int left = x + col * scale;
                    int top = y + row * scale;
                    cup_pong_bg_fill((rect_t){left, top, left + scale - 1, top + scale - 1}, color);
                }
            }
        }
    }
}

void cup_pong_bg_center(int y, const char *text, int scale, uint16_t color) {
    cup_pong_bg_text((SCREEN_WIDTH - (int)strlen(text) * 8 * scale) / 2, y, text, scale, color);
}

static void set_cup_foreground(int x, int y) {
    unsigned index = (unsigned)y * SCREEN_WIDTH + x;
    cup_foreground[index / 8] |= (uint8_t)(1u << (index % 8));
}

bool cup_pong_cup_in_front(int x, int y) {
    if (y > RACK_BOTTOM) return false;
    unsigned index = (unsigned)y * SCREEN_WIDTH + x;
    return (cup_foreground[index / 8] & (1u << (index % 8))) != 0;
}

// Fill a span with 1/256-pixel endpoints and blend fractional edge coverage.
void cup_pong_blend_span(rect_t clip, int first, int end, int y, uint16_t color, unsigned opacity) {
    const int pixel = 256;
    int left = max_int(clip.x0, max_int(0, first) / pixel);
    int right = min_int(clip.x1, (end - 1) / pixel);
    for (int x = left; x <= right; ++x) {
        int covered = min_int(end, (x + 1) * pixel) - max_int(first, x * pixel);
        uint16_t *dst = &cup_pong_background[y * SCREEN_WIDTH + x];
        *dst = cup_pong_blend565(*dst, color, covered * opacity / pixel);
    }
}

void cup_pong_paint_cup(rect_t clip, cup_t c, bool shadow_only) {
    rect_t bounds = intersection(clip, cup_pong_cup_bounds(c));
    for (int y = bounds.y0; y <= bounds.y1; ++y) {
        const cup_sprite_pixel_t *row = cup_sprite_row(c.radius, y - c.y);
        for (int x = bounds.x0; x <= bounds.x1; ++x) {
            const cup_sprite_pixel_t *p = &row[x - c.x + CUP_SPRITE_LEFT];
            uint16_t *pixel = &cup_pong_background[y * SCREEN_WIDTH + x];
            if (shadow_only) {
                if (p->shadow) *pixel = cup_pong_blend565(*pixel, display.theme->shadow, p->shadow);
            } else if (p->coverage) {
                *pixel = cup_pong_blend565(*pixel, p->colors[display.blue_rack], p->coverage);
                if (p->coverage >= 128) set_cup_foreground(x, y);
            }
        }
    }
}

void cup_pong_prepare_theme(void) {
    if (display.cups_ready) return;
    cup_sprite_init(display.theme->cups);
    const int depth = TABLE_BOTTOM - TABLE_TOP;
    for (int y = 0; y <= depth; ++y) {
        display.table_rows[y] = cup_pong_blend565(display.theme->table_far, display.theme->table_near, y * 255 / depth);
    }
    display.cups_ready = true;
}

void cup_pong_set_theme(unsigned selected) {
    if (selected >= CUP_PONG_THEME_COUNT || &themes[selected] == display.theme) return;
    display.theme = &themes[selected];
    display.cups_ready = false;
}

void cup_pong_paint_floor(rect_t clip) {
    for (int y = clip.y0; y <= clip.y1; ++y) {
        int plank = (y + 5) / 15;
        uint16_t floor = (y + 5) % 15 == 0 ? display.theme->seam : display.theme->floor[plank % 4];
        cup_pong_bg_span(clip, clip.x0, clip.x1, y, floor);
        int seam = ((plank * 53) % 130) + 8;
        cup_pong_bg_span(clip, seam, seam, y, display.theme->joint);
        cup_pong_bg_span(clip, seam + 128, seam + 128, y, display.theme->joint);
        if ((y + 5) % 15 == 4) {
            cup_pong_bg_span(clip, seam + 6, seam + 65, y, display.theme->floor[(plank + 1) % 4]);
        }
    }
}

void cup_pong_paint_empty_table(rect_t clip) {
    clip = intersection(clip, screen);
    if (!area(clip)) return;
    cup_pong_paint_floor(clip);
    for (int y = clip.y0; y <= min_int(clip.y1, RACK_BOTTOM); ++y) {
        uint8_t *first = cup_foreground + (y * SCREEN_WIDTH + clip.x0) / 8;
        uint8_t *last = cup_foreground + (y * SCREEN_WIDTH + clip.x1) / 8;
        uint8_t before = *first & ((1u << (clip.x0 % 8)) - 1u);
        uint8_t after = *last & (0xffu << (clip.x1 % 8 + 1));
        // Clear whole bytes and retain bits outside either edge of this patch.
        memset(first, 0, (size_t)(last - first + 1));
        *first |= before;
        *last |= after;
    }
    if (display.theme->basketball) {
        cup_pong_paint_purdue_table(clip);
        return;
    }
    for (int y = max_int(clip.y0, TABLE_TOP); y <= min_int(clip.y1, TABLE_BOTTOM); ++y) {
        int depth = y - TABLE_TOP;
        int half = cup_pong_table_half_width(y);
        int left = BALL_X * 256 - half, right = BALL_X * 256 + half;
        cup_pong_blend_span(clip, left, right, y, display.theme->line, y == TABLE_TOP ? 192 : 255);
        if (y > TABLE_TOP + 1) {
            cup_pong_blend_span(clip, left + 512, right - 512, y, display.table_rows[depth], 255);
            cup_pong_blend_span(clip, BALL_X * 256 - 224, BALL_X * 256 + 224, y, display.theme->line, 255);
        }
    }
}

// Restore the table, then paint the cups and their shadows from back to front.
void cup_pong_paint_rack(rect_t clip, const cup_t *positions, int count, unsigned mask) {
    cup_pong_paint_empty_table(clip);
    // Cast shadows onto the table first, then layer cup walls from back to front.
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = count - 1; i >= 0; --i) {
            if ((mask & (1u << i)) && area(intersection(clip, cup_pong_cup_bounds(positions[i])))) {
                cup_pong_paint_cup(clip, positions[i], pass == 0);
            }
        }
    }
}

void cup_pong_paint_table(rect_t clip) {
    cup_pong_paint_rack(clip, cups, TOTAL_CUPS, display.rack);
}

void cup_pong_present_region(rect_t dirty, bool overlays) {
    dirty = intersection(dirty, screen);
    if (!area(dirty)) return;
    // One window for small patches. Large regions are streamed as full rows.
    int width = dirty.x1 - dirty.x0 + 1;
    int rows_per_patch = PATCH_PIXELS / width;
    for (int y = dirty.y0; y <= dirty.y1; y += rows_per_patch) {
        int height = min_int(rows_per_patch, dirty.y1 - y + 1);
        uint16_t *tile = tiles[tile_index];
        for (int row = 0; row < height; ++row) {
            memcpy(tile + row * width, cup_pong_background + (y + row) * SCREEN_WIDTH + dirty.x0,
                   (size_t)width * sizeof(*tile));
        }
        if (overlays) cup_pong_paint_overlays(tile, (rect_t){dirty.x0, y, dirty.x1, y + height - 1});
        // The other tile can still be transmitting while we prepare this one.
        lcd_dma_start(dirty.x0, y, width, height, tile);
        tile_index ^= 1;
    }
}

void cup_pong_present(rect_t dirty) {
    cup_pong_present_region(dirty, true);
}

void cup_pong_present_pair(rect_t a, rect_t b) {
    a = intersection(a, screen);
    b = intersection(b, screen);
    if (!area(a)) { cup_pong_present(b); return; }
    if (!area(b)) { cup_pong_present(a); return; }
    rect_t combined = enclosing(a, b);
    // A new address window costs 11 wire bytes plus SPI/DMA setup.
    if ((area(combined) <= PATCH_PIXELS && area(intersection(a, b))) ||
        area(combined) <= area(a) + area(b) + 24) {
        cup_pong_present(combined);
    } else {
        cup_pong_present(a);
        cup_pong_present(b);
    }
}

void cup_pong_present_with_shadow(rect_t sprite, rect_t old_shadow, rect_t next_shadow) {
    rect_t shadow = motion_bounds(old_shadow, next_shadow);
    if (area(intersection(sprite, shadow))) {
        rect_t patch = enclosing(sprite, shadow);
        if (area(patch) <= PATCH_PIXELS) {
            cup_pong_present(patch);
            return;
        }
    }
    cup_pong_present_pair(old_shadow, next_shadow);
    cup_pong_present(sprite);
}

void cup_pong_show_scene(void) {
    lcd_dma_blit(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, cup_pong_background);
}

void cup_pong_present_turn_frame(bool first_frame) {
    if (first_frame) {
        cup_pong_show_scene();
        memcpy(cup_pong_scratch, cup_pong_background, sizeof(cup_pong_scratch));
        return;
    }

    // Changes on opposite sides of the screen often have clean pixels between
    // them. Update small regions through the gameplay DMA buffers to skip that gap.
    for (int y = 0; y < SCREEN_HEIGHT; y += TURN_PATCH_HEIGHT) {
        int bottom = min_int(y + TURN_PATCH_HEIGHT, SCREEN_HEIGHT);
        for (int x = 0; x < SCREEN_WIDTH; x += TURN_PATCH_WIDTH) {
            int right = min_int(x + TURN_PATCH_WIDTH, SCREEN_WIDTH);
            rect_t dirty = {right, bottom, -1, -1};
            for (int row = y; row < bottom; ++row) {
                const uint16_t *src = cup_pong_background + row * SCREEN_WIDTH;
                const uint16_t *old = cup_pong_scratch + row * SCREEN_WIDTH;
                if (memcmp(src + x, old + x, (right - x) * sizeof(*src)) == 0) continue;
                int first = x, last = right - 1;
                while (src[first] == old[first]) ++first;
                while (src[last] == old[last]) --last;
                dirty.x0 = min_int(dirty.x0, first);
                dirty.x1 = max_int(dirty.x1, last);
                dirty.y0 = min_int(dirty.y0, row);
                dirty.y1 = row;
            }
            cup_pong_present_region(dirty, false);
        }
    }
    lcd_dma_wait();
    memcpy(cup_pong_scratch, cup_pong_background, sizeof(cup_pong_scratch));
}
