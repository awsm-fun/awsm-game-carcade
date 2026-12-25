// sound.h — what the page's sound is told: where you listen from, and for every car
// and everything in the air what it is doing to itself and to the ground. Forces, not
// sounds: the page (audio/) decides what they sound like.
//
// The numbers go to the page behind those of the HUD (hud.h), once a step.
// dom/layout.js and audio/mixer/src/layout.rs have the same ones; `task test` compares them.

#ifndef GAME_SOUND_H
#define GAME_SOUND_H

#include "game/game.h"
#include "runtime/camera.h"

// By place, from GAME_HUD_SOUND on.
enum {
    GAME_SOUND_EYE,                             // where the camera is, three
    GAME_SOUND_TARGET = GAME_SOUND_EYE + 3,     // where it looks, three
    GAME_SOUND_WATCHED = GAME_SOUND_TARGET + 3, // the car it follows
    GAME_SOUND_CARS,                            // GAME_SOUND_CAR_* of the first car
};

// For each car.
enum {
    GAME_SOUND_CAR_AT,                                 // three
    GAME_SOUND_CAR_VELOCITY = GAME_SOUND_CAR_AT + 3,   // three, m/s
    GAME_SOUND_CAR_KIND = GAME_SOUND_CAR_VELOCITY + 3, // CAR_*
    GAME_SOUND_CAR_SPEED,                              // along its nose, m/s
    GAME_SOUND_CAR_DRIVE,                              // the throttle, -1 .. 1
    GAME_SOUND_CAR_BOOST,                              // 0 or 1: the turbo, or the afterburner
    GAME_SOUND_CAR_WHEELS,                             // on the ground, 0 .. 1
    GAME_SOUND_CAR_SLIP_FRONT,                         // m/s sideways over the ground
    GAME_SOUND_CAR_SLIP_BACK,
    GAME_SOUND_CAR_TREAD,     // how fast the driven tyres' tread runs, m/s
    GAME_SOUND_CAR_SURFACE,   // ARENA_SURFACE_* under it
    GAME_SOUND_CAR_SCRAPE,    // how fast its body slides along something, m/s
    GAME_SOUND_CAR_SCRAPE_ON, // GAME_SOUND_OF_*
    GAME_SOUND_CAR_SUNK,      // 1: a wreck, in the sea
    GAME_SOUND_CAR_HORN,      // 1: as long as it is pressed
    // Above 0: how far its wave is from where it started, m. Below 0: its whirlpool, and at -1
    // it bursts.
    GAME_SOUND_CAR_WATER,
    GAME_SOUND_CAR_SIZE,
};

// For each thing in the air, and a remote that sticks.
enum {
    GAME_SOUND_SHOT_KIND,                              // sim_weapon or SIM_SHOT_*, + 1; 0: none
    GAME_SOUND_SHOT_SLOT,                              // which one, while it flies
    GAME_SOUND_SHOT_AT,                                // three
    GAME_SOUND_SHOT_VELOCITY = GAME_SOUND_SHOT_AT + 3, // three, m/s
    GAME_SOUND_SHOT_CLOSE = GAME_SOUND_SHOT_VELOCITY +
        3, // 0 .. 1: a seeker or a pip to its target, a remote to its end
    GAME_SOUND_SHOT_SIZE,
};

enum {
    GAME_SOUND_SHOTS = 6, // the nearest that make a sound, swarms last
    GAME_SOUND_SHOT = GAME_SOUND_CARS + SIM_CARS * GAME_SOUND_CAR_SIZE, // the first one's
    // The nearest burning road: where, three, and how much of it burns there, 0 .. 1.
    GAME_SOUND_FIRE = GAME_SOUND_SHOT + GAME_SOUND_SHOTS * GAME_SOUND_SHOT_SIZE,
    GAME_SOUND_WHEEL = GAME_SOUND_FIRE + 4,  // GAME_SOUND_WHEEL_* of the Ferris wheel
    GAME_SOUND_ARENA = GAME_SOUND_WHEEL + 5, // ARENA_*
    GAME_SOUND_TRAM,                         // GAME_SOUND_TRAM_*, and in the Drydock:
    GAME_SOUND_CRANE = GAME_SOUND_TRAM,      // GAME_SOUND_CRANE_*, and in Gladeport:
    GAME_SOUND_STORM = GAME_SOUND_TRAM,      // GAME_SOUND_STORM_*. No arena has two of them.
    GAME_SOUND_WAITS = GAME_SOUND_TRAM + 9,  // 1: a match with others stands, and waits for them
    GAME_SOUND_BOSS,                         // GAME_SOUND_BOSS_*
    GAME_SOUND_COUNT = GAME_SOUND_BOSS + 8,
};

enum {
    GAME_SOUND_WHEEL_AT,                              // its middle, three
    GAME_SOUND_WHEEL_THERE = GAME_SOUND_WHEEL_AT + 3, // 0: not in this arena, or gone
    GAME_SOUND_WHEEL_ROLLS, // m/s over the ground; 0 in the air and in the sea
};

// All 0 while no tram is announced. It runs along X, through the middle.
enum {
    GAME_SOUND_TRAM_GATE,  // x where it comes in
    GAME_SOUND_TRAM_NOSE,  // x of its front
    GAME_SOUND_TRAM_TAIL,  // and of its end
    GAME_SOUND_TRAM_UNTIL, // seconds until its front comes in, negative after that
    GAME_SOUND_TRAM_SPEED, // m/s along X
};

enum {
    GAME_SOUND_CRANE_AT,                              // three, the magnet
    GAME_SOUND_CRANE_UNTIL = GAME_SOUND_CRANE_AT + 3, // seconds until it grabs, while it warns
    GAME_SOUND_CRANE_HOLDS, // 0: the magnet is off, 1: it is on, 2: something hangs from it
};

// Of the storm, and of the lightning while it crackles; without them 0.
enum {
    GAME_SOUND_STORM_AT,                              // three: what the lightning is on now,
    GAME_SOUND_STORM_ON = GAME_SOUND_STORM_AT + 3,    // 1 + the car, or 0: the tower,
    GAME_SOUND_STORM_STRIKES,                         // and seconds until it strikes
    GAME_SOUND_STORM_WAY,                             // where the wind blows to: 0 is +Z, a quarter +X
    GAME_SOUND_STORM_UNTIL,                           // seconds until it does, while it is announced
    GAME_SOUND_STORM_BLOWS,                           // seconds that it still does
    GAME_SOUND_STORM_RAIN,                            // where the camera is, 0 .. 1; 0: under a roof
};

// All 0 while there is no boss. Which one it is, and how often it was hurt, the HUD says.
enum {
    GAME_SOUND_BOSS_STATE,                               // sim_boss_state
    GAME_SOUND_BOSS_AT,                                  // three
    GAME_SOUND_BOSS_VELOCITY = GAME_SOUND_BOSS_AT + 3,   // three, m/s
    GAME_SOUND_BOSS_LEFT = GAME_SOUND_BOSS_VELOCITY + 3, // seconds until it strikes, once it
                                                         // aims no more; before that 0
};

// What something is made of: first the ARENA_SURFACE_*, then a car, then the ARENA_PROP_*,
// then what comes off a car (bits.h).
enum {
    GAME_SOUND_OF_NOTHING = -1,
    GAME_SOUND_OF_CAR = ARENA_SURFACE_COUNT,
    GAME_SOUND_OF_PROP,
    GAME_SOUND_OF_PANEL = GAME_SOUND_OF_PROP + ARENA_PROP_KINDS,
    GAME_SOUND_OF_BUMPER,
    GAME_SOUND_OF_TYRE,
};

// Fills GAME_SOUND_COUNT numbers.
void sound_step(float *out, const game_state *game, const view_camera *camera);

// What a hit or a shot met, GAME_SOUND_OF_*.
int sound_of_event(const sim_event *event);

#endif // GAME_SOUND_H
