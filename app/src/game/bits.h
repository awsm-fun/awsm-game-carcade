// bits.h — what comes off a car that is hit hard: panels in its colour, a bumper, a
// wheel. They fly, bounce off the arena and lie about for a while. Only drawn: nobody
// can drive into them, and the simulation doesn't know them.
#ifndef GAME_BITS_H
#define GAME_BITS_H

#include "game/game.h"
#include "runtime/runtime.h"

// Throws `count` of them off car `car`.
void bits_burst(runtime_state *runtime, game_state *game, int car, int count);

// Every step.
void bits_step(runtime_state *runtime, game_state *game);

// A new match: gone.
void bits_clear(runtime_state *runtime, game_state *game);

#endif // GAME_BITS_H
