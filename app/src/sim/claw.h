// claw.h — the Boardwalk's boss: a prize machine's claw, as big as a truck, that runs
// on rails over the pier and is after whoever plays. Its ring on the ground follows.
// When that turns red it stops, and a moment later the claw comes down: a car in it is
// carried out over the sea.
//
// Nothing hurts it. But its own machine's three buttons lie in the deck, and only a
// slam is heavy enough to press one: stand on a button, and be gone in time. The third
// is a TILT.
//
// It isn't solid, so nothing gets stuck on it.

#ifndef SIM_CLAW_H
#define SIM_CLAW_H

#include "sim/sim.h"

static constexpr int CLAW_BUTTONS = 3;
static constexpr b3Vec3 CLAW_BUTTON[CLAW_BUTTONS] = {// as in tools/art/boardwalk.py
                                                     {0.0f, 0.0f, 4.0f},
                                                     {24.0f, 0.0f, -10.5f},
                                                     {-26.0f, 0.0f, 44.0f}};
static constexpr float CLAW_BUTTON_SIZE = 2.5f; // radius
static constexpr float CLAW_PRESSES = 3.7f;     // this near to its middle is near enough
static constexpr float CLAW_REACH = 3.2f;       // radius: who is in here is caught
static constexpr float CLAW_HIGH = 7.5f;        // how high its fingers hang, over the coaster

void claw_start(sim_match *match);

// Before the physics: it follows, comes down, or carries.
void claw_move(sim_match *match, sim_events *events);

bool claw_holds(const sim_match *match, int index);

// Whether it is about to come down on `at`, give or take a car's length; `away` then
// leads out of its reach.
bool claw_comes_by(const sim_match *match, b3Vec3 at, b3Vec3 *away);

#endif // SIM_CLAW_H
