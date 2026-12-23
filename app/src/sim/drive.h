// drive.h — how a car drives. Part of the match (sim.h).

#ifndef SIM_DRIVE_H
#define SIM_DRIVE_H

#include "sim/sim.h"

// Creates the car's body at a starting place.
void car_create(sim_match *match, int index, int kind, const arena_place *place);

// Before the physics: wheels, engine, steering, slides, hop, turbo.
void car_drive(sim_match *match, int index, const sim_input *input, sim_events *events);

// After the physics: reads back where the car is.
void car_read(sim_car *car);

// Puts a car down at rest.
// Whether it was asked to drive for a while and can't get away: hung up on its
// hull, or neither forwards nor backwards helps. Call it once after every tick.
bool car_is_stranded(sim_car *car);

void car_place(sim_car *car, b3Vec3 position, b3Quat rotation);

// Adds an event, unless the list is full or null.
void sim_emit(sim_match *match, sim_events *events, sim_event event);

#endif // SIM_DRIVE_H
