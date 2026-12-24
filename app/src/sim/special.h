// special.h — the special moves: one for each kind of car.

#ifndef SIM_SPECIAL_H
#define SIM_SPECIAL_H

#include "sim/sim.h"

// Once a tick for each car, before the physics. `pressed`: its button went down.
void special_act(sim_match *match, int index, bool pressed, sim_events *events);

// The harpoon of car `index` hit car `on`, or something else (-1).
void special_hook(sim_match *match, int index, int on, b3Vec3 at, sim_events *events);

// A wrecking ball hit something.
void special_ball_hit(sim_match *match, const sim_event *hit, sim_events *events);

// Burning road, after the physics.
void special_burn(sim_match *match, sim_events *events);

// Waves on their way outwards, and whirlpools, after the physics.
void special_roll(sim_match *match, sim_events *events);

// How far from its middle a car's wave is, or 0 when it has none.
float special_get_wave(const sim_car *car);

// How far a car's whirlpool is on its way to bursting, or 0 when it has none.
float special_get_pool(const sim_car *car);

// Whether a car's sunroof is open, with fireworks coming out.
bool special_is_open(const sim_car *car);

// Cuts every rope and chain at car `index`: it is a wreck, or about to be elsewhere.
void special_drop(sim_match *match, int index, sim_events *events);

// Whether it is in its afterburn.
bool special_burns(const sim_car *car);

// How much of the running one is left, 1 .. 0; 0 when none is.
float special_get_left(const sim_car *car);

#endif // SIM_SPECIAL_H
