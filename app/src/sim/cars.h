// cars.h — what each car is: size, weight, and how it drives.

#ifndef SIM_CARS_H
#define SIM_CARS_H

#include <stdint.h>

enum {
    CAR_MARLIN,  // the all-rounder
    CAR_ZEST,    // tiny, light and quick to turn
    CAR_REPO,    // a tow truck: slow, heavy, hard to wreck
    CAR_COMET,   // flat and fast, and slides like one
    CAR_KAHUNA,  // a surfers' van: tall, soft and in no hurry
    CAR_RIPTIDE, // a beach buggy: light, soft, and never short of grip
    CAR_STRETCH, // a limousine: far too long, and it turns like it
    CAR_MULCH,   // a dustcart: the slowest, and the hardest to wreck
    CAR_KINDS,
};

// Each kind of car has one special move. It is ready again after a while, sooner if hit.
enum {
    CAR_SPECIAL_HARPOON,   // hooks a rival on a rope
    CAR_SPECIAL_PIPS,      // six little seekers, each after someone
    CAR_SPECIAL_BALL,      // a wrecking ball on a chain
    CAR_SPECIAL_AFTERBURN, // a burst of speed that leaves the road burning
    CAR_SPECIAL_WIPEOUT,   // a wave rolls out through the ground and throws whoever it meets
    CAR_SPECIAL_UNDERTOW,  // a whirlpool that pulls everyone in, and then bursts
    CAR_SPECIAL_SUNROOF,   // it opens, and fireworks leave in every direction
    CAR_SPECIAL_COMPACTOR, // swallows the car in front, chews, and spits it out
    CAR_SPECIALS,
};

typedef struct car_spec {
    const char *name;
    // What the garage shows, 1 .. 5: the numbers below in short.
    uint8_t speed_marks, armour_marks, grip_marks;

    uint8_t special; // CAR_SPECIAL_*

    // ── Shape, metres ──
    // The car's own origin is on the ground, in the middle, at rest.
    float half_width, half_length;
    float floor, waist, roof;      // heights of the underside, the shoulder and the top
    float nose;                    // height of the front: lower than the waist on a wedge
    float cabin_front, cabin_back; // where the cabin starts and ends along +Z
    float roof_front, roof_back;   // and its roof; 0: a little further in
    float crane;                   // height of what stands behind the cabin, or 0
    float wheel_radius, wheel_width;
    float track;                 // from the middle to a wheel's centre
    float axle_front, axle_back; // along +Z (the back one is negative)

    // ── Weight ──
    float mass;          // kg
    float health;        // what it takes
    float centre_height; // of the mass, above the ground
    float inertia;       // times a solid box's; more is calmer in the air

    // ── Suspension ──
    float travel;  // m
    float hertz;   // stiffness
    float damping; // 1 stops without bouncing

    // ── Going ──
    float speed;       // top speed, m/s
    float turbo_speed; // with the turbo
    float accel;       // m/s² from standing
    float turbo_accel;
    float brake;   // m/s²
    float reverse; // m/s

    // ── Turning ──
    float grip;        // tyre friction, sideways
    float slide_grip;  // the rear's, in a slide
    float turn_radius; // m, slowly
    float turn_accel;  // m/s² sideways it steers for at speed: less than the grip holds
    float slide_turn;  // rad/s the nose swings in a slide
} car_spec;

const car_spec *car_get_spec(int kind);

// How far the springs give when the car stands still.
float car_sag(const car_spec *spec);

#endif // SIM_CARS_H
