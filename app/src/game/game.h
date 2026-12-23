// game.h — carcade around the match: what the player presses becomes the match's
// input, and what happened in the match becomes a picture and a sound. The match
// itself, everything that decides who wins, is in src/sim/ and knows nothing of
// this.
//
// The hooks the runtime calls are declared in runtime/runtime.h; game.c defines
// them.

#ifndef GAME_H
#define GAME_H

#include <stdint.h>

#include "game/follow.h"
#include "sim/sim.h"

// Fixed steps a second. Every player must run the same number.
enum { APP_STEP_HZ = SIM_HZ };

// 1: a hot-swapped app build reloads the scene, so every save starts afresh.
#define GAME_RELOAD_SCENE_ON_HOT_SWAP 1

// 1: input applies in the first step after it arrives, not a frame later.
#define GAME_IMMEDIATE_INPUT 1

// ── Pose slots: what the game moves on screen ──────────────────────────────

enum {
    SLOT_CARS = 0,
    SLOT_WHEELS = SLOT_CARS + SIM_CARS,
    SLOT_PROPS = SLOT_WHEELS + SIM_CARS * SIM_WHEELS,
    GAME_SLOT_COUNT = SLOT_PROPS + SIM_PROPS,
};

// ── State ──────────────────────────────────────────────────────────────────

typedef struct game_state {
    int me; // which car is mine
    follow_camera follow;
    float wheel_angles[SIM_CARS][SIM_WHEELS]; // how far each has turned
} game_state;

#endif // GAME_H
