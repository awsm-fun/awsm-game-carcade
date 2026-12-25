// storm_view.h — Gladeport's weather and its mud, as they are drawn: the wind in the reeds,
// the rain and the windsocks (sim/storm.h), the light of the lightning, and what lives in
// the bog. In another arena, nothing is.

#ifndef GAME_STORM_VIEW_H
#define GAME_STORM_VIEW_H

#include "runtime/runtime.h"

void storm_begin(runtime_state *runtime, game_state *game);
void storm_step(runtime_state *runtime, game_state *game, bool teleport);

// Lightning has struck: for a moment it lights the whole place. Not for those who asked for
// less motion.
void storm_flash(game_state *game);

// This car fell into the mud, and isn't alone there.
void storm_feed(game_state *game, int car);

#endif // GAME_STORM_VIEW_H
