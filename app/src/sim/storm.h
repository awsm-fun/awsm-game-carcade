// storm.h — wind that carries off whoever is in the air, and lightning that looks for
// the highest car. When it blows, and where to, follows from the match's tick alone,
// like the tram.
//
// The lightning crackles around the highest car for a while before it strikes, and
// moves on when another one is higher. Shortly before the end it settles on one.

#ifndef SIM_STORM_H
#define SIM_STORM_H

#include "sim/sim.h"

typedef struct storm_now {
    b3Vec3 way;    // where the wind blows to, or will blow to next
    float until;   // seconds until it starts to blow, negative after that
    float strikes; // seconds until the lightning strikes, while it crackles; or else -1
    bool warns;
    bool blows;
} storm_now;

// What it does at the match's tick. False: no storm in this arena.
bool storm_look(const sim_match *match, storm_now *now);

// Whom the lightning would strike now: a car, or -1, the arena's tower.
int storm_target(const sim_match *match);

// Before the physics: the wind.
void storm_blow(sim_match *match, sim_events *events);

// After the physics: the lightning.
void storm_strike(sim_match *match, sim_events *events);

#endif // SIM_STORM_H
