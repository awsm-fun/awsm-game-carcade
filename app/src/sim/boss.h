// boss.h — what the bosses at the end of a stage share: whom they are after, what they
// say, and what hurting them brings. What each one does is in a file of its own
// (claw.h, runaway.h).

#ifndef SIM_BOSS_H
#define SIM_BOSS_H

#include "sim/sim.h"

static constexpr int BOSS_LIVES = 3; // so often it has to be hurt

void boss_start(sim_match *match, int kind);

// Before the physics.
void boss_move(sim_match *match, sim_events *events);

// After the physics.
void boss_hit(sim_match *match, sim_events *events);

// Whether it is about to strike at `at`; `away` then leads out of there.
bool boss_comes_by(const sim_match *match, b3Vec3 at, b3Vec3 *away);

// ── For the bosses themselves ──

// Whoever plays, or -1. The bots only get in its way.
int boss_prey(const sim_match *match);

// How often it was hurt.
int boss_hurts(const sim_boss *boss);

void boss_turn_to(sim_boss *boss, sim_boss_state state, uint16_t ticks);
void boss_tell(sim_match *match, sim_boss_news news, int car, float value, sim_events *events);

// One of its lives is gone: points, and with the last one the end.
void boss_hurt(sim_match *match, int which, sim_events *events);

#endif // SIM_BOSS_H
