// smooth.h — moves what a rewind has put right to its new place, instead of
// jumping there.
//
// After a wrong guess a rival is a little beside where it was drawn. So the
// difference is kept, added to what is drawn, and shrinks to nothing within a
// tenth of a second. Only the drawing is ever off, never the match.

#ifndef GAME_SMOOTH_H
#define GAME_SMOOTH_H

#include "runtime/runtime.h"
#include "sim/sim.h"

// A car, or a loose thing.
enum { SMOOTH_BODIES = SIM_CARS + SIM_PROPS };

typedef struct smooth_body {
    b3Vec3 was; // at the newest tick, as it was played last
    b3Quat turned;
    b3Vec3 off; // from the truth to where it is drawn
    b3Quat turn;
    bool moves; // off and turn aren't nothing
    bool cut;   // too far to glide: be there at once
} smooth_body;

typedef struct smooth_state {
    uint32_t tick; // the newest one played
    float moved;   // the most a correction has moved a car, in metres. replay_moved() resets it
    smooth_body bodies[SMOOTH_BODIES];
} smooth_state;

// From here on, with the match as it is now.
void smooth_begin(smooth_state *smooth);

// After every tick of the match, played for the first time or again.
void smooth_tick(smooth_state *smooth);

// After view_step(), which drew everything where it really is. `dt`: seconds since
// the last time.
void smooth_draw(smooth_state *smooth, runtime_state *runtime, float dt);

// `car` as it is drawn, for the camera.
sim_car smooth_car(const smooth_state *smooth, int car);

#endif // GAME_SMOOTH_H
