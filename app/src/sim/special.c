// special.c — see special.h. The rope and the chain are real: joints that only
// hold when they are tight, so whoever is at the other end pulls back.

#include "sim/special.h"

#include "sim/claw.h"
#include "sim/crane.h"
#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/tuning.h"

// Where the chain hangs: on the crane, or on the roof.
static b3Vec3 hook_place(const car_spec *spec) {
    float height = spec->crane > 0.0f ? spec->crane : spec->roof;
    return (b3Vec3){0.0f, height, spec->axle_back};
}

static void say(sim_match *m, sim_event_type type, int index, int other, b3Vec3 at,
                sim_events *events) {
    sim_emit(m, events,
             (sim_event){.type = (uint8_t)type,
                         .car = (int8_t)index,
                         .other = (int16_t)other,
                         .where = at,
                         .normal = car_nose(&m->cars[index])});
}

static b3JointId tie(sim_match *m, b3BodyId from, b3Vec3 at, b3BodyId to, b3Vec3 there,
                     float length) {
    b3DistanceJointDef def = b3DefaultDistanceJointDef();
    def.base.bodyIdA = from;
    def.base.bodyIdB = to;
    def.base.localFrameA.p = at;
    def.base.localFrameB.p = there;
    def.base.collideConnected = true;
    def.length = length;
    // A spring without force: only the greatest length holds.
    def.enableSpring = true;
    def.hertz = 0.0f;
    def.enableLimit = true;
    def.minLength = 0.0f;
    def.maxLength = length;
    return b3CreateDistanceJoint(m->world, &def);
}

static void cut_rope(sim_match *m, int index, sim_events *events) {
    sim_car *car = &m->cars[index];
    if (B3_IS_NULL(car->rope)) {
        return;
    }
    b3DestroyJoint(car->rope, true);
    car->rope = b3_nullJointId;
    car->hooked = -1;
    say(m, SIM_EVENT_LOOSE, index, -1, car_middle(car), events);
}

static void let_go(sim_match *m, int index);

void special_drop(sim_match *m, int index, sim_events *events) {
    let_go(m, index);
    for (int i = 0; i < SIM_CARS; ++i) {
        if (i == index || m->cars[i].hooked == index) {
            cut_rope(m, i, events);
            m->cars[i].special_left = 0;
        }
    }
    sim_car *car = &m->cars[index];
    if (B3_IS_NON_NULL(car->ball)) {
        b3DestroyBody(car->ball);
        car->ball = b3_nullBodyId;
    }
}

// ── The harpoon ────────────────────────────────────────────────────────────

static void shoot_hook(sim_match *m, int index) {
    b3Vec3 way;
    fight_aim(m, index, HOOK_RANGE, HOOK_CONE, &way);
    sim_shot *shot = fight_new_shot(m, index, SIM_SHOT_HOOK);
    if (shot != nullptr) {
        shot->velocity = b3MulSV(HOOK_SPEED, way);
        shot->damage = HOOK_DAMAGE;
    }
}

void special_hook(sim_match *m, int index, int on, b3Vec3 at, sim_events *events) {
    sim_car *car = &m->cars[index];
    if (on >= 0 && car->wrecked == 0) {
        fight_hurt(m, on, index, HOOK_DAMAGE, SIM_BY_HOOK, events);
    }
    bool holds = on >= 0 && on != index && car->wrecked == 0 && !sim_is_out(&m->cars[on]) &&
                 m->cars[on].shield == 0;
    say(m, SIM_EVENT_HOOK, index, holds ? on : -1, at, events);
    if (!holds) {
        // Not to someone who only parried it: it didn't cost them anything.
        if (car_get_spec(car->kind)->special == CAR_SPECIAL_HARPOON) {
            car->special = b3MaxFloat(car->special, HOOK_BACK);
        }
        return;
    }
    sim_car *other = &m->cars[on];
    // Whoever parried the hook may have a rope or a ball already.
    special_drop(m, index, events);
    const car_spec *mine = car_get_spec(car->kind), *theirs = car_get_spec(other->kind);
    car->rope_length = b3MaxFloat(b3Distance(car->position, other->position), ROPE_SHORT);
    car->rope = tie(m, car->body, (b3Vec3){0.0f, mine->centre_height, 0.0f}, other->body,
                    (b3Vec3){0.0f, theirs->centre_height, 0.0f}, car->rope_length);
    car->hooked = (int8_t)on;
    car->rope_hidden = 0;
    car->special_left = ROPE_LASTS;
}

static void reel_in(sim_match *m, int index, sim_events *events) {
    sim_car *car = &m->cars[index];
    sim_car *other = &m->cars[car->hooked];
    float fraction;
    b3Vec3 normal, from = car_middle(car);
    bool hidden = sim_look(from, b3Sub(car_middle(other), from), &fraction, &normal);
    car->rope_hidden = hidden ? car->rope_hidden + 1 : 0;
    car->special_left -= car->special_left > 0 ? 1 : 0;
    if (car->special_left == 0 || car->rope_hidden > ROPE_HIDDEN) {
        car->special_left = 0;
        cut_rope(m, index, events);
        return;
    }
    // What the rope does to them is the work of whoever holds it.
    other->last_by = (int8_t)index;
    other->last_tick = m->tick;
    float now = b3Distance(car->position, other->position);
    car->rope_length =
        b3MaxFloat(b3MinFloat(car->rope_length, now + 1.0f) - ROPE_REEL * SIM_DT, ROPE_SHORT);
    // Never much shorter than the way between them: behind a column, it would pull harder
    // and harder until one of them shoots out.
    car->rope_length = b3MaxFloat(car->rope_length, now - ROPE_TIGHT);
    b3DistanceJoint_SetLengthRange(car->rope, 0.0f, car->rope_length);
}

// ── Pips ───────────────────────────────────────────────────────────────────

static void send_pip(sim_match *m, int index, int nth) {
    sim_car *car = &m->cars[index];
    // Each has a mind of its own: the first after the nearest, the next after another.
    int near[SIM_CARS], count = 0;
    for (int i = 0; i < SIM_CARS; ++i) {
        float far = b3Distance(m->cars[i].position, car->position);
        if (i == index || sim_is_out(&m->cars[i]) || far > PIP_RANGE) {
            continue;
        }
        int at = count++;
        while (at > 0 && b3Distance(m->cars[near[at - 1]].position, car->position) > far) {
            near[at] = near[at - 1];
            at -= 1;
        }
        near[at] = i;
    }
    float side = (float)(nth % 2 == 0 ? 1 : -1) * (0.5f + 0.5f * sim_random(m));
    float speed = PIP_SPEED * (0.85f + 0.3f * sim_random(m));
    sim_shot *shot = fight_new_shot(m, index, SIM_SHOT_PIP);
    if (shot == nullptr) {
        return;
    }
    b3Vec3 out = b3RotateVector(car->rotation, (b3Vec3){side, 0.8f, 0.7f});
    shot->position = b3MulAdd(car_middle(car), 1.2f, b3Vec3_axisY);
    shot->velocity = b3MulSV(speed, b3Normalize(out));
    shot->damage = PIP_DAMAGE;
    shot->target = (int8_t)(count > 0 ? near[nth % count] : -1);
}

// ── The wrecking ball ──────────────────────────────────────────────────────

static void hang_ball(sim_match *m, int index) {
    sim_car *car = &m->cars[index];
    const car_spec *spec = car_get_spec(car->kind);
    b3Vec3 hook = b3Add(car->position, b3RotateVector(car->rotation, hook_place(spec)));
    // Behind the car, or on its roof if there is a wall.
    b3Vec3 way = b3RotateVector(
        car->rotation, (b3Vec3){0.0f, 0.0f, -(spec->half_length + spec->axle_back + 1.6f)});
    b3Vec3 at = b3Add(hook, way), normal;
    float fraction;
    if (sim_look(hook, b3MulSV(1.6f, way), &fraction, &normal)) {
        at = b3MulAdd(hook, 1.4f, b3Vec3_axisY);
    }
    b3BodyDef def = b3DefaultBodyDef();
    def.type = b3_dynamicBody;
    def.position = b3ToPos(at);
    def.linearVelocity = car->velocity;
    def.angularDamping = 0.6f;
    def.enableSleep = false;
    def.userData = (void *)(uintptr_t)(SIM_TAG_BALL + index);
    car->ball = b3CreateBody(m->world, &def);
    b3ShapeDef shape = b3DefaultShapeDef();
    shape.density = BALL_MASS / (4.18879f * BALL_RADIUS * BALL_RADIUS * BALL_RADIUS);
    shape.filter.categoryBits = SIM_CATEGORY_GHOST;
    shape.baseMaterial.friction = 0.35f;
    shape.baseMaterial.restitution = 0.25f;
    shape.enableHitEvents = true;
    b3Sphere ball = {{0.0f, 0.0f, 0.0f}, BALL_RADIUS};
    b3CreateSphereShape(car->ball, &shape, &ball);
    car->rope = tie(m, car->body, hook_place(spec), car->ball, b3Vec3_zero, BALL_CHAIN);
    car->special_left = BALL_LASTS;
}

static void swing(sim_match *m, int index, sim_events *events) {
    sim_car *car = &m->cars[index];
    car->special_left -= 1;
    bool fell = b3Body_GetPosition(car->ball).y < arena_get_spec(m->arena)->fall;
    if (car->special_left == BALL_FREE) {
        cut_rope(m, index, events); // off it goes, wherever it was going
    } else if (car->special_left == 0 || (fell && car->special_left < BALL_FREE)) {
        b3DestroyBody(car->ball);
        car->ball = b3_nullBodyId;
        car->special_left = 0;
    }
}

void special_ball_hit(sim_match *m, const sim_event *hit, sim_events *events) {
    int by = hit->car, victim = hit->other;
    if (victim < 0 || sim_is_out(&m->cars[victim])) {
        return;
    }
    sim_car *car = &m->cars[victim];
    if (car->ram_wait[by] > 0 || hit->value < BALL_FROM) {
        return;
    }
    car->ram_wait[by] = RAM_WAIT;
    if (car->parry > 0) {
        return;
    }
    float damage = b3MinFloat((hit->value - BALL_FROM) * BALL_DAMAGE, BALL_MOST);
    fight_hurt(m, victim, by, victim == by ? BALL_OWN * damage : damage, SIM_BY_BALL, events);
}

// ── Afterburn ──────────────────────────────────────────────────────────────

// Wheels find a wall too, when the car climbs it. Nothing pushes it up there.
static bool on_the_ground(const sim_car *car) {
    for (int i = 0; i < SIM_WHEELS; ++i) {
        if (B3_IS_NON_NULL(car->wheels[i].joint) && car->wheels[i].normal.y < 0.6f) {
            return false;
        }
    }
    return car->grounded > 0;
}

static void burn(sim_match *m, int index) {
    sim_car *car = &m->cars[index];
    car->special_left -= 1;
    b3Vec3 ahead = car_nose(car);
    if (car->speed < BURN_SPEED && on_the_ground(car)) {
        b3Body_SetLinearVelocity(car->body, b3MulAdd(car->velocity, BURN_ACCEL * SIM_DT, ahead));
    }
    if (car->grounded < 3) {
        return;
    }
    b3Vec3 at = b3MulSV(0.5f, b3Add(car->wheels[2].contact, car->wheels[3].contact));
    const sim_flame *last = &m->flames[(m->next_flame + SIM_FLAMES - 1) % SIM_FLAMES];
    if (last->left > 0 && last->owner == index &&
        b3DistanceSquared(last->position, at) < FLAME_EVERY * FLAME_EVERY) {
        return;
    }
    m->flames[m->next_flame] =
        (sim_flame){.owner = (int8_t)index, .left = FLAME_LASTS, .position = at};
    m->next_flame = (m->next_flame + 1) % SIM_FLAMES;
}

void special_burn(sim_match *m, sim_events *events) {
    int burnt[SIM_CARS] = {-1, -1, -1, -1};
    for (int i = 0; i < SIM_FLAMES; ++i) {
        sim_flame *flame = &m->flames[i];
        if (flame->left == 0) {
            continue;
        }
        flame->left -= 1;
        for (int c = 0; c < SIM_CARS; ++c) {
            const sim_car *car = &m->cars[c];
            // Whoever lit it drives away from it at first.
            bool own = c == flame->owner && flame->left > FLAME_LASTS - 60;
            if (!own && car->wrecked == 0 && car->grounded > 0 &&
                b3DistanceSquared(car->position, flame->position) < FLAME_REACH * FLAME_REACH) {
                burnt[c] = flame->owner;
            }
        }
    }
    // Two flames don't burn twice as much.
    for (int c = 0; c < SIM_CARS; ++c) {
        if (burnt[c] >= 0 && m->tick % FLAME_BITES == 0) {
            fight_hurt(m, c, burnt[c], FLAME_DAMAGE, SIM_BY_FIRE, events);
        }
    }
}

// ── Wipeout ────────────────────────────────────────────────────────────────

float special_get_wave(const sim_car *car) {
    // With a rope (a hook that was parried), it is the rope that still goes on.
    if (car_get_spec(car->kind)->special != CAR_SPECIAL_WIPEOUT || car->special_left == 0 ||
        car->hooked >= 0) {
        return 0.0f;
    }
    return WAVE_SPEED * SIM_DT * (float)(WAVE_TICKS - car->special_left);
}

// Where something at `at` is from the wave's middle, along the ground: outwards, and
// how far. False if it is on another level.
static bool find_way_out(const sim_car *from, b3Vec3 at, b3Vec3 *out, float *far) {
    b3Vec3 to = b3Sub(at, from->special_at);
    bool level = b3AbsFloat(to.y) < WAVE_HIGH;
    to.y = 0.0f;
    *far = b3Length(to);
    *out = b3MulSV(1.0f / b3MaxFloat(*far, 0.1f), to);
    return level;
}

// Up and outwards goes a car that car `by` caught, near side first.
static void throw_car(sim_match *m, int index, int by, b3Vec3 out, float away, float up, float part,
                      sim_events *events) {
    sim_car *car = &m->cars[index];
    b3Vec3 v = b3MulAdd(b3MulSV(0.4f, car->velocity), away, out);
    v.y = up;
    b3Body_SetLinearVelocity(car->body, v);
    b3Body_SetAngularVelocity(car->body, b3MulSV(WAVE_TUMBLE, b3Cross(b3Vec3_axisY, out)));
    sim_emit(m, events,
             (sim_event){.type = SIM_EVENT_THROWN,
                         .car = (int8_t)index,
                         .other = (int16_t)by,
                         .value = part,
                         .where = car->position,
                         .normal = out});
}

// Gives every prop between `near` and `far` metres from the middle a push outwards (or
// inwards) and up, in m/s.
static void push_props(sim_match *m, const sim_car *from, float near, float far, float away,
                       float up) {
    for (int i = 0; i < m->prop_count; ++i) {
        b3BodyId body = m->props[i].body;
        b3Vec3 out;
        float at;
        if (m->props[i].gone == 0 &&
            find_way_out(from, b3ToVec3(b3Body_GetPosition(body)), &out, &at) && at <= far &&
            at > near) {
            b3Vec3 v = b3MulAdd(b3MulSV(away, out), up, b3Vec3_axisY);
            b3Body_ApplyLinearImpulseToCenter(body, b3MulSV(b3Body_GetMass(body), v), true);
        }
    }
}

static void roll_wave(sim_match *m, int index, float front, sim_events *events) {
    sim_car *from = &m->cars[index];
    push_props(m, from, front - WAVE_SPEED * SIM_DT, front, 1.3f * WAVE_OUT, 0.8f * WAVE_UP);
    for (int c = 0; c < SIM_CARS; ++c) {
        sim_car *car = &m->cars[c];
        b3Vec3 out;
        float far;
        // In the air, one lets it roll through underneath.
        if (c == index || car->wrecked > 0 || (from->special_met & 1u << c) != 0 ||
            car->grounded == 0 || car->parry > 0 ||
            !find_way_out(from, car->position, &out, &far) || far > front ||
            far < front - WAVE_BROAD) {
            continue;
        }
        from->special_met |= (uint8_t)(1u << c);
        float part = 1.0f - WAVE_FADES * front / (WAVE_SPEED * SIM_DT * WAVE_TICKS);
        throw_car(m, c, index, out, WAVE_OUT, WAVE_UP, part, events);
        fight_hurt(m, c, index, part * WAVE_DAMAGE, SIM_BY_WAVE, events);
    }
}

// ── Undertow ───────────────────────────────────────────────────────────────

float special_get_pool(const sim_car *car) {
    if (car_get_spec(car->kind)->special != CAR_SPECIAL_UNDERTOW || car->special_left == 0 ||
        car->hooked >= 0) {
        return 0.0f;
    }
    return 1.0f - (float)car->special_left / (float)(POOL_TICKS + 1);
}

// Round and inwards, harder towards the middle. Whoever is in the air is out of it.
static void turn_pool(sim_match *m, int index, sim_events *events) {
    sim_car *from = &m->cars[index];
    bool bursts = from->special_left == 1;
    if (bursts) {
        say(m, SIM_EVENT_BURST, index, -1, from->special_at, events);
        push_props(m, from, -1.0f, POOL_BURST, POOL_OUT, POOL_UP);
    } else {
        push_props(m, from, 1.0f, POOL_REACH, -0.6f * POOL_PULL * SIM_DT, 0.0f);
    }
    for (int c = 0; c < SIM_CARS; ++c) {
        sim_car *car = &m->cars[c];
        b3Vec3 out;
        float far;
        if (c == index || car->wrecked > 0 || car->grounded == 0 ||
            !find_way_out(from, car->position, &out, &far) || far > POOL_REACH) {
            continue;
        }
        if (bursts) {
            if (far < POOL_BURST && car->parry == 0) {
                float part = 1.0f - 0.5f * far / POOL_BURST;
                throw_car(m, c, index, out, POOL_OUT, POOL_UP, part, events);
                fight_hurt(m, c, index, part * POOL_DAMAGE, SIM_BY_POOL, events);
            }
            continue;
        }
        float pull = POOL_PULL * b3LerpFloat(1.0f, POOL_EDGE, far / POOL_REACH) * SIM_DT;
        // The water takes it along: up to its own speed, and no faster.
        b3Vec3 v = b3Body_GetLinearVelocity(car->body), round = b3Cross(b3Vec3_axisY, out);
        float in = b3MinFloat(POOL_IN, 2.5f * far) + b3Dot(v, out);
        float along = b3MinFloat(POOL_SPIN, 2.0f * far) - b3Dot(v, round);
        v = b3MulAdd(v, -b3ClampFloat(in, -pull, pull), out);
        v = b3MulAdd(v, b3ClampFloat(along, -0.5f * pull, 0.5f * pull), round);
        b3Body_SetLinearVelocity(car->body, v);
        car->afloat = true;
        car->last_by = (int8_t)index;
        car->last_tick = m->tick;
    }
}

void special_roll(sim_match *m, sim_events *events) {
    for (int i = 0; i < SIM_CARS; ++i) {
        float front = special_get_wave(&m->cars[i]);
        if (front > 0.0f) {
            roll_wave(m, i, front, events);
        }
        if (special_get_pool(&m->cars[i]) > 0.0f) {
            turn_pool(m, i, events);
        }
    }
}

// ── Sunroof ────────────────────────────────────────────────────────────────

// By the golden angle from one to the next: however many there are, no side is left out.
static void send_star(sim_match *m, int index, int nth) {
    static const b3Vec3 RINGS[] = {{9.0f, 8.0f, 0.0f}, {15.0f, 9.0f, 0.0f}, {22.0f, 10.0f, 0.0f}};
    const sim_car *car = &m->cars[index];
    sim_shot *shot = fight_new_shot(m, index, SIM_SHOT_STAR);
    if (shot == nullptr) {
        return;
    }
    float turns = 0.381966f * (float)nth;
    turns -= (float)(int)turns;
    b3CosSin way = b3ComputeCosSin(2.0f * B3_PI * (turns - 0.5f));
    b3Vec3 ring = RINGS[nth % 3];
    b3Vec3 out = {ring.x * way.sine, 0.0f, ring.x * way.cosine};
    shot->position = b3Add(
        car->position,
        b3RotateVector(car->rotation, (b3Vec3){0.0f, car_get_spec(car->kind)->roof + 0.4f, 0.5f}));
    shot->velocity = b3Add(b3RotateVector(car->rotation, out), (b3Vec3){0.0f, ring.y, 0.0f});
    shot->damage = ROOF_DAMAGE;
}

bool special_is_open(const sim_car *car) {
    int special = car_get_spec(car->kind)->special;
    return (special == CAR_SPECIAL_SUNROOF || special == CAR_SPECIAL_COMPACTOR) &&
           car->special_left > 0 && car->hooked < 0;
}

// ── The Compactor ──────────────────────────────────────────────────────────

static bool wall_between(b3Vec3 from, b3Vec3 to) {
    float fraction;
    b3Vec3 normal;
    return sim_look(from, b3Sub(to, from), &fraction, &normal);
}

static bool found(b3ShapeId shape, void *context) {
    (void)shape;
    *(bool *)context = true;
    return false;
}

// Whether all of a car has room there, and no wall is between it and the dustcart.
static bool has_room(const sim_match *m, const sim_car *car, const sim_car *meal, b3Vec3 at,
                     b3Quat turned) {
    const car_spec *spec = car_get_spec(meal->kind);
    b3Vec3 corners[8];
    for (int i = 0; i < 8; ++i) {
        corners[i] =
            b3RotateVector(turned, (b3Vec3){i & 1 ? spec->half_width : -spec->half_width,
                                            i & 2 ? spec->roof : spec->floor,
                                            i & 4 ? spec->half_length : -spec->half_length});
    }
    b3ShapeProxy proxy = {.points = corners, .count = 8};
    b3QueryFilter filter = b3DefaultQueryFilter();
    filter.maskBits = SIM_CATEGORY_WORLD;
    bool full = false;
    b3World_OverlapShape(m->world, b3ToPos(at), &proxy, filter, found, &full);
    return !full && !wall_between(car_middle(car), b3MulAdd(at, 0.7f, b3Vec3_axisY));
}

// Puts it over the cab, facing `way`, or where there is a roof above or a wall ahead, to
// the first side that has room. Returns where it faces then.
static b3Vec3 put_out(sim_match *m, const sim_car *car, sim_car *meal, b3Vec3 way) {
    const car_spec *mine = car_get_spec(car->kind), *its = car_get_spec(meal->kind);
    b3Vec3 ahead = b3RotateVector(car->rotation, b3Vec3_axisZ);
    ahead = b3Normalize((b3Vec3){ahead.x, 0.0f, ahead.z});
    b3Vec3 left = b3Cross(b3Vec3_axisY, ahead);
    const b3Vec3 ways[] = {way, way, ahead, b3Neg(ahead), left, b3Neg(left)};
    for (int i = 0; i < 6; ++i) {
        float far = (i < 4 ? mine->half_length : mine->half_width) + its->half_length + 0.4f;
        b3Vec3 at = b3MulAdd(car->position, i == 0 ? 0.0f : far, i == 1 ? ahead : ways[i]);
        at.y += i == 0 ? mine->roof + 0.5f : 0.4f;
        b3Quat turned = b3MakeQuatFromAxisAngle(b3Vec3_axisY, b3Atan2(ways[i].x, ways[i].z));
        if (has_room(m, car, meal, at, turned)) {
            car_place(meal, at, turned);
            return ways[i];
        }
    }
    // No room anywhere: where the dustcart is, there must be some.
    car_place(meal, b3MulAdd(car->position, 0.4f, b3Vec3_axisY), car->rotation);
    return ahead;
}

// Whoever is inside is in the world again, and can be hit.
static sim_car *open_up(sim_match *m, sim_car *car) {
    sim_car *meal = &m->cars[car->meal];
    car->meal = meal->inside = -1;
    car->special_left = 0;
    b3Body_Enable(meal->body);
    // Wherever it comes out, and be it under water: that is the dustcart's work.
    meal->last_by = (int8_t)(car - m->cars);
    meal->last_tick = m->tick;
    return meal;
}

// Where it is, if it has room there.
static void let_go(sim_match *m, int index) {
    sim_car *car = &m->cars[index];
    if (car->meal >= 0) {
        sim_car *meal = open_up(m, car);
        if (!has_room(m, car, meal, meal->position, meal->rotation)) {
            put_out(m, car, meal, b3RotateVector(car->rotation, b3Vec3_axisZ));
        }
    }
}

static void gulp(sim_match *m, int index, sim_events *events) {
    sim_car *car = &m->cars[index];
    const car_spec *spec = car_get_spec(car->kind);
    for (int i = 0; i < SIM_CARS; ++i) {
        sim_car *other = &m->cars[i];
        b3Vec3 to = b3InvRotateVector(car->rotation, b3Sub(other->position, car->position));
        // From its side it is only as long as it is wide.
        b3Vec3 nose = b3RotateVector(other->rotation, b3Vec3_axisZ);
        float along = b3AbsFloat(b3Dot(nose, b3RotateVector(car->rotation, b3Vec3_axisZ)));
        const car_spec *its = car_get_spec(other->kind);
        float half = b3LerpFloat(its->half_width, its->half_length, along);
        if (i == index || sim_is_out(other) || other->meal >= 0 || other->shield > 0 ||
            claw_holds(m, i) || crane_holds(m, i) || to.z < 0.0f ||
            to.z > spec->half_length + half + GULP_REACH || b3AbsFloat(to.x) > GULP_WIDE ||
            b3AbsFloat(to.y) > 1.6f || wall_between(car_middle(car), car_middle(other))) {
            continue;
        }
        if (other->parry > 0) {
            // On the bumper: it shuts, and that was all.
            car->special_left = 0;
            other->parry_wait = 0;
            sim_emit(m, events,
                     (sim_event){.type = SIM_EVENT_PARRY,
                                 .car = (int8_t)i,
                                 .other = (int16_t)index,
                                 .value = 1.0f,
                                 .where = other->position,
                                 .normal = b3Neg(car_nose(car))});
            return;
        }
        special_drop(m, i, events);
        other->special_left = 0;
        other->boosting = other->drifting = false;
        other->grounded = 0;
        other->inside = (int8_t)index;
        car->meal = (int8_t)i;
        car->special_left = CHEW_TICKS;
        b3Body_Disable(other->body);
        say(m, SIM_EVENT_SWALLOW, index, i, other->position, events);
        return;
    }
}

// Between its teeth, then further and further in, and shaken all the way.
static void hold(sim_match *m, int index) {
    const sim_car *car = &m->cars[index];
    sim_car *meal = &m->cars[car->meal];
    float out = (float)car->special_left / (float)CHEW_TICKS;
    float bite = (float)(car->special_left % CHEW_EVERY) / (float)CHEW_EVERY - 0.5f;
    b3Vec3 at = {0.0f, 0.35f + 0.25f * b3AbsFloat(bite),
                 out * (car_get_spec(car->kind)->half_length + 1.2f)};
    b3Quat shaken = b3MakeQuatFromAxisAngle(b3Vec3_axisZ, 0.5f * bite);
    b3Body_SetTransform(meal->body,
                        b3ToPos(b3Add(car->position, b3RotateVector(car->rotation, at))),
                        b3MulQuat(car->rotation, shaken));
}

static void spit(sim_match *m, int index, sim_events *events) {
    sim_car *car = &m->cars[index];
    int on = car->meal;
    sim_car *meal = &m->cars[on];
    b3Vec3 ahead = b3RotateVector(car->rotation, b3Vec3_axisZ);
    ahead = b3Normalize((b3Vec3){ahead.x, 0.0f, ahead.z});
    b3Vec3 way = ahead;
    if (fight_aim(m, index, 45.0f, 0.85f, &way) >= 0) {
        way = b3Normalize((b3Vec3){way.x, 0.0f, way.z});
    }
    way = put_out(m, car, open_up(m, car), way);
    b3Vec3 v = b3MulSV(SPIT_SPEED + b3MaxFloat(car->speed, 0.0f), way);
    v.y = SPIT_UP;
    b3Body_SetLinearVelocity(meal->body, v);
    b3Body_SetAngularVelocity(meal->body, b3MulSV(2.5f, b3Cross(b3Vec3_axisY, way)));
    meal->spat = SPAT_TICKS;
    meal->spat_by = (int8_t)index;
    car->ram_wait[on] = meal->ram_wait[index] = RAM_WAIT;
    sim_emit(m, events,
             (sim_event){.type = SIM_EVENT_SPIT,
                         .car = (int8_t)index,
                         .other = (int16_t)on,
                         .where = meal->position,
                         .normal = way});
    fight_hurt(m, on, index, SPIT_DAMAGE, SIM_BY_COMPACTOR, events);
}

static void compact(sim_match *m, int index, sim_events *events) {
    sim_car *car = &m->cars[index];
    car->special_left -= 1;
    if (car->meal < 0) {
        bool shuts = car->special_left == 0;
        gulp(m, index, events);
        if (shuts && car->meal < 0) {
            say(m, SIM_EVENT_CHEW, index, -1, b3Add(car->position, car_nose(car)), events);
        }
    } else if (car->special_left == 0) {
        spit(m, index, events);
    } else {
        hold(m, index);
        if (car->special_left % CHEW_EVERY == 0) {
            say(m, SIM_EVENT_CHEW, index, car->meal, m->cars[car->meal].position, events);
        }
    }
}

// ── The button ─────────────────────────────────────────────────────────────

void special_act(sim_match *m, int index, bool pressed, sim_events *events) {
    sim_car *car = &m->cars[index];
    int special = car_get_spec(car->kind)->special;
    car->spat -= car->spat > 0 ? 1 : 0;
    // A parried hook gives a rope to a car that has another special.
    if (car->hooked >= 0) {
        if (pressed) {
            car->special_left = 0;
        }
        reel_in(m, index, events);
        return;
    }
    if (B3_IS_NON_NULL(car->ball)) {
        swing(m, index, events);
        return;
    }
    if (car->special_left > 0) {
        if (special == CAR_SPECIAL_PIPS) {
            car->special_left -= 1;
            if (car->special_left % PIP_EVERY == 0) {
                send_pip(m, index, car->special_left / PIP_EVERY);
            }
        } else if (special == CAR_SPECIAL_COMPACTOR) {
            compact(m, index, events);
        } else if (special == CAR_SPECIAL_SUNROOF) {
            car->special_left -= 1;
            if (car->special_left % ROOF_EVERY == 0) {
                send_star(m, index, car->special_left / ROOF_EVERY);
            }
        } else if (special == CAR_SPECIAL_WIPEOUT || special == CAR_SPECIAL_UNDERTOW) {
            car->special_left -= 1;
        } else {
            burn(m, index);
        }
        return;
    }
    if (m->phase != SIM_PHASE_COUNTDOWN && !sim_is_out(car)) {
        car->special = b3MinFloat(car->special + SIM_DT / SPECIAL_EVERY, 1.0f);
    }
    if (!pressed || car->special < 1.0f) {
        return;
    }
    car->special = 0.0f;
    say(m, SIM_EVENT_SPECIAL, index, special, car_middle(car), events);
    switch (special) {
    case CAR_SPECIAL_HARPOON:
        shoot_hook(m, index);
        break;
    case CAR_SPECIAL_PIPS:
        car->special_left = PIPS * PIP_EVERY;
        break;
    case CAR_SPECIAL_BALL:
        hang_ball(m, index);
        break;
    case CAR_SPECIAL_WIPEOUT:
        car->special_left = WAVE_TICKS;
        car->special_at = car->position;
        car->special_met = 0;
        break;
    case CAR_SPECIAL_COMPACTOR:
        car->special_left = GULP_TICKS;
        break;
    case CAR_SPECIAL_SUNROOF:
        car->special_left = ROOF_SHOTS * ROOF_EVERY;
        break;
    case CAR_SPECIAL_UNDERTOW:
        car->special_left = POOL_TICKS + 1;
        car->special_at = car->position;
        break;
    default:
        car->special_left = BURN_TICKS;
        break;
    }
}

bool special_burns(const sim_car *car) {
    return car->special_left > 0 && car->hooked < 0 &&
           car_get_spec(car->kind)->special == CAR_SPECIAL_AFTERBURN;
}

float special_get_left(const sim_car *car) {
    int lasts = PIPS * PIP_EVERY;
    if (car->hooked >= 0) {
        lasts = ROPE_LASTS; // also on a car that has another special: a hook that was parried
    } else if (B3_IS_NON_NULL(car->ball)) {
        lasts = BALL_LASTS;
    } else if (special_burns(car)) {
        lasts = BURN_TICKS;
    } else if (car_get_spec(car->kind)->special == CAR_SPECIAL_WIPEOUT) {
        lasts = WAVE_TICKS;
    } else if (car_get_spec(car->kind)->special == CAR_SPECIAL_UNDERTOW) {
        lasts = POOL_TICKS + 1;
    } else if (car_get_spec(car->kind)->special == CAR_SPECIAL_SUNROOF) {
        lasts = ROOF_SHOTS * ROOF_EVERY;
    } else if (car_get_spec(car->kind)->special == CAR_SPECIAL_COMPACTOR) {
        lasts = car->meal >= 0 ? CHEW_TICKS : GULP_TICKS;
    }
    return b3MinFloat((float)car->special_left / (float)lasts, 1.0f);
}
