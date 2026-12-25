// garage.h — what one looks at in the garage: my car on a turntable. Once round, then it stops,
// the camera makes room, and it does its special move to somebody. Then all of it starts again.
//
// The move is the real one, in a match of its own (sim.h) that nobody else is in.

#ifndef GAME_GARAGE_H
#define GAME_GARAGE_H

#include "runtime/runtime.h"

// A new car on the turntable, in the arena that is there.
void garage_start(game_state *game, int arena);

// Before each step of the match. Returns what my car does in it.
sim_input garage_step(game_state *game);

// My car as it is drawn: the turntable is only for the eye.
sim_car garage_car(const game_state *game);

void garage_camera(const game_state *game, view_camera *camera);

#endif // GAME_GARAGE_H
