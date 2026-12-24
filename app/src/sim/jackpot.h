// jackpot.h — the slot machine: whoever takes it pulls the lever for everyone.

#ifndef SIM_JACKPOT_H
#define SIM_JACKPOT_H

#include "sim/sim.h"

// Car `index` pulls. False if the reels turn already, or the last result still holds.
bool jackpot_pull(sim_match *match, int index, sim_events *events);

// Once a tick.
void jackpot_step(sim_match *match, sim_events *events);

#endif // SIM_JACKPOT_H
