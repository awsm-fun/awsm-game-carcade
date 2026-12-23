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
#include "runtime/math3d.h"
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
    SLOT_SHOTS = SLOT_PROPS + SIM_PROPS,
    SLOT_PICKUPS = SLOT_SHOTS + SIM_SHOTS,
    SLOT_SHIELDS = SLOT_PICKUPS + SIM_PICKUPS, // one for each car
    SLOT_CROWN = SLOT_SHIELDS + SIM_CARS,
    SLOT_EFFECTS = SLOT_CROWN + 1,
    GAME_EFFECTS = 24, // flashes and tracers at once
    GAME_SLOT_COUNT = SLOT_EFFECTS + GAME_EFFECTS,
};

// ── State ──────────────────────────────────────────────────────────────────

// Something that is only drawn, for a few steps.
typedef struct game_effect {
    uint8_t left, life; // steps
    bool grows;         // a flash; or else it flies
    float size;         // of a flash, m
    vec3 position, step;
    quat rotation;
} game_effect;

typedef struct game_state {
    int screen;  // game_screen
    int match;   // how many so far
    int skill;   // of the bots, 1 .. 3
    int me;      // which car is mine
    float over;  // seconds since the match ended
    int killer;  // who wrecked me last, or -1
    int watched; // whom the camera follows
    float time;

    follow_camera follow;
    float wide;  // field of view, 1 = as made
    float shake; // 0 .. 1

    // The mouse's buttons, and what was only tapped.
    uint32_t mouse, mouse_tapped; // BRIDGE_EV_POINTER_MOVE's bits
    int wheel;                    // -1, 0, 1

    game_effect effects[GAME_EFFECTS];
    int next_effect;
    // What each slot shows now, or 0: a kind, plus one.
    uint8_t shown_shots[SIM_SHOTS], shown_pickups[SIM_PICKUPS], shown_wrecks[SIM_CARS];
    bool shown_shields[SIM_CARS], shown_crown;
    float wheel_angles[SIM_CARS][SIM_WHEELS]; // how far each has turned
} game_state;

#endif // GAME_H
