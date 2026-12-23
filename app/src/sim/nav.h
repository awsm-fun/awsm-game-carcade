// nav.h — the map the bots drive by: points on everything one can stand on, and
// which of them a car gets to from which.
//
// It is made from the arena with rays when a match starts, so it is never out of
// date, and never changes during one. So it isn't part of what is saved.

#ifndef SIM_NAV_H
#define SIM_NAV_H

#include "sim/sim.h"

void nav_build(const sim_match *match);

// The nearest point of the map, or -1 (in the air, say).
int nav_find(b3Vec3 at);

// Where to head for now, on the way from one point to another: some way ahead, but
// only as far as one can drive straight. False if there is no way.
bool nav_next(b3Vec3 from, int start, int goal, b3Vec3 *next);

// Whether a car can drive straight from one place to the other.
bool nav_straight(b3Vec3 from, b3Vec3 to);

// For tests: how many points there are, and how many one can get to from `start`.
int nav_count(void);
int nav_reach(int start);
b3Vec3 nav_position(int node);

#endif // SIM_NAV_H
