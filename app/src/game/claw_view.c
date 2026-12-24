// claw_view.c — see claw_view.h.

#include "game/claw_view.h"

#include <math.h>

#include "sim/claw.h"

enum { GANTRY, TROLLEY, POLE, FINGERS, RING = FINGERS + 4, BUTTONS };
constexpr int PARTS = BUTTONS + CLAW_BUTTONS;
static_assert(PARTS <= GAME_BOSS_PARTS, "a slot for each part");

static constexpr float RAILS = 20.0f; // as in tools/art/claw.py
static constexpr float JOINT = 3.45f; // how far over the fingers' tips they hang
static constexpr float OPEN = 0.42f;  // rad
static constexpr float STEP = 1.0f / (float)SIM_HZ;
static constexpr vec3 SLEEPS = {-30.0f, CLAW_HIGH, 55.0f}; // where it hangs before that
static constexpr vec3 UP = {0.0f, 1.0f, 0.0f};
static constexpr vec3 ACROSS = {1.0f, 0.0f, 0.0f};
static constexpr vec3 ALONG = {0.0f, 0.0f, 1.0f};

static uint32_t part(int which) {
    return (uint32_t)(SLOT_BOSS + which);
}

static bool awake(void) {
    return sim_get()->boss.kind == SIM_BOSS_CLAW;
}

static vec3 place(void) {
    b3Vec3 at = sim_get()->boss.at;
    return awake() ? (vec3){at.x, at.y, at.z} : SLEEPS;
}

// The ground under it, for the ring.
static float ground(vec3 at) {
    float fraction;
    b3Vec3 normal;
    b3Vec3 from = {at.x, 6.0f, at.z}, down = {0.0f, -12.0f, 0.0f};
    return sim_look(from, down, &fraction, &normal) ? 6.0f - 12.0f * fraction : 0.0f;
}

static bool aims(void) {
    return sim_get()->boss.state == SIM_BOSS_AIMS;
}

static void lay_ring(runtime_state *runtime, game_state *game, vec3 at) {
    int state = sim_get()->boss.state;
    bool there = awake() && sim_get()->phase == SIM_PHASE_PLAY &&
                 (state == SIM_BOSS_LOOKS || state == SIM_BOSS_AIMS);
    bool drawn = runtime_get_slot(runtime, part(RING))->active;
    at.y = ground(at) + 0.02f;
    quat turn = quat_from_axis_angle(UP, aims() ? 0.0f : fmodf(game->time * 0.9f, 6.2832f));
    if (drawn && (!there || game->claw_red != aims())) {
        runtime_release_slot(runtime, part(RING));
        drawn = false;
    }
    if (there && !drawn) {
        game->claw_red = aims();
        runtime_spawn_node(runtime, part(RING), game->claw_red ? "claw_aim" : "claw_ring", at,
                           turn);
    } else if (there) {
        runtime_set_pose(runtime, part(RING), at, turn, false);
    }
}

static void light_buttons(runtime_state *runtime, game_state *game) {
    uint8_t lit = awake() ? (uint8_t)(((1 << CLAW_BUTTONS) - 1) & ~sim_get()->boss.hit) : 0;
    for (int i = 0; i < CLAW_BUTTONS; ++i) {
        uint8_t bit = (uint8_t)(1u << i);
        if (((lit ^ game->claw_lit) & bit) == 0) {
            continue;
        }
        if ((lit & bit) != 0) {
            b3Vec3 at = CLAW_BUTTON[i];
            runtime_spawn_node(runtime, part(BUTTONS + i), "claw_button", (vec3){at.x, at.y, at.z},
                               quat_identity());
        } else {
            runtime_release_slot(runtime, part(BUTTONS + i));
        }
    }
    game->claw_lit = lit;
}

void claw_begin(runtime_state *runtime, game_state *game) {
    static const char *const NODES[] = {"claw_gantry", "claw_trolley", "claw_pole",  "claw_finger",
                                        "claw_finger", "claw_finger",  "claw_finger"};
    for (int i = 0; i < RING; ++i) {
        runtime_spawn_node(runtime, part(i), NODES[i], place(), quat_identity());
    }
    game->claw_open = 0.3f;
    game->claw_lit = 0;
    for (int i = RING; i < PARTS; ++i) {
        if (runtime_get_slot(runtime, part(i))->active) {
            runtime_release_slot(runtime, part(i));
        }
    }
    claw_step(runtime, game, true);
}

void claw_step(runtime_state *runtime, game_state *game, bool teleport) {
    const sim_boss *boss = &sim_get()->boss;
    vec3 at = place();
    float open = 0.3f; // asleep, or broken
    if (awake() && boss->state != SIM_BOSS_BEATEN) {
        bool shut = boss->holds >= 0 || boss->state == SIM_BOSS_LIES;
        open = shut ? 0.0f : 1.0f;
    }
    float fast = open < game->claw_open ? 9.0f : 2.5f; // it snaps shut
    game->claw_open += clampf(open - game->claw_open, -fast * STEP, fast * STEP);

    runtime_set_pose(runtime, part(GANTRY), (vec3){0.0f, RAILS, at.z}, quat_identity(), teleport);
    runtime_set_pose(runtime, part(TROLLEY), (vec3){at.x, RAILS, at.z}, quat_identity(), teleport);
    // Beaten, it shakes in its rails until nothing moves any more.
    float sway = awake() ? 0.0f : 0.012f * sinf(game->time * 0.8f);
    if (awake() && boss->state == SIM_BOSS_BEATEN) {
        sway = 0.05f * sinf(game->time * 31.0f) * (float)sim_get()->clock / 150.0f;
    }
    quat hangs = quat_from_axis_angle(ALONG, sway);
    vec3 joint = {at.x - sway * (RAILS - at.y), at.y + JOINT, at.z};
    runtime_set_pose(runtime, part(POLE), joint, hangs, teleport);
    for (int i = 0; i < 4; ++i) {
        quat round = quat_from_axis_angle(UP, MATH3D_PI * (0.25f + 0.5f * (float)i));
        quat bend = quat_from_axis_angle(ACROSS, -OPEN * game->claw_open);
        runtime_set_pose(runtime, part(FINGERS + i), joint, quat_mul(hangs, quat_mul(round, bend)),
                         teleport);
    }
    lay_ring(runtime, game, at);
    light_buttons(runtime, game);
}
