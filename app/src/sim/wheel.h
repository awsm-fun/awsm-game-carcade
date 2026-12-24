// wheel.h — the Boardwalk's Ferris wheel. Shoot its hub often enough, and it breaks
// loose, falls onto the pier and rolls through the arena until the sea has it. If
// nobody does, it gives way by itself when the last minute begins.
//
// It is not a body: it follows a route, and the ground under it. Nothing gets caught
// between it and a wall, because whatever it touches is thrown out to the side. Cars
// without a shield are wrecks, and whoever shot it loose gets the points.

#ifndef SIM_WHEEL_H
#define SIM_WHEEL_H

#include "sim/sim.h"

static constexpr b3Vec3 WHEEL_HUB = {0.0f, 17.5f, 4.0f}; // as in tools/art/boardwalk.py
static constexpr float WHEEL_RADIUS = 11.0f;
static constexpr float WHEEL_HEALTH = 70.0f; // of the hub: three seconds of the gun
static constexpr uint16_t WHEEL_CREAKS = 80; // ticks before it falls

// Where it is, and which way it rolls.
typedef struct wheel_now {
    b3Vec3 hub;
    b3Vec3 ahead; // along the ground
    b3Vec3 axle;  // to its left
} wheel_now;

void wheel_start(sim_match *match);

// After the physics: it moves, and hits what is there.
void wheel_move(sim_match *match, sim_events *events);

wheel_now wheel_look(const sim_match *match);

// Loose, and not yet in the sea.
bool wheel_is_loose(const sim_match *match);

// Something hit the hub, or went off near it.
void wheel_hurt(sim_match *match, int by, float amount, sim_events *events);

// Whether the hub can be shot, and is in the sights of car `index`: one only has to
// face it, not to point upwards. `way` is then the way to it.
bool wheel_aim(const sim_match *match, int index, b3Vec3 from, float range, b3Vec3 *way);

// Whether something on its way from `from` by `step` hits the hub.
bool wheel_in_the_way(const sim_match *match, b3Vec3 from, b3Vec3 step);

// Whether it comes by `at` within the next `seconds`; `away` then leads out of its way.
bool wheel_comes_by(const sim_match *match, b3Vec3 at, float seconds, b3Vec3 *away);

#endif // SIM_WHEEL_H
