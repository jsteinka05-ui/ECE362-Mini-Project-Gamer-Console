#include "cup_pong_shot.h"

#include <math.h>
#include <string.h>

// Fit the launch to the observed screen motion, then resolve contacts on the
// table plane. Screen y is ground y minus height for both parts of the shot.
#define SUBSTEPS 4
#define GRAVITY 1530.0f
#define REST_HEIGHT 8.0f
#define LOWER_FLOOR (-27.0f)
#define BALL_MARGIN 8

typedef struct { float x, y, z; } position_t;

typedef struct {
    float target_x, target_y, apex_y, apex_time, rim_time, ground_ease;
} launch_t;

typedef enum { NO_CONTACT, CUP_OPENING, CUP_RIM, CUP_WALL, TABLE, FLOOR } contact_kind_t;

typedef struct {
    float fraction;
    int cup;
    contact_kind_t kind;
    bool inside_lip;
} contact_t;

static float clampf(float value, float lo, float hi) {
    return value < lo ? lo : value > hi ? hi : value;
}

static float square(float value) { return value * value; }

static float half_width(const cup_pong_shot_geometry_t *scene, float y) {
    return scene->far_half_width + (y - scene->far_edge_y) * scene->side_run / scene->side_rise;
}

static bool over_table(const cup_pong_shot_geometry_t *scene, float x, float y) {
    return y >= scene->far_edge_y && y < scene->screen_height &&
           fabsf(x - scene->launch_x) <= half_width(scene, y);
}

static float cup_height(cup_pong_cup_t cup) { return 26.0f + (cup.radius - 13) * 2.0f; }
static float cup_ground_y(cup_pong_cup_t cup) { return cup.y + cup_height(cup); }

static launch_t make_launch(const cup_pong_shot_geometry_t *scene, float x, float y, int power) {
    float strength = clampf(power, 0, 100) / 100.0f;
    float range = 0.55f + 0.90f * strength;
    float target_y = scene->launch_y + (y - scene->launch_y) * range;
    float apex = clampf(scene->far_edge_y - 45 + (target_y - 77) * 0.50f, -18, 205);
    float apex_time = 0.46f + 0.08f * strength;
    float rim_time = apex_time + 0.265f + 0.025f * strength;
    float projected_speed = (scene->launch_y - apex) * 1.86f / apex_time;
    float ground_travel = scene->launch_y + REST_HEIGHT - target_y - 27.0f;
    float ground_ease = clampf(projected_speed * rim_time * 0.85f / fmaxf(1, ground_travel), 1.0f, 4.0f);
    return (launch_t){scene->launch_x + (x - scene->launch_x) * range, target_y,
                      apex, apex_time, rim_time, ground_ease};
}

static position_t flight_position(const cup_pong_shot_geometry_t *scene, launch_t launch, float t) {
    float progress = t / launch.rim_time;
    float ground_fraction = launch.ground_ease * progress / (1.0f + (launch.ground_ease - 1.0f) * progress);
    float ground_start = scene->launch_y + REST_HEIGHT;
    float ground = ground_start + (launch.target_y + 27.0f - ground_start) * ground_fraction;
    float screen_y;
    if (t < launch.apex_time) {
        float u = t / launch.apex_time;
        float ease = 1.0f - square(1.0f - u) * (1.0f + 0.14f * u);
        screen_y = scene->launch_y + (launch.apex_y - scene->launch_y) * ease;
    } else {
        float u = (t - launch.apex_time) / (launch.rim_time - launch.apex_time);
        screen_y = launch.apex_y + (launch.target_y - launch.apex_y) * u * u;
    }
    // Horizontal screen speed decreases with distance, as it does in the clip.
    float x = scene->launch_x + (launch.target_x - scene->launch_x) *
                                progress * (1.78f - 0.78f * progress);
    return (position_t){x, ground, ground - screen_y};
}

static position_t interpolate(position_t a, position_t b, float t) {
    return (position_t){a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

static void check_opening(contact_t *hit, position_t a, position_t b, cup_pong_cup_t cup, int i) {
    float height = cup_height(cup);
    if (a.z < height || b.z >= height || a.z <= b.z) return;
    float fraction = (a.z - height) / (a.z - b.z);
    if (fraction > hit->fraction) return;

    position_t cross = interpolate(a, b, fraction);
    float dx = cross.x - cup.x, dy = cross.y - cup_ground_y(cup);
    float opening_x = cup.radius - 3.5f, opening_y = cup.radius * 0.562f - 1.5f;
    bool opening = square(dx / opening_x) + square(dy / opening_y) <= 1.0f;
    if (opening || square(dx / (cup.radius + 3.0f)) + square(dy / (cup.radius * 0.63f + 2.4f)) <= 1.0f) {
        // If two adjacent outer rims overlap, a clear opening at that height wins.
        if (fraction < hit->fraction || opening || hit->kind != CUP_OPENING) {
            bool inside_lip = square(dx / cup.radius) + square(dy / (cup.radius * 0.60f)) < 1.0f;
            *hit = (contact_t){fraction, i, opening ? CUP_OPENING : CUP_RIM, inside_lip};
        }
    }
}

static void check_wall(contact_t *hit, position_t a, position_t b, cup_pong_cup_t cup, int i) {
    float height = cup_height(cup);
    if ((a.z > height && b.z > height) || (a.z < REST_HEIGHT && b.z < REST_HEIGHT)) return;
    float y = cup_ground_y(cup);
    float outer = cup.radius + 3.0f;
    if (fminf(a.x, b.x) > cup.x + outer || fmaxf(a.x, b.x) < cup.x - outer ||
        fminf(a.y, b.y) > y + outer || fmaxf(a.y, b.y) < y - outer) return;

    // Intersect the swept center with the tapered wall, expanded for a near miss.
    float taper = 0.64f + 0.36f * clampf((a.z + b.z) / (2.0f * height), 0, 1);
    float rx = cup.radius * taper + 2.1f, ry = rx * 0.61f + 1.0f;
    float dx = (b.x - a.x) / rx, dy = (b.y - a.y) / ry;
    float x0 = (a.x - cup.x) / rx, y0 = (a.y - y) / ry;
    float speed = dx * dx + dy * dy;
    float offset = x0 * x0 + y0 * y0 - 1.0f;
    float approach = x0 * dx + y0 * dy;
    if (speed < 0.000001f || approach >= 0 || offset < 0) return;
    float discriminant = approach * approach - speed * offset;
    if (discriminant < 0) return;
    float fraction = (-approach - sqrtf(discriminant)) / speed;
    if (fraction < 0 || fraction > 1.0f || fraction >= hit->fraction) return;
    float z = a.z + (b.z - a.z) * fraction;
    if (z >= REST_HEIGHT && z < height) *hit = (contact_t){fraction, i, CUP_WALL, false};
}

static contact_t find_contact(const cup_pong_shot_geometry_t *scene, unsigned rack,
                              position_t a, position_t b, bool rolling) {
    contact_t hit = {1.001f, -1, NO_CONTACT, false};
    for (int i = 0; i < TOTAL_CUPS; ++i) {
        if (!(rack & (1u << i))) continue;
        cup_pong_cup_t cup = scene->cups[i];
        check_opening(&hit, a, b, cup, i);
        check_wall(&hit, a, b, cup, i);
    }
    if (rolling || a.z <= b.z) return hit;

    if (a.z >= REST_HEIGHT && b.z < REST_HEIGHT) {
        float fraction = (a.z - REST_HEIGHT) / (a.z - b.z);
        position_t cross = interpolate(a, b, fraction);
        if (fraction < hit.fraction && over_table(scene, cross.x, cross.y)) {
            hit = (contact_t){fraction, -1, TABLE, false};
        }
    }
    if (a.z >= LOWER_FLOOR && b.z < LOWER_FLOOR) {
        float fraction = (a.z - LOWER_FLOOR) / (a.z - b.z);
        if (fraction < hit.fraction) hit = (contact_t){fraction, -1, FLOOR, false};
    }
    return hit;
}

static void deflect_from_cup(position_t *pos, position_t *velocity, cup_pong_cup_t cup, contact_t hit) {
    float nx = pos->x - cup.x, ny = (pos->y - cup_ground_y(cup)) * 1.52f;
    float length = sqrtf(nx * nx + ny * ny);
    nx /= length;
    ny /= length;
    float towards = fminf(0, velocity->x * nx + velocity->y * ny);
    if (hit.inside_lip) {
        // An inside graze can still drop into this cup or a neighbor.
        velocity->x = velocity->x * 0.58f - nx * 63.0f;
        velocity->y = velocity->y * 0.58f - ny * 57.0f;
        velocity->z = clampf(-velocity->z * 0.13f, 45.0f, 100.0f);
        pos->z = cup_height(cup) + 0.08f;
        return;
    }
    float speed = hit.kind == CUP_RIM ? 1.30f : 1.42f;
    velocity->x = (velocity->x - speed * towards * nx) * 0.80f;
    velocity->y = (velocity->y - speed * towards * ny) * 0.80f;
    if (hit.kind == CUP_RIM) {
        // A lip strike can pop sideways or back toward the player.
        velocity->x += nx * (112.0f + 0.36f * fabsf(velocity->z));
        velocity->y += ny * 95.0f;
        velocity->z = clampf(-velocity->z * 0.49f + 39.0f, 129.0f, 350.0f);
        pos->z = cup_height(cup) + 0.08f;
    } else {
        velocity->z = fmaxf(velocity->z, 66.0f);
        pos->x += 0.4f * nx;
        pos->y += 0.4f * ny;
    }
}

static void rebound_from_surface(position_t *velocity, bool floor, unsigned landings, bool *rolling) {
    float upward = -velocity->z * (floor ? 0.58f : 0.53f);
    velocity->x *= floor ? 0.74f : 0.79f;
    velocity->y *= floor ? 0.68f : 0.77f;
    *rolling = upward < 80.0f || landings >= 3;
    velocity->z = *rolling ? 0 : fminf(upward, floor ? 284.0f : 318.0f);
}

static cup_pong_shot_frame_t project(const cup_pong_shot_geometry_t *scene, position_t pos) {
    const float scale = CUP_PONG_SHOT_SUBPIXEL;
    float y = pos.y - pos.z;
    float shadow_x = pos.x + 2.0f - clampf(pos.z - REST_HEIGHT, 0, 110.0f) * 0.69f;
    unsigned flags = SHOT_VISIBLE;
    if (pos.z >= 0 && over_table(scene, shadow_x, pos.y)) flags |= SHOT_TABLE_SHADOW;
    if (pos.z < 0) flags |= SHOT_BELOW_TABLE;
    return (cup_pong_shot_frame_t){(int16_t)lroundf(pos.x * scale), (int16_t)lroundf(y * scale),
        (int16_t)lroundf(pos.y * scale), (int16_t)lroundf(shadow_x * scale), (uint8_t)flags};
}

void cup_pong_compute_shot(cup_pong_shot_t *shot, const cup_pong_shot_geometry_t *scene,
                           unsigned rack, float aim_x, float aim_y, int power) {
    const float step = 1.0f / (CUP_PONG_SHOT_HZ * SUBSTEPS);
    memset(shot, 0, sizeof(*shot));
    shot->scored_cup = -1;
    launch_t launch = make_launch(scene, aim_x, aim_y, power);
    position_t pos = flight_position(scene, launch, 0), velocity = {0};
    bool first_arc = true, rolling = false, floor_roll = false;
    unsigned rest = 0;
    shot->frames[0] = project(scene, pos);

    for (unsigned substep = 1; substep < CUP_PONG_SHOT_MAX_FRAMES * SUBSTEPS; ++substep) {
        position_t from = pos;
        if (first_arc) {
            float elapsed = substep * step;
            pos = flight_position(scene, launch, elapsed);
            velocity = (position_t){(pos.x - from.x) / step, (pos.y - from.y) / step, (pos.z - from.z) / step};
            if (elapsed >= launch.rim_time) first_arc = false;
        } else {
            pos.x += velocity.x * step;
            pos.y += velocity.y * step;
            if (rolling && !floor_roll && !over_table(scene, pos.x, pos.y)) rolling = false;
            if (rolling) {
                velocity.x *= 0.979f;
                velocity.y *= 0.979f;
                if (velocity.x * velocity.x + velocity.y * velocity.y < 400.0f) ++rest;
            } else {
                rest = 0;
                pos.z += (velocity.z - GRAVITY * step / 2.0f) * step;
                velocity.z -= GRAVITY * step;
            }
        }

        contact_t hit = find_contact(scene, rack, from, pos, rolling);
        if (hit.kind != NO_CONTACT) {
            unsigned frame = (substep + SUBSTEPS - 1) / SUBSTEPS;
            if (!shot->first_contact_frame) shot->first_contact_frame = frame;
            pos = interpolate(from, pos, hit.fraction);
            first_arc = false;
            rolling = false;
            rest = 0;
            if (hit.kind == CUP_OPENING) {
                shot->scored_cup = hit.cup;
                shot->score_frame = frame;
                shot->last_frame = frame;
                shot->frames[frame] = project(scene, pos);
                return;
            }
            if (hit.kind == CUP_RIM || hit.kind == CUP_WALL) {
                if (hit.kind == CUP_RIM) ++shot->rim_contacts;
                else ++shot->wall_contacts;
                deflect_from_cup(&pos, &velocity, scene->cups[hit.cup], hit);
            } else {
                floor_roll = hit.kind == FLOOR;
                unsigned landings = floor_roll ? shot->floor_bounces : shot->table_bounces;
                rebound_from_surface(&velocity, floor_roll, landings, &rolling);
                if (!rolling) {
                    if (floor_roll) ++shot->floor_bounces;
                    else ++shot->table_bounces;
                }
                // Use an exact contact height to avoid repeated zero-time hits.
                pos.z = floor_roll ? LOWER_FLOOR : REST_HEIGHT;
            }
        }

        if (substep % SUBSTEPS == 0) {
            unsigned frame = substep / SUBSTEPS;
            shot->frames[frame] = project(scene, pos);
            shot->last_frame = frame;
            // A high ball can return from above the view. A ball going out the
            // side or continuing well beyond the far edge has left the scene.
            if (rest >= 15 || (pos.x < -BALL_MARGIN && velocity.x <= 0) ||
                (pos.x > scene->screen_width + BALL_MARGIN && velocity.x >= 0) ||
                (pos.y < scene->far_edge_y - 69 && velocity.y <= 0) ||
                (pos.y > scene->screen_height + 23 && velocity.y >= 0)) break;
        }
    }
    // Let the compositor erase the last visible patch with the final sample.
    shot->frames[++shot->last_frame] = (cup_pong_shot_frame_t){0};
}
