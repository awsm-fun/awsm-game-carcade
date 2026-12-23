// view.c — see view.h.

#include "game/view.h"

#include <math.h>

#include "sim/arena.h"
#include "sim/cars.h"

// Scene nodes. Every slot is a copy. The four cars of a match differ in paint and
// markings, so there is one node for each seat.
static const char *const CAR_NODES[CAR_KINDS][SIM_CARS] = {
    [CAR_MARLIN] = {"car_marlin_1", "car_marlin_2", "car_marlin_3", "car_marlin_4"},
};
static const char *const WRECK_NODES[CAR_KINDS] = {[CAR_MARLIN] = "wreck_marlin"};
static const char *const WHEEL_NODES[CAR_KINDS] = {[CAR_MARLIN] = "wheel_marlin"};
static const char *const PROP_NODES[ARENA_PROP_KINDS] = {
    [ARENA_PROP_CRATE] = "prop_crate",
    [ARENA_PROP_BARREL] = "prop_barrel",
    [ARENA_PROP_BALL] = "prop_ball",
    [ARENA_PROP_BIN] = "prop_bin",
};
static const char *const SHOT_NODES[SIM_WEAPONS] = {
    [SIM_WEAPON_ROCKET] = "shot_rocket",
    [SIM_WEAPON_SEEKER] = "shot_seeker",
    [SIM_WEAPON_PINBALL] = "shot_pinball",
};
static const char *const PICKUP_NODES[SIM_PICKUP_KINDS] = {
    [SIM_WEAPON_ROCKET] = "pickup_rocket",   [SIM_WEAPON_SEEKER] = "pickup_seeker",
    [SIM_WEAPON_PINBALL] = "pickup_pinball", [SIM_PICKUP_REPAIR] = "pickup_repair",
    [SIM_PICKUP_TURBO] = "pickup_turbo",     [SIM_PICKUP_SHIELD] = "pickup_shield",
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
static void wheel_pose(const sim_car *car, int index, float angle, vec3 *position, quat *rotation) {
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

// Shows `node` in `slot`, or nothing for null. Only when that changes.
static void show(runtime_state *runtime, uint32_t slot, const char *node, vec3 position,
                 quat rotation) {
    if (node != nullptr) {
        runtime_spawn_node(runtime, slot, node, position, rotation);
    } else {
        runtime_release_slot(runtime, slot);
    }
}

static void show_car(runtime_state *runtime, game_state *game, int index) {
    const sim_car *car = &sim_get()->cars[index];
    bool wreck = car->wrecked > 0;
    game->shown_wrecks[index] = wreck ? 1 : 0;
    runtime_spawn_node(runtime, (uint32_t)(SLOT_CARS + index),
                       wreck ? WRECK_NODES[car->kind] : CAR_NODES[car->kind][index],
                       to_vec3(car->position), to_quat(car->rotation));
}

void view_begin(runtime_state *runtime, game_state *game) {
    const sim_match *match = sim_get();
    for (int c = 0; c < SIM_CARS; ++c) {
        const sim_car *car = &match->cars[c];
        show_car(runtime, game, c);
        for (int w = 0; w < SIM_WHEELS; ++w) {
            vec3 position;
            quat rotation;
            game->wheel_angles[c][w] = 0.0f;
            wheel_pose(car, w, 0.0f, &position, &rotation);
            runtime_spawn_node(runtime, wheel_slot(c, w), WHEEL_NODES[car->kind], position,
                               rotation);
        }
        game->shown_shields[c] = false;
        runtime_release_slot(runtime, (uint32_t)(SLOT_SHIELDS + c));
    }
    for (int i = 0; i < match->prop_count; ++i) {
        const sim_prop *prop = &match->props[i];
        runtime_spawn_node(runtime, (uint32_t)(SLOT_PROPS + i), PROP_NODES[prop->kind],
                           to_vec3(b3ToVec3(b3Body_GetPosition(prop->body))),
                           to_quat(b3Body_GetRotation(prop->body)));
    }
    for (int i = 0; i < SIM_SHOTS; ++i) {
        game->shown_shots[i] = 0;
        runtime_release_slot(runtime, (uint32_t)(SLOT_SHOTS + i));
    }
    for (int i = 0; i < SIM_PICKUPS; ++i) {
        game->shown_pickups[i] = 0;
        runtime_release_slot(runtime, (uint32_t)(SLOT_PICKUPS + i));
    }
    for (int i = 0; i < GAME_EFFECTS; ++i) {
        game->effects[i].left = 0;
        runtime_release_slot(runtime, (uint32_t)(SLOT_EFFECTS + i));
    }
    game->shown_crown = false;
    runtime_release_slot(runtime, SLOT_CROWN);
}

// ── What is only drawn ─────────────────────────────────────────────────────

static void add_effect(runtime_state *runtime, game_state *game, const char *node,
                       game_effect effect) {
    int index = game->next_effect;
    game->next_effect = (index + 1) % GAME_EFFECTS;
    effect.left = effect.life;
    game->effects[index] = effect;
    uint32_t slot = (uint32_t)(SLOT_EFFECTS + index);
    runtime_spawn_node(runtime, slot, node, effect.position, effect.rotation);
    if (effect.grows) {
        runtime_set_scale(runtime, slot, 0.2f * effect.size);
    }
}

static void add_flash(runtime_state *runtime, game_state *game, vec3 at, float size, int life) {
    add_effect(runtime, game, "fx_flash",
               (game_effect){.life = (uint8_t)life,
                             .grows = true,
                             .size = size,
                             .position = at,
                             .rotation = quat_identity()});
}

// +Z turned towards `way`.
static quat facing(vec3 way) {
    float yaw = atan2f(way.x, way.z);
    float pitch = -atan2f(way.y, sqrtf(way.x * way.x + way.z * way.z));
    return quat_mul(quat_from_axis_angle((vec3){0.0f, 1.0f, 0.0f}, yaw),
                    quat_from_axis_angle((vec3){1.0f, 0.0f, 0.0f}, pitch));
}

static void add_tracer(runtime_state *runtime, game_state *game, const sim_event *event) {
    constexpr float STEP = 5.0f; // m
    vec3 way = to_vec3(event->normal);
    add_effect(runtime, game, "fx_tracer",
               (game_effect){.life = (uint8_t)clampf(event->value / STEP, 1.0f, 16.0f),
                             .position = to_vec3(event->where),
                             .step = vec3_scale(way, STEP),
                             .rotation = facing(way)});
    if (event->other >= 0 || event->value < 70.0f) {
        vec3 end = vec3_add(to_vec3(event->where), vec3_scale(way, event->value));
        add_flash(runtime, game, end, 0.35f, 4);
    }
}

static void step_effects(runtime_state *runtime, game_state *game) {
    for (int i = 0; i < GAME_EFFECTS; ++i) {
        game_effect *effect = &game->effects[i];
        uint32_t slot = (uint32_t)(SLOT_EFFECTS + i);
        if (effect->left == 0) {
            continue;
        }
        effect->left -= 1;
        if (effect->left == 0) {
            runtime_release_slot(runtime, slot);
        } else if (effect->grows) {
            float t = 1.0f - (float)effect->left / (float)effect->life;
            // Quickly out, then in again.
            float wide = t < 0.35f ? t / 0.35f : 1.0f - (t - 0.35f) / 0.65f;
            runtime_set_scale(runtime, slot, effect->size * fmaxf(wide, 0.05f));
        } else {
            effect->position = vec3_add(effect->position, effect->step);
            runtime_set_pose(runtime, slot, effect->position, effect->rotation, false);
        }
    }
}

static void read_events(runtime_state *runtime, game_state *game, const sim_events *events,
                        bool jumped[SIM_CARS]) {
    const sim_match *match = sim_get();
    for (int i = 0; i < events->count; ++i) {
        const sim_event *event = &events->list[i];
        bool mine = event->car == game->me;
        float shake = 0.0f;
        switch (event->type) {
        case SIM_EVENT_PLACED:
            jumped[event->car] = true;
            if (event->car == game->watched) {
                game->follow.settled = false;
            }
            break;
        case SIM_EVENT_HIT:
            shake = mine && event->value > 4.0f ? clampf(event->value / 30.0f, 0.15f, 0.8f) : 0.0f;
            break;
        case SIM_EVENT_LAND:
            shake = mine ? clampf(event->value / 26.0f, 0.0f, 0.6f) : 0.0f;
            break;
        case SIM_EVENT_SHOT:
            add_tracer(runtime, game, event);
            break;
        case SIM_EVENT_EXPLODE: {
            add_flash(runtime, game, to_vec3(event->where), fmaxf(event->value * 0.7f, 1.5f), 22);
            float far = b3Distance(event->where, match->cars[game->me].position);
            shake = clampf(1.0f - far / 35.0f, 0.0f, 1.0f);
            break;
        }
        case SIM_EVENT_WRECK:
            if ((int)event->value != SIM_BY_FALL) { // the sea puts it out
                add_flash(runtime, game, to_vec3(event->where), 5.0f, 30);
            }
            if (mine) {
                game->killer = event->other;
                shake = 1.0f;
            }
            break;
        case SIM_EVENT_PARRY:
            add_flash(runtime, game, to_vec3(match->cars[event->car].position),
                      event->value > 0.0f ? 3.5f : 1.6f, 10);
            break;
        case SIM_EVENT_HURT:
            shake = mine ? clampf(event->value / 40.0f, 0.1f, 0.9f) : 0.0f;
            break;
        default:
            break;
        }
        if (shake > 0.0f) {
            follow_shake(&game->follow, shake * game->shake);
        }
    }
}

// ── Every tick ─────────────────────────────────────────────────────────────

static void step_shots(runtime_state *runtime, game_state *game) {
    for (int i = 0; i < SIM_SHOTS; ++i) {
        const sim_shot *shot = &sim_get()->shots[i];
        uint32_t slot = (uint32_t)(SLOT_SHOTS + i);
        uint8_t shows = shot->live ? (uint8_t)(shot->kind + 1) : 0;
        vec3 position = to_vec3(shot->position);
        quat rotation = facing(to_vec3(shot->velocity));
        // A place that is used again at once must not glide from the old shot.
        if (shows != game->shown_shots[i] || (shows != 0 && shot->age <= 1)) {
            game->shown_shots[i] = shows;
            show(runtime, slot, shows != 0 ? SHOT_NODES[shot->kind] : nullptr, position, rotation);
        } else if (shows != 0) {
            runtime_set_pose(runtime, slot, position, rotation, false);
        }
    }
}

static void step_pickups(runtime_state *runtime, game_state *game) {
    const sim_match *match = sim_get();
    const arena_spec *arena = arena_get_spec(match->arena);
    quat rotation =
        quat_from_axis_angle((vec3){0.0f, 1.0f, 0.0f}, fmodf(game->time * 1.8f, 6.2832f));
    for (int i = 0; i < match->pickup_count; ++i) {
        const sim_pickup *pickup = &match->pickups[i];
        const float *at = arena->pickups[i].position;
        vec3 position = {at[0], at[1] + 0.95f + 0.12f * sinf(game->time * 2.4f + (float)i), at[2]};
        uint32_t slot = (uint32_t)(SLOT_PICKUPS + i);
        uint8_t shows = pickup->wait == 0 ? (uint8_t)(pickup->kind + 1) : 0;
        if (shows != game->shown_pickups[i]) {
            game->shown_pickups[i] = shows;
            show(runtime, slot, shows != 0 ? PICKUP_NODES[pickup->kind] : nullptr, position,
                 rotation);
        } else if (shows != 0) {
            runtime_set_pose(runtime, slot, position, rotation, false);
        }
    }
}

// The leader's crown, and the shields.
static void step_marks(runtime_state *runtime, game_state *game) {
    const sim_match *match = sim_get();
    quat rotation =
        quat_from_axis_angle((vec3){0.0f, 1.0f, 0.0f}, fmodf(game->time * 1.2f, 6.2832f));
    int leader = sim_leader(match);
    vec3 above = to_vec3(match->cars[leader >= 0 ? leader : 0].position);
    above.y += 2.0f;
    bool crown = leader >= 0 && match->cars[leader].wrecked == 0;
    if (crown != game->shown_crown) {
        game->shown_crown = crown;
        show(runtime, SLOT_CROWN, crown ? "crown" : nullptr, above, rotation);
    }
    // It may have passed to another car, so it never glides far.
    vec3 was = runtime_get_slot(runtime, SLOT_CROWN)->position;
    runtime_set_pose(runtime, SLOT_CROWN, above, rotation,
                     vec3_length(vec3_sub(was, above)) > 3.0f);
    for (int c = 0; c < SIM_CARS; ++c) {
        const sim_car *car = &match->cars[c];
        uint32_t slot = (uint32_t)(SLOT_SHIELDS + c);
        vec3 middle = to_vec3(car->position);
        middle.y += 0.7f;
        // Blinks when it is about to end.
        bool on =
            car->wrecked == 0 && car->shield > 0 && (car->shield > 45 || car->shield % 10 < 6);
        if (on != game->shown_shields[c]) {
            game->shown_shields[c] = on;
            show(runtime, slot, on ? "fx_shield" : nullptr, middle, rotation);
        } else if (on) {
            runtime_set_pose(runtime, slot, middle, rotation, false);
        }
    }
}

void view_step(runtime_state *runtime, game_state *game, const sim_events *events, float dt) {
    const sim_match *match = sim_get();
    bool jumped[SIM_CARS] = {0};
    read_events(runtime, game, events, jumped);
    for (int c = 0; c < SIM_CARS; ++c) {
        const sim_car *car = &match->cars[c];
        if ((car->wrecked > 0) != (game->shown_wrecks[c] != 0)) {
            show_car(runtime, game, c);
        }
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
    step_shots(runtime, game);
    step_pickups(runtime, game);
    step_marks(runtime, game);
    step_effects(runtime, game);
}
