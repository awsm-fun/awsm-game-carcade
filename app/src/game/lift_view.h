// lift_view.h — how the Drydock's boss is drawn (sim/lift.h): the cab at the crane's bridge,
// its three lamps and their shutter, and its light on the ground. view.c draws the crane.

#ifndef GAME_LIFT_VIEW_H
#define GAME_LIFT_VIEW_H

#include "runtime/runtime.h"

void lift_begin(runtime_state *runtime, game_state *game);
void lift_step(runtime_state *runtime, game_state *game, bool teleport);

#endif // GAME_LIFT_VIEW_H
