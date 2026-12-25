// fight.h — damage, weapons, pickups and points.

#ifndef SIM_FIGHT_H
#define SIM_FIGHT_H

#include "sim/sim.h"

// Once, when a match starts.
void fight_start(sim_match *match);

// Before the physics: guns, launches, parries. `input` is what the car's player
// does; a wreck does nothing.
void fight_act(sim_match *match, int index, const sim_input *input, sim_events *events);

// After the physics: rams, what flies, pickups, wrecks that come back.
// `before` is how fast each car went into the tick.
void fight_rams(sim_match *match, const b3Vec3 before[SIM_CARS], const sim_events *hits,
                sim_events *events);
void fight_near_misses(sim_match *match, sim_events *events);
void fight_move(sim_match *match, sim_events *events);

// Takes `amount` off car `victim`, and wrecks it at 0. `by`: a car, or -1.
void fight_hurt(sim_match *match, int victim, int by, float amount, sim_how how,
                sim_events *events);

// Points that aren't for a wreck. They count as they are, also in the last minute.
void fight_give(sim_match *match, int index, int points, sim_events *events);

// Wrecks a car at once: it fell off, say.
void fight_wreck(sim_match *match, int victim, int by, sim_how how, sim_events *events);

// The car nearest to the middle of `index`'s sights, or -1: at most `range` metres
// away, within the cone, and in plain view. `cosine` is the cone's half angle's.
int fight_aim(const sim_match *match, int index, float range, float cosine, b3Vec3 *way);

// Something new that flies, from the muzzle of car `index`; or null if there is no room.
sim_shot *fight_new_shot(sim_match *match, int index, int kind);

// The remote car `index` has out, or null. It goes off when its weapon is pressed again.
const sim_shot *fight_remote(const sim_match *match, int index);

// 0 .. 1, part of the match: the only random numbers there are.
float sim_random(sim_match *match);

#endif // SIM_FIGHT_H
