// special.c — see special.h. The rope and the chain are real: joints that only
// hold when they are tight, so whoever is at the other end pulls back.

#include "sim/special.h"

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

void special_drop(sim_match *m, int index, sim_events *events) {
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
    bool holds = on >= 0 && on != index && car->wrecked == 0 && m->cars[on].wrecked == 0 &&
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
    b3DistanceJoint_SetLengthRange(car->rope, 0.0f, car->rope_length);
}

// ── Pips ───────────────────────────────────────────────────────────────────

static void send_pip(sim_match *m, int index, int nth) {
    sim_car *car = &m->cars[index];
    // Each has a mind of its own: the first after the nearest, the next after another.
    int near[SIM_CARS], count = 0;
    for (int i = 0; i < SIM_CARS; ++i) {
        float far = b3Distance(m->cars[i].position, car->position);
        if (i == index || m->cars[i].wrecked > 0 || far > PIP_RANGE) {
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
    if (victim < 0 || m->cars[victim].wrecked > 0) {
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

// ── The button ─────────────────────────────────────────────────────────────

void special_act(sim_match *m, int index, bool pressed, sim_events *events) {
    sim_car *car = &m->cars[index];
    int special = car_get_spec(car->kind)->special;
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
        } else {
            burn(m, index);
        }
        return;
    }
    if (m->phase != SIM_PHASE_COUNTDOWN && car->wrecked == 0) {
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
    }
    return b3MinFloat((float)car->special_left / (float)lasts, 1.0f);
}
