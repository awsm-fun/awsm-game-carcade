// crane.h — picks up what stands on its marks and drops it somewhere else, cars
// included. When it does what follows from the match's tick, like the tram. Each time it
// goes to the mark that most cars are near.
//
// What it carries hangs from its magnet on a short rope, a real joint: whatever hangs
// from that in turn comes along. A car can still turn, aim and shoot, but it can't get
// off: the time to leave is while the mark is lit.

#ifndef SIM_CRANE_H
#define SIM_CRANE_H

#include "sim/sim.h"

typedef struct crane_now {
    b3Vec3 magnet; // where it is
    b3Vec3 from;   // the mark it takes from, this time
    bool chosen;   // it knows which: before that `from` is the last one
    b3Vec3 to;     // the ground under the place where it drops
    float until;   // seconds until it grabs, negative after that
    bool warns;    // the mark is lit: it comes down soon
    bool carries;  // from the grab until it opens
} crane_now;

// Where it is at the match's tick. False: no crane in this arena.
bool crane_look(const sim_match *match, crane_now *now);

// Once, when a match starts.
void crane_start(sim_match *match);

// Before the physics: moves it on, and it grabs, pulls up or opens when it is time.
void crane_move(sim_match *match, sim_events *events);

// The car falls off: it was wrecked, or comes back elsewhere.
void crane_let_go(sim_match *match, int index, sim_events *events);

bool crane_holds(const sim_match *match, int index);

// ── For the boss, which is the same crane (lift.h) ──

void crane_take(sim_match *match, int index, b3Vec3 magnet);

// The magnet goes from `before` to `now` in this step, and what hangs from it comes along.
void crane_carry(sim_match *match, b3Vec3 before, b3Vec3 now, sim_events *events);

// Is this place on the mark it takes from?
bool crane_reaches(const crane_now *now, b3Vec3 at);

#endif // SIM_CRANE_H
