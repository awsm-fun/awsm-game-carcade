// runaway.h — Neon Mile's boss: the front of the last tram, off its rails. It hunts for
// whoever plays through the streets, stops when it sees them, and charges in a straight
// line. What it hits flies, and is wrecked by the third time.
//
// Nothing hurts it but itself: once it charges it can neither turn nor brake in time.
// There are three targets on the walls of the strip. Stand in front of one, and be gone
// when it comes. Any other wall only stops it for a moment.
//
// Cars don't touch it as they touch other things: what comes near is pushed aside, so
// nothing gets stuck or squeezed. Shots end at it, and loose things fly.

#ifndef SIM_RUNAWAY_H
#define SIM_RUNAWAY_H

#include "sim/boss.h"
#include "sim/sim.h"

// Half its size, and how high its floor is. As in tools/art/strip.py.
static constexpr float RUNAWAY_HALF[3] = {1.25f, 1.65f, 5.0f};
static constexpr float RUNAWAY_ABOVE = 0.15f;
// On the diner, on the tower, and on the gate it came from, at the east end. `way`: where each
// looks (rad).
typedef struct runaway_target {
    b3Vec3 at;
    float way;
} runaway_target;
static constexpr runaway_target RUNAWAY_TARGET[BOSS_LIVES] = {{{-4.0f, 0.0f, -25.0f}, 0.0f},
                                                              {{5.5f, 0.0f, 24.0f}, B3_PI},
                                                              {{88.0f, 0.0f, 0.0f}, -0.5f * B3_PI}};
static constexpr float RUNAWAY_TARGET_SIZE = 2.0f; // radius
static constexpr float RUNAWAY_HITS = 4.6f;        // m; its front this near to the middle is a hit
static constexpr uint16_t RUNAWAY_LOCKED = 36;     // ticks before it charges it aims no more

void runaway_start(sim_match *match);
void runaway_move(sim_match *match, sim_events *events); // before the physics
void runaway_hit(sim_match *match, sim_events *events);  // after it

// It has made up its mind: it charges, or is about to. Then boss.to is where its front
// will be at the end.
bool runaway_charges(const sim_boss *boss);

// Whether `at` is in the way of its charge, or nearly; `away` leads out of it.
bool runaway_comes_by(const sim_match *match, b3Vec3 at, b3Vec3 *away);

#endif // SIM_RUNAWAY_H
