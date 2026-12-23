// view.h — shows the match: gives every car, wheel and loose thing a slot, and
// puts it where the match has it.

#ifndef GAME_VIEW_H
#define GAME_VIEW_H

#include "runtime/runtime.h"

// After a match starts: everything that moves gets its scene node.
void view_begin(runtime_state *runtime, game_state *game);

// After every tick.
void view_step(runtime_state *runtime, game_state *game, const sim_events *events, float dt);

#endif // GAME_VIEW_H
