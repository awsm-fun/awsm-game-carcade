// bots.h — cars nobody drives. They see what a player sees, press the same
// buttons, and get no help. They are part of the match, so they are rewound with
// it.

#ifndef SIM_BOTS_H
#define SIM_BOTS_H

#include "sim/sim.h"

void bots_start(sim_match *match);

// What this bot presses now.
sim_input bots_drive(sim_match *match, int index);

#endif // SIM_BOTS_H
