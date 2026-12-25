// sim.c — the match, one tick at a time. See sim.h.

#include "sim/sim.h"

#include <string.h>

#include "sim/block.h"
#include "sim/boss.h"
#include "sim/bots.h"
#include "sim/crane.h"
#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/nav.h"
#include "sim/special.h"
#include "sim/storm.h"
#include "sim/tram.h"
#include "sim/tuning.h"
#include "sim/wheel.h"

// Lives in the block, so it is saved and restored with the physics. The block
// never moves, so neither does this.
static sim_match *match;

const sim_match *sim_get(void) {
    return match;
}

// ── Starting ───────────────────────────────────────────────────────────────

static void create_prop(sim_match *m, const arena_prop *from) {
    const arena_prop_spec *spec = arena_get_prop_spec(from->kind);
    int index = m->prop_count++;
    sim_prop *prop = &m->props[index];
    prop->kind = from->kind;

    b3BodyDef def = b3DefaultBodyDef();
    def.type = b3_dynamicBody;
    def.position =
        (b3Pos){from->place.position[0], from->place.position[1], from->place.position[2]};
    def.rotation = arena_yaw(from->place.yaw);
    def.angularDamping = 0.3f;
    def.sleepThreshold = 0.15f;
    def.userData = (void *)(uintptr_t)(SIM_TAG_PROP + index);
    prop->body = b3CreateBody(m->world, &def);

    b3ShapeDef shape = b3DefaultShapeDef();
    shape.density = spec->density;
    shape.filter.categoryBits = SIM_CATEGORY_PROP;
    shape.baseMaterial.friction = spec->friction;
    shape.baseMaterial.restitution = spec->bounce;
    shape.enableHitEvents = true;
    if (spec->shape == 2) {
        shape.baseMaterial.rollingResistance = 0.02f;
        b3Sphere ball = {{0.0f, 0.0f, 0.0f}, spec->half[0]};
        b3CreateSphereShape(prop->body, &shape, &ball);
    } else if (spec->shape == 1) {
        b3HullData *hull =
            b3CreateCylinder(2.0f * spec->half[1], spec->half[0], -spec->half[1], 10);
        b3CreateHullShape(prop->body, &shape, hull);
        b3DestroyHull(hull);
    } else {
        b3BoxHull box = b3MakeBoxHull(spec->half[0], spec->half[1], spec->half[2]);
        b3CreateHullShape(prop->body, &shape, &box.base);
    }
}

void sim_start(const sim_setup *setup) {
    block_reset();
    match = block_alloc(sizeof *match);
    match->arena = setup->arena;
    match->random = setup->seed != 0 ? setup->seed : 1u; // 0 would stay 0

    b3WorldDef def = b3DefaultWorldDef();
    def.gravity = (b3Vec3){0.0f, -SIM_GRAVITY, 0.0f};
    def.hitEventThreshold = 1.0f;
    def.workerCount = 1; // one thread, so the order of everything is fixed
    match->world = b3CreateWorld(&def);

    const arena_spec *arena = arena_get_spec(setup->arena);
    arena_build(match->world, arena);
    for (int i = 0; i < arena->prop_count && i < SIM_PROPS; ++i) {
        create_prop(match, &arena->props[i]);
    }
    for (int i = 0; i < SIM_CARS; ++i) {
        car_create(match, i, setup->cars[i],
                   setup->places != nullptr ? &setup->places[i]
                                            : &arena->starts[i % arena->start_count]);
        match->cars[i].bot.skill = setup->bots[i];
    }
    boss_start(match, setup->boss);
    tram_start(match);
    match->crane_rests = setup->ready;
    crane_start(match);
    match->length = setup->length;
    match->phase = setup->length > 0 ? SIM_PHASE_COUNTDOWN : SIM_PHASE_FREE;
    match->clock = setup->length > 0 ? COUNTDOWN : 0;
    nav_build(match);
    fight_start(match);
    for (int i = 0; setup->ready && i < SIM_CARS; ++i) {
        match->cars[i].special = 1.0f;
    }
    wheel_start(match);
    bots_start(match);
}

// ── The step ───────────────────────────────────────────────────────────────

static int tag_of(b3ShapeId shape) {
    return b3Shape_IsValid(shape) ? (int)(uintptr_t)b3Body_GetUserData(b3Shape_GetBody(shape)) : 0;
}

static bool is_car(int tag) {
    return tag >= SIM_TAG_CAR && tag < SIM_TAG_CAR + SIM_CARS;
}

static bool is_ball(int tag) {
    return tag >= SIM_TAG_BALL && tag < SIM_TAG_BALL + SIM_CARS;
}

static void read_hits(sim_events *events) {
    b3ContactEvents contacts = b3World_GetContactEvents(match->world);
    for (int i = 0; i < contacts.hitCount; ++i) {
        const b3ContactHitEvent *hit = &contacts.hitEvents[i];
        int a = tag_of(hit->shapeIdA);
        int b = tag_of(hit->shapeIdB);
        b3Vec3 normal = hit->normal;
        if (is_ball(a) || is_ball(b)) {
            // The clang counts for its owner; `normal` is where the ball was going.
            int ball = is_ball(a) ? a : b, other = is_ball(a) ? b : a;
            const sim_car *owner = &match->cars[ball - SIM_TAG_BALL];
            sim_emit(match, events,
                     (sim_event){
                         .type = SIM_EVENT_BALL,
                         .car = (int8_t)(ball - SIM_TAG_BALL),
                         .other = (int16_t)(is_car(other) ? other - SIM_TAG_CAR : -1),
                         .value = hit->approachSpeed,
                         .where = b3ToVec3(hit->point),
                         .normal = b3Normalize(b3Body_GetLinearVelocity(owner->ball)),
                     });
            continue;
        }
        if (!is_car(a)) { // the car first, if there is one
            int swap = a;
            a = b;
            b = swap;
            normal = b3Neg(normal);
        }
        sim_event event = {
            .type = SIM_EVENT_HIT,
            .car = -1,
            .other = -1,
            .value = hit->approachSpeed,
            .where = b3ToVec3(hit->point),
            .normal = normal,
        };
        if (is_car(a)) {
            event.car = (int8_t)(a - SIM_TAG_CAR);
            event.other = (int16_t)(b == 0 ? -1 : b);
        } else {
            event.type = SIM_EVENT_PROP;
            event.other = (int16_t)((a >= SIM_TAG_PROP ? a : b) - SIM_TAG_PROP);
        }
        sim_emit(match, events, event);
    }
}

// A wreck, or a car that can't get away from where it is, comes back at the starting
// place furthest from the others. Only the wreck is as good as new: being stuck
// must not be a way to get repaired.
static void bring_back(int index, bool wreck, sim_events *events) {
    const arena_spec *arena = arena_get_spec(match->arena);
    int best = 0;
    float best_room = -1.0f;
    for (int s = 0; s < arena->start_count; ++s) {
        const float *p = arena->starts[s].position;
        float room = 1e9f;
        for (int c = 0; c < SIM_CARS; ++c) {
            if (c != index) {
                room = b3MinFloat(
                    room, b3DistanceSquared(match->cars[c].position, (b3Vec3){p[0], p[1], p[2]}));
            }
        }
        b3Vec3 away;
        if (wheel_comes_by(match, (b3Vec3){p[0], p[1], p[2]}, 3.0f, &away)) {
            room = 0.0f; // not in front of the Ferris wheel
        }
        if (boss_comes_by(match, (b3Vec3){p[0], p[1], p[2]}, &away)) {
            room = 0.0f;
        }
        if (room > best_room) {
            best_room = room;
            best = s;
        }
    }
    const arena_place *start = &arena->starts[best];
    b3Vec3 at = {start->position[0], start->position[1] + 0.05f, start->position[2]};
    sim_car *car = &match->cars[index];
    special_drop(match, index, events);
    crane_let_go(match, index, events);
    car_place(car, at, arena_yaw(start->yaw));
    if (wreck) {
        car->health = car_get_spec(car->kind)->health;
        car->shield = BACK_SHIELD;
        car->last_by = -1;
        for (int c = 0; c < SIM_CARS; ++c) {
            car->damage_by[c] = 0.0f;
        }
    }
    sim_emit(match, events,
             (sim_event){.type = SIM_EVENT_PLACED, .car = (int8_t)index, .other = -1, .where = at});
}

// Loose things that fell off come back where they were, when nobody is there.
static void bring_props_back(void) {
    const arena_spec *arena = arena_get_spec(match->arena);
    for (int i = 0; i < match->prop_count; ++i) {
        sim_prop *prop = &match->props[i];
        if (prop->gone == 0) {
            if (b3Body_GetPosition(prop->body).y < arena->fall) {
                prop->gone = PROP_BACK;
                b3Body_Disable(prop->body);
            }
            continue;
        }
        if (prop->gone > 1) {
            prop->gone -= 1;
            continue;
        }
        const arena_place *home = &arena->props[i].place;
        b3Vec3 at = {home->position[0], home->position[1], home->position[2]};
        bool clear = true;
        for (int c = 0; c < SIM_CARS; ++c) {
            clear = clear && b3DistanceSquared(match->cars[c].position, at) > 144.0f;
        }
        if (clear) {
            prop->gone = 0;
            b3Body_SetTransform(prop->body, b3ToPos(at), arena_yaw(home->yaw));
            b3Body_SetLinearVelocity(prop->body, b3Vec3_zero);
            b3Body_SetAngularVelocity(prop->body, b3Vec3_zero);
            b3Body_Enable(prop->body);
        }
    }
}

static void run_clock(sim_events *events) {
    if (match->phase == SIM_PHASE_FREE || match->phase == SIM_PHASE_OVER) {
        return;
    }
    match->clock -= 1;
    if (match->clock > 0) {
        return;
    }
    bool starts = match->phase == SIM_PHASE_COUNTDOWN;
    match->phase = starts ? SIM_PHASE_PLAY : SIM_PHASE_OVER;
    match->clock = starts ? match->length : 0;
    sim_emit(
        match, events,
        (sim_event){.type = SIM_EVENT_PHASE, .car = -1, .other = -1, .value = (float)match->phase});
}

int sim_leader(const sim_match *m) {
    int best = -1;
    int32_t most = 0;
    for (int i = 0; i < SIM_CARS; ++i) {
        if (m->cars[i].score > most) {
            most = m->cars[i].score;
            best = i;
        } else if (m->cars[i].score == most) {
            best = -1;
        }
    }
    return best;
}

void sim_step(const sim_input inputs[SIM_CARS], sim_events *events) {
    if (events != nullptr) {
        events->count = 0;
    }
    match->tick += 1;
    run_clock(events);
    bool still = match->phase == SIM_PHASE_COUNTDOWN || match->phase == SIM_PHASE_OVER;
    // Everyone decides before anyone acts, so that no seat is first.
    sim_input does[SIM_CARS] = {0};
    b3Vec3 before[SIM_CARS];
    for (int i = 0; i < SIM_CARS; ++i) {
        before[i] = match->cars[i].velocity;
        if (!still && !sim_is_out(&match->cars[i])) {
            does[i] = match->cars[i].bot.skill > 0 ? bots_drive(match, i) : inputs[i];
        }
    }
    for (int i = 0; i < SIM_CARS; ++i) {
        fight_act(match, i, &does[i], events);
        car_drive(match, i, &does[i], events);
    }
    tram_move(match, events);
    boss_move(match, events);
    crane_move(match, events);
    storm_blow(match, events);
    b3World_Step(match->world, SIM_DT, SIM_SUB_STEPS);
    sim_events hits = {0};
    read_hits(&hits);
    for (int i = 0; i < hits.count; ++i) {
        sim_emit(match, events, hits.list[i]);
    }
    float fall = arena_get_spec(match->arena)->fall;
    for (int i = 0; i < SIM_CARS; ++i) {
        car_read(&match->cars[i]);
    }
    fight_rams(match, before, &hits, events);
    fight_near_misses(match, events);
    tram_hit(match, events);
    boss_hit(match, events);
    fight_move(match, events);
    wheel_move(match, events);
    storm_strike(match, events);
    for (int i = 0; i < SIM_CARS; ++i) {
        sim_car *car = &match->cars[i];
        if (!sim_is_out(car) && car->position.y < fall) {
            fight_wreck(match, i, -1, SIM_BY_FALL, events);
        }
        // Nobody loses points for being stuck.
        if (!sim_is_out(car) && !crane_holds(match, i) && car_is_stranded(car)) {
            bring_back(i, false, events);
        } else if (car->wrecked > 0 && --car->wrecked == 0) {
            bring_back(i, true, events);
        }
    }
    bring_props_back();
}

// ── Looking ────────────────────────────────────────────────────────────────

bool sim_look(b3Vec3 from, b3Vec3 along, float *fraction, b3Vec3 *normal) {
    b3QueryFilter filter = b3DefaultQueryFilter();
    filter.maskBits = SIM_CATEGORY_WORLD;
    b3RayResult ray = b3World_CastRayClosest(match->world, b3ToPos(from), along, filter);
    if (ray.hit) {
        *fraction = ray.fraction;
        *normal = ray.normal;
    }
    return ray.hit;
}

b3Profile sim_profile(void) {
    return b3World_GetProfile(match->world);
}

// ── Saving ─────────────────────────────────────────────────────────────────

size_t sim_save_size(void) {
    return block_save_size();
}

size_t sim_save(void *to, size_t capacity) {
    return block_save(to, capacity);
}

void sim_restore(const void *from) {
    block_restore(from);
}

// ── The hash (FNV-1a) ──────────────────────────────────────────────────────

static void mix(uint64_t *hash, const void *data, size_t size) {
    const unsigned char *bytes = data;
    for (size_t i = 0; i < size; ++i) {
        *hash = (*hash ^ bytes[i]) * 1099511628211ull;
    }
}

static void mix_body(uint64_t *hash, b3BodyId body) {
    struct {
        b3Pos p;
        b3Quat q;
        b3Vec3 v, w;
    } state = {b3Body_GetPosition(body), b3Body_GetRotation(body), b3Body_GetLinearVelocity(body),
               b3Body_GetAngularVelocity(body)};
    mix(hash, &state, sizeof state);
}

uint64_t sim_hash(void) {
    uint64_t hash = 14695981039346656037ull;
    mix(&hash, &match->tick, sizeof match->tick);
    mix(&hash, &match->random, sizeof match->random);
    for (int i = 0; i < SIM_CARS; ++i) {
        const sim_car *car = &match->cars[i];
        mix_body(&hash, car->body);
        float rules[] = {car->steer, car->drive, car->turbo, car->grip_back};
        mix(&hash, rules, sizeof rules);
        uint16_t counts[] = {car->hop_wait, car->air_ticks,     car->down_ticks,
                             car->righting, car->tried_forward, car->tried_back};
        mix(&hash, counts, sizeof counts);
        float fight[] = {car->health, car->heat, car->bot.wander, car->bot.aim.x, car->bot.aim.z};
        mix(&hash, fight, sizeof fight);
        int32_t tally[] = {car->score,      car->wrecked,  car->shield, car->parry,
                           car->parry_wait, car->weapon,   car->gummed, car->held_ticks,
                           car->drifting,   car->boosting, car->chain,  car->bot.rival,
                           car->bot.pickup};
        mix(&hash, tally, sizeof tally);
        mix(&hash, car->ammo, sizeof car->ammo);
        float special[] = {car->special, car->rope_length, (float)car->special_left,
                           (float)car->hooked};
        mix(&hash, special, sizeof special);
        if (B3_IS_NON_NULL(car->ball)) {
            mix_body(&hash, car->ball);
        }
        if (car->special_met != 0) {
            float wave[] = {car->special_at.x, car->special_at.y, car->special_at.z,
                            (float)car->special_met};
            mix(&hash, wave, sizeof wave);
        }
    }
    for (int i = 0; i < SIM_SHOTS; ++i) {
        const sim_shot *shot = &match->shots[i];
        if (shot->live) {
            float state[] = {shot->position.x, shot->position.y, shot->position.z, shot->velocity.x,
                             shot->velocity.y, shot->velocity.z, shot->damage};
            mix(&hash, state, sizeof state);
        }
    }
    for (int i = 0; i < SIM_FLAMES; ++i) {
        const sim_flame *flame = &match->flames[i];
        float state[] = {flame->position.x, flame->position.z, (float)flame->left};
        mix(&hash, state, sizeof state);
    }
    for (int i = 0; i < match->pickup_count; ++i) {
        uint16_t state[] = {match->pickups[i].kind, match->pickups[i].wait};
        mix(&hash, state, sizeof state);
    }
    uint32_t clock[] = {match->phase, match->clock, match->jackpot, match->jackpot_reels,
                        match->jackpot_left};
    mix(&hash, clock, sizeof clock);
    const sim_big_wheel *wheel = &match->wheel;
    float rolls[] = {(float)wheel->state, wheel->health, wheel->way, wheel->height};
    mix(&hash, rolls, sizeof rolls);
    for (int i = 0; i < match->prop_count; ++i) {
        mix_body(&hash, match->props[i].body);
    }
    if (B3_IS_NON_NULL(match->tram)) {
        mix_body(&hash, match->tram);
    }
    const sim_boss *boss = &match->boss;
    if (boss->kind != SIM_BOSS_NONE) {
        float after[] = {boss->at.x,         boss->at.y,         boss->at.z,
                         boss->to.x,         boss->to.z,         boss->way,
                         boss->fast,         (float)boss->state, (float)boss->hit,
                         (float)boss->holds, (float)boss->ticks, (float)boss->near,
                         (float)boss->rammed};
        mix(&hash, after, sizeof after);
    }
    if (boss->kind == SIM_BOSS_LIFT) {
        float after[] = {boss->to.y,         boss->from.x, boss->from.y,     boss->from.z,
                         (float)boss->whole, boss->harm,   (float)boss->shut};
        mix(&hash, after, sizeof after);
    }
    if (B3_IS_NON_NULL(match->magnet)) {
        mix_body(&hash, match->magnet);
        mix(&hash, &match->crane_mark, sizeof match->crane_mark);
        for (int i = 0; i < SIM_HELD; ++i) {
            float held[] = {(float)match->held[i].tag, match->held[i].rope};
            mix(&hash, held, sizeof held);
        }
    }
    if (arena_get_spec(match->arena)->storm.every > 0) {
        mix(&hash, &match->bolt, sizeof match->bolt);
    }
    return hash;
}
