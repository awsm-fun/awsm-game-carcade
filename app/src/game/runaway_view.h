// runaway_view.h — how Neon Mile's boss is drawn (sim/runaway.h): the tram's front car,
// the way it is going to charge, and the signs that can stop it. Without it, nothing is.

#ifndef GAME_RUNAWAY_VIEW_H
#define GAME_RUNAWAY_VIEW_H

#include "runtime/runtime.h"

void runaway_begin(runtime_state *runtime, game_state *game);
void runaway_step(runtime_state *runtime, game_state *game, bool teleport);

#endif // GAME_RUNAWAY_VIEW_H
