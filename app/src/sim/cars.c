// cars.c — the numbers. Change one, then run the `drive` test: it prints what
// the change does to the driving.

#include "sim/cars.h"

#include <box3d/math_functions.h>

#include "sim/tuning.h"

static const car_spec SPECS[CAR_KINDS] = {
    [CAR_MARLIN] =
        {
            .name = "Marlin",
            .half_width = 0.98f,
            .half_length = 2.35f,
            .floor = 0.30f,
            .waist = 0.92f,
            .roof = 1.34f,
            .cabin_front = 0.55f,
            .cabin_back = -1.05f,
            .wheel_radius = 0.38f,
            .wheel_width = 0.26f,
            .track = 0.86f,
            .axle_front = 1.45f,
            .axle_back = -1.40f,
            .mass = 1400.0f,
            .health = 100.0f,
            .centre_height = 0.42f,
            .inertia = 1.25f,
            .travel = 0.34f,
            .hertz = 2.3f,
            .damping = 0.55f,
            .speed = 31.0f,
            .turbo_speed = 44.0f,
            .accel = 19.0f,
            .turbo_accel = 30.0f,
            .brake = 38.0f,
            .reverse = 14.0f,
            .grip = 2.1f,
            .slide_grip = 0.75f,
            .turn_radius = 6.0f,
            .turn_accel = 26.0f,
            .slide_turn = 2.7f,
        },
};

const car_spec *car_get_spec(int kind) {
    return &SPECS[kind >= 0 && kind < CAR_KINDS ? kind : 0];
}

float car_sag(const car_spec *spec) {
    return SIM_GRAVITY / (4.0f * B3_PI * B3_PI * spec->hertz * spec->hertz);
}
