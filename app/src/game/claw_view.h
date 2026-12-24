// claw_view.h — how the Boardwalk's claw is drawn. It hangs over the end of the pier all
// the time, and is only awake when it is the boss (sim/claw.h).

#ifndef GAME_CLAW_VIEW_H
#define GAME_CLAW_VIEW_H

#include "runtime/runtime.h"

void claw_begin(runtime_state *runtime, game_state *game);
void claw_step(runtime_state *runtime, game_state *game, bool teleport);

#endif // GAME_CLAW_VIEW_H
