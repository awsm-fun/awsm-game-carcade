// view.c — see view.h.

#include "game/view.h"

#include <math.h>

#include "sim/arena.h"
#include "sim/cars.h"

// Scene nodes, by car and by kind of loose thing. Every slot is a copy.
static const char *const CAR_NODES[CAR_KINDS] = {[CAR_MARLIN] = "car_marlin"};
static const char *const WHEEL_NODES[CAR_KINDS] = {[CAR_MARLIN] = "wheel_marlin"};
static const char *const PROP_NODES[ARENA_PROP_KINDS] = {
    [ARENA_PROP_CRATE] = "prop_crate",
    [ARENA_PROP_BARREL] = "prop_barrel",
    [ARENA_PROP_BALL] = "prop_ball",
    [ARENA_PROP_BIN] = "prop_bin",
};

static vec3 to_vec3(b3Vec3 v) {
    return (vec3){v.x, v.y, v.z};
}

static quat to_quat(b3Quat q) {
    return (quat){q.v.x, q.v.y, q.v.z, q.s};
}

static uint32_t wheel_slot(int car, int wheel) {
    return (uint32_t)(SLOT_WHEELS + car * SIM_WHEELS + wheel);
}

// Where a wheel is drawn: hanging from its spring, steered and turning.
static void wheel_pose(const sim_car *car, int index, float angle, vec3 *position,
                       quat *rotation) {
    const car_spec *spec = car_get_spec(car->kind);
    const sim_wheel *wheel = &car->wheels[index];
    float side = index % 2 == 0 ? 1.0f : -1.0f;
    float hang = wheel->length - (spec->travel - car_sag(spec));
    b3Vec3 at = {side * spec->track, spec->wheel_radius - hang,
                 index < 2 ? spec->axle_front : spec->axle_back};
    *position = to_vec3(b3Add(car->position, b3RotateVector(car->rotation, at)));
    quat turn = quat_from_axis_angle((vec3){0.0f, 1.0f, 0.0f}, wheel->turned);
    quat roll = quat_from_axis_angle((vec3){1.0f, 0.0f, 0.0f}, angle);
    // The model's hub cap is on its +X side.
    quat face = side > 0.0f ? quat_identity() : (quat){0.0f, 1.0f, 0.0f, 0.0f};
    *rotation = quat_mul(to_quat(car->rotation), quat_mul(turn, quat_mul(roll, face)));
}

void view_begin(runtime_state *runtime, game_state *game) {
    const sim_match *match = sim_get();
    for (int c = 0; c < SIM_CARS; ++c) {
        const sim_car *car = &match->cars[c];
        runtime_spawn_node(runtime, (uint32_t)(SLOT_CARS + c), CAR_NODES[car->kind],
                           to_vec3(car->position), to_quat(car->rotation));
        for (int w = 0; w < SIM_WHEELS; ++w) {
            vec3 position;
            quat rotation;
            game->wheel_angles[c][w] = 0.0f;
            wheel_pose(car, w, 0.0f, &position, &rotation);
            runtime_spawn_node(runtime, wheel_slot(c, w), WHEEL_NODES[car->kind], position,
                               rotation);
        }
    }
    for (int i = 0; i < match->prop_count; ++i) {
        const sim_prop *prop = &match->props[i];
        runtime_spawn_node(runtime, (uint32_t)(SLOT_PROPS + i), PROP_NODES[prop->kind],
                           to_vec3(b3ToVec3(b3Body_GetPosition(prop->body))),
                           to_quat(b3Body_GetRotation(prop->body)));
    }
}

void view_step(runtime_state *runtime, game_state *game, const sim_events *events, float dt) {
    const sim_match *match = sim_get();
    bool jumped[SIM_CARS] = {0};
    for (int i = 0; i < events->count; ++i) {
        const sim_event *event = &events->list[i];
        if (event->type == SIM_EVENT_PLACED) {
            jumped[event->car] = true;
            game->follow.settled = game->follow.settled && event->car != game->me;
        } else if (event->car == game->me && event->type == SIM_EVENT_HIT && event->value > 4.0f) {
            follow_shake(&game->follow, clampf(event->value / 30.0f, 0.15f, 0.8f));
        } else if (event->car == game->me && event->type == SIM_EVENT_LAND) {
            follow_shake(&game->follow, clampf(event->value / 26.0f, 0.0f, 0.6f));
        }
    }
    for (int c = 0; c < SIM_CARS; ++c) {
        const sim_car *car = &match->cars[c];
        runtime_set_pose(runtime, (uint32_t)(SLOT_CARS + c), to_vec3(car->position),
                         to_quat(car->rotation), jumped[c]);
        for (int w = 0; w < SIM_WHEELS; ++w) {
            float *angle = &game->wheel_angles[c][w];
            *angle = fmodf(*angle + car->wheels[w].spin * dt, 2.0f * MATH3D_PI);
            vec3 position;
            quat rotation;
            wheel_pose(car, w, *angle, &position, &rotation);
            runtime_set_pose(runtime, wheel_slot(c, w), position, rotation, jumped[c]);
        }
    }
    for (int i = 0; i < match->prop_count; ++i) {
        b3BodyId body = match->props[i].body;
        runtime_set_pose(runtime, (uint32_t)(SLOT_PROPS + i),
                         to_vec3(b3ToVec3(b3Body_GetPosition(body))),
                         to_quat(b3Body_GetRotation(body)), false);
    }
}
