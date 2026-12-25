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
#include "sim/arena.h"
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
    SLOT_BURNS = SLOT_CROWN + 1, // a car's smoke, or the fire of a wreck
    SLOT_TURBOS = SLOT_BURNS + SIM_CARS,
    SLOT_WHEEL = SLOT_TURBOS + SIM_CARS, // the Ferris wheel
    SLOT_GONDOLAS = SLOT_WHEEL + 1,
    GAME_GONDOLAS = 12,
    GAME_BOSS_PARTS = 16, // of the arena's own: claw_view.c, runaway_view.c
    SLOT_CAROUSEL = SLOT_GONDOLAS + GAME_GONDOLAS, // its horses
    // Another arena, other things: Neon Mile's tram uses the same slots.
    SLOT_TRAM = SLOT_WHEEL,
    SLOT_SIGNALS,
    SLOT_GATES,               // one at each end of the rails
    SLOT_BRIDGE = SLOT_WHEEL, // and the Drydock's crane: what goes to and fro,
    SLOT_TROLLEY,             // what runs along it,
    SLOT_CABLES,              // and what hangs from that
    SLOT_MAGNET,
    SLOT_MARK,               // where it comes down next
    SLOT_CABIN,              // of the one who works it
    SLOT_SOCKS = SLOT_WHEEL, // and Gladeport's windsocks
    GAME_SOCKS = 3,
    SLOT_RAIN = SLOT_SOCKS + GAME_SOCKS,
    SLOT_EYES,                           // what lives in the mud: how one sees it mostly,
    SLOT_JAWS,                           // and its mouth, two halves
    SLOT_GUMMED = SLOT_CAROUSEL + 1,     // the gum that holds a car
    SLOT_ROPES = SLOT_GUMMED + SIM_CARS, // the rope or chain at each car
    SLOT_BALLS = SLOT_ROPES + SIM_CARS,
    SLOT_FLAMES = SLOT_BALLS + SIM_CARS,
    SLOT_WATER = SLOT_FLAMES + SIM_FLAMES, // each car's wave or whirlpool
    SLOT_LIDS = SLOT_WATER + SIM_CARS,     // of a sunroof, or a dustcart's jaw
    SLOT_BOSS = SLOT_LIDS + SIM_CARS,
    SLOT_SKIDS = SLOT_BOSS + GAME_BOSS_PARTS,
    GAME_SKIDS = 150, // two metres of rubber each
    SLOT_EFFECTS = SLOT_SKIDS + GAME_SKIDS,
    GAME_EFFECTS = 96, // blasts, puffs and tracers at once
    SLOT_BITS = SLOT_EFFECTS + GAME_EFFECTS,
    GAME_BITS = 24,                        // what came off the cars
    SLOT_FITTINGS = SLOT_BITS + GAME_BITS, // a car's metal and trim, which never dent
    GAME_SLOT_COUNT = SLOT_FITTINGS + SIM_CARS,
};

// ── State ──────────────────────────────────────────────────────────────────

// Something that is only drawn, for a few steps.
typedef struct game_effect {
    uint8_t left, life; // steps
    bool puffs;         // it faces the camera and is told its age; or else it flies
    vec3 position, step;
    quat rotation;
} game_effect;

// What came off a car: a panel, a bumper, a wheel. See bits.h.
typedef struct game_bit {
    uint16_t left; // steps until it is gone, 0: it already is
    bool rests;
    bool round;       // a wheel: it comes to lie on its side
    uint8_t made_of;  // GAME_SOUND_OF_*
    float reach;      // m, from its middle to its edge, while it tumbles,
    float half_thick; // and to the ground when it lies there
    vec3 bed;         // where it lies in the end,
    quat lies;        // and how
    vec3 position, velocity;
    vec3 axis;  // what it tumbles around,
    float spin; // rad/s
    quat rotation;
} game_bit;

// The rubber a sliding tyre leaves.
typedef struct game_skid {
    bool sliding;
    vec3 from; // where the piece that comes next starts
} game_skid;

// A gondola of the Ferris wheel, once it has come off.
typedef struct game_gondola {
    bool flying, burst; // burst: gone, and in this step it is shown
    uint8_t bounces;
    vec3 position, speed; // of its middle
    float turned, yaw;
} game_gondola;

// How long time is held, or slow (tempo.h).
typedef struct game_tempo {
    int hold, slow; // steps left
    int since;      // steps since a hit held it, up to where the next one may
} game_tempo;

// The turntable of the garage (garage.h).
typedef struct game_garage {
    int tick;  // since it began to turn
    int turn;  // when it stops
    bool away; // the car drove off, and comes back from somewhere else
    bool cut;  // in this step things are at another place at once
} game_garage;

typedef struct game_tally {
    int score, wrecks, deaths;
} game_tally;

// Arcade: one match in every arena, one after the other, each with its boss after it if
// it has one. `stages` is 0 when I'm not at it.
typedef struct game_run {
    uint32_t seed;               // the same rivals all the way
    uint8_t stage, stages;       // the one I'm in, from 0, and how many there are
    uint8_t arenas[ARENA_COUNT]; // where each is
    int score;                   // mine, of the stages that are over
    bool boss;                   // the stage is over, and now its boss
    game_tally before[SIM_CARS]; // what everyone had when the boss came
} game_run;

// How a car looks.
typedef enum game_body { GAME_BODY_WHOLE, GAME_BODY_BEATEN, GAME_BODY_WRECK } game_body;

typedef struct game_state {
    int screen; // game_screen
    int match;  // how many so far
    int skill;  // of the bots, 1 .. 3
    int arena;  // ARENA_*, where the next run begins
    int asked;  // the arena whose scene was last asked for
    bool plays; // a match starts as soon as that is there
    game_run run;
    int me;      // which car is mine
    int kind;    // and what I drive, CAR_*
    float over;  // seconds since the match ended
    int killer;  // who wrecked me last, or -1
    int watched; // whom the camera follows
    float time;
    uint32_t steps; // drawn so far: see every() in view.c

    follow_camera follow;
    float wide;  // field of view, 1 = as made
    float shake; // 0 .. 1
    game_tempo tempo;
    game_garage garage;

    // The mouse's buttons, and what was only tapped.
    uint32_t mouse, mouse_tapped; // BRIDGE_EV_POINTER_MOVE's bits
    int wheel;                    // -1, 0, 1

    // Gladeport's weather (storm_view.c).
    float wind;               // how hard it blows, 0 .. 1,
    vec3 blows;               // and the same with its way
    float rain;               // how much of it there is, 0 .. 1
    vec3 rain_eye, rain_gone; // where the camera was, and how far the wind has carried it
    float flash;              // 1 .. 0, after lightning
    vec3 lurks;               // where the eyes in the mud are,
    float lurks_deep;         // and whether one sees them: 0 .. 1, not
    int bite;                 // steps left of it
    vec3 bite_at;
    float bite_yaw;

    game_effect effects[GAME_EFFECTS];
    int next_effect;
    game_bit bits[GAME_BITS];
    int next_bit;
    game_skid skids[SIM_CARS][SIM_WHEELS];
    uint16_t skid_left[GAME_SKIDS]; // steps until it is gone
    int next_skid;
    // What each slot shows now, or 0: a kind, plus one.
    uint8_t shown_shots[SIM_SHOTS], shown_pickups[SIM_PICKUPS];
    bool shown_lit[SIM_SHOTS];      // the bomb's lamp
    uint8_t shown_bodies[SIM_CARS]; // game_body
    // How it looked when parts last came off or it was repaired, and since which tick it has
    // looked different, or 0. See shed() in view.c.
    uint8_t shed[SIM_CARS];
    uint32_t shed_waits[SIM_CARS];
    uint8_t shown_burns[SIM_CARS];
    bool shown_shields[SIM_CARS], shown_turbos[SIM_CARS], shown_gummed[SIM_CARS], shown_crown;
    uint8_t shown_ropes[SIM_CARS]; // 1: a rope, 2: a chain
    bool shown_balls[SIM_CARS], shown_water[SIM_CARS], shown_lids[SIM_CARS];
    uint16_t shown_flames[SIM_FLAMES];        // how long it still burnt, or 0
    float lids[SIM_CARS];                     // 0: closed, 1: open
    float shield_flare[SIM_CARS];             // 1 .. 0, bright when it comes up
    float gates;                              // how far the tram's gates are open: 0 .. 1
    float wheel_angles[SIM_CARS][SIM_WHEELS]; // how far each has turned
    float ferris_turned;                      // and the Ferris wheel
    bool ferris_rolls;                        // when it was last drawn
    float claw_open;                          // its fingers: 0 closed .. 1
    bool claw_red;                            // which ring lies there
    uint8_t claw_lit;                         // a bit for each button that is drawn
    float runaway_lean;                       // how far its nose is up, rad
    game_gondola gondolas[GAME_GONDOLAS];
} game_state;

// Who has the most points, those from before the boss included, or -1 while two share it.
int game_leader(const game_state *game);

// Whose turn it is after this stage, or already: SIM_BOSS_*.
int game_boss(const game_state *game);

#endif // GAME_H
