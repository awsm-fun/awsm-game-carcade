// rivals.h — for the tests of a match with others: people who play, more or less.

#ifndef TESTS_RIVALS_H
#define TESTS_RIVALS_H

#include <stdint.h>

#include "sim/sim.h"

// A person: goes for the nearest car and shoots. `mood` changes now and then, so
// that guessing they still press the same is often wrong.
static inline sim_input rival_plays(int index, uint32_t tick) {
    const sim_match *match = sim_get();
    const sim_car *car = &match->cars[index];
    uint32_t mood = (tick / 23u + (uint32_t)index * 7u) * 2654435761u >> 24;
    int target = -1;
    float nearest = 1e9f;
    for (int i = 0; i < SIM_CARS; ++i) {
        float far = b3Distance(match->cars[i].position, car->position);
        if (i != index && match->cars[i].wrecked == 0 && far < nearest) {
            nearest = far;
            target = i;
        }
    }
    sim_input input = {.drive = 127};
    if (target < 0) {
        return input;
    }
    b3Vec3 to =
        b3InvRotateVector(car->rotation, b3Sub(match->cars[target].position, car->position));
    input.steer = (int8_t)(to.x > 1.0f ? -127 : to.x < -1.0f ? 127 : 0); // +X is left
    input.buttons = (uint16_t)(SIM_BUTTON_FIRE * (to.z > 0.0f && mood % 4 != 0));
    input.buttons |= (uint16_t)(tick % 41u == 0 ? SIM_BUTTON_WEAPON : 0);
    input.buttons |= (uint16_t)(mood % 5 == 0 ? SIM_BUTTON_HANDBRAKE : 0);
    input.buttons |= (uint16_t)(mood % 7 == 0 ? SIM_BUTTON_TURBO : 0);
    if (mood % 9 == 0) {
        input.drive = -127;
    }
    return input;
}

#endif // TESTS_RIVALS_H
