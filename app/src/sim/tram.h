// tram.h — what comes through an arena on a timetable and doesn't brake. Where it
// is follows from the match's tick alone, so nothing about it has to be agreed on.
//
// It is a body that nothing can push. It throws what stands in its way, and wrecks
// cars that have no shield. Only before the wall that it leaves through it pushes them
// aside: nothing is squeezed there.

#ifndef SIM_TRAM_H
#define SIM_TRAM_H

#include "sim/sim.h"

typedef struct tram_now {
    float way;      // +1: it goes towards +X, -1: towards -X; where the next one goes, too
    float nose;     // x of its front
    float middle;   // x of its middle
    float until;    // seconds until its front comes in, negative after that
    bool announced; // from `warn` before it comes in until its end is out again
    bool there;     // some of it can be inside
} tram_now;

// Where it is at the match's tick. False: no tram in this arena.
bool tram_look(const sim_match *match, tram_now *now);

// Once, when a match starts.
void tram_start(sim_match *match);

// Before the physics: puts it where it was a tick ago, and lets it go on.
void tram_move(sim_match *match, sim_events *events);

// After the physics: whom did it catch?
void tram_hit(sim_match *match, sim_events *events);

// For the bots. Whether it is, or soon will be, at `x`: `after` seconds from now, or up
// to `margin` seconds later.
bool tram_comes_by(const sim_match *match, float x, float after, float margin);

// How high its roof is over `at`, if that is inside it or within `margin` m. Else 0.
// The one off its rails counts too (runaway.h).
float tram_roof(const sim_match *match, b3Vec3 at, float margin);

#endif // SIM_TRAM_H
