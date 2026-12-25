// lift_view.c — see lift_view.h.

#include "game/lift_view.h"

#include <math.h>

#include "sim/boss.h"
#include "sim/lift.h"

enum { CAB, SHUTTER, LAMPS, LIGHT = LAMPS + BOSS_LIVES, PARTS };
static_assert(PARTS <= GAME_BOSS_PARTS, "a slot for each part");

static constexpr float ROLLS = 1.80f; // how far the shutter goes up, as in tools/art/lift.py
static constexpr float DRAWN = 3.2f;  // the reach that the light has there
static constexpr vec3 UP = {0.0f, 1.0f, 0.0f};

static uint32_t part(int which) {
    return (uint32_t)(SLOT_BOSS + which);
}

static bool is_drawn(runtime_state *runtime, int which) {
    return runtime_get_slot(runtime, part(which))->active;
}

static void hide(runtime_state *runtime, int which) {
    if (is_drawn(runtime, which)) {
        runtime_release_slot(runtime, part(which));
    }
}

// What it would come down on, for its light.
static float ground(b3Vec3 at) {
    float fraction;
    b3Vec3 normal, from = {at.x, LIFT_HIGH, at.z}, down = {0.0f, -40.0f, 0.0f};
    return sim_look(from, down, &fraction, &normal) ? from.y - 40.0f * fraction : 0.0f;
}

static void lay_light(runtime_state *runtime, game_state *game) {
    const sim_boss *boss = &sim_get()->boss;
    bool red = boss->state == SIM_BOSS_AIMS;
    if (sim_get()->phase != SIM_PHASE_PLAY || (!red && boss->state != SIM_BOSS_LOOKS)) {
        hide(runtime, LIGHT);
        return;
    }
    vec3 at = {boss->at.x, ground(boss->at) + 0.02f, boss->at.z};
    quat turn = quat_from_axis_angle(UP, red ? 0.0f : fmodf(game->time * 0.9f, 6.2832f));
    if (is_drawn(runtime, LIGHT) && game->claw_red == red) {
        runtime_set_pose(runtime, part(LIGHT), at, turn, false);
    } else {
        hide(runtime, LIGHT);
        runtime_spawn_node(runtime, part(LIGHT), red ? "lift_aim" : "lift_light", at, turn);
        game->claw_red = red;
    }
    runtime_set_scale(runtime, part(LIGHT), lift_reach(boss) / DRAWN);
    // As bright as its lamps: dull, and one should get away; bright, and one may stay.
    float bright = red ? 2.8f : 2.4f;
    runtime_set_slot_uniform(runtime, part(LIGHT), "strength",
                             boss->shut > 0 ? 0.3f * bright : bright);
}

void lift_begin(runtime_state *runtime, game_state *game) {
    for (int i = 0; i < GAME_BOSS_PARTS; ++i) {
        hide(runtime, i);
    }
    game->claw_red = false;
    const sim_boss *boss = &sim_get()->boss;
    if (boss->kind != SIM_BOSS_LIFT) {
        return;
    }
    game->claw_open = boss->shut > 0 ? 0.0f : 1.0f;
    b3Vec3 cab = lift_cab(boss);
    vec3 at = {cab.x, cab.y, cab.z};
    runtime_spawn_node(runtime, part(CAB), "lift_cab", at, quat_identity());
    runtime_spawn_node(runtime, part(SHUTTER), "lift_shutter", at, quat_identity());
}

void lift_step(runtime_state *runtime, game_state *game, bool teleport) {
    const sim_match *match = sim_get();
    const sim_boss *boss = &match->boss;
    if (boss->kind != SIM_BOSS_LIFT) {
        return;
    }
    b3Vec3 cab = lift_cab(boss);
    bool beaten = boss->state == SIM_BOSS_BEATEN;
    float open = boss->shut > 0 && !beaten ? 0.0f : 1.0f;
    game->claw_open =
        teleport ? open : game->claw_open + clampf(open - game->claw_open, -0.08f, 0.03f);
    runtime_set_pose(runtime, part(CAB), (vec3){cab.x, cab.y, cab.z}, quat_identity(), teleport);
    runtime_set_slot_uniform(runtime, part(CAB), "strength",
                             beaten ? 0.03f : 0.4f + 1.4f * game->claw_open);
    runtime_set_pose(runtime, part(SHUTTER), (vec3){cab.x, cab.y + ROLLS * game->claw_open, cab.z},
                     quat_identity(), teleport);

    // They flicker while somebody can reach them.
    bool now =
        boss->shut == 0 && (boss->state == SIM_BOSS_LIFTS || boss->state == SIM_BOSS_CARRIES);
    float light = now ? 4.0f + 2.0f * sinf(0.4f * (float)match->tick) : 3.5f;
    for (int i = 0; i < BOSS_LIVES; ++i) {
        if (((boss->hit >> i) & 1) != 0 || game->claw_open < 0.1f) { // or behind the shutter
            hide(runtime, LAMPS + i);
            continue;
        }
        b3Vec3 lamp = lift_lamp(boss, i);
        vec3 at = {lamp.x, lamp.y, lamp.z};
        if (is_drawn(runtime, LAMPS + i)) {
            runtime_set_pose(runtime, part(LAMPS + i), at, quat_identity(), teleport);
        } else { // also after a rewind
            runtime_spawn_node(runtime, part(LAMPS + i), "lift_lamp", at, quat_identity());
        }
        runtime_set_slot_uniform(runtime, part(LAMPS + i), "strength", light);
    }
    lay_light(runtime, game);
}
