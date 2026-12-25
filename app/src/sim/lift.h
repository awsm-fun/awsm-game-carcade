// lift.h — the Drydock's boss: its crane, which has had enough of waiting for somebody on
// its marks. It is after whoever plays, its light on the ground follows, and when that turns
// red it stops, and a moment later the magnet comes down. A car on it is pulled up, carried
// past the crane's cab, and dropped into the dry dock.
//
// Nothing hurts it from the ground. But on the ropes one can still turn and shoot, and
// the cab hangs just as high, with three big lamps to see by. Whoever breaks one is let go
// over the quay. With the third it is blind, and its magnet falls into its own dock.

#ifndef SIM_LIFT_H
#define SIM_LIFT_H

#include "sim/boss.h"
#include "sim/sim.h"

static constexpr float LIFT_HIGH = 24.0f;     // of the magnet, over the ship's masts
static constexpr float LIFT_LAMP_SIZE = 1.1f; // radius, for what flies

void lift_start(sim_match *match);
void lift_move(sim_match *match, sim_events *events); // before the physics

// Whether it is about to come down on `at`, or nearly; `away` leads out of its reach.
bool lift_comes_by(const sim_match *match, b3Vec3 at, b3Vec3 *away);

// How far from its middle it catches a car: a little further with every lamp it lost.
float lift_reach(const sim_boss *boss);

// The middle of the cab, and its lamps. They hang from the bridge, which goes where the
// magnet goes along the dock, but not across it.
b3Vec3 lift_cab(const sim_boss *boss);
b3Vec3 lift_lamp(const sim_boss *boss, int which);

// Whether it is beaten and its magnet came off: that falls from boss.from.
bool lift_is_torn(const sim_match *match);

// The lamp in the sights of car `index`, or -1. Only whoever hangs on it sees into them. One
// only has to face it, with no wall between. `way` is then the way to it.
int lift_aim(const sim_match *match, int index, b3Vec3 from, float range, b3Vec3 *way);

// The nearest lamp to `from`, for what finds its own way: true if car `by` can break one now.
bool lift_find(const sim_match *match, int by, b3Vec3 from, b3Vec3 *lamp);

// The lamp that something on its way from `from` by `step` hits, or -1.
int lift_in_the_way(const sim_match *match, int by, b3Vec3 from, b3Vec3 step);
void lift_hurt(sim_match *match, int which, float amount, sim_events *events);

#endif // SIM_LIFT_H
