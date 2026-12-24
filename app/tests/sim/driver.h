// driver.h — somebody at the wheel of car 0, for the tests of the bosses.

#ifndef TESTS_DRIVER_H
#define TESTS_DRIVER_H

#include "sim/arena.h"
#include "sim/nav.h"
#include "sim/sim.h"

// Drives to `to` by the bots' map, and stops there if told to. Backs out when stuck.
static inline sim_input drive_to(b3Vec3 to, bool stops) {
    static int stuck, back;
    const sim_car *me = &sim_get()->cars[0];
    b3Vec3 next = to;
    if (!nav_straight(me->position, to)) {
        int here = nav_find(me->position), there = nav_find(to);
        if (here < 0 || !nav_next(me->position, here, there, &next)) {
            next = to;
        }
    }
    b3Vec3 way = b3Sub(next, me->position);
    way.y = 0.0f;
    float far = b3Length(b3Sub(to, me->position));
    b3Vec3 local = b3InvRotateVector(me->rotation, way);
    float turn = b3Atan2(-local.x, local.z);
    bool there = stops && far < 1.2f;
    stuck = !there && b3AbsFloat(me->speed) < 1.0f ? stuck + 1 : 0;
    if (stuck > 40) {
        stuck = 0;
        back = 45;
    }
    float want = stops ? b3MinFloat(1.1f * far, 20.0f) : 20.0f;
    float drive = b3ClampFloat(0.3f * (want - me->speed), -1.0f, 1.0f);
    if (there) {
        drive = b3ClampFloat(-0.5f * me->speed, -1.0f, 1.0f);
    }
    float steer = b3ClampFloat(2.0f * turn, -1.0f, 1.0f);
    if (back > 0) {
        back -= 1;
        drive = -1.0f;
        steer = -steer;
    }
    return (sim_input){.steer = (int8_t)(127.0f * steer), .drive = (int8_t)(127.0f * drive)};
}

// Whoever knows nothing drives around, from one pickup to the next.
static inline sim_input knows_nothing(int *next) {
    const sim_match *m = sim_get();
    const float *p = arena_get_spec(m->arena)->pickups[*next].position;
    b3Vec3 to = {p[0], p[1], p[2]};
    if (b3Distance(sim_get()->cars[0].position, to) < 3.0f || m->tick % 480 == 0) {
        *next = (*next + 5) % m->pickup_count;
    }
    return drive_to(to, false);
}

#endif // TESTS_DRIVER_H
