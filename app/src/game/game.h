// YOUR GAME: start here
//
// game.h — carcade: what the runtime needs to know about the game at compile
// time (its pose slots, state, step rate and physics world), and the tuning
// numbers. The hooks the runtime calls are declared in runtime/runtime.h;
// game.c defines them.
//
// So far: one box, loaded from a GLB, that W/A/S/D or the arrows push around
// a flat arena seen from above.

#ifndef GAME_H
#define GAME_H

#include "runtime/math3d.h"

// Fixed steps a second. Every player must run the same number.
enum { APP_STEP_HZ = 60 };

// 1: a hot-swapped app build reloads the scene, so every save starts afresh.
#define GAME_RELOAD_SCENE_ON_HOT_SWAP 1

// 1: input applies in the first step after it arrives, not a frame later.
#define GAME_IMMEDIATE_INPUT 1

// ── The physics world (Box3D; nothing in it yet) ───────────────────────────

static constexpr float GAME_GRAVITY = 9.81f;
static constexpr float GAME_HIT_MIN_SPEED = 0.5f;
static constexpr int GAME_SOLVER_SUB_STEPS = 4;

// ── Pose slots: what the game moves on screen ──────────────────────────────

enum {
    SLOT_BOX = 0,
    GAME_SLOT_COUNT = 1,
};

// ── Tuning ─────────────────────────────────────────────────────────────────

static constexpr float ARENA_HALF = 10.0f; // the ground is 20 × 20 m (scene.toml)
static constexpr float BOX_HALF = 0.5f;    // the box is a 1 m cube (its GLB)
static constexpr float BOX_SPEED = 8.0f;   // m/s at full input
static constexpr float BOX_ACCEL = 40.0f;  // m/s²: full speed in 0.2 s

// ── State ──────────────────────────────────────────────────────────────────

typedef struct game_state {
    vec3 position; // the box's centre
    vec3 velocity;
} game_state;

#endif // GAME_H
