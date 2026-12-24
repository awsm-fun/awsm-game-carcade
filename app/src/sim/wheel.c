// wheel.c — see wheel.h.

#include "sim/wheel.h"

#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/tuning.h"

static constexpr float HALF = 1.3f;      // half as wide as it is
static constexpr float HUB_SIZE = 2.4f;  // for what is shot at it
static constexpr uint16_t RESTS = 24;    // ticks against the ramp
static constexpr float STARTS_AT = 3.0f; // m/s
static constexpr float GAINS = 5.5f;     // m/s²
static constexpr float MOST = 14.5f;     // m/s
static constexpr float SINKS = 7.0f;     // m/s, in the water
static constexpr float LEANS = 0.22f;    // rad, into the bend

// The route. To the shore, where the ramp to the hall's roof stops it at OUT. Back
// towards the sea, a bend to the west, and straight on: between a stall and a shed,
// down to the lower deck, through its railing.
static constexpr float OUT = 54.3f;
static constexpr float BEND = 18.0f; // the bend's radius
static constexpr float BEND_FROM = 15.3f;
static constexpr float BEND_LENGTH = 0.5f * B3_PI * BEND;

static bool on_the_ground(const sim_match *m) {
    return m->wheel.state >= SIM_WHEEL_OUT && m->wheel.state <= SIM_WHEEL_BACK;
}

bool wheel_is_loose(const sim_match *m) {
    return m->wheel.state >= SIM_WHEEL_FALLS && m->wheel.state < SIM_WHEEL_GONE;
}

// Where the route is after `way` metres, on the plane of the ground.
static void route(int state, float way, b3Vec3 *at, b3Vec3 *ahead, float *lean) {
    float shore = WHEEL_HUB.z - OUT;
    *lean = 0.0f;
    if (state < SIM_WHEEL_RESTS) {
        *at = (b3Vec3){0.0f, 0.0f, WHEEL_HUB.z - way};
        *ahead = (b3Vec3){0.0f, 0.0f, -1.0f};
    } else if (way < BEND_FROM) {
        *at = (b3Vec3){0.0f, 0.0f, shore + way};
        *ahead = (b3Vec3){0.0f, 0.0f, 1.0f};
    } else if (way < BEND_FROM + BEND_LENGTH) {
        float part = (way - BEND_FROM) / BEND_LENGTH;
        b3CosSin turn = b3ComputeCosSin(0.5f * B3_PI * part);
        *at = (b3Vec3){BEND * (turn.cosine - 1.0f), 0.0f, shore + BEND_FROM + BEND * turn.sine};
        *ahead = (b3Vec3){-turn.sine, 0.0f, turn.cosine};
        *lean = LEANS * b3MinFloat(1.0f, 4.0f * b3MinFloat(part, 1.0f - part));
    } else {
        float on = way - BEND_FROM - BEND_LENGTH;
        *at = (b3Vec3){-BEND - on, 0.0f, shore + BEND_FROM + BEND};
        *ahead = (b3Vec3){-1.0f, 0.0f, 0.0f};
    }
}

wheel_now wheel_look(const sim_match *m) {
    const sim_big_wheel *wheel = &m->wheel;
    if (!wheel_is_loose(m)) {
        return (wheel_now){
            .hub = WHEEL_HUB, .ahead = {0.0f, 0.0f, -1.0f}, .axle = {-1.0f, 0.0f, 0.0f}};
    }
    wheel_now now;
    b3Vec3 at;
    float lean;
    route(wheel->state, wheel->way, &at, &now.ahead, &lean);
    // It leans over the point where it stands, to the right: that is where it turns.
    b3Vec3 right = b3Cross(now.ahead, b3Vec3_axisY);
    b3CosSin tilt = b3ComputeCosSin(lean);
    b3Vec3 up = b3Add(b3MulSV(tilt.cosine, b3Vec3_axisY), b3MulSV(tilt.sine, right));
    at.y = wheel->height - WHEEL_RADIUS;
    now.hub = b3MulAdd(at, WHEEL_RADIUS, up);
    now.axle = b3Cross(up, now.ahead);
    return now;
}

static void tell(const sim_match *m, sim_wheel_news news, float value, b3Vec3 where,
                 sim_events *events) {
    sim_emit((sim_match *)m, events,
             (sim_event){.type = SIM_EVENT_WHEEL,
                         .car = m->wheel.by,
                         .other = (int16_t)news,
                         .value = value,
                         .where = where,
                         .normal = b3Vec3_axisY});
}

void wheel_start(sim_match *m) {
    m->wheel = (sim_big_wheel){.by = -1, .health = WHEEL_HEALTH, .height = WHEEL_HUB.y};
    if (m->arena == ARENA_BOARDWALK) {
        // It doesn't get in the boss's way: it went into the sea before that.
        m->wheel.state = m->boss.kind == SIM_BOSS_NONE ? SIM_WHEEL_UP : SIM_WHEEL_GONE;
    }
}

// ── Shooting it ────────────────────────────────────────────────────────────

void wheel_hurt(sim_match *m, int by, float amount, sim_events *events) {
    bool playing = m->phase == SIM_PHASE_PLAY || m->phase == SIM_PHASE_FREE;
    if (m->wheel.state != SIM_WHEEL_UP || !playing || amount <= 0.0f) {
        return;
    }
    m->wheel.health = b3MaxFloat(m->wheel.health - amount, 0.0f);
    m->wheel.by = (int8_t)by;
    if (m->wheel.health > 0.0f) {
        tell(m, SIM_WHEEL_HURT, m->wheel.health / WHEEL_HEALTH, WHEEL_HUB, events);
        return;
    }
    m->wheel.state = SIM_WHEEL_CREAKS;
    m->wheel.ticks = WHEEL_CREAKS;
    tell(m, SIM_WHEEL_BREAKS, (float)WHEEL_CREAKS * SIM_DT, WHEEL_HUB, events);
}

bool wheel_aim(const sim_match *m, int index, b3Vec3 from, float range, b3Vec3 *way) {
    constexpr float CONE = 0.985f; // cosine, seen from above
    if (m->wheel.state != SIM_WHEEL_UP) {
        return false;
    }
    b3Vec3 to = b3Sub(WHEEL_HUB, from);
    b3Vec3 nose = car_nose(&m->cars[index]);
    b3Vec3 flat = {to.x, 0.0f, to.z};
    nose.y = 0.0f;
    float far = b3Length(to), beside = b3Length(flat), ahead = b3Length(nose);
    // Not when it is nearly overhead: nobody means it then.
    if (far > range || beside < 0.7f * to.y || ahead < 0.5f ||
        b3Dot(flat, nose) < CONE * beside * ahead) {
        return false;
    }
    float fraction;
    b3Vec3 normal;
    if (sim_look(from, to, &fraction, &normal)) {
        return false;
    }
    *way = b3MulSV(1.0f / far, to);
    return true;
}

bool wheel_in_the_way(const sim_match *m, b3Vec3 from, b3Vec3 step) {
    if (m->wheel.state != SIM_WHEEL_UP) {
        return false;
    }
    b3Vec3 to = b3Sub(WHEEL_HUB, from);
    float length = b3LengthSquared(step);
    float t = length > 0.0f ? b3ClampFloat(b3Dot(to, step) / length, 0.0f, 1.0f) : 0.0f;
    return b3DistanceSquared(to, b3MulSV(t, step)) < HUB_SIZE * HUB_SIZE;
}

// ── Rolling ────────────────────────────────────────────────────────────────

static float nearest(b3ShapeId shape, b3Pos point, b3Vec3 normal, float fraction, uint64_t material,
                     int triangle, int child, void *context) {
    (void)shape, (void)point, (void)normal, (void)material, (void)triangle, (void)child;
    *(float *)context = fraction;
    return fraction;
}

// How high its middle is when it stands on what is there; far down if nothing is.
static float stands_at(const sim_match *m, b3Vec3 at, b3Vec3 ahead, float height) {
    constexpr float LIFT = 3.0f, DEEP = 40.0f;
    enum { ARC = 11 };
    // The lower part of its rim. The upper one would only find what it passes under.
    b3Vec3 rim[2 * ARC], side = b3Cross(b3Vec3_axisY, ahead);
    for (int i = 0; i < ARC; ++i) {
        b3CosSin turn = b3ComputeCosSin(0.16f * (float)(i - ARC / 2));
        b3Vec3 on = b3MulSV(WHEEL_RADIUS * turn.sine, ahead);
        on.y = -WHEEL_RADIUS * turn.cosine;
        rim[2 * i] = b3MulAdd(on, HALF, side);
        rim[2 * i + 1] = b3MulAdd(on, -HALF, side);
    }
    b3ShapeProxy proxy = {.points = rim, .count = 2 * ARC};
    b3QueryFilter filter = b3DefaultQueryFilter();
    filter.maskBits = SIM_CATEGORY_WORLD;
    float fraction = 1.0f;
    b3Pos from = {at.x, height + LIFT, at.z};
    b3World_CastShape(m->world, from, &proxy, (b3Vec3){0.0f, -DEEP, 0.0f}, filter, nearest,
                      &fraction);
    return height + LIFT - DEEP * fraction;
}

// How high its middle is when it touches the water.
static float in_water(const sim_match *m) {
    return arena_get_spec(m->arena)->fall + 0.8f + WHEEL_RADIUS;
}

static void fall_and_bounce(sim_match *m, sim_events *events) {
    sim_big_wheel *wheel = &m->wheel;
    b3Vec3 at, ahead;
    float lean, water = in_water(m);
    route(wheel->state, wheel->way, &at, &ahead, &lean);
    bool above = wheel->height > water;
    wheel->rise -= SIM_GRAVITY * SIM_DT;
    if (!above) {
        wheel->rise = b3MaxFloat(wheel->rise, -SINKS);
    }
    wheel->height += wheel->rise * SIM_DT;
    float ground = stands_at(m, at, ahead, wheel->height);
    if (wheel->height <= ground) {
        wheel->height = ground;
        if (wheel->rise < -3.0f) {
            tell(m, SIM_WHEEL_LANDS, -wheel->rise, (b3Vec3){at.x, ground - WHEEL_RADIUS, at.z},
                 events);
        }
        wheel->rise = wheel->rise < -3.0f ? -0.3f * wheel->rise : 0.0f;
        if (wheel->state == SIM_WHEEL_FALLS) {
            wheel->state = SIM_WHEEL_OUT;
            wheel->speed = STARTS_AT;
        }
    } else if (above && wheel->height <= water) {
        tell(m, SIM_WHEEL_SPLASHES, -wheel->rise, (b3Vec3){at.x, water - WHEEL_RADIUS, at.z},
             events);
    }
    if (wheel->height < water - 2.2f * WHEEL_RADIUS) {
        wheel->state = SIM_WHEEL_GONE;
    }
}

static void roll(sim_match *m, sim_events *events) {
    sim_big_wheel *wheel = &m->wheel;
    if (wheel->state == SIM_WHEEL_RESTS) {
        if (--wheel->ticks == 0) {
            wheel->state = SIM_WHEEL_BACK;
        }
        return;
    }
    if (!on_the_ground(m)) {
        return;
    }
    if (wheel->height < in_water(m)) {
        wheel->speed = b3MaxFloat(wheel->speed - 12.0f * SIM_DT, 2.0f);
    } else {
        wheel->speed = b3MinFloat(wheel->speed + GAINS * SIM_DT, MOST);
    }
    wheel->way += wheel->speed * SIM_DT;
    if (wheel->state == SIM_WHEEL_OUT && wheel->way >= OUT) {
        tell(m, SIM_WHEEL_CRASHES, wheel->speed,
             (b3Vec3){0.0f, 3.0f, WHEEL_HUB.z - OUT - 0.75f * WHEEL_RADIUS}, events);
        wheel->state = SIM_WHEEL_RESTS;
        wheel->ticks = RESTS;
        wheel->speed = 0.0f;
        wheel->way = 0.0f;
    }
}

// ── What it hits ───────────────────────────────────────────────────────────

// Whether something that reaches `along` and `beside` it, and up to `top` over `at`,
// touches it.
static bool touches(const wheel_now *now, b3Vec3 at, float along, float beside, float top) {
    b3Vec3 to = b3Sub(at, now->hub);
    float ahead = b3MaxFloat(b3AbsFloat(b3Dot(to, now->ahead)) - along, 0.0f);
    float under = b3MaxFloat(-to.y - top, 0.0f);
    return b3AbsFloat(b3Dot(to, now->axle)) < HALF + beside && to.y < WHEEL_RADIUS &&
           ahead * ahead + under * under < WHEEL_RADIUS * WHEEL_RADIUS;
}

// Whether there is room to throw a car to that side: no wall right there, and ground
// where it comes down, also a little further along the wheel's way.
static bool room_beside(b3Vec3 at, b3Vec3 out, b3Vec3 ahead) {
    float fraction;
    b3Vec3 normal;
    at.y += 1.0f;
    if (sim_look(at, b3MulSV(5.0f, out), &fraction, &normal)) {
        return false;
    }
    for (float far = 4.0f; far < 13.0f; far += 4.0f) {
        b3Vec3 there = b3MulAdd(at, far, out), down = {0.0f, -6.0f, 0.0f};
        if (!sim_look(there, down, &fraction, &normal) ||
            !sim_look(b3MulAdd(there, 3.0f, ahead), down, &fraction, &normal)) {
            return false;
        }
    }
    return true;
}

static void hit_cars(sim_match *m, const wheel_now *now, sim_events *events) {
    for (int i = 0; i < SIM_CARS; ++i) {
        sim_car *car = &m->cars[i];
        m->wheel.threw[i] -= m->wheel.threw[i] > 0 ? 1 : 0;
        const car_spec *spec = car_get_spec(car->kind);
        b3Vec3 nose = b3RotateVector(car->rotation, (b3Vec3){0.0f, 0.0f, spec->half_length});
        b3Vec3 door = b3RotateVector(car->rotation, (b3Vec3){spec->half_width, 0.0f, 0.0f});
        float along = b3AbsFloat(b3Dot(nose, now->ahead)) + b3AbsFloat(b3Dot(door, now->ahead));
        float beside = b3AbsFloat(b3Dot(nose, now->axle)) + b3AbsFloat(b3Dot(door, now->axle));
        if (car->inside >= 0 || !touches(now, car->position, 0.9f * along, 0.8f * beside, 1.1f)) {
            continue;
        }
        float side = b3Dot(b3Sub(car->position, now->hub), now->axle) < 0.0f ? -1.0f : 1.0f;
        bool saved = car->wrecked == 0 && car->shield > 0;
        b3Vec3 level = {now->axle.x, 0.0f, now->axle.z};
        if (saved && !room_beside(car->position, b3MulSV(side, level), now->ahead) &&
            room_beside(car->position, b3MulSV(-side, level), now->ahead)) {
            side = -side; // a shield is no use in the sea
        }
        if (side * b3Dot(car->velocity, now->axle) > 7.0f) {
            continue; // on its way out
        }
        float along_with = saved ? 0.1f : 0.5f;
        b3Vec3 out =
            b3MulAdd(b3MulSV(along_with * m->wheel.speed, now->ahead), 11.0f * side, now->axle);
        out.y = 5.0f;
        b3Body_SetLinearVelocity(car->body, out);
        b3Body_SetAngularVelocity(car->body, b3MulSV(-2.5f * side, now->ahead));
        if (car->wrecked > 0) {
            continue;
        }
        if (saved) {
            if (m->wheel.by >= 0 && m->wheel.by != i) { // should it fall off now
                car->last_by = m->wheel.by;
                car->last_tick = m->tick;
            }
            if (m->wheel.threw[i] == 0) {
                sim_emit(m, events,
                         (sim_event){.type = SIM_EVENT_SAVED,
                                     .car = (int8_t)i,
                                     .other = m->wheel.by,
                                     .where = car->position});
            }
            m->wheel.threw[i] = 40;
        } else {
            fight_wreck(m, i, m->wheel.by, SIM_BY_WHEEL, events);
        }
    }
}

static void hit_props(sim_match *m, const wheel_now *now) {
    for (int i = 0; i < m->prop_count; ++i) {
        const sim_prop *prop = &m->props[i];
        if (prop->gone > 0) {
            continue;
        }
        b3Vec3 at = b3ToVec3(b3Body_GetPosition(prop->body));
        if (!touches(now, at, 0.5f, 0.5f, 0.5f)) {
            continue;
        }
        float side = b3Dot(b3Sub(at, now->hub), now->axle) < 0.0f ? -1.0f : 1.0f;
        if (side * b3Dot(b3Body_GetLinearVelocity(prop->body), now->axle) > 5.0f) {
            continue;
        }
        b3Vec3 out = b3MulAdd(b3MulSV(0.8f * m->wheel.speed, now->ahead), 9.0f * side, now->axle);
        out.y = 5.0f;
        b3Body_SetAwake(prop->body, true);
        b3Body_SetLinearVelocity(prop->body, out);
        b3Body_SetAngularVelocity(prop->body, b3MulSV(-4.0f * side, now->ahead));
    }
}

void wheel_move(sim_match *m, sim_events *events) {
    sim_big_wheel *wheel = &m->wheel;
    if (wheel->state == SIM_WHEEL_UP && m->phase == SIM_PHASE_PLAY && m->clock == DOUBLE_POINTS) {
        wheel->state = SIM_WHEEL_CREAKS;
        wheel->ticks = WHEEL_CREAKS;
        wheel->by = -1; // it wasn't anybody
        tell(m, SIM_WHEEL_BREAKS, (float)WHEEL_CREAKS * SIM_DT, WHEEL_HUB, events);
    } else if (wheel->state == SIM_WHEEL_CREAKS && --wheel->ticks == 0) {
        wheel->state = SIM_WHEEL_FALLS;
    }
    if (!wheel_is_loose(m)) {
        return;
    }
    roll(m, events);
    fall_and_bounce(m, events);
    if (m->phase == SIM_PHASE_OVER || !wheel_is_loose(m)) {
        return;
    }
    wheel_now now = wheel_look(m);
    hit_cars(m, &now, events);
    hit_props(m, &now);
}

// ── For the bots, and for whoever comes back ───────────────────────────────

bool wheel_comes_by(const sim_match *m, b3Vec3 at, float seconds, b3Vec3 *away) {
    constexpr float BESIDE = HALF + 3.2f, EVERY = 0.2f; // m; s
    const sim_big_wheel *wheel = &m->wheel;
    if (wheel->state < SIM_WHEEL_CREAKS || wheel->state >= SIM_WHEEL_GONE) {
        return false;
    }
    int state = wheel->state;
    float way = wheel->way, speed = b3MaxFloat(wheel->speed, STARTS_AT);
    for (float t = 0.0f; t < seconds; t += EVERY) {
        b3Vec3 there, ahead;
        float lean;
        route(state, way, &there, &ahead, &lean);
        b3Vec3 to = b3Sub(at, there);
        to.y = 0.0f;
        b3Vec3 left = b3Cross(b3Vec3_axisY, ahead);
        float beside = b3Dot(to, left), along = b3Dot(to, ahead);
        if (b3AbsFloat(beside) < BESIDE && b3AbsFloat(along) < 8.0f) {
            *away = b3MulSV(beside < 0.0f ? -1.0f : 1.0f, left);
            return true;
        }
        speed = b3MinFloat(speed + GAINS * EVERY, MOST);
        way += speed * EVERY;
        if (state < SIM_WHEEL_RESTS && way >= OUT) {
            state = SIM_WHEEL_RESTS;
            way = 0.0f;
            speed = STARTS_AT;
        }
    }
    return false;
}
