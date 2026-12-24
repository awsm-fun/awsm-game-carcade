// tempo.h — time itself, when one plays alone: a hard hit holds it for a few hundredths of
// a second, and the last wreck of a match, or the end of a boss, is seen in slow motion. The match doesn't know:
// its steps are the same, they only take longer (runtime_set_rate). With others in it,
// time is everybody's, and this is never asked.

#ifndef GAME_TEMPO_H
#define GAME_TEMPO_H

#include "runtime/runtime.h"

// After each step of a match alone: how fast the next one goes.
float tempo_step(game_state *game, const sim_events *events);

#endif // GAME_TEMPO_H
