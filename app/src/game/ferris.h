// ferris.h — how the Boardwalk's Ferris wheel is drawn: turning in its place, and
// rolling through the arena. What it does there is in sim/wheel.h.

#ifndef GAME_FERRIS_H
#define GAME_FERRIS_H

#include "game/game.h"
#include "runtime/runtime.h"

// A match begins: the wheel hangs in its place, with all of its gondolas.
void ferris_begin(runtime_state *runtime, game_state *game);

// Every step, while a match is on the Boardwalk. Shows no effects: game->gondolas says
// which of them burst.
void ferris_step(runtime_state *runtime, game_state *game, bool teleport);

#endif // GAME_FERRIS_H
