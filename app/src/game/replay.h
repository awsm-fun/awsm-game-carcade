// replay.h — a match whose last ticks are played again and again, as the truth
// about the others comes in: its saves, and one calm picture of it.
//
// Whoever plays it (online.c, or a test) calls step, save and restore as often as
// it takes, and then show once per frame. The picture only ever goes forwards: from
// the newest tick shown to the newest one played.

#ifndef GAME_REPLAY_H
#define GAME_REPLAY_H

#include <stddef.h>
#include <stdint.h>

#include "game/smooth.h"
#include "runtime/runtime.h"
#include "sim/sim.h"

enum {
    REPLAY_SAVES = 16,
    // Room for one save. A match with four bots gets to 1 MB; test_replay notices
    // when that grows.
    REPLAY_SAVE_BYTES = 3 * 512 * 1024,
};

// Memory for the saves: once, and then kept. False if there isn't enough.
bool replay_prepare(void);

// From here on with the match as it is now, and as it is drawn now.
void replay_begin(void);

void replay_step(runtime_state *runtime, const sim_input inputs[SIM_CARS]);
void replay_save(uint32_t slot);
void replay_restore(uint32_t slot);

// A save didn't fit: what this match shows from now on may be wrong.
bool replay_failed(void);

// The most that a correction has moved a car since the last call, in metres.
float replay_moved(void);

// Ticks played that aren't shown yet, or 0.
uint32_t replay_waiting(void);

// Shows them: draws the match as it is now, and says what is new. Everything
// before `settled` ticks are over is final. Returns how many ticks it went on.
uint32_t replay_show(runtime_state *runtime, game_state *game, uint32_t settled);

// Car `car` as it is drawn, which is a moment behind the truth after a wrong guess.
sim_car replay_car(int car);

#endif // GAME_REPLAY_H
