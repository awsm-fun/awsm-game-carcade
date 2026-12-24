// runaway_view.c — see runaway_view.h.

#include "game/runaway_view.h"

#include <math.h>

#include "sim/boss.h"
#include "sim/runaway.h"

enum { BODY, TARGETS, LANE = TARGETS + BOSS_LIVES, LANES = 12 };
static_assert(LANE + LANES == GAME_BOSS_PARTS, "a slot for each part");

static constexpr float PIECE = 4.5f; // of the lane, as in tools/art/runaway.py
static constexpr int LOOKS = 3;      // pieces in front of it while it still turns
static constexpr float SIGN = 2.7f;  // how high a target's middle is
static constexpr vec3 UP = {0.0f, 1.0f, 0.0f};

static uint32_t part(int which) {
    return (uint32_t)(SLOT_BOSS + which);
}

static void hide(runtime_state *runtime, int which) {
    if (runtime_get_slot(runtime, part(which))->active) {
        runtime_release_slot(runtime, part(which));
    }
}

static void hang_target(runtime_state *runtime, int which) {
    const runaway_target *target = &RUNAWAY_TARGET[which];
    b3Vec3 out = {b3Sin(target->way), 0.0f, b3Cos(target->way)}, at = target->at, normal;
    at.y += SIGN;
    // On the wall, wherever exactly that is.
    float fraction;
    b3Vec3 from = b3MulAdd(at, 5.0f, out);
    if (sim_look(from, b3MulSV(-10.0f, out), &fraction, &normal)) {
        at = b3MulAdd(from, -10.0f * fraction, out);
    }
    runtime_spawn_node(runtime, part(TARGETS + which), "runaway_target", (vec3){at.x, at.y, at.z},
                       quat_from_axis_angle(UP, target->way));
}

static void lay_piece(runtime_state *runtime, int which, const char *node, float along) {
    const sim_boss *boss = &sim_get()->boss;
    vec3 at = {boss->at.x + along * sinf(boss->way), boss->at.y,
               boss->at.z + along * cosf(boss->way)};
    float fraction;
    b3Vec3 normal;
    if (sim_look((b3Vec3){at.x, at.y + 3.0f, at.z}, (b3Vec3){0.0f, -6.0f, 0.0f}, &fraction,
                 &normal)) {
        at.y += 3.0f - 6.0f * fraction;
    }
    quat turn = quat_from_axis_angle(UP, boss->way);
    if (runtime_get_slot(runtime, part(which))->active) {
        runtime_set_pose(runtime, part(which), at, turn, false);
    } else {
        runtime_spawn_node(runtime, part(which), node, at, turn);
    }
}

// Yellow and short while it still turns with you; red, and as long as it will go, from
// then on. The red pieces lie still, and are gone once it is over them.
static void lay_lane(runtime_state *runtime, game_state *game) {
    const sim_boss *boss = &sim_get()->boss;
    bool red = runaway_charges(boss);
    bool there = red || boss->state == SIM_BOSS_AIMS;
    float left = b3Length((b3Vec3){boss->to.x - boss->at.x, 0.0f, boss->to.z - boss->at.z});
    for (int i = 0; i < LANES; ++i) {
        float along =
            red ? left - PIECE * (float)(i + 1) : RUNAWAY_HALF[2] + 0.6f + PIECE * (float)i;
        bool lies = there && (red ? along > RUNAWAY_HALF[2] - 1.0f : i < LOOKS);
        if (!lies || red != game->claw_red) {
            hide(runtime, LANE + i);
        }
        if (lies) {
            lay_piece(runtime, LANE + i, red ? "runaway_lane" : "runaway_looks", along);
        }
    }
    game->claw_red = red;
}

// It sits back before it charges, and its nose goes up when it hits something.
static float lean(const sim_boss *boss) {
    switch (boss->state) {
    case SIM_BOSS_AIMS:
        return 0.045f;
    case SIM_BOSS_CHARGES:
        return -0.03f;
    case SIM_BOSS_LIES:
        return 0.07f;
    default:
        return 0.0f;
    }
}

static void pose_body(runtime_state *runtime, game_state *game, bool teleport) {
    const sim_boss *boss = &sim_get()->boss;
    game->runaway_lean += 0.14f * (lean(boss) - game->runaway_lean);
    float shake = boss->state == SIM_BOSS_AIMS ? 0.012f * sinf(game->time * 47.0f) : 0.0f;
    float roll = shake;
    if (boss->state == SIM_BOSS_BEATEN) { // it settles on one side
        roll = -0.12f;
    }
    // The model looks along +X.
    quat turn = quat_from_axis_angle(UP, boss->way - 0.5f * MATH3D_PI);
    quat nose = quat_from_axis_angle((vec3){0.0f, 0.0f, 1.0f}, game->runaway_lean);
    quat side = quat_from_axis_angle((vec3){1.0f, 0.0f, 0.0f}, roll);
    runtime_set_pose(runtime, part(BODY), (vec3){boss->at.x, boss->at.y, boss->at.z},
                     quat_mul(turn, quat_mul(nose, side)), teleport);
    // Its lamps: brighter when it has seen you, and out at the end.
    float strength = boss->state == SIM_BOSS_BEATEN ? 0.15f : 2.2f;
    if (boss->state == SIM_BOSS_AIMS || boss->state == SIM_BOSS_CHARGES) {
        strength = fmodf(game->time, 0.16f) < 0.08f ? 7.0f : 3.0f;
    }
    runtime_set_slot_uniform(runtime, part(BODY), "strength", strength);
}

void runaway_begin(runtime_state *runtime, game_state *game) {
    for (int i = 0; i < GAME_BOSS_PARTS; ++i) {
        hide(runtime, i);
    }
    game->claw_red = false;
    game->runaway_lean = 0.0f;
    if (sim_get()->boss.kind != SIM_BOSS_RUNAWAY) {
        return;
    }
    runtime_spawn_node(runtime, part(BODY), "runaway", (vec3){}, quat_identity());
    for (int i = 0; i < BOSS_LIVES; ++i) {
        hang_target(runtime, i);
    }
}

void runaway_step(runtime_state *runtime, game_state *game, bool teleport) {
    const sim_boss *boss = &sim_get()->boss;
    if (boss->kind != SIM_BOSS_RUNAWAY) {
        return;
    }
    pose_body(runtime, game, teleport);
    lay_lane(runtime, game);
    for (int i = 0; i < BOSS_LIVES; ++i) {
        if (((boss->hit >> i) & 1) != 0) {
            hide(runtime, TARGETS + i);
        }
    }
}
