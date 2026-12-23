// sim.h — the match: everything that decides what happens, and nothing else.
//
// One function, sim_step(), takes the players' inputs for one tick and moves
// the match on by a 60th of a second. It gives exactly the same result in every
// browser, and the match can be saved, restored and played again from there
// (rollback). That is what makes a game without a server possible. So, in this
// folder:
//
//   * + - * / , square root and Box3D's own maths (b3ComputeCosSin and
//     friends) only. No sinf() from a C library: they differ.
//   * No clock, no input but sim_input, and no random numbers but sim_random().
//   * Nothing about cameras, effects, sound, the HUD or settings. Those look at
//     sim_get() and at the events, and never change them. This folder is a
//     library of its own that links only Box3D, so it can't reach them.
//
// Units are metres, kilograms, seconds and radians. +Y is up. A car faces its
// own +Z, and its left is +X.
//
// There is one match at a time (see block.h). It is started with sim_start().

#ifndef SIM_H
#define SIM_H

#include <box3d/box3d.h>
#include <stddef.h>
#include <stdint.h>

#include "sim/arena.h"
#include "sim/cars.h"

enum {
    SIM_HZ = 60,
    SIM_CARS = 4,
    SIM_WHEELS = 4,  // front left, front right, rear left, rear right
    SIM_PROPS = 96,  // loose things, at most
    SIM_EVENTS = 64, // in one tick, at most; more are dropped, the same in every browser
};

// What a shape is, for rays and collisions. Each car has a bit of its own, so
// that its wheels don't stand on itself.
static constexpr uint64_t SIM_CATEGORY_WORLD = 1u << 0;
static constexpr uint64_t SIM_CATEGORY_PROP = 1u << 1;
static constexpr uint64_t SIM_CATEGORY_GHOST = 1u << 2; // nothing stands on it
static constexpr uint64_t SIM_CATEGORY_CAR = 1u << 4;   // << the car's index

// What a body is: its user data. 0 is the arena.
enum {
    SIM_TAG_CAR = 1,
    SIM_TAG_PROP = 100,
};

// ── Input ──────────────────────────────────────────────────────────────────

// What one player does in one tick: whole numbers, so that everyone reads the
// same thing. This is all that is ever sent of a player.
typedef struct sim_input {
    int8_t steer; // -127 left .. 127 right
    int8_t drive; // -127 brake, then reverse .. 127 full throttle
    uint16_t buttons;
} sim_input;

static_assert(sizeof(sim_input) == 4, "sent as it is");

enum {
    SIM_BUTTON_HANDBRAKE = 1u << 0,
    SIM_BUTTON_TURBO = 1u << 1,
    SIM_BUTTON_HOP = 1u << 2,
};

// ── Events ─────────────────────────────────────────────────────────────────

// Something that happened in a tick, for the drawing and the sound. A tick that
// is played again after a rewind reports its events again, with the same tick
// and index: whoever listens acts on each only once.
typedef enum sim_event_type {
    SIM_EVENT_HIT,    // a car hit something: value = closing speed, other = car, prop or -1
    SIM_EVENT_HOP,    // a car hopped
    SIM_EVENT_LAND,   // a car's wheels are down again: value = speed downwards
    SIM_EVENT_RIGHT,  // a car rolls itself back onto its wheels
    SIM_EVENT_PLACED, // a car is somewhere else at once: don't glide there
    SIM_EVENT_PROP,   // a loose thing was knocked: other = its index, value = speed
} sim_event_type;

typedef struct sim_event {
    uint32_t tick;
    uint8_t type;  // sim_event_type
    int8_t car;    // whose, or -1
    int16_t other; // by type
    float value;
    b3Vec3 where;
    b3Vec3 normal;
} sim_event;

typedef struct sim_events {
    int count;
    sim_event list[SIM_EVENTS];
} sim_events;

// ── State ──────────────────────────────────────────────────────────────────

typedef struct sim_wheel {
    b3JointId joint; // to what it stands on, or null in the air
    b3BodyId on;
    b3Vec3 contact; // where it touches, world
    b3Vec3 normal;
    float length;    // the suspension now: 0 pushed in .. the spec's travel
    float grip;      // sideways friction the joint was made with
    float slip;      // sideways speed of the tyre over the ground, m/s
    float spin;      // how fast it turns, rad/s (for drawing and sound)
    float turned;    // the front ones: how far, radians, + is left
    uint8_t surface; // ARENA_SURFACE_*
} sim_wheel;

typedef struct sim_car {
    uint8_t kind; // CAR_*
    b3BodyId body;
    sim_wheel wheels[SIM_WHEELS];
    int grounded; // wheels down

    float steer; // where the front wheels are, -1 left .. 1 right
    float drive; // the throttle after smoothing, -1 .. 1
    float turbo; // 0 .. 1
    bool boosting;
    bool drifting;
    bool held_up;       // pushing against a wall, and steering away from it
    uint8_t held_ticks; // how long it has pushed and not moved
    // Asked to move and getting nowhere: since it was last at another place, for
    // how many ticks it was driven forwards, backwards, and with wheels in the air.
    b3Vec3 anchor;
    uint16_t tried_forward, tried_back, tried_hung;
    float grip_back; // 1 = the rear holds, towards 0 = it slides freely

    uint16_t buttons;  // last tick's, to see a press
    uint16_t hop_wait; // ticks until it can hop again
    uint16_t air_ticks;
    uint16_t down_ticks; // how long it has been lying on its side or roof
    uint16_t righting;   // ticks left of rolling back onto its wheels

    // Read after the physics, for this tick's rules, the drawing and the bots.
    b3Vec3 position, velocity, angular;
    b3Quat rotation;
    float speed; // along its own nose
} sim_car;

typedef struct sim_prop {
    uint8_t kind; // ARENA_PROP_*
    b3BodyId body;
} sim_prop;

typedef struct sim_match {
    uint32_t tick;
    uint32_t random;
    b3WorldId world;
    uint8_t arena; // ARENA_*
    sim_car cars[SIM_CARS];
    int prop_count;
    sim_prop props[SIM_PROPS];
} sim_match;

typedef struct sim_setup {
    uint8_t arena;
    uint8_t cars[SIM_CARS]; // CAR_*
    uint32_t seed;
} sim_setup;

// Starts a match, dropping the one before it.
void sim_start(const sim_setup *setup);

// One tick. `events` (may be null) is emptied first.
void sim_step(const sim_input inputs[SIM_CARS], sim_events *events);

// What a ray through the arena hits first, for the camera. Loose things and cars
// don't count. Returns false if nothing; changes nothing.
bool sim_look(b3Vec3 from, b3Vec3 along, float *fraction, b3Vec3 *normal);

// What the last tick's physics cost, for the stats panel.
b3Profile sim_profile(void);

// The match as it is. Don't keep the pointer across sim_start().
const sim_match *sim_get(void);

// Saving and restoring: about 1 MB, a few hundredths of a millisecond.
size_t sim_save_size(void);
size_t sim_save(void *to, size_t capacity); // bytes written, 0 if it doesn't fit
void sim_restore(const void *from);

// Every player's must be the same. It covers positions, rotations and speeds of
// everything that moves and the rules' state, never the memory itself, which
// holds pointers.
uint64_t sim_hash(void);

#endif // SIM_H
