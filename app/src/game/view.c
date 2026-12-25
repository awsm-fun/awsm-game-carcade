// view.c — see view.h.

#include "game/view.h"
#include "game/claw_view.h"
#include "game/lift_view.h"
#include "game/runaway_view.h"
#include "game/storm_view.h"

#include <math.h>

#include "game/bits.h"
#include "game/ferris.h"
#include "game/garage.h"
#include "game/hud.h"
#include "sim/arena.h"
#include "sim/boss.h"
#include "sim/cars.h"
#include "sim/crane.h"
#include "sim/drive.h"
#include "sim/lift.h"
#include "sim/special.h"
#include "sim/storm.h"
#include "sim/tram.h"
#include "sim/tuning.h"
#include "sim/wheel.h"

// Scene nodes. Every slot is a copy. The four cars of a match differ in paint and
// markings, so there is one node for each seat.
static const char *const CAR_NODES[CAR_KINDS][SIM_CARS] = {
    [CAR_MARLIN] = {"car_marlin_1", "car_marlin_2", "car_marlin_3", "car_marlin_4"},
    [CAR_ZEST] = {"car_zest_1", "car_zest_2", "car_zest_3", "car_zest_4"},
    [CAR_REPO] = {"car_repo_1", "car_repo_2", "car_repo_3", "car_repo_4"},
    [CAR_COMET] = {"car_comet_1", "car_comet_2", "car_comet_3", "car_comet_4"},
    [CAR_KAHUNA] = {"car_kahuna_1", "car_kahuna_2", "car_kahuna_3", "car_kahuna_4"},
    [CAR_RIPTIDE] = {"car_riptide_1", "car_riptide_2", "car_riptide_3", "car_riptide_4"},
    [CAR_STRETCH] = {"car_stretch_1", "car_stretch_2", "car_stretch_3", "car_stretch_4"},
    [CAR_MULCH] = {"car_mulch_1", "car_mulch_2", "car_mulch_3", "car_mulch_4"},
};
// The same after some hard hits.
static const char *const BEATEN_NODES[CAR_KINDS][SIM_CARS] = {
    [CAR_MARLIN] = {"beaten_marlin_1", "beaten_marlin_2", "beaten_marlin_3", "beaten_marlin_4"},
    [CAR_ZEST] = {"beaten_zest_1", "beaten_zest_2", "beaten_zest_3", "beaten_zest_4"},
    [CAR_REPO] = {"beaten_repo_1", "beaten_repo_2", "beaten_repo_3", "beaten_repo_4"},
    [CAR_COMET] = {"beaten_comet_1", "beaten_comet_2", "beaten_comet_3", "beaten_comet_4"},
    [CAR_KAHUNA] = {"beaten_kahuna_1", "beaten_kahuna_2", "beaten_kahuna_3", "beaten_kahuna_4"},
    [CAR_RIPTIDE] = {"beaten_riptide_1", "beaten_riptide_2", "beaten_riptide_3",
                     "beaten_riptide_4"},
    [CAR_STRETCH] = {"beaten_stretch_1", "beaten_stretch_2", "beaten_stretch_3",
                     "beaten_stretch_4"},
    [CAR_MULCH] = {"beaten_mulch_1", "beaten_mulch_2", "beaten_mulch_3", "beaten_mulch_4"},
};
// Its bumpers, grille and exhausts: the same for every seat, and for a beaten car.
static const char *const FITTINGS_NODES[CAR_KINDS] = {
    [CAR_MARLIN] = "fittings_marlin",   [CAR_ZEST] = "fittings_zest",
    [CAR_REPO] = "fittings_repo",       [CAR_COMET] = "fittings_comet",
    [CAR_KAHUNA] = "fittings_kahuna",   [CAR_RIPTIDE] = "fittings_riptide",
    [CAR_STRETCH] = "fittings_stretch", [CAR_MULCH] = "fittings_mulch",
};
static const char *const WRECK_NODES[CAR_KINDS] = {
    [CAR_MARLIN] = "wreck_marlin",   [CAR_ZEST] = "wreck_zest",     [CAR_REPO] = "wreck_repo",
    [CAR_COMET] = "wreck_comet",     [CAR_KAHUNA] = "wreck_kahuna", [CAR_RIPTIDE] = "wreck_riptide",
    [CAR_STRETCH] = "wreck_stretch", [CAR_MULCH] = "wreck_mulch",
};
static const char *const WHEEL_NODES[CAR_KINDS] = {
    [CAR_MARLIN] = "wheel_marlin",   [CAR_ZEST] = "wheel_zest",     [CAR_REPO] = "wheel_repo",
    [CAR_COMET] = "wheel_comet",     [CAR_KAHUNA] = "wheel_kahuna", [CAR_RIPTIDE] = "wheel_riptide",
    [CAR_STRETCH] = "wheel_stretch", [CAR_MULCH] = "wheel_mulch",
};
static const char *const TURBO_NODES[CAR_KINDS] = {
    [CAR_MARLIN] = "fx_turbo_marlin",   [CAR_ZEST] = "fx_turbo_zest",
    [CAR_REPO] = "fx_turbo_repo",       [CAR_COMET] = "fx_turbo_comet",
    [CAR_KAHUNA] = "fx_turbo_kahuna",   [CAR_RIPTIDE] = "fx_turbo_riptide",
    [CAR_STRETCH] = "fx_turbo_stretch", [CAR_MULCH] = "fx_turbo_mulch",
};
static const char *const PROP_NODES[ARENA_PROP_KINDS] = {
    [ARENA_PROP_CRATE] = "prop_crate",
    [ARENA_PROP_BARREL] = "prop_barrel",
    [ARENA_PROP_BALL] = "prop_ball",
    [ARENA_PROP_BIN] = "prop_bin",
};
static const char *const SHOT_NODES[SIM_SHOT_KINDS] = {
    [SIM_WEAPON_ROCKET] = "shot_rocket",   [SIM_WEAPON_SEEKER] = "shot_seeker",
    [SIM_WEAPON_PINBALL] = "shot_pinball", [SIM_WEAPON_GUM] = "shot_gum",
    [SIM_WEAPON_REMOTE] = "shot_remote",   [SIM_WEAPON_SKYROCKET] = "shot_skyrocket",
    [SIM_SHOT_PIP] = "shot_pip",           [SIM_SHOT_HOOK] = "shot_harpoon",
    [SIM_SHOT_STAR] = "shot_star",
};
static const char *const PICKUP_NODES[SIM_PICKUP_KINDS] = {
    [SIM_WEAPON_ROCKET] = "pickup_rocket",       [SIM_WEAPON_SEEKER] = "pickup_seeker",
    [SIM_WEAPON_PINBALL] = "pickup_pinball",     [SIM_WEAPON_GUM] = "pickup_gum",
    [SIM_WEAPON_ZAPPER] = "pickup_zapper",       [SIM_WEAPON_REMOTE] = "pickup_remote",
    [SIM_WEAPON_SKYROCKET] = "pickup_skyrocket", [SIM_PICKUP_REPAIR] = "pickup_repair",
    [SIM_PICKUP_TURBO] = "pickup_turbo",         [SIM_PICKUP_SHIELD] = "pickup_shield",
    [SIM_PICKUP_JACKPOT] = "pickup_jackpot",
};

static const vec3 CAROUSEL = {-22.0f, 0.0f, 24.0f};
constexpr float CAROUSEL_SPEED = 0.42f;

constexpr float CRANE_BEAM = 27.0f; // m, where the cables come out of its trolley
constexpr float CRANE_TOP = 0.9f;   // and where they end, on the magnet
constexpr float GATE_LIFT = 4.1f;   // m, as high as the gates of the tram are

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

// A car as it is drawn: in the garage mine isn't where it is in the match.
static sim_car get_car(const game_state *game, int index) {
    bool turns = game->screen == GAME_SCREEN_GARAGE && index == game->me;
    return turns ? garage_car(game) : sim_get()->cars[index];
}

const char *view_wheel_node(int kind) {
    return WHEEL_NODES[kind];
}

// One can read from its body how a car is doing: below half its health it is dented.
static game_body body_of(const sim_car *car) {
    if (car->wrecked > 0) {
        return GAME_BODY_WRECK;
    }
    return car->health < 0.5f * car_get_spec(car->kind)->health ? GAME_BODY_BEATEN
                                                                : GAME_BODY_WHOLE;
}

static void show_car(runtime_state *runtime, game_state *game, int index) {
    const sim_car shown = get_car(game, index), *car = &shown;
    game_body body = body_of(car);
    game->shown_bodies[index] = (uint8_t)body;
    runtime_spawn_node(runtime, (uint32_t)(SLOT_CARS + index),
                       body == GAME_BODY_WRECK    ? WRECK_NODES[car->kind]
                       : body == GAME_BODY_BEATEN ? BEATEN_NODES[car->kind][index]
                                                  : CAR_NODES[car->kind][index],
                       to_vec3(car->position), to_quat(car->rotation));
    // A wreck is one piece.
    show(runtime, (uint32_t)(SLOT_FITTINGS + index),
         body == GAME_BODY_WRECK ? nullptr : FITTINGS_NODES[car->kind], to_vec3(car->position),
         to_quat(car->rotation));
}

// Where a car that falls meets the water.
static float water(void) {
    return arena_get_spec(sim_get()->arena)->fall + 0.8f;
}

static void add_puff(runtime_state *runtime, game_state *game, const char *node, vec3 at,
                     float size, int life);

// Whether it is time again for something that comes every `steps` steps. It counts what is
// drawn, not the match's ticks: online, a picture shows several ticks at once, all of them as
// the newest one. At 30 pictures a second that can always be an odd one.
static bool every(const game_state *game, uint32_t steps) {
    return game->steps % steps == 0;
}

// The Ferris wheel's gondolas burst, dust comes from under it, and the ground shakes for
// whoever is near.
static void step_rolling(runtime_state *runtime, game_state *game) {
    const sim_match *match = sim_get();
    for (int i = 0; i < GAME_GONDOLAS; ++i) {
        if (game->gondolas[i].burst) {
            add_puff(runtime, game, i % 2 == 0 ? "fx_spark" : "fx_dust", game->gondolas[i].position,
                     2.6f, 50);
        }
    }
    if (!wheel_is_loose(match) || match->wheel.speed < 4.0f || !every(game, 7)) {
        return;
    }
    vec3 foot = to_vec3(wheel_look(match).hub);
    foot.y -= WHEEL_RADIUS;
    if (foot.y > water()) {
        add_puff(runtime, game, every(game, 3) ? "fx_spark" : "fx_dust",
                 vec3_add(foot, (vec3){0.0f, 0.6f, 0.0f}), 2.4f, 48);
        float far = vec3_length(vec3_sub(foot, to_vec3(match->cars[game->me].position)));
        follow_shake(&game->follow, 0.3f * clampf(1.0f - far / 45.0f, 0.0f, 1.0f) * game->shake);
    }
}

static void step_boardwalk(runtime_state *runtime, game_state *game, bool teleport) {
    ferris_step(runtime, game, teleport);
    claw_step(runtime, game, teleport);
    step_rolling(runtime, game);
    runtime_set_pose(runtime, SLOT_CAROUSEL, CAROUSEL,
                     quat_from_axis_angle((vec3){0.0f, 1.0f, 0.0f},
                                          fmodf(game->time * CAROUSEL_SPEED, 2.0f * MATH3D_PI)),
                     teleport);
}

// The tram, the gates that let it in and out, and the lamps that warn of it.
static void step_tram(runtime_state *runtime, game_state *game, bool teleport) {
    const arena_tram *tram = &arena_get_spec(sim_get()->arena)->tram;
    const vec3 up = {0.0f, 1.0f, 0.0f};
    tram_now now;
    if (!tram_look(sim_get(), &now)) {
        if (sim_get()->boss.kind != SIM_BOSS_RUNAWAY) {
            return; // no rails here
        }
        now = (tram_now){0}; // its gates stay shut
    }
    vec3 at = {now.middle, 0.0f, 0.0f};
    quat facing_way = quat_from_axis_angle(up, now.way > 0.0f ? 0.0f : MATH3D_PI);
    if (now.there != runtime_get_slot(runtime, SLOT_TRAM)->active) {
        show(runtime, SLOT_TRAM, now.there ? "tram" : nullptr, at, facing_way);
    } else if (now.there) {
        runtime_set_pose(runtime, SLOT_TRAM, at, facing_way, teleport);
    }

    if (now.announced != runtime_get_slot(runtime, SLOT_SIGNALS)->active) {
        show(runtime, SLOT_SIGNALS, now.announced ? "tram_signals" : nullptr, (vec3){},
             quat_identity());
    }
    if (now.announced) { // twice a second until it is here
        bool on = now.until < 0.0f || fmodf(now.until, 0.5f) > 0.2f;
        runtime_set_slot_uniform(runtime, SLOT_SIGNALS, "strength", on ? 6.0f : 0.5f);
    }

    float open = now.announced ? 1.0f : 0.0f;
    game->gates = teleport ? open : game->gates + 0.08f * (open - game->gates);
    for (int i = 0; i < 2; ++i) {
        vec3 gate = {i == 0 ? tram->from : tram->to, GATE_LIFT * game->gates, 0.0f};
        runtime_set_pose(runtime, (uint32_t)(SLOT_GATES + i), gate,
                         quat_from_axis_angle(up, (i == 0 ? 0.5f : -0.5f) * MATH3D_PI), teleport);
    }
}

static void begin_tram(runtime_state *runtime) {
    runtime_release_slot(runtime, SLOT_TRAM);
    runtime_release_slot(runtime, SLOT_SIGNALS);
    for (int i = 0; i < 2; ++i) {
        runtime_spawn_node(runtime, (uint32_t)(SLOT_GATES + i), "tram_gate", (vec3){},
                           quat_identity());
    }
}

// Sparks from under it while it charges, and smoke once it is hurt.
static void step_runaway(runtime_state *runtime, game_state *game) {
    const sim_match *match = sim_get();
    const sim_boss *boss = &match->boss;
    if (boss->kind != SIM_BOSS_RUNAWAY) {
        return;
    }
    vec3 way = {sinf(boss->way), 0.0f, cosf(boss->way)}, at = to_vec3(boss->at);
    if (boss->state == SIM_BOSS_CHARGES && every(game, 4)) {
        float side = every(game, 8) ? 1.2f : -1.2f;
        vec3 wheel = vec3_add(at, (vec3){side * way.z, 0.4f, -side * way.x});
        add_puff(runtime, game, "fx_spark", wheel, 1.5f, 26);
        float far = b3Distance(boss->at, match->cars[game->me].position);
        follow_shake(&game->follow, 0.25f * clampf(1.0f - far / 40.0f, 0.0f, 1.0f) * game->shake);
    }
    int hurts = boss_hurts(boss);
    if (hurts > 0 && every(game, (uint32_t)(36 / hurts))) {
        vec3 nose = vec3_add(at, vec3_scale(way, 3.6f));
        nose.y += 2.6f;
        add_puff(runtime, game, "fx_dust", nose, 1.0f + 0.5f * (float)hurts, 70);
    }
}

// Smoke from the cab once it is hurt.
static void step_lift(runtime_state *runtime, game_state *game) {
    const sim_match *match = sim_get();
    int hurts = match->boss.kind == SIM_BOSS_LIFT ? boss_hurts(&match->boss) : 0;
    if (hurts > 0 && every(game, (uint32_t)(48 / hurts))) {
        vec3 cab = to_vec3(lift_cab(&match->boss));
        add_puff(runtime, game, "fx_dust", cab, 0.8f + 0.4f * (float)hurts, 70);
    }
}

static void step_crane(runtime_state *runtime, bool teleport) {
    const sim_boss *boss = &sim_get()->boss;
    crane_now now = {0};
    if (!crane_look(sim_get(), &now)) {
        if (boss->kind != SIM_BOSS_LIFT) {
            return;
        }
        now.magnet = boss->at;
    }
    vec3 magnet = to_vec3(now.magnet), top = magnet;
    float whips = 0.0f;
    if (lift_is_torn(sim_get())) { // the ropes whip where it was, until nothing moves
        top = to_vec3(boss->from);
        float left = clampf((float)sim_get()->clock / 50.0f, 0.0f, 1.0f);
        whips = 0.22f * left * sinf(0.35f * (float)sim_get()->clock);
    }
    vec3 trolley = {top.x, CRANE_BEAM, top.z};
    const quat down = quat_from_axis_angle((vec3){1.0f, 0.0f, 0.0f}, 0.5f * MATH3D_PI + whips);
    runtime_set_pose(runtime, SLOT_BRIDGE, (vec3){top.x, 0.0f, 0.0f}, quat_identity(), teleport);
    runtime_set_pose(runtime, SLOT_TROLLEY, trolley, quat_identity(), teleport);
    if (boss->kind != SIM_BOSS_LIFT) { // that has a cab of its own
        runtime_set_pose(runtime, SLOT_CABIN, trolley, quat_identity(), teleport);
    }
    runtime_set_pose(runtime, SLOT_CABLES, trolley, down, teleport);
    runtime_set_slot_uniform(runtime, SLOT_CABLES, "long", CRANE_BEAM - CRANE_TOP - top.y);
    runtime_set_pose(runtime, SLOT_MAGNET, magnet, quat_identity(), teleport);

    // One always sees where it goes next. Lit, it blinks, faster towards the end.
    bool marked = now.chosen && now.until > 0.0f;
    if (marked != runtime_get_slot(runtime, SLOT_MARK)->active) {
        show(runtime, SLOT_MARK, marked ? "crane_mark" : nullptr, to_vec3(now.from),
             quat_identity());
    }
    if (marked) {
        // A rewind may have changed which one it is.
        runtime_set_pose(runtime, SLOT_MARK, to_vec3(now.from), quat_identity(), true);
        float beat = now.until > 1.5f ? 0.5f : 0.2f;
        bool on = now.warns && fmodf(now.until, beat) > 0.4f * beat;
        runtime_set_slot_uniform(runtime, SLOT_MARK, "strength", on ? 5.0f : 0.8f);
    }
}

static void begin_crane(runtime_state *runtime) {
    static const char *const PARTS[] = {"crane_bridge", "crane_trolley", "crane_cables",
                                        "crane_magnet"};
    for (uint32_t i = 0; i < 4; ++i) {
        runtime_spawn_node(runtime, SLOT_BRIDGE + i, PARTS[i], (vec3){}, quat_identity());
    }
    runtime_release_slot(runtime, SLOT_MARK);
    show(runtime, SLOT_CABIN, sim_get()->boss.kind == SIM_BOSS_LIFT ? nullptr : "crane_cabin",
         (vec3){}, quat_identity());
}

// What moves in an arena besides the match.
static void step_scenery(runtime_state *runtime, game_state *game, bool teleport) {
    if (sim_get()->arena == ARENA_BOARDWALK) {
        step_boardwalk(runtime, game, teleport);
    } else {
        step_tram(runtime, game, teleport);
        if (sim_get()->arena == ARENA_NEON_MILE) {
            runaway_step(runtime, game, teleport);
            step_runaway(runtime, game);
        }
        step_crane(runtime, teleport);
        storm_step(runtime, game, teleport);
        if (sim_get()->arena == ARENA_DRYDOCK) {
            lift_step(runtime, game, teleport);
            step_lift(runtime, game);
        }
    }
}

void view_begin(runtime_state *runtime, game_state *game) {
    const sim_match *match = sim_get();
    for (int c = 0; c < SIM_CARS; ++c) {
        const sim_car shown = get_car(game, c), *car = &shown;
        show_car(runtime, game, c);
        game->shed[c] = game->shown_bodies[c];
        game->shed_waits[c] = 0;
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
    bits_clear(runtime, game);
    game->shown_crown = false;
    runtime_release_slot(runtime, SLOT_CROWN);
    for (int c = 0; c < SIM_CARS; ++c) {
        game->shown_burns[c] = 0;
        game->shown_turbos[c] = false;
        game->shown_gummed[c] = false;
        game->shown_ropes[c] = 0;
        game->shown_balls[c] = false;
        game->shown_water[c] = false;
        game->shown_lids[c] = false;
        game->lids[c] = 0.0f;
        runtime_release_slot(runtime, (uint32_t)(SLOT_GUMMED + c));
        runtime_release_slot(runtime, (uint32_t)(SLOT_ROPES + c));
        runtime_release_slot(runtime, (uint32_t)(SLOT_BALLS + c));
        runtime_release_slot(runtime, (uint32_t)(SLOT_WATER + c));
        runtime_release_slot(runtime, (uint32_t)(SLOT_LIDS + c));
        runtime_release_slot(runtime, (uint32_t)(SLOT_BURNS + c));
        runtime_release_slot(runtime, (uint32_t)(SLOT_TURBOS + c));
        for (int w = 0; w < SIM_WHEELS; ++w) {
            game->skids[c][w].sliding = false;
        }
    }
    for (int i = 0; i < SIM_FLAMES; ++i) {
        game->shown_flames[i] = 0;
        runtime_release_slot(runtime, (uint32_t)(SLOT_FLAMES + i));
    }
    for (int i = 0; i < GAME_SKIDS; ++i) {
        game->skid_left[i] = 0;
        runtime_release_slot(runtime, (uint32_t)(SLOT_SKIDS + i));
    }
    if (match->arena == ARENA_BOARDWALK) {
        ferris_begin(runtime, game);
        claw_begin(runtime, game);
        runtime_spawn_node(runtime, SLOT_CAROUSEL, "carousel", CAROUSEL, quat_identity());
    } else if (match->arena == ARENA_NEON_MILE) {
        begin_tram(runtime);
        runaway_begin(runtime, game);
    } else if (match->arena == ARENA_DRYDOCK) {
        begin_crane(runtime);
        lift_begin(runtime, game);
    } else if (match->arena == ARENA_GLADEPORT) {
        storm_begin(runtime, game);
    }
    step_scenery(runtime, game, true);
}

// ── What is only drawn ─────────────────────────────────────────────────────

// +Z turned towards `way`.
static quat facing(vec3 way) {
    float yaw = atan2f(way.x, way.z);
    float pitch = -atan2f(way.y, sqrtf(way.x * way.x + way.z * way.z));
    return quat_mul(quat_from_axis_angle((vec3){0.0f, 1.0f, 0.0f}, yaw),
                    quat_from_axis_angle((vec3){1.0f, 0.0f, 0.0f}, pitch));
}

// Particles are flat: they are turned towards the camera.
static quat to_camera(runtime_state *runtime, vec3 at) {
    return facing(vec3_sub(runtime_get_camera(runtime)->eye, at));
}

static uint32_t add_effect(runtime_state *runtime, game_state *game, const char *node,
                           game_effect effect) {
    int index = game->next_effect;
    game->next_effect = (index + 1) % GAME_EFFECTS;
    effect.left = effect.life;
    game->effects[index] = effect;
    uint32_t slot = (uint32_t)(SLOT_EFFECTS + index);
    runtime_spawn_node(runtime, slot, node, effect.position, effect.rotation);
    return slot;
}

// Fire, smoke, sparks: `node` says which, `life` is in steps.
static void add_puff(runtime_state *runtime, game_state *game, const char *node, vec3 at,
                     float size, int life) {
    uint32_t slot = add_effect(runtime, game, node,
                               (game_effect){.life = (uint8_t)life,
                                             .puffs = true,
                                             .position = at,
                                             .rotation = to_camera(runtime, at)});
    runtime_set_scale(runtime, slot, size);
}

static void add_tracer(runtime_state *runtime, game_state *game, const sim_event *event) {
    constexpr float STEP = 5.0f; // m
    vec3 way = to_vec3(event->normal), from = to_vec3(event->where);
    add_effect(runtime, game, "fx_tracer",
               (game_effect){.life = (uint8_t)clampf(event->value / STEP, 1.0f, 16.0f),
                             .position = from,
                             .step = vec3_scale(way, STEP),
                             .rotation = facing(way)});
    add_puff(runtime, game, "fx_muzzle", from, 1.0f, 4);
    if (event->other >= 0 || event->value < 70.0f) {
        vec3 end = vec3_add(from, vec3_scale(way, event->value));
        add_puff(runtime, game, "fx_spark", end, 1.0f, 22);
    }
}

// Lightning: crooked pieces in a row, a little different each time.
static void add_zap(runtime_state *runtime, game_state *game, const sim_event *event) {
    constexpr float PIECE = 3.0f; // m, as the mesh is long
    static const char *const NODES[] = {"fx_zap_1", "fx_zap_2", "fx_zap_3"};
    vec3 way = to_vec3(event->normal), from = to_vec3(event->where);
    int pieces = (int)clampf(ceilf(event->value / PIECE), 1.0f, 12.0f);
    float apart = event->value / (float)pieces;
    for (int i = 0; i < pieces; ++i) {
        quat roll = quat_from_axis_angle((vec3){0.0f, 0.0f, 1.0f},
                                         2.4f * (float)(i + (int)(event->tick % 5)));
        add_effect(runtime, game, NODES[(i + (int)event->tick) % 3],
                   (game_effect){.life = (uint8_t)(12 + i % 3),
                                 .position = vec3_add(from, vec3_scale(way, apart * (float)i)),
                                 .rotation = quat_mul(facing(way), roll)});
    }
    add_puff(runtime, game, "fx_zapped", vec3_add(from, vec3_scale(way, event->value)), 1.3f, 26);
}

// Lightning out of the sky. Before it strikes, small ones look for whom to strike.
static void add_bolt(runtime_state *runtime, game_state *game, b3Vec3 at, float high) {
    const sim_event down = {.tick = sim_get()->tick,
                            .where = {at.x, at.y + high, at.z},
                            .normal = {0.0f, -1.0f, 0.0f},
                            .value = high};
    add_zap(runtime, game, &down);
}

static void step_lightning(runtime_state *runtime, game_state *game) {
    storm_now now;
    if (!storm_look(sim_get(), &now) || now.strikes < 0.0f) {
        return;
    }
    if (every(game, now.strikes < STORM_SETTLES ? 5 : now.strikes < 1.5f ? 10 : 18)) {
        int target = storm_target(sim_get());
        const float *tower = arena_get_spec(sim_get()->arena)->storm.tower;
        b3Vec3 at =
            target >= 0 ? sim_get()->cars[target].position : (b3Vec3){tower[0], tower[1], tower[2]};
        add_bolt(runtime, game, at, 6.0f);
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
        } else if (effect->puffs) {
            runtime_set_pose(runtime, slot, effect->position, to_camera(runtime, effect->position),
                             false);
            // Every second step is enough for what lasts.
            if (effect->life < 30 || (effect->left & 1) == 0) {
                runtime_set_slot_uniform(runtime, slot, "age",
                                         1.0f - (float)effect->left / (float)effect->life);
            }
        } else {
            effect->position = vec3_add(effect->position, effect->step);
            runtime_set_pose(runtime, slot, effect->position, effect->rotation, false);
        }
    }
}

// ── Rubber, smoke and dust off the tyres ───────────────────────────────────

static void add_skid(runtime_state *runtime, game_state *game, vec3 from, vec3 to, vec3 up) {
    int index = game->next_skid;
    game->next_skid = (index + 1) % GAME_SKIDS;
    game->skid_left[index] = 1500;
    // Lies along the way it was made, a hair above the ground.
    vec3 z = vec3_normalize(vec3_sub(to, from));
    vec3 x = vec3_normalize(vec3_cross(up, z));
    vec3 y = vec3_cross(z, x);
    b3Matrix3 axes = {{x.x, x.y, x.z}, {y.x, y.y, y.z}, {z.x, z.y, z.z}};
    vec3 at = vec3_add(vec3_scale(vec3_add(from, to), 0.5f), vec3_scale(up, 0.018f));
    runtime_spawn_node(runtime, (uint32_t)(SLOT_SKIDS + index), "fx_skid", at,
                       to_quat(b3MakeQuatFromMatrix(&axes)));
}

static void step_skids(runtime_state *runtime, game_state *game) {
    constexpr float PIECE = 1.9f; // m
    constexpr int FADE = 180;
    for (int c = 0; c < SIM_CARS; ++c) {
        const sim_car *car = &sim_get()->cars[c];
        for (int w = 0; w < SIM_WHEELS; ++w) {
            const sim_wheel *wheel = &car->wheels[w];
            game_skid *skid = &game->skids[c][w];
            bool down = B3_IS_NON_NULL(wheel->joint) && car->wrecked == 0;
            vec3 at = to_vec3(wheel->contact);
            bool slides = down && fabsf(wheel->slip) > 3.2f;
            if (!slides || !skid->sliding) {
                skid->sliding = slides;
                skid->from = at;
                continue;
            }
            float made = vec3_length(vec3_sub(at, skid->from));
            if (made > PIECE) {
                if (made < 2.0f * PIECE) { // or else it jumped
                    add_skid(runtime, game, skid->from, at, to_vec3(wheel->normal));
                    if (w >= 2) {
                        add_puff(runtime, game, "fx_tyre", vec3_add(at, (vec3){0.0f, 0.12f, 0.0f}),
                                 clampf(fabsf(wheel->slip) / 9.0f, 0.6f, 1.3f), 48);
                    }
                }
                skid->from = at;
            }
        }
    }
    for (int i = 0; i < GAME_SKIDS; ++i) {
        uint32_t slot = (uint32_t)(SLOT_SKIDS + i);
        if (game->skid_left[i] == 0) {
            continue;
        }
        int left = --game->skid_left[i];
        if (left == 0) {
            runtime_release_slot(runtime, slot);
        } else if (left < FADE && left % 12 == 0) {
            runtime_set_slot_uniform(runtime, slot, "age", 1.0f - (float)left / (float)FADE);
        }
    }
}

// ── Special moves ──────────────────────────────────────────────────────────

// Between two places, `length` long if it is loose: then it hangs through.
static void draw_rope(runtime_state *runtime, game_state *game, int index, uint8_t kind, vec3 from,
                      vec3 to, float length) {
    uint32_t slot = (uint32_t)(SLOT_ROPES + index);
    vec3 way = vec3_sub(to, from);
    float apart = fmaxf(vec3_length(way), 0.1f);
    quat rotation = facing(way);
    if (game->shown_ropes[index] != kind) {
        game->shown_ropes[index] = kind;
        show(runtime, slot, kind == 1 ? "rope" : "chain", from, rotation);
    } else {
        runtime_set_pose(runtime, slot, from, rotation, false);
    }
    // A shallow bow: its depth from how much longer it is than what it spans.
    float loose = fmaxf(length * length - apart * apart, 0.0f);
    float sag = fminf(sqrtf(0.1875f * loose), fmaxf(0.5f * (from.y + to.y) - 0.1f, 0.0f));
    runtime_set_slot_uniform(runtime, slot, "long", apart);
    runtime_set_slot_uniform(runtime, slot, "sag", sag);
}

static void draw_ball(runtime_state *runtime, game_state *game, int index, b3BodyId ball) {
    uint32_t slot = (uint32_t)(SLOT_BALLS + index);
    bool there = B3_IS_NON_NULL(ball);
    if (there) {
        vec3 at = to_vec3(b3ToVec3(b3Body_GetPosition(ball)));
        quat turned = to_quat(b3Body_GetRotation(ball));
        if (game->shown_balls[index]) {
            runtime_set_pose(runtime, slot, at, turned, false);
        } else {
            show(runtime, slot, "wrecking_ball", at, turned);
        }
    } else if (game->shown_balls[index]) {
        runtime_release_slot(runtime, slot);
    }
    game->shown_balls[index] = there;
}

// How far it is open, 0 .. 1.
static float find_opening(const sim_car *car) {
    if (car->meal >= 0) { // it bites
        return fabsf((float)(car->special_left % CHEW_EVERY) / (float)CHEW_EVERY - 0.5f) + 0.3f;
    }
    return special_is_open(car) ? 1.0f : 0.0f;
}

// What opens on some cars: the lid of a sunroof slides back, a dustcart's jaw drops.
static void draw_lid(runtime_state *runtime, game_state *game, int index) {
    const sim_car shown = get_car(game, index), *car = &shown;
    const car_spec *spec = car_get_spec(car->kind);
    uint32_t slot = (uint32_t)(SLOT_LIDS + index);
    bool roof = spec->special == CAR_SPECIAL_SUNROOF;
    bool there = (roof || spec->special == CAR_SPECIAL_COMPACTOR) && car->wrecked == 0;
    game->lids[index] += clampf(find_opening(car) - game->lids[index], -0.12f, 0.12f);
    float open = game->lids[index];
    // Their closed places: ROOF in tools/art/stretch.py and JAW in mulch.py.
    vec3 on = roof ? (vec3){0.0f, spec->roof + 0.022f, 0.55f - 0.78f * open}
                   : (vec3){0.0f, 0.56f - 0.30f * open, 2.70f + 0.12f * open};
    quat turned = to_quat(car->rotation);
    vec3 at = vec3_add(to_vec3(car->position), quat_rotate(turned, on));
    if (there != game->shown_lids[index]) {
        game->shown_lids[index] = there;
        show(runtime, slot, !there ? nullptr : (roof ? "lid_stretch" : "jaw_mulch"), at, turned);
    } else if (there) {
        runtime_set_pose(runtime, slot, at, turned, false);
    }
}

// The water of car `index`: a wave rises, rolls out and sinks away; a whirlpool turns
// faster and faster until it bursts. No car has both.
static void draw_water(runtime_state *runtime, game_state *game, int index) {
    const sim_car *car = &sim_get()->cars[index];
    uint32_t slot = (uint32_t)(SLOT_WATER + index);
    float reach = special_get_wave(car), age = special_get_pool(car);
    bool there = reach > 0.0f || age > 0.0f;
    if (there != game->shown_water[index]) {
        game->shown_water[index] = there;
        show(runtime, slot, !there ? nullptr : (reach > 0.0f ? "fx_wave" : "fx_pool"),
             to_vec3(car->special_at), quat_identity());
    }
    if (reach > 0.0f) {
        float left = (float)car->special_left / (float)WAVE_TICKS;
        runtime_set_slot_uniform(runtime, slot, "reach", reach);
        runtime_set_slot_uniform(runtime, slot, "high",
                                 fminf((1.0f - left) * 8.0f, 0.6f + 0.5f * left));
        runtime_set_slot_uniform(runtime, slot, "left", fminf(left * 4.0f, 1.0f));
    } else if (there) {
        runtime_set_slot_uniform(runtime, slot, "age", age);
    }
}

static void step_specials(runtime_state *runtime, game_state *game) {
    const sim_match *match = sim_get();
    b3Vec3 ends[SIM_CARS]; // of the ropes
    uint8_t kinds[SIM_CARS] = {0};
    for (int i = 0; i < SIM_SHOTS; ++i) {
        const sim_shot *shot = &match->shots[i];
        if (shot->live && shot->kind == SIM_SHOT_HOOK) {
            kinds[shot->owner] = 1;
            ends[shot->owner] = shot->position;
        }
    }
    for (int c = 0; c < SIM_CARS; ++c) {
        const sim_car *car = &match->cars[c];
        const car_spec *spec = car_get_spec(car->kind);
        draw_ball(runtime, game, c, car->ball);
        draw_water(runtime, game, c);
        draw_lid(runtime, game, c);
        b3Vec3 from = car_muzzle(car);
        if (car->hooked >= 0) {
            kinds[c] = 1;
            ends[c] = car_middle(&match->cars[car->hooked]);
        } else if (B3_IS_NON_NULL(car->rope)) {
            kinds[c] = 2;
            ends[c] = b3ToVec3(b3Body_GetPosition(car->ball));
            b3Vec3 crane = {0.0f, spec->crane > 0.0f ? spec->crane : spec->roof, spec->axle_back};
            from = b3Add(car->position, b3RotateVector(car->rotation, crane));
        }
        if (kinds[c] > 0) {
            draw_rope(runtime, game, c, kinds[c], to_vec3(from), to_vec3(ends[c]),
                      kinds[c] == 2 ? BALL_CHAIN : 0.0f);
        } else if (game->shown_ropes[c] > 0) {
            game->shown_ropes[c] = 0;
            runtime_release_slot(runtime, (uint32_t)(SLOT_ROPES + c));
        }
    }
    for (int i = 0; i < SIM_FLAMES; ++i) {
        const sim_flame *flame = &match->flames[i];
        uint32_t slot = (uint32_t)(SLOT_FLAMES + i);
        bool burns = flame->left > 0;
        vec3 at = vec3_add(to_vec3(flame->position), (vec3){0.0f, 0.08f, 0.0f});
        // Its place in the list may be used again while it still burns: then it has more left.
        uint16_t was = game->shown_flames[i];
        game->shown_flames[i] = flame->left;
        if (burns != (was > 0) || flame->left > was) {
            show(runtime, slot, burns ? "road_fire" : nullptr, at, to_camera(runtime, at));
        } else if (burns) {
            runtime_set_pose(runtime, slot, at, to_camera(runtime, at), false);
            if (flame->left < 60 && every(game, 6)) {
                runtime_set_scale(runtime, slot, 0.2f + 0.8f * (float)flame->left / 60.0f);
            }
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
            if (event->car >= 0 && event->value > 5.0f) {
                add_puff(runtime, game, "fx_spark", to_vec3(event->where),
                         clampf(event->value / 12.0f, 0.8f, 2.2f), 28);
            }
            break;
        case SIM_EVENT_LAND:
            shake = mine ? clampf(event->value / 26.0f, 0.0f, 0.6f) : 0.0f;
            if (event->value > 5.0f) {
                add_puff(runtime, game, "fx_dust", to_vec3(match->cars[event->car].position),
                         clampf(event->value / 10.0f, 0.7f, 1.5f), 55);
            }
            break;
        case SIM_EVENT_SHOT:
            add_tracer(runtime, game, event);
            break;
        case SIM_EVENT_ZAP:
            add_zap(runtime, game, event);
            break;
        case SIM_EVENT_STICK:
            if ((int)event->value == SIM_WEAPON_GUM) {
                add_puff(runtime, game, "fx_gum", to_vec3(event->where),
                         event->other >= 0 ? 1.6f : 0.8f, 32);
            }
            break;
        case SIM_EVENT_BALL:
            add_puff(runtime, game, event->other >= 0 ? "fx_spark" : "fx_dust",
                     to_vec3(event->where), clampf(event->value / 8.0f, 0.5f, 1.5f), 26);
            shake = mine || event->other == game->me ? event->value * 0.012f : 0.0f;
            break;
        case SIM_EVENT_THROWN:
            add_puff(runtime, game, "fx_splash", to_vec3(event->where), 0.8f, 50);
            shake = mine ? 0.9f : 0.0f;
            break;
        case SIM_EVENT_BURST:
            add_puff(runtime, game, "fx_spout", to_vec3(event->where), 1.3f, 75);
            shake = mine ? 0.3f : 0.0f;
            break;
        case SIM_EVENT_SPECIAL:
            if (event->other == CAR_SPECIAL_WIPEOUT) {
                add_puff(runtime, game, "fx_splash", to_vec3(event->where), 1.0f, 60);
                shake = mine ? 0.5f : 0.0f;
            }
            break;
        case SIM_EVENT_WHEEL: {
            static const struct {
                const char *node;
                float size, shake;
            } NEWS[] = {
                [SIM_WHEEL_HURT] = {"fx_spark", 2.2f, 0.0f},
                [SIM_WHEEL_BREAKS] = {"fx_blast", 1.6f, 0.3f},
                [SIM_WHEEL_LANDS] = {"fx_dust", 5.0f, 1.0f},
                [SIM_WHEEL_CRASHES] = {"fx_dust", 6.0f, 1.0f},
                [SIM_WHEEL_SPLASHES] = {"fx_splash", 5.0f, 0.5f},
            };
            add_puff(runtime, game, NEWS[event->other].node, to_vec3(event->where),
                     NEWS[event->other].size, 90);
            float far = b3Distance(event->where, match->cars[game->me].position);
            shake = NEWS[event->other].shake * clampf(1.0f - far / 70.0f, 0.0f, 1.0f);
            break;
        }
        case SIM_EVENT_BOSS: {
            float far = b3Distance(event->where, match->cars[game->me].position);
            float close = clampf(1.0f - far / 60.0f, 0.0f, 1.0f);
            vec3 at = to_vec3(event->where);
            if (event->other == SIM_BOSS_SLAMS) {
                add_puff(runtime, game, "fx_dust", at, 3.6f, 80);
                add_puff(runtime, game, "fx_spark", at, 2.4f, 40);
                shake = close;
            } else if (event->other == SIM_BOSS_HURT) {
                at.y += 3.5f;
                if (match->boss.kind == SIM_BOSS_LIFT) { // glass
                    at = to_vec3(lift_cab(&match->boss));
                    add_puff(runtime, game, "fx_spark", at, 2.6f, 40);
                    add_puff(runtime, game, "fx_scrap", at, 1.4f, 60);
                }
                add_puff(runtime, game, "fx_blast", at, 1.3f, 90);
                shake = close;
            } else if (event->other == SIM_BOSS_FALLS) {
                static const char *const STARS[] = {"fx_stars_1", "fx_stars_2", "fx_stars_3"};
                for (int s = 0; s < 3; ++s) {
                    add_puff(runtime, game, STARS[s],
                             vec3_add(at, (vec3){6.0f * (float)(s - 1), 14.0f, 0.0f}), 1.4f,
                             90 + 25 * s);
                }
                shake = 1.0f;
            }
            break;
        }
        case SIM_EVENT_SWALLOW:
        case SIM_EVENT_CHEW:
            if (event->other < 0) {
                break; // on air: that is only heard
            }
            add_puff(runtime, game, "fx_scrap", to_vec3(event->where), 1.0f, 45);
            shake = mine || event->other == game->me ? 0.45f : 0.0f;
            break;
        case SIM_EVENT_SPIT:
            add_puff(runtime, game, "fx_scrap", to_vec3(event->where), 1.7f, 60);
            add_puff(runtime, game, "fx_dust", to_vec3(event->where), 1.6f, 50);
            shake = mine || event->other == game->me ? 0.8f : 0.0f;
            break;
        case SIM_EVENT_HOOK:
            add_puff(runtime, game, "fx_spark", to_vec3(event->where), 1.3f, 24);
            break;
        case SIM_EVENT_SNAP:
            add_puff(runtime, game, "fx_gum", to_vec3(match->cars[event->car].position), 2.0f, 40);
            break;
        case SIM_EVENT_EXPLODE: {
            if (event->other == SIM_BY_SKYROCKET || event->other == SIM_BY_ROOF) {
                static const char *const STARS[] = {"fx_stars_1", "fx_stars_2", "fx_stars_3"};
                add_puff(runtime, game, STARS[(event->tick / 7) % 3], to_vec3(event->where),
                         event->other == SIM_BY_ROOF ? 0.6f : 1.0f, 75);
            }
            add_puff(runtime, game, "fx_blast", to_vec3(event->where),
                     clampf(event->value / 5.0f, 0.55f, 1.4f), 90);
            float far = b3Distance(event->where, match->cars[game->me].position);
            shake = clampf(1.0f - far / 35.0f, 0.0f, 1.0f);
            break;
        }
        case SIM_EVENT_WRECK:
            if ((int)event->value != SIM_BY_FALL || arena_get_spec(match->arena)->dry) {
                add_puff(runtime, game, "fx_blast", to_vec3(event->where), 1.7f, 120);
            } else {
                vec3 in = {event->where.x, water(), event->where.z};
                bool mud = match->arena == ARENA_GLADEPORT;
                add_puff(runtime, game, mud ? "fx_mud" : "fx_splash", in, 1.5f, 80);
                storm_feed(game, event->car);
            }
            if (mine) {
                game->killer = event->other;
                shake = 1.0f;
            }
            break;
        case SIM_EVENT_PARRY:
            add_puff(runtime, game, "fx_spark", to_vec3(match->cars[event->car].position),
                     event->value > 0.0f ? 3.0f : 1.6f, 20);
            break;
        case SIM_EVENT_BOLT: {
            add_bolt(runtime, game, event->where, 36.0f);
            storm_flash(game);
            add_puff(runtime, game, "fx_blast", to_vec3(event->where), 1.2f, 40);
            float far = b3Distance(event->where, match->cars[game->me].position);
            shake = clampf(1.0f - far / 60.0f, 0.1f, 1.0f);
            break;
        }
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
        bool patch = shot->stuck && shot->kind == SIM_WEAPON_GUM;
        uint8_t shows = shot->live ? (uint8_t)(shot->kind + 1 + (patch ? SIM_SHOT_KINDS : 0)) : 0;
        vec3 position = to_vec3(shot->position);
        quat rotation = facing(to_vec3(shot->velocity));
        if (shot->stuck) {
            // Its top points away from what it is stuck to.
            b3Vec3 up = shot->normal;
            if (shot->on >= 0) {
                const sim_car *car = &sim_get()->cars[shot->on];
                up = b3Normalize(b3Sub(shot->position, car->position));
            }
            rotation = to_quat(b3ComputeQuatBetweenUnitVectors(b3Vec3_axisY, up));
        }
        // A place that is used again at once must not glide from the old shot.
        if (shows != game->shown_shots[i] || (shows != 0 && shot->age <= 1 && !shot->stuck)) {
            game->shown_shots[i] = shows;
            game->shown_lit[i] = false;
            const char *node = patch ? "gum_patch" : SHOT_NODES[shot->kind];
            show(runtime, slot, shows != 0 ? node : nullptr, position, rotation);
        } else if (shows != 0) {
            runtime_set_pose(runtime, slot, position, rotation, false);
        }
        if (shows != 0 && shot->kind == SIM_WEAPON_REMOTE && shot->stuck) {
            // Blinks, and faster towards the end.
            int beat = shot->age > REMOTE_LASTS - 180 ? 10 : 30;
            bool lit = shot->age % beat < beat / 2;
            if (lit != game->shown_lit[i]) {
                game->shown_lit[i] = lit;
                runtime_set_slot_uniform(runtime, slot, "strength", lit ? 14.0f : 0.6f);
            }
        }
        bool burns = shot->kind == SIM_WEAPON_ROCKET || shot->kind == SIM_WEAPON_SEEKER ||
                     shot->kind == SIM_WEAPON_SKYROCKET || shot->kind == SIM_SHOT_PIP ||
                     shot->kind == SIM_SHOT_STAR;
        if (shows != 0 && burns && every(game, shot->kind == SIM_WEAPON_SKYROCKET ? 6 : 3)) {
            vec3 back = vec3_scale(vec3_normalize(to_vec3(shot->velocity)), -0.6f);
            add_puff(runtime, game, "fx_trail", vec3_add(position, back), 1.0f, 42);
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
    int leader = game_leader(game);
    vec3 above = to_vec3(match->cars[leader >= 0 ? leader : 0].position);
    above.y += car_get_spec(match->cars[leader >= 0 ? leader : 0].kind)->roof + 0.66f;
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
        bool gummed = car->wrecked == 0 && car->gummed > 0;
        vec3 under = to_vec3(car->position);
        if (gummed != game->shown_gummed[c]) {
            game->shown_gummed[c] = gummed;
            show(runtime, (uint32_t)(SLOT_GUMMED + c), gummed ? "gum_on_wheels" : nullptr, under,
                 to_quat(car->rotation));
            if (gummed) {
                // Made for the Marlin's wheels.
                const car_spec *spec = car_get_spec(car->kind);
                float apart = (spec->axle_front - spec->axle_back) / 2.85f;
                runtime_set_scale(runtime, (uint32_t)(SLOT_GUMMED + c),
                                  0.5f * (apart + spec->track / 0.86f));
            }
        } else if (gummed) {
            runtime_set_pose(runtime, (uint32_t)(SLOT_GUMMED + c), under, to_quat(car->rotation),
                             false);
        }
        // Blinks when it is about to end.
        bool on =
            car->wrecked == 0 && car->shield > 0 && (car->shield > 45 || car->shield % 10 < 6);
        if (on != game->shown_shields[c]) {
            game->shown_shields[c] = on;
            show(runtime, slot, on ? "fx_shield" : nullptr, middle, to_quat(car->rotation));
            if (on) {
                // Made for the Marlin: as long as the car, and high enough.
                const car_spec *spec = car_get_spec(car->kind);
                runtime_set_scale(runtime, slot,
                                  fmaxf(spec->half_length / 2.35f, (spec->roof + 0.3f) / 2.05f));
            }
        } else if (on) {
            runtime_set_pose(runtime, slot, middle, to_quat(car->rotation), false);
        }
        if (on) {
            // Flares up, then lets one see the car.
            float flare = game->shield_flare[c];
            runtime_set_slot_uniform(runtime, slot, "strength", 0.65f + 1.6f * flare);
            game->shield_flare[c] = flare * 0.93f;
        } else if (car->shield == 0) {
            game->shield_flare[c] = 1.0f;
        }
    }
}

// Smoke from a car that is nearly done, fire on a wreck, flames from the turbo.
static void step_burns(runtime_state *runtime, game_state *game) {
    enum { NOTHING, SMOKE, FIRE };
    for (int c = 0; c < SIM_CARS; ++c) {
        const sim_car *car = &sim_get()->cars[c];
        const car_spec *spec = car_get_spec(car->kind);
        float whole = spec->health;
        uint8_t burns = NOTHING;
        if (car->position.y < water() + 2.0f && !arena_get_spec(sim_get()->arena)->dry) {
            burns = NOTHING; // the water puts it out
        } else if (car->wrecked > 0) {
            burns = FIRE;
        } else if (car->health < 0.35f * whole) {
            burns = SMOKE;
        }
        b3Vec3 from = burns == FIRE ? (b3Vec3){0.0f, spec->waist - 0.12f, 0.4f}
                                    : (b3Vec3){0.0f, spec->nose + 0.03f, 0.64f * spec->half_length};
        vec3 at = to_vec3(b3Add(car->position, b3RotateVector(car->rotation, from)));
        quat rotation = to_camera(runtime, at);
        uint32_t slot = (uint32_t)(SLOT_BURNS + c);
        if (burns != game->shown_burns[c]) {
            game->shown_burns[c] = burns;
            const char *node = burns == FIRE ? "fx_fire" : "fx_smoke";
            show(runtime, slot, burns == NOTHING ? nullptr : node, at, rotation);
        } else if (burns != NOTHING) {
            runtime_set_pose(runtime, slot, at, rotation, false);
        }

        slot = (uint32_t)(SLOT_TURBOS + c);
        bool boosts = (car->boosting || special_burns(car)) && car->wrecked == 0;
        vec3 position = to_vec3(car->position);
        rotation = to_quat(car->rotation);
        if (boosts != game->shown_turbos[c]) {
            game->shown_turbos[c] = boosts;
            show(runtime, slot, boosts ? TURBO_NODES[car->kind] : nullptr, position, rotation);
        } else if (boosts) {
            runtime_set_pose(runtime, slot, position, rotation, false);
        }
    }
}

// Parts come off a car that got worse, once each time. After a wrong guess its health can
// go up and down again in a few ticks, so a change only counts when it is final. Only a
// wreck doesn't wait: its parts fly with the explosion.
static void shed(runtime_state *runtime, game_state *game, int index, game_body now,
                 uint32_t settled) {
    if (now == game->shed[index]) {
        game->shed_waits[index] = 0;
        return;
    }
    if (game->shed_waits[index] == 0) {
        game->shed_waits[index] = sim_get()->tick;
    }
    if (now != GAME_BODY_WRECK && game->shed_waits[index] > settled) {
        return;
    }
    if (now > game->shed[index] && sim_get()->cars[index].position.y > water()) {
        bits_burst(runtime, game, index, now == GAME_BODY_WRECK ? 6 : 2);
    }
    game->shed[index] = (uint8_t)now;
    game->shed_waits[index] = 0;
}

void view_step(runtime_state *runtime, game_state *game, const sim_events *events, uint32_t settled,
               float dt) {
    const sim_match *match = sim_get();
    game->steps += 1;
    bool cut = game->screen == GAME_SCREEN_GARAGE && game->garage.cut;
    bool jumped[SIM_CARS] = {cut, cut, cut, cut};
    read_events(runtime, game, events, jumped);
    for (int c = 0; c < SIM_CARS; ++c) {
        const sim_car shown = get_car(game, c), *car = &shown;
        game_body now = body_of(car);
        shed(runtime, game, c, now, settled);
        if (now != game->shown_bodies[c]) {
            show_car(runtime, game, c);
        }
        runtime_set_pose(runtime, (uint32_t)(SLOT_CARS + c), to_vec3(car->position),
                         to_quat(car->rotation), jumped[c]);
        if (now != GAME_BODY_WRECK) {
            runtime_set_pose(runtime, (uint32_t)(SLOT_FITTINGS + c), to_vec3(car->position),
                             to_quat(car->rotation), jumped[c]);
        }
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
    step_skids(runtime, game);
    step_specials(runtime, game);
    step_burns(runtime, game);
    step_lightning(runtime, game);
    step_effects(runtime, game);
    bits_step(runtime, game);
    step_scenery(runtime, game, false);
}
