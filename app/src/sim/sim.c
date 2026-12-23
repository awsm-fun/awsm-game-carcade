// sim.c — the match, one tick at a time. See sim.h.

#include "sim/sim.h"

#include <string.h>

#include "sim/block.h"
#include "sim/drive.h"
#include "sim/tuning.h"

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
        car_create(match, i, setup->cars[i], &arena->starts[i % arena->start_count]);
    }
}

// ── The step ───────────────────────────────────────────────────────────────

static int tag_of(b3ShapeId shape) {
    return b3Shape_IsValid(shape) ? (int)(uintptr_t)b3Body_GetUserData(b3Shape_GetBody(shape)) : 0;
}

static bool is_car(int tag) {
    return tag >= SIM_TAG_CAR && tag < SIM_TAG_CAR + SIM_CARS;
}

static void read_hits(sim_events *events) {
    b3ContactEvents contacts = b3World_GetContactEvents(match->world);
    for (int i = 0; i < contacts.hitCount; ++i) {
        const b3ContactHitEvent *hit = &contacts.hitEvents[i];
        int a = tag_of(hit->shapeIdA);
        int b = tag_of(hit->shapeIdB);
        b3Vec3 normal = hit->normal;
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

// A car that fell off, or can't get away from where it is, comes back at the starting place
// furthest from the others.
static void bring_back(int index, sim_events *events) {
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
        if (room > best_room) {
            best_room = room;
            best = s;
        }
    }
    const arena_place *start = &arena->starts[best];
    b3Vec3 at = {start->position[0], start->position[1] + 0.05f, start->position[2]};
    car_place(&match->cars[index], at, arena_yaw(start->yaw));
    sim_emit(match, events,
             (sim_event){.type = SIM_EVENT_PLACED, .car = (int8_t)index, .other = -1, .where = at});
}

void sim_step(const sim_input inputs[SIM_CARS], sim_events *events) {
    if (events != nullptr) {
        events->count = 0;
    }
    match->tick += 1;
    for (int i = 0; i < SIM_CARS; ++i) {
        car_drive(match, i, &inputs[i], events);
    }
    b3World_Step(match->world, SIM_DT, SIM_SUB_STEPS);
    read_hits(events);
    float fall = arena_get_spec(match->arena)->fall;
    for (int i = 0; i < SIM_CARS; ++i) {
        car_read(&match->cars[i]);
        bool stranded = car_is_stranded(&match->cars[i]);
        if (stranded || match->cars[i].position.y < fall) {
            bring_back(i, events);
        }
    }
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
        uint16_t counts[] = {car->hop_wait,      car->air_ticks,  car->down_ticks, car->righting,
                             car->tried_forward, car->tried_back, car->tried_hung};
        mix(&hash, counts, sizeof counts);
    }
    for (int i = 0; i < match->prop_count; ++i) {
        mix_body(&hash, match->props[i].body);
    }
    return hash;
}
