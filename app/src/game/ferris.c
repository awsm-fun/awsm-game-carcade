// ferris.c — see ferris.h.

#include "game/ferris.h"

#include <math.h>

#include "sim/wheel.h"

static constexpr float TURNS = 0.09f; // rad/s, in its place
static constexpr float HANGS = 2.25f; // m, a gondola's height
static constexpr float FALLS = 17.0f; // m/s²
static constexpr float STEP = 1.0f / (float)SIM_HZ;
static constexpr vec3 ACROSS = {1.0f, 0.0f, 0.0f};
static constexpr vec3 UP = {0.0f, 1.0f, 0.0f};
static constexpr vec3 ALONG = {0.0f, 0.0f, 1.0f};

static vec3 to_vec3(b3Vec3 v) {
    return (vec3){v.x, v.y, v.z};
}

static vec3 hub(void) {
    return to_vec3(wheel_look(sim_get()).hub);
}

void ferris_begin(runtime_state *runtime, game_state *game) {
    vec3 at = hub();
    if (sim_get()->wheel.state == SIM_WHEEL_GONE) { // from the start: the boss is here
        for (int i = SLOT_WHEEL; i < SLOT_GONDOLAS + GAME_GONDOLAS; ++i) {
            if (runtime_get_slot(runtime, (uint32_t)i)->active) {
                runtime_release_slot(runtime, (uint32_t)i);
            }
        }
        for (int i = 0; i < GAME_GONDOLAS; ++i) {
            game->gondolas[i] = (game_gondola){.flying = true};
        }
        game->ferris_rolls = true;
        return;
    }
    runtime_spawn_node(runtime, SLOT_WHEEL, "ferris_wheel", at, quat_identity());
    for (int i = 0; i < GAME_GONDOLAS; ++i) {
        runtime_spawn_node(runtime, (uint32_t)(SLOT_GONDOLAS + i), "gondola", at, quat_identity());
        game->gondolas[i].flying = false;
    }
    game->ferris_rolls = false;
}

// Where gondola `i` hangs on the wheel that turns in its place, or falls from it.
static vec3 hangs_at(const game_state *game, vec3 middle, int i) {
    float angle = game->ferris_turned + 2.0f * MATH3D_PI * (float)i / (float)GAME_GONDOLAS;
    return vec3_add(middle, (vec3){0.0f, WHEEL_RADIUS * cosf(angle), WHEEL_RADIUS * sinf(angle)});
}

// The wheel hits the ground, and they come off: to both sides, and over the deck.
static void let_go(game_state *game, vec3 middle, int i) {
    float side = i % 2 == 0 ? 1.0f : -1.0f;
    game->gondolas[i] = (game_gondola){
        .flying = true,
        .position = hangs_at(game, middle, i),
        .speed = {side * (4.0f + 1.3f * (float)(i % 5)), 3.0f + 1.7f * (float)(i % 4),
                  2.5f * (float)(i % 6) - 6.0f},
    };
}

static void step_gondola(runtime_state *runtime, game_state *game, int i, vec3 middle,
                         bool teleport) {
    uint32_t slot = (uint32_t)(SLOT_GONDOLAS + i);
    game_gondola *gondola = &game->gondolas[i];
    if (!gondola->flying) {
        float swing = 0.05f * sinf(game->time * 0.9f + (float)i * 1.7f);
        runtime_set_pose(runtime, slot, hangs_at(game, middle, i),
                         quat_from_axis_angle(ACROSS, swing), teleport);
        return;
    }
    gondola->burst = false;
    if (!runtime_get_slot(runtime, slot)->active) {
        return;
    }
    gondola->speed.y -= FALLS * STEP;
    gondola->position = vec3_add(gondola->position, vec3_scale(gondola->speed, STEP));
    float x = gondola->position.x, z = gondola->position.z;
    bool deck = fabsf(x) < 40.0f && z > -72.0f && z < 58.0f;
    float ground = deck ? 0.9f : -100.0f; // it lies on its side
    if (gondola->position.y < ground && gondola->position.y > ground - 2.0f) {
        gondola->position.y = ground;
        gondola->bounces += 1;
        gondola->speed =
            (vec3){0.7f * gondola->speed.x, -0.35f * gondola->speed.y, 0.7f * gondola->speed.z};
    }
    // They are only drawn, so they mustn't lie around where cars drive.
    gondola->burst = gondola->bounces == 2;
    if (gondola->burst || gondola->position.y < -14.0f) {
        runtime_release_slot(runtime, slot);
        return;
    }
    float fast = sqrtf(gondola->speed.x * gondola->speed.x + gondola->speed.z * gondola->speed.z);
    gondola->turned += fast / 0.9f * STEP;
    float yaw = atan2f(gondola->speed.x, gondola->speed.z);
    if (fast > 0.3f) {
        gondola->yaw = yaw;
    }
    // It turns about its middle, not about the hook it hung from.
    quat rotation = quat_mul(quat_from_axis_angle(UP, gondola->yaw),
                             quat_from_axis_angle(ACROSS, gondola->turned));
    vec3 hook = quat_rotate(rotation, (vec3){0.0f, 0.5f * HANGS, 0.0f});
    runtime_set_pose(runtime, slot, vec3_add(gondola->position, hook), rotation, teleport);
}

void ferris_step(runtime_state *runtime, game_state *game, bool teleport) {
    const sim_match *match = sim_get();
    const sim_big_wheel *wheel = &match->wheel;
    wheel_now now = wheel_look(match);
    vec3 middle = to_vec3(now.hub);
    bool rolls = wheel->state >= SIM_WHEEL_OUT;
    if (wheel->state == SIM_WHEEL_GONE) {
        if (runtime_get_slot(runtime, SLOT_WHEEL)->active) {
            runtime_release_slot(runtime, SLOT_WHEEL);
        }
    } else if (!rolls) {
        // Shot at, it sways; when it gives way, more and more.
        float sway = 0.004f * (1.0f - wheel->health / WHEEL_HEALTH);
        if (wheel->state == SIM_WHEEL_CREAKS) {
            sway = 0.03f * (1.0f - (float)wheel->ticks / (float)WHEEL_CREAKS);
        } else if (wheel->state == SIM_WHEEL_FALLS) {
            sway = 0.0f;
        }
        game->ferris_turned = fmodf(game->ferris_turned + TURNS * STEP, 2.0f * MATH3D_PI);
        quat turn = quat_from_axis_angle(ACROSS, game->ferris_turned);
        quat tilt = quat_from_axis_angle(ALONG, sway * sinf(game->time * 23.0f));
        runtime_set_pose(runtime, SLOT_WHEEL, middle, quat_mul(tilt, turn),
                         teleport || game->ferris_rolls);
    } else {
        // The way it goes is the way it turns. Its model's axle is along X.
        float forwards = wheel->state == SIM_WHEEL_RESTS ? 0.0f : wheel->speed;
        game->ferris_turned =
            fmodf(game->ferris_turned + forwards / WHEEL_RADIUS * STEP, 2.0f * MATH3D_PI);
        float yaw = atan2f(now.ahead.x, now.ahead.z);
        float lean = asinf(now.axle.y);
        quat stands = quat_mul(quat_from_axis_angle(UP, yaw), quat_from_axis_angle(ALONG, lean));
        runtime_set_pose(runtime, SLOT_WHEEL, middle,
                         quat_mul(stands, quat_from_axis_angle(ACROSS, game->ferris_turned)),
                         teleport || !game->ferris_rolls);
    }
    for (int i = 0; i < GAME_GONDOLAS; ++i) {
        if (rolls && !game->gondolas[i].flying) {
            let_go(game, middle, i);
        } else if (!rolls && game->gondolas[i].flying) {
            // A rewind: it hasn't happened.
            game->gondolas[i].flying = false;
            if (!runtime_get_slot(runtime, (uint32_t)(SLOT_GONDOLAS + i))->active) {
                runtime_spawn_node(runtime, (uint32_t)(SLOT_GONDOLAS + i), "gondola", middle,
                                   quat_identity());
            }
        }
        step_gondola(runtime, game, i, middle, teleport);
    }
    game->ferris_rolls = rolls;
}
