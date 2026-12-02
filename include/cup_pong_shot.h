#ifndef CUP_PONG_SHOT_H
#define CUP_PONG_SHOT_H

#include <stdbool.h>
#include <stdint.h>
#include "cup_pong.h"

#define CUP_PONG_SHOT_HZ 60
#define CUP_PONG_SHOT_SUBPIXEL 16
#define CUP_PONG_SHOT_MAX_FRAMES 156

typedef struct { int x, y, radius; } cup_pong_cup_t;

typedef struct {
    int launch_x, launch_y, screen_width, screen_height;
    int far_edge_y, far_half_width, side_run, side_rise;
    const cup_pong_cup_t *cups;
} cup_pong_shot_geometry_t;

typedef struct {
    // Screen position and table-plane depth in sixteenths of a pixel.
    int16_t x, y, ground_y, shadow_x;
    uint8_t flags;
} cup_pong_shot_frame_t;

enum {
    SHOT_VISIBLE = 1,
    SHOT_TABLE_SHADOW = 2,
    SHOT_BELOW_TABLE = 4
};

typedef struct {
    cup_pong_shot_frame_t frames[CUP_PONG_SHOT_MAX_FRAMES + 1];
    unsigned last_frame;
    unsigned rim_contacts, wall_contacts, table_bounces, floor_bounces;
    unsigned first_contact_frame, score_frame;
    int scored_cup;
} cup_pong_shot_t;

void cup_pong_compute_shot(cup_pong_shot_t *shot, const cup_pong_shot_geometry_t *scene,
                           unsigned rack, float aim_x, float aim_y, int power);

#endif
