// fight.c — see fight.h. Rockets and the like are points that move in straight
// lines from tick to tick, not bodies: a ray tells what is in the way.

#include "sim/fight.h"

#include <math.h>

#include "sim/arena.h"
#include "sim/crane.h"
#include "sim/drive.h"
#include "sim/jackpot.h"
#include "sim/lift.h"
#include "sim/special.h"
#include "sim/tuning.h"
#include "sim/wheel.h"

float sim_random(sim_match *m) {
    uint32_t r = m->random;
    r ^= r << 13;
    r ^= r >> 17;
    r ^= r << 5;
    m->random = r;
    return (float)(r >> 8) / 16777216.0f;
}

static bool in_play(const sim_match *m) {
    return m->phase == SIM_PHASE_PLAY || m->phase == SIM_PHASE_FREE;
}

static bool plain_view(b3Vec3 from, b3Vec3 to) {
    float fraction;
    b3Vec3 normal;
    return !sim_look(from, b3Sub(to, from), &fraction, &normal);
}

int fight_aim(const sim_match *m, int index, float range, float cosine, b3Vec3 *way) {
    const sim_car *car = &m->cars[index];
    b3Vec3 from = car_muzzle(car), ahead = car_nose(car);
    int best = -1;
    *way = ahead;
    for (int i = 0; i < SIM_CARS; ++i) {
        const sim_car *other = &m->cars[i];
        if (i == index || sim_is_out(other)) {
            continue;
        }
        b3Vec3 to = b3Sub(car_middle(other), from);
        float far = b3Length(to);
        if (far > range || far < 0.5f) {
            continue;
        }
        to = b3MulSV(1.0f / far, to);
        float straight = b3Dot(to, ahead);
        if (straight > cosine && plain_view(from, car_middle(other))) {
            cosine = straight;
            best = i;
            *way = to;
        }
    }
    return best;
}

// What is in its sights and isn't a car.
enum { AT_NOTHING = -1, AT_LAMP, AT_HUB = AT_LAMP + BOSS_LIVES };

// The way for something that flies straight: to a lamp of the lift it hangs on, to the car in
// its sights, or else to the Ferris wheel's hub.
static int aim_gun(const sim_match *m, int index, float cosine, b3Vec3 *way) {
    b3Vec3 from = car_muzzle(&m->cars[index]);
    int lamp = lift_aim(m, index, from, GUN_RANGE, way);
    if (lamp >= 0) {
        return AT_LAMP + lamp;
    }
    bool hub = fight_aim(m, index, GUN_RANGE, cosine, way) < 0 &&
               wheel_aim(m, index, from, GUN_RANGE, way);
    return hub ? AT_HUB : AT_NOTHING;
}

// ── Points ─────────────────────────────────────────────────────────────────

static void give(sim_match *m, int index, int points, int chain, sim_events *events) {
    m->cars[index].score += points;
    sim_emit(m, events,
             (sim_event){.type = SIM_EVENT_POINTS,
                         .car = (int8_t)index,
                         .other = (int16_t)chain,
                         .value = (float)points,
                         .where = m->cars[index].position});
}

static void add_points(sim_match *m, int index, int points, int chain, sim_events *events) {
    if (m->phase != SIM_PHASE_PLAY) {
        return;
    }
    // A boss's match is short, and nothing but a last minute.
    if (m->clock <= DOUBLE_POINTS && points > 0 && m->boss.kind == SIM_BOSS_NONE) {
        points *= 2;
    }
    give(m, index, points, chain, events);
}

void fight_give(sim_match *m, int index, int points, sim_events *events) {
    give(m, index, points, -1, events);
}

// Worth more than a shot: these take driving.
static bool is_driven(sim_how how) {
    return how == SIM_BY_RAM || how == SIM_BY_WALL || how == SIM_BY_FALL || how == SIM_BY_BALL ||
           how == SIM_BY_WHEEL || how == SIM_BY_TRAM || how == SIM_BY_COMPACTOR;
}

static void count_wreck(sim_match *m, int victim, int by, sim_how how, sim_events *events) {
    sim_car *lost = &m->cars[victim];
    lost->deaths += 1;
    if (by == victim || by < 0) {
        add_points(m, victim, -50, 0, events);
    } else {
        sim_car *winner = &m->cars[by];
        int points = 100;
        if (is_driven(how)) {
            points += 50;
        }
        if (lost->streak >= 3) {
            points += 50;
        }
        winner->chain = winner->chain_left > 0 ? (uint8_t)b3MinInt(winner->chain + 1, 4) : 1;
        winner->chain_left = 6 * SIM_HZ;
        winner->wrecks += 1;
        winner->streak += winner->streak < 200 ? 1 : 0;
        add_points(m, by, points * winner->chain, winner->chain, events);
    }
    float whole = car_get_spec(lost->kind)->health;
    for (int i = 0; i < SIM_CARS; ++i) {
        if (i != by && i != victim && lost->damage_by[i] >= whole / 3.0f) {
            add_points(m, i, 40, 0, events);
        }
    }
    lost->streak = 0;
    lost->chain = 0;
    lost->chain_left = 0;
}

// ── Damage ─────────────────────────────────────────────────────────────────

// Pushes everything loose away, and hurts cars: less the further away.
static void explode(sim_match *m, b3Vec3 at, float wide, float damage, float push, int by,
                    int spare, sim_how how, sim_events *events) {
    sim_emit(m, events,
             (sim_event){.type = SIM_EVENT_EXPLODE,
                         .car = (int8_t)by,
                         .other = (int16_t)how,
                         .value = wide,
                         .where = at,
                         .normal = b3Vec3_axisY});
    for (int i = 0; i < m->prop_count; ++i) {
        b3BodyId body = m->props[i].body;
        if (m->props[i].gone > 0) {
            continue;
        }
        b3Vec3 away = b3Sub(b3ToVec3(b3Body_GetPosition(body)), at);
        float far = b3Length(away);
        if (far < wide * 1.4f) {
            float part = 1.0f - far / (wide * 1.4f);
            away = b3MulSV(1.0f / b3MaxFloat(far, 0.3f), away);
            away.y += 0.6f;
            float kick = push * 1.6f * part * b3Body_GetMass(body);
            b3Body_ApplyLinearImpulseToCenter(body, b3MulSV(kick, away), true);
        }
    }
    for (int i = 0; i < SIM_CARS; ++i) {
        sim_car *car = &m->cars[i];
        b3Vec3 away = b3Sub(car_middle(car), at);
        float far = b3Length(away);
        if (i == spare || far > wide + 1.0f) {
            continue;
        }
        float part = 1.0f - b3MaxFloat(far - 1.0f, 0.0f) / wide;
        away = b3MulSV(1.0f / b3MaxFloat(far, 0.3f), away);
        away.y = b3MaxFloat(away.y, 0.0f) + 0.55f;
        float kick = push * part * car_get_spec(car->kind)->mass;
        // A little beside the middle, so that it also turns.
        b3Pos where = b3OffsetPos(b3Body_GetWorldCenter(car->body),
                                  b3MulSV(-0.35f, b3Cross(away, b3Vec3_axisY)));
        b3Body_ApplyLinearImpulse(car->body, b3MulSV(kick, away), where, true);
        fight_hurt(m, i, by, damage * part, how, events);
    }
}

void fight_wreck(sim_match *m, int victim, int by, sim_how how, sim_events *events) {
    sim_car *car = &m->cars[victim];
    if (car->wrecked > 0) {
        return;
    }
    // Whoever pushed it off, or into something, gets the credit.
    if (by < 0 && car->last_by >= 0 && m->tick - car->last_tick < BLAME) {
        by = car->last_by;
    }
    crane_let_go(m, victim, events);
    car->wrecked = WRECKED;
    car->health = 0.0f;
    car->shield = 0;
    car->parry = 0;
    car->gummed = 0;
    special_drop(m, victim, events);
    for (int w = 0; w < SIM_WEAPONS; ++w) {
        car->ammo[w] = 0;
    }
    car->weapon = -1;
    sim_emit(m, events,
             (sim_event){.type = SIM_EVENT_WRECK,
                         .car = (int8_t)victim,
                         .other = (int16_t)by,
                         .value = (float)how,
                         .where = car->position,
                         .normal = b3Vec3_axisY});
    count_wreck(m, victim, by, how, events);
    if (how != SIM_BY_FALL || arena_get_spec(m->arena)->dry) {
        b3Vec3 up = {0.0f, 7.0f * car_get_spec(car->kind)->mass, 0.0f};
        b3Pos at = b3OffsetPos(b3Body_GetWorldCenter(car->body),
                               b3RotateVector(car->rotation, (b3Vec3){0.5f, 0.0f, 0.6f}));
        b3Body_ApplyLinearImpulse(car->body, up, at, true);
        explode(m, car_middle(car), 6.0f, 12.0f, 7.0f, by, victim, SIM_BY_BLAST, events);
    }
}

void fight_hurt(sim_match *m, int victim, int by, float amount, sim_how how, sim_events *events) {
    sim_car *car = &m->cars[victim];
    if (sim_is_out(car) || amount <= 0.0f || !in_play(m)) {
        return;
    }
    if (by >= 0 && by != victim) {
        car->last_by = (int8_t)by;
        car->last_tick = m->tick;
    }
    if (car->shield > 0) {
        sim_emit(m, events,
                 (sim_event){.type = SIM_EVENT_SAVED,
                             .car = (int8_t)victim,
                             .other = (int16_t)by,
                             .where = car->position});
        return;
    }
    amount = b3MinFloat(amount, car->health);
    car->health -= amount;
    car->special = b3MinFloat(car->special + SPECIAL_HURT * amount, 1.0f);
    if (by >= 0 && by != victim) {
        car->damage_by[by] += amount;
    }
    sim_emit(m, events,
             (sim_event){.type = SIM_EVENT_HURT,
                         .car = (int8_t)victim,
                         .other = (int16_t)by,
                         .value = amount,
                         .where = car->position,
                         .normal = b3Vec3_axisY});
    if (car->health <= 0.0f) {
        fight_wreck(m, victim, by, how, events);
    }
}

// ── What flies ─────────────────────────────────────────────────────────────

sim_shot *fight_new_shot(sim_match *m, int index, int kind) {
    for (int i = 0; i < SIM_SHOTS; ++i) {
        sim_shot *shot = &m->shots[i];
        if (!shot->live) {
            *shot = (sim_shot){.live = true,
                               .kind = (uint8_t)kind,
                               .owner = (int8_t)index,
                               .target = -1,
                               .on = -1,
                               .position = car_muzzle(&m->cars[index])};
            return shot;
        }
    }
    return nullptr;
}

// Lightning needs no time: from car to car, as long as the next one is near.
static void zap(sim_match *m, int index, sim_events *events) {
    b3Vec3 way, from = car_muzzle(&m->cars[index]);
    int lamp = lift_aim(m, index, from, ZAPPER_RANGE, &way);
    if (lamp >= 0) {
        b3Vec3 arc = b3Sub(lift_lamp(&m->boss, lamp), from);
        sim_emit(m, events,
                 (sim_event){.type = SIM_EVENT_ZAP,
                             .car = (int8_t)index,
                             .other = -1,
                             .value = b3Length(arc),
                             .where = from,
                             .normal = way});
        lift_hurt(m, lamp, ZAPPER_DAMAGE, events);
        return;
    }
    int victim = fight_aim(m, index, ZAPPER_RANGE, ZAPPER_CONE, &way);
    if (victim < 0) {
        sim_emit(m, events,
                 (sim_event){.type = SIM_EVENT_ZAP,
                             .car = (int8_t)index,
                             .other = -1,
                             .value = 9.0f,
                             .where = from,
                             .normal = car_nose(&m->cars[index])});
        return;
    }
    float damage = ZAPPER_DAMAGE;
    int by = index;
    uint32_t been = 1u << index;
    while (victim >= 0) {
        sim_car *car = &m->cars[victim];
        b3Vec3 to = car_middle(car), arc = b3Sub(to, from);
        sim_emit(m, events,
                 (sim_event){.type = SIM_EVENT_ZAP,
                             .car = (int8_t)by,
                             .other = (int16_t)victim,
                             .value = b3Length(arc),
                             .where = from,
                             .normal = b3Normalize(arc)});
        been |= 1u << victim;
        if (car->parry > 0 && by != victim) {
            // Thrown back: now it is this car's lightning, and it goes home.
            car->parry_wait = 0;
            sim_emit(m, events,
                     (sim_event){.type = SIM_EVENT_PARRY,
                                 .car = (int8_t)victim,
                                 .other = (int16_t)by,
                                 .value = 1.0f,
                                 .where = to,
                                 .normal = b3Neg(b3Normalize(arc))});
            int back = by;
            by = victim;
            from = to;
            been = 1u << victim;
            victim = !sim_is_out(&m->cars[back]) && m->cars[back].parry == 0 ? back : -1;
            continue;
        }
        if (car->shield == 0) {
            car->turbo *= ZAPPER_TURBO;
        }
        fight_hurt(m, victim, by, damage, SIM_BY_ZAPPER, events);
        damage *= ZAPPER_FADES;
        int next = -1;
        float best = ZAPPER_JUMP;
        for (int i = 0; i < SIM_CARS; ++i) {
            float far = b3Distance(car_middle(&m->cars[i]), to);
            if ((been & (1u << i)) == 0 && !sim_is_out(&m->cars[i]) && far < best &&
                plain_view(to, car_middle(&m->cars[i]))) {
                best = far;
                next = i;
            }
        }
        from = to;
        victim = next;
    }
}

// Whether a lamp of the lift is in its sights: then it is thrown so that it gets there. The
// lamps go along the dock with whoever hangs on it, and what falls has to be thrown higher.
static bool throw_at_lamp(const sim_match *m, int index, sim_shot *shot, float speed, float falls) {
    b3Vec3 way;
    int lamp = lift_aim(m, index, shot->position, GUN_RANGE, &way);
    if (lamp < 0) {
        return false;
    }
    float time = b3Distance(shot->position, lift_lamp(&m->boss, lamp)) / speed;
    shot->velocity = b3MulSV(speed, way);
    shot->velocity.x += m->cars[index].velocity.x;
    shot->velocity.y += 0.5f * falls * time;
    return true;
}

// Up over the walls, and down around whoever is nearest ahead, in sight or not.
static void volley(sim_match *m, int index) {
    const sim_car *car = &m->cars[index];
    b3Vec3 ahead = car_nose(car), goal = b3MulAdd(car->position, 40.0f, ahead), moves = b3Vec3_zero;
    float best = SKYROCKET_FAR;
    for (int i = 0; i < SIM_CARS; ++i) {
        b3Vec3 to = b3Sub(m->cars[i].position, car->position);
        float far = b3Length(to);
        if (i != index && !sim_is_out(&m->cars[i]) && far > 6.0f && far < best &&
            b3Dot(to, ahead) > 0.3f * far) {
            best = far;
            goal = m->cars[i].position;
            moves = m->cars[i].velocity;
        }
    }
    for (int i = 0; i < SKYROCKETS; ++i) {
        // The random numbers are drawn whether or not there is room for the shot.
        float x = 9.0f * (sim_random(m) - 0.5f), z = 9.0f * (sim_random(m) - 0.5f);
        sim_shot *shot = fight_new_shot(m, index, SIM_WEAPON_SKYROCKET);
        if (shot == nullptr) {
            continue;
        }
        float time = SKYROCKET_TIME + 0.16f * (float)i;
        shot->position = b3Add(car_middle(car), (b3Vec3){0.0f, 1.0f, 0.0f});
        shot->damage = SKYROCKET_DAMAGE;
        b3Vec3 to = b3Sub(b3MulAdd(goal, 0.5f * time, moves), shot->position);
        shot->velocity =
            (b3Vec3){(to.x + x) / time, to.y / time + 0.5f * SIM_GRAVITY * time, (to.z + z) / time};
        // At a lamp they go one after the other.
        throw_at_lamp(m, index, shot, 36.0f - 3.0f * (float)i, SIM_GRAVITY);
    }
}

const sim_shot *fight_remote(const sim_match *m, int index) {
    for (int i = 0; i < SIM_SHOTS; ++i) {
        const sim_shot *shot = &m->shots[i];
        if (shot->live && shot->kind == SIM_WEAPON_REMOTE && shot->owner == index) {
            return shot;
        }
    }
    return nullptr;
}

static void launch(sim_match *m, int index, sim_weapon kind, sim_events *events) {
    sim_car *car = &m->cars[index];
    b3Vec3 way = car_nose(car);
    if (car->ammo[kind] == 0) {
        return;
    }
    if (kind == SIM_WEAPON_ZAPPER || kind == SIM_WEAPON_SKYROCKET) {
        car->ammo[kind] -= 1;
        car->weapon_wait = WEAPON_EVERY;
        sim_emit(m, events,
                 (sim_event){.type = SIM_EVENT_LAUNCH,
                             .car = (int8_t)index,
                             .other = (int16_t)kind,
                             .where = car_muzzle(car),
                             .normal = way});
        if (kind == SIM_WEAPON_ZAPPER) {
            zap(m, index, events);
        } else {
            volley(m, index);
        }
        return;
    }
    sim_shot *shot = fight_new_shot(m, index, (int)kind);
    if (shot == nullptr) {
        return;
    }
    car->ammo[kind] -= 1;
    car->weapon_wait = WEAPON_EVERY;
    float along = b3MaxFloat(car->speed, 0.0f);
    float speed, falls = 0.0f;
    if (kind == SIM_WEAPON_ROCKET) {
        aim_gun(m, index, ROCKET_CONE, &way);
        speed = ROCKET_SPEED + along;
        shot->damage = ROCKET_DAMAGE;
    } else if (kind == SIM_WEAPON_SEEKER) {
        shot->target = (int8_t)fight_aim(m, index, 90.0f, SEEKER_CONE, &way);
        way = car_nose(car);
        speed = SEEKER_SPEED;
        shot->damage = SEEKER_DAMAGE;
    } else if (kind == SIM_WEAPON_GUM) {
        shot->position =
            b3MulAdd(car_middle(car), -car_get_spec(car->kind)->half_length - 0.5f, way);
        way = b3Normalize((b3Vec3){-way.x, 0.3f, -way.z});
        speed = 5.0f;
        shot->damage = GUM_DAMAGE;
    } else if (kind == SIM_WEAPON_REMOTE) {
        fight_aim(m, index, GUN_RANGE, ROCKET_CONE, &way);
        speed = REMOTE_SPEED + along;
        falls = REMOTE_FALLS;
        shot->damage = REMOTE_DAMAGE;
    } else {
        way = car_nose(car);
        way.y = 0.0f;
        way = b3LengthSquared(way) > 0.01f ? b3Normalize(way) : b3Vec3_axisZ;
        speed = PINBALL_SPEED + 0.5f * along;
        falls = SIM_GRAVITY;
        shot->damage = PINBALL_DAMAGE;
    }
    shot->velocity = b3MulSV(speed, way);
    if (kind != SIM_WEAPON_GUM && throw_at_lamp(m, index, shot, speed, falls)) {
        way = b3Normalize(shot->velocity);
    }
    sim_emit(m, events,
             (sim_event){.type = SIM_EVENT_LAUNCH,
                         .car = (int8_t)index,
                         .other = (int16_t)kind,
                         .where = shot->position,
                         .normal = way});
}

static void end_shot(sim_match *m, sim_shot *shot, b3Vec3 at, int direct, sim_events *events) {
    shot->live = false;
    if (shot->kind == SIM_WEAPON_GUM) {
        return; // it fell off, or never found a place: gum doesn't go bang
    }
    if (shot->kind == SIM_SHOT_HOOK) {
        special_hook(m, shot->owner, -1, at, events);
        return;
    }
    sim_how how = shot->kind == SIM_SHOT_PIP    ? SIM_BY_PIP
                  : shot->kind == SIM_SHOT_STAR ? SIM_BY_ROOF
                                                : (sim_how)(SIM_BY_ROCKET + shot->kind);
    if (direct >= 0) {
        fight_hurt(m, direct, shot->owner, shot->damage, how, events);
    }
    if (shot->kind == SIM_WEAPON_PINBALL) {
        // Parried back and forth it does ever more harm, but it doesn't push ever harder.
        float gained = b3MinFloat(shot->damage, PINBALL_DAMAGE + PINBALL_BOUNCES * PINBALL_GAIN);
        explode(m, at, 2.5f, 0.0f, 4.0f + 0.12f * gained, shot->owner, -1, how, events);
    } else {
        // Whoever was hit has had its damage; the others get a part. A remote does all
        // of its harm this way: it hits nobody, it waits.
        static const struct {
            float shows, push, wide, part;
        } BLAST[SIM_SHOT_KINDS] = {
            [SIM_WEAPON_ROCKET] = {5.0f, 8.0f, 5.0f, 0.5f},
            [SIM_WEAPON_SEEKER] = {3.5f, 5.0f, 5.0f, 0.5f},
            [SIM_WEAPON_REMOTE] = {REMOTE_WIDE, 11.0f, REMOTE_WIDE, 1.25f},
            [SIM_WEAPON_SKYROCKET] = {4.0f, 5.0f, 5.0f, 0.8f},
            [SIM_SHOT_PIP] = {1.8f, 2.5f, 2.0f, 0.5f},
            [SIM_SHOT_STAR] = {2.5f, 3.5f, 4.0f, 0.8f},
        };
        float wide = BLAST[shot->kind].wide;
        explode(m, at, BLAST[shot->kind].shows, 0.0f, BLAST[shot->kind].push, shot->owner, -1, how,
                events);
        for (int i = 0; i < SIM_CARS; ++i) {
            float far = b3Distance(car_middle(&m->cars[i]), at);
            if (i != direct && far < wide) {
                float own = i == shot->owner ? 0.4f : 1.0f;
                float amount = BLAST[shot->kind].part * shot->damage * (1.0f - far / wide);
                fight_hurt(m, i, shot->owner, own * b3MinFloat(amount, shot->damage), how, events);
            }
        }
    }
}

// Which car a shot passes close enough to, on its way from `from`: its index, or -1.
static int car_in_the_way(const sim_match *m, const sim_shot *shot, b3Vec3 step, float *part) {
    int best = -1;
    float length = b3LengthSquared(step);
    for (int i = 0; i < SIM_CARS; ++i) {
        const sim_car *car = &m->cars[i];
        // Not its own, until it could have come back.
        if (sim_is_out(car) || (i == shot->owner && shot->bounces == 0)) {
            continue;
        }
        b3Vec3 to = b3Sub(car_middle(car), shot->position);
        float t = length > 0.0f ? b3ClampFloat(b3Dot(to, step) / length, 0.0f, 1.0f) : 0.0f;
        if (b3DistanceSquared(to, b3MulSV(t, step)) < HIT_RADIUS * HIT_RADIUS && t <= *part) {
            *part = t;
            best = i;
        }
    }
    return best;
}

static bool parried(sim_match *m, sim_shot *shot, int index, sim_events *events) {
    sim_car *car = &m->cars[index];
    if (car->parry == 0) {
        return false;
    }
    int back = shot->owner;
    b3Vec3 way = b3Neg(b3Normalize(shot->velocity));
    if (back != index && !sim_is_out(&m->cars[back])) {
        way = b3Normalize(b3Sub(car_middle(&m->cars[back]), car_middle(car)));
    }
    float speed = b3Length(shot->velocity) * 1.2f;
    if (shot->kind == SIM_WEAPON_PINBALL) {
        way.y = 0.0f;
        way = b3Normalize(way);
    }
    shot->owner = (int8_t)index;
    shot->target = (int8_t)(back == index ? -1 : back);
    shot->bounces = 0;
    shot->age = 0;
    shot->damage *= 1.3f;
    shot->velocity = b3MulSV(speed, way);
    shot->position = b3MulAdd(car_middle(car), 2.4f, way);
    car->parry_wait = 0; // done well, so do it again
    sim_emit(m, events,
             (sim_event){.type = SIM_EVENT_PARRY,
                         .car = (int8_t)index,
                         .other = (int16_t)back,
                         .value = 1.0f,
                         .where = shot->position,
                         .normal = way});
    return true;
}

static void steer_seeker(sim_match *m, sim_shot *shot) {
    b3Vec3 way = b3Normalize(shot->velocity);
    b3Vec3 want = way, lamp;
    if (lift_find(m, shot->owner, shot->position, &lamp)) {
        want = b3Normalize(b3Sub(lamp, shot->position));
    } else if (shot->target >= 0 && !sim_is_out(&m->cars[shot->target])) {
        want = b3Normalize(b3Sub(car_middle(&m->cars[shot->target]), shot->position));
    } else {
        want.y = 0.0f;
    }
    // Not into the ground.
    float fraction;
    b3Vec3 normal, down = {way.x * 1.5f, -1.3f, way.z * 1.5f};
    if (sim_look(shot->position, down, &fraction, &normal) && normal.y > 0.5f) {
        want.y = b3MaxFloat(want.y, 0.5f * (0.7f - fraction));
    }
    b3Vec3 off = b3MulSub(want, b3Dot(want, way), way);
    float size = b3Length(off);
    if (size > 0.001f) {
        float most = shot->kind == SIM_SHOT_PIP ? PIP_TURN : SEEKER_TURN;
        float turn = b3MinFloat(most * SIM_DT, size);
        way = b3Normalize(b3MulAdd(way, turn / size, off));
    }
    shot->velocity = b3MulSV(b3Length(shot->velocity), way);
}

static void bounce(sim_match *m, sim_shot *shot, b3Vec3 at, b3Vec3 normal, sim_events *events) {
    float into = b3Dot(shot->velocity, normal);
    if (normal.y > 0.5f) {
        // The floor: it rolls on.
        shot->velocity = b3MulSub(shot->velocity, into, normal);
        shot->position = b3MulAdd(at, 0.42f, normal);
        return;
    }
    shot->velocity = b3MulSub(shot->velocity, 2.0f * into, normal);
    shot->position = b3MulAdd(at, 0.42f, normal);
    shot->bounces += 1;
    shot->damage += PINBALL_GAIN;
    sim_emit(m, events,
             (sim_event){.type = SIM_EVENT_BOUNCE,
                         .car = shot->owner,
                         .other = -1,
                         .value = (float)shot->bounces,
                         .where = at,
                         .normal = normal});
}

// Gum on the road, or a remote on whatever it hit.
static void stick(sim_match *m, sim_shot *shot, b3Vec3 at, b3Vec3 normal, int on,
                  sim_events *events) {
    shot->stuck = true;
    shot->on = (int8_t)on;
    shot->age = 0;
    shot->position = at;
    shot->normal = normal;
    shot->velocity = b3Vec3_zero;
    if (on >= 0) {
        const sim_car *car = &m->cars[on];
        shot->normal = b3InvRotateVector(car->rotation, b3Sub(at, car->position));
    }
    sim_emit(m, events,
             (sim_event){.type = SIM_EVENT_STICK,
                         .car = shot->owner,
                         .other = (int16_t)on,
                         .value = (float)shot->kind,
                         .where = at,
                         .normal = normal});
}

static void wait_in_gum(sim_match *m, sim_shot *shot, sim_events *events) {
    if (shot->age > GUM_LASTS) {
        shot->live = false;
        return;
    }
    for (int i = 0; i < SIM_CARS; ++i) {
        sim_car *car = &m->cars[i];
        b3Vec3 off = b3Sub(car->position, shot->position);
        // Whoever laid it has a second to get away.
        if (sim_is_out(car) || car->grounded == 0 || car->gummed > 0 || b3AbsFloat(off.y) > 1.2f ||
            off.x * off.x + off.z * off.z > GUM_REACH * GUM_REACH ||
            (i == shot->owner && shot->age < SIM_HZ)) {
            continue;
        }
        shot->live = false;
        if (car->shield == 0) {
            car->gummed = GUM_HOLDS;
        }
        sim_emit(m, events,
                 (sim_event){.type = SIM_EVENT_STICK,
                             .car = shot->owner,
                             .other = (int16_t)(car->gummed > 0 ? i : -1), // not with a shield
                             .value = (float)SIM_WEAPON_GUM,
                             .where = shot->position,
                             .normal = shot->normal});
        fight_hurt(m, i, shot->owner, shot->damage, SIM_BY_GUM, events);
        return;
    }
}

static void wait_to_go_off(sim_match *m, sim_shot *shot, sim_events *events) {
    if (shot->on >= 0) {
        const sim_car *car = &m->cars[shot->on];
        if (sim_is_out(car)) {
            end_shot(m, shot, shot->position, -1, events);
            return;
        }
        shot->position = b3Add(car->position, b3RotateVector(car->rotation, shot->normal));
    }
    if (shot->age > REMOTE_LASTS) {
        end_shot(m, shot, shot->position, -1, events);
    }
}

static void move_shot(sim_match *m, sim_shot *shot, sim_events *events) {
    static const uint16_t LIFE[SIM_SHOT_KINDS] = {
        [SIM_WEAPON_ROCKET] = 150,    [SIM_WEAPON_SEEKER] = 300, [SIM_WEAPON_PINBALL] = 420,
        [SIM_WEAPON_GUM] = 300,       [SIM_WEAPON_ZAPPER] = 0,   [SIM_WEAPON_REMOTE] = 300,
        [SIM_WEAPON_SKYROCKET] = 420, [SIM_SHOT_PIP] = 260,      [SIM_SHOT_HOOK] = HOOK_LIFE,
        [SIM_SHOT_STAR] = 200,
    };
    shot->age += 1;
    if (shot->stuck) {
        if (shot->kind == SIM_WEAPON_GUM) {
            wait_in_gum(m, shot, events);
        } else {
            wait_to_go_off(m, shot, events);
        }
        return;
    }
    if (shot->kind == SIM_WEAPON_SEEKER || shot->kind == SIM_SHOT_PIP) {
        steer_seeker(m, shot);
    } else if (shot->kind == SIM_WEAPON_REMOTE) {
        shot->velocity.y -= REMOTE_FALLS * SIM_DT;
    } else if (shot->kind != SIM_WEAPON_ROCKET && shot->kind != SIM_SHOT_HOOK) {
        shot->velocity.y -= SIM_GRAVITY * SIM_DT;
    }
    b3Vec3 step = b3MulSV(SIM_DT, shot->velocity);
    // A pinball has a size: its middle stops before the wall.
    float size = shot->kind == SIM_WEAPON_PINBALL ? 0.42f : 0.0f;
    float length = b3Length(step);
    b3Vec3 reach = b3MulSV((length + size) / b3MaxFloat(length, 0.001f), step);

    b3QueryFilter filter = b3DefaultQueryFilter();
    bool through = size > 0.0f || shot->kind == SIM_WEAPON_GUM; // loose things don't stop it
    filter.maskBits = SIM_CATEGORY_WORLD | (through ? 0 : SIM_CATEGORY_PROP) |
                      (shot->kind == SIM_WEAPON_GUM ? 0 : SIM_CATEGORY_TRAM);
    b3RayResult ray = b3World_CastRayClosest(m->world, b3ToPos(shot->position), reach, filter);
    float part = ray.hit ? ray.fraction : 1.0f;
    int car = shot->kind == SIM_WEAPON_GUM ? -1 : car_in_the_way(m, shot, step, &part);
    if (car >= 0) {
        b3Vec3 at = b3MulAdd(shot->position, part, step);
        if (parried(m, shot, car, events)) {
            return;
        }
        if (shot->kind == SIM_WEAPON_REMOTE) {
            // It ends up on the car's skin, not somewhere near it.
            b3Vec3 out = b3Normalize(b3Sub(at, car_middle(&m->cars[car])));
            stick(m, shot, b3MulAdd(car_middle(&m->cars[car]), 0.75f, out), out, car, events);
        } else if (shot->kind == SIM_SHOT_HOOK) {
            shot->live = false;
            special_hook(m, shot->owner, car, at, events);
        } else {
            end_shot(m, shot, at, car, events);
        }
        return;
    }
    if (shot->kind != SIM_WEAPON_GUM && shot->kind != SIM_SHOT_HOOK &&
        wheel_in_the_way(m, shot->position, step)) {
        wheel_hurt(m, shot->owner, shot->damage, events);
        end_shot(m, shot, shot->position, -1, events);
        return;
    }
    int lamp = lift_in_the_way(m, shot->owner, shot->position, step);
    if (lamp >= 0 && shot->kind != SIM_WEAPON_GUM && shot->kind != SIM_SHOT_HOOK) {
        lift_hurt(m, lamp, shot->damage, events);
        end_shot(m, shot, shot->position, -1, events);
        return;
    }
    if (ray.hit && shot->kind == SIM_WEAPON_GUM && ray.normal.y < 0.5f) {
        // Off a wall, it drops.
        shot->velocity = (b3Vec3){0.0f, b3MinFloat(shot->velocity.y, 0.0f), 0.0f};
        shot->position = b3MulAdd(b3ToVec3(ray.point), 0.1f, ray.normal);
        return;
    }
    // A remote would stay behind in the air when the tram goes on, so there it goes off.
    bool moves = ray.hit && (b3Shape_GetFilter(ray.shapeId).categoryBits & SIM_CATEGORY_TRAM) != 0;
    if (ray.hit && !moves && (shot->kind == SIM_WEAPON_GUM || shot->kind == SIM_WEAPON_REMOTE)) {
        stick(m, shot, b3ToVec3(ray.point), ray.normal, -1, events);
        return;
    }
    if (ray.hit) {
        b3Vec3 at = b3ToVec3(ray.point);
        if (shot->kind != SIM_WEAPON_PINBALL || shot->bounces >= PINBALL_BOUNCES) {
            end_shot(m, shot, b3MulAdd(at, 0.1f, ray.normal), -1, events);
            return;
        }
        bounce(m, shot, at, ray.normal, events);
    } else {
        shot->position = b3Add(shot->position, step);
    }
    if (shot->age > LIFE[shot->kind] || shot->position.y < arena_get_spec(m->arena)->fall) {
        end_shot(m, shot, shot->position, -1, events);
    }
}

// ── What a player does ─────────────────────────────────────────────────────

static void fire_gun(sim_match *m, int index, sim_events *events) {
    sim_car *car = &m->cars[index];
    b3Vec3 way, from = car_muzzle(car);
    int at = aim_gun(m, index, GUN_CONE, &way);
    b3QueryFilter filter = b3DefaultQueryFilter();
    filter.maskBits = ~((SIM_CATEGORY_CAR << index) | SIM_CATEGORY_GHOST);
    b3RayResult ray =
        b3World_CastRayClosest(m->world, b3ToPos(from), b3MulSV(GUN_RANGE, way), filter);
    sim_event event = {.type = SIM_EVENT_SHOT,
                       .car = (int8_t)index,
                       .other = -1,
                       .value = GUN_RANGE,
                       .where = from,
                       .normal = way};
    int hurt = -1;
    if (ray.hit) {
        event.value = ray.fraction * GUN_RANGE;
        b3BodyId body = b3Shape_GetBody(ray.shapeId);
        int tag = (int)(uintptr_t)b3Body_GetUserData(body);
        if (tag >= SIM_TAG_CAR && tag < SIM_TAG_CAR + SIM_CARS) {
            hurt = tag - SIM_TAG_CAR;
            event.other = (int16_t)hurt;
        } else if (tag >= SIM_TAG_PROP) {
            b3Body_ApplyLinearImpulse(body, b3MulSV(60.0f, way), ray.point, true);
        }
    }
    bool at_wheel = at == AT_HUB && !ray.hit;
    if (at_wheel) {
        event.value = b3Distance(from, WHEEL_HUB);
    }
    int lamp = at >= AT_LAMP && at < AT_HUB ? at - AT_LAMP : -1;
    if (lamp >= 0) {
        float far = b3Distance(from, lift_lamp(&m->boss, lamp));
        lamp = far < event.value ? lamp : -1;
        event.value = b3MinFloat(far, event.value);
    }
    sim_emit(m, events, event);
    if (lamp >= 0) {
        lift_hurt(m, lamp, GUN_DAMAGE, events);
    } else if (hurt >= 0) {
        fight_hurt(m, hurt, index, GUN_DAMAGE, SIM_BY_GUN, events);
    } else if (at_wheel) {
        wheel_hurt(m, index, GUN_DAMAGE, events);
    }
}

// One can choose what one has rounds for, and a remote that is out.
static bool can_use(const sim_match *m, int index, int w) {
    return m->cars[index].ammo[w] > 0 ||
           (w == SIM_WEAPON_REMOTE && fight_remote(m, index) != nullptr);
}

static void choose(sim_match *m, int index, int by) {
    sim_car *car = &m->cars[index];
    int from = car->weapon < 0 ? 0 : car->weapon;
    for (int i = by == 0 ? 0 : 1; i <= SIM_WEAPONS; ++i) {
        int w = (from + (by < 0 ? -i : i) + 2 * SIM_WEAPONS) % SIM_WEAPONS;
        if (can_use(m, index, w)) {
            car->weapon = (int8_t)w;
            return;
        }
    }
    car->weapon = -1;
}

// Stuck in gum: hardly moving, until it snaps, or until the springs tear it loose.
static void crawl(sim_match *m, int index, sim_events *events) {
    sim_car *car = &m->cars[index];
    b3Vec3 v = car->velocity;
    bool hopped = car->grounded == 0;
    car->gummed = hopped ? 0 : car->gummed - 1;
    if (car->gummed > 0) {
        float speed = sqrtf(v.x * v.x + v.z * v.z);
        float keep = speed > GUM_CRAWL ? b3MaxFloat(0.86f, GUM_CRAWL / speed) : 1.0f;
        b3Body_SetLinearVelocity(car->body, (b3Vec3){v.x * keep, v.y, v.z * keep});
        return;
    }
    if (!hopped) {
        b3Vec3 push = b3MulSV(GUM_SNAP * (car->drive < 0.0f ? -1.0f : 1.0f), car_nose(car));
        b3Body_SetLinearVelocity(car->body, b3Add(v, push));
    }
    sim_emit(m, events,
             (sim_event){.type = SIM_EVENT_SNAP,
                         .car = (int8_t)index,
                         .other = -1,
                         .where = car->position,
                         .normal = car_nose(car)});
}

void fight_act(sim_match *m, int index, const sim_input *input, sim_events *events) {
    sim_car *car = &m->cars[index];
    // car->buttons is still the last tick's: car_drive() sets it after this.
    uint16_t pressed = input->buttons & (uint16_t)~car->buttons;

    car->gun_wait -= car->gun_wait > 0 ? 1 : 0;
    car->weapon_wait -= car->weapon_wait > 0 ? 1 : 0;
    car->parry -= car->parry > 0 ? 1 : 0;
    car->parry_wait -= car->parry_wait > 0 ? 1 : 0;
    car->shield -= car->shield > 0 ? 1 : 0;
    car->chain_left -= car->chain_left > 0 ? 1 : 0;
    for (int i = 0; i < SIM_CARS; ++i) {
        car->ram_wait[i] -= car->ram_wait[i] > 0 ? 1 : 0;
        car->touched[i] -= car->touched[i] > 0 ? 1 : 0;
    }

    bool firing = (input->buttons & SIM_BUTTON_FIRE) != 0 && !car->jammed;
    if (firing && car->gun_wait == 0) {
        car->gun_wait = GUN_EVERY;
        car->heat += GUN_HEAT;
        fire_gun(m, index, events);
        if (car->heat >= 1.0f) {
            car->heat = 1.0f;
            car->jammed = true;
            sim_emit(m, events,
                     (sim_event){.type = SIM_EVENT_JAM,
                                 .car = (int8_t)index,
                                 .other = -1,
                                 .where = car->position});
        }
    } else if (!firing) {
        car->heat = b3MaxFloat(car->heat - GUN_COOL * SIM_DT, 0.0f);
        car->jammed = car->jammed && car->heat > 0.35f;
    }

    if (pressed & SIM_BUTTON_NEXT) {
        choose(m, index, 1);
    }
    if (pressed & SIM_BUTTON_PREVIOUS) {
        choose(m, index, -1);
    }
    for (int w = 0, nth = 0; w < SIM_WEAPONS; ++w) {
        if (can_use(m, index, w)) {
            if (nth < SIM_CARRIED && (pressed & (SIM_BUTTON_FIRST << nth))) {
                car->weapon = (int8_t)w;
            }
            nth += 1;
        }
    }
    if ((pressed & SIM_BUTTON_WEAPON) && car->weapon >= 0 && car->weapon_wait == 0) {
        const sim_shot *remote =
            car->weapon == SIM_WEAPON_REMOTE ? fight_remote(m, index) : nullptr;
        if (remote != nullptr) {
            car->weapon_wait = WEAPON_EVERY;
            end_shot(m, &m->shots[remote - m->shots], remote->position, -1, events);
        } else {
            launch(m, index, (sim_weapon)car->weapon, events);
        }
    }
    // What is used up makes room for the next: also a remote that went off by itself.
    // And a remote that is out can always be reached, also after a wreck.
    if (car->weapon < 0) {
        choose(m, index, 0);
    } else if (!can_use(m, index, car->weapon)) {
        choose(m, index, 1);
    }
    if (car->gummed > 0) {
        crawl(m, index, events);
    }
    special_act(m, index, (pressed & SIM_BUTTON_SPECIAL) != 0, events);
    if ((pressed & SIM_BUTTON_PARRY) && car->parry_wait == 0) {
        car->parry = PARRY_TICKS;
        car->parry_wait = PARRY_WAIT;
        sim_emit(m, events,
                 (sim_event){.type = SIM_EVENT_PARRY,
                             .car = (int8_t)index,
                             .other = -1,
                             .where = car->position,
                             .normal = car_nose(car)});
    }
}

// ── Rams ───────────────────────────────────────────────────────────────────

// How much a hit there hurts: into the side most, on the nose least.
static float weak_spot(const sim_car *car, b3Vec3 towards) {
    float ahead = b3Dot(car_nose(car), towards);
    return ahead > 0.7f ? 0.6f : ahead < -0.7f ? 0.95f : 1.3f;
}

// A remote stuck to one of them is now stuck to the other.
static void pass_on(sim_match *m, int a, int b, b3Vec3 across, sim_events *events) {
    for (int i = 0; i < SIM_SHOTS; ++i) {
        sim_shot *shot = &m->shots[i];
        if (!shot->live || shot->kind != SIM_WEAPON_REMOTE || !shot->stuck ||
            (shot->on != a && shot->on != b)) {
            continue;
        }
        int to = shot->on == a ? b : a;
        b3Vec3 out = to == b ? b3Neg(across) : across;
        uint16_t age = shot->age; // passing it on doesn't win time
        stick(m, shot, b3MulAdd(car_middle(&m->cars[to]), 0.75f, out), out, to, events);
        shot->age = age;
    }
}

// Who is behind it when `other` runs into `index`: whoever spat one of the two out.
static int find_shover(const sim_match *m, int index, int other) {
    const sim_car *flies = &m->cars[other];
    if (flies->spat > 0 && flies->spat_by != index) {
        return flies->spat_by;
    }
    return m->cars[index].spat > 0 ? m->cars[index].spat_by : other;
}

static void ram(sim_match *m, int a, int b, const b3Vec3 before[SIM_CARS], float closing,
                sim_events *events) {
    sim_car *cars[2] = {&m->cars[a], &m->cars[b]};
    if (cars[0]->ram_wait[b] > 0 || closing < RAM_FROM || sim_is_out(cars[0]) ||
        sim_is_out(cars[1])) {
        return;
    }
    cars[0]->ram_wait[b] = RAM_WAIT;
    cars[1]->ram_wait[a] = RAM_WAIT;
    b3Vec3 across = b3Normalize(b3Sub(cars[1]->position, cars[0]->position));
    // Whose speed it was, 0 .. 1 each: who brings it takes less.
    float push[2] = {b3MaxFloat(b3Dot(before[a], across), 0.0f) + 0.5f,
                     b3MaxFloat(-b3Dot(before[b], across), 0.0f) + 0.5f};
    float both = push[0] + push[1];
    for (int i = 0; i < 2; ++i) {
        sim_car *car = cars[i], *other = cars[1 - i];
        float mass = car_get_spec(other->kind)->mass / car_get_spec(car->kind)->mass;
        float share = 0.35f + 1.1f * push[1 - i] / both;
        float damage = (closing - RAM_FROM) * RAM_DAMAGE * share * sqrtf(mass) *
                       weak_spot(car, i == 0 ? across : b3Neg(across));
        if (car->parry > 0) {
            damage = 0.0f;
        }
        if (other->parry > 0) {
            damage *= 1.8f;
        }
        if (special_burns(other)) {
            damage *= BURN_RAM;
        } else if (other->boosting) {
            damage *= 1.25f;
        }
        if (special_burns(car)) {
            damage *= BURN_TAKES;
        }
        int by = find_shover(m, i == 0 ? a : b, i == 0 ? b : a);
        sim_how how = by == (i == 0 ? b : a) ? SIM_BY_RAM : SIM_BY_COMPACTOR;
        if (by == other->spat_by && other->spat > 0) {
            damage = b3MaxFloat(damage, SPAT_DAMAGE);
        }
        fight_hurt(m, i == 0 ? a : b, by, b3MinFloat(damage, RAM_MOST), how, events);
    }
    pass_on(m, a, b, across, events);
    for (int i = 0; i < 2; ++i) {
        if (cars[i]->parry > 0 && cars[1 - i]->parry == 0) {
            b3Vec3 way = i == 0 ? across : b3Neg(across);
            way.y = 0.4f;
            float kick = 9.0f * car_get_spec(cars[1 - i]->kind)->mass;
            b3Body_ApplyLinearImpulseToCenter(cars[1 - i]->body, b3MulSV(kick, way), true);
            cars[i]->parry_wait = 0;
            sim_emit(m, events,
                     (sim_event){.type = SIM_EVENT_PARRY,
                                 .car = (int8_t)(i == 0 ? a : b),
                                 .other = (int16_t)(i == 0 ? b : a),
                                 .value = 1.0f,
                                 .where = cars[i]->position,
                                 .normal = way});
        }
    }
}

// How fast two cars came together. The hit's own speed is along its normal, which says
// little when a flat nose gets under someone: then what counts is how fast that was
// level with the ground. Brushing past stays harmless either way.
static float closing_speed(b3Vec3 a, b3Vec3 b, const sim_event *hit) {
    b3Vec3 speed = b3Sub(a, b);
    b3Vec3 level = {hit->normal.x, 0.0f, hit->normal.z};
    float length = b3Length(level);
    float into = hit->value * 1.5f;
    if (length > 0.1f) { // or else one landed on the other
        into = b3MaxFloat(into, b3AbsFloat(b3Dot(speed, level)) / length);
    }
    return b3MinFloat(b3Length(speed), into);
}

void fight_rams(sim_match *m, const b3Vec3 before[SIM_CARS], const sim_events *hits,
                sim_events *events) {
    for (int i = 0; i < hits->count; ++i) {
        const sim_event *hit = &hits->list[i];
        if (hit->type == SIM_EVENT_BALL) {
            special_ball_hit(m, hit, events);
        }
        if (hit->type != SIM_EVENT_HIT) {
            continue;
        }
        int a = hit->car, b = hit->other - SIM_TAG_CAR;
        if (b >= 0 && b < SIM_CARS) {
            if (sim_is_out(&m->cars[a]) || sim_is_out(&m->cars[b])) {
                continue; // a burnt-out hull is only in the way
            }
            m->cars[a].touched[b] = m->cars[b].touched[a] = 30;
            if (crane_holds(m, a) && crane_holds(m, b)) {
                continue; // they swing against each other
            }
            // Any shove counts, if it ends in the sea.
            m->cars[a].last_by = (int8_t)find_shover(m, a, b);
            m->cars[b].last_by = (int8_t)find_shover(m, b, a);
            m->cars[a].last_tick = m->cars[b].last_tick = m->tick;
            ram(m, a, b, before, closing_speed(before[a], before[b], hit), events);
        } else if (hit->other == -1 && hit->value > WALL_FROM) {
            // Your own bad driving costs nothing. Being thrown does.
            sim_car *car = &m->cars[a];
            if (car->last_by >= 0 && m->tick - car->last_tick < 90) {
                fight_hurt(m, a, car->last_by, (hit->value - WALL_FROM) * WALL_DAMAGE, SIM_BY_WALL,
                           events);
            }
        }
    }
}

// Two cars that race past each other and don't touch: this is the moment they are nearest.
void fight_near_misses(sim_match *m, sim_events *events) {
    for (int a = 0; a < SIM_CARS; ++a) {
        for (int b = a + 1; b < SIM_CARS; ++b) {
            sim_car *cars[] = {&m->cars[a], &m->cars[b]};
            b3Vec3 off = b3Sub(cars[1]->position, cars[0]->position);
            b3Vec3 past = b3Sub(cars[1]->velocity, cars[0]->velocity);
            float now = b3Dot(off, past);
            float then = b3Dot(b3MulAdd(off, -SIM_DT, past), past);
            if (then >= 0.0f || now < 0.0f || b3Length(off) > CLOSE_BY ||
                b3Length(past) < CLOSE_FAST || cars[0]->touched[b] > 0 || sim_is_out(cars[0]) ||
                sim_is_out(cars[1])) {
                continue;
            }
            cars[0]->touched[b] = cars[1]->touched[a] = 30; // that was it: not twice in a turn
            for (int i = 0; i < 2; ++i) {
                cars[i]->turbo = b3MinFloat(cars[i]->turbo + TURBO_CLOSE, 1.0f);
                sim_emit(m, events,
                         (sim_event){.type = SIM_EVENT_CLOSE,
                                     .car = (int8_t)(i == 0 ? a : b),
                                     .other = (int8_t)(i == 0 ? b : a),
                                     .where = cars[i]->position,
                                     .value = b3Length(off)});
            }
        }
    }
}

// ── Pickups ────────────────────────────────────────────────────────────────

static uint8_t draw_pickup(sim_match *m, bool good) {
    // How often each comes: weak ones everywhere, strong ones where it is dangerous.
    static const uint8_t OFTEN[2][SIM_PICKUP_KINDS] = {
        {[SIM_WEAPON_ROCKET] = 13,
         [SIM_WEAPON_SEEKER] = 20,
         [SIM_WEAPON_PINBALL] = 17,
         [SIM_WEAPON_GUM] = 14,
         [SIM_WEAPON_ZAPPER] = 7,
         [SIM_WEAPON_REMOTE] = 7,
         [SIM_WEAPON_SKYROCKET] = 4,
         [SIM_PICKUP_TURBO] = 10,
         [SIM_PICKUP_REPAIR] = 8},
        {[SIM_WEAPON_ROCKET] = 20,
         [SIM_WEAPON_ZAPPER] = 14,
         [SIM_WEAPON_REMOTE] = 14,
         [SIM_WEAPON_SKYROCKET] = 12,
         [SIM_PICKUP_REPAIR] = 20,
         [SIM_PICKUP_SHIELD] = 12,
         [SIM_PICKUP_JACKPOT] = 8},
    };
    int left = (int)(sim_random(m) * 100.0f);
    for (int kind = 0; kind < SIM_PICKUP_KINDS; ++kind) {
        left -= OFTEN[good][kind];
        if (left < 0) {
            return (uint8_t)kind;
        }
    }
    return SIM_PICKUP_REPAIR;
}

// Whether the car that is nearest to `place` is far behind the leader.
static bool is_for_the_last(const sim_match *m, const float place[3]) {
    int nearest = -1, best = 0;
    float nearest_far = 0.0f;
    for (int i = 0; i < SIM_CARS; ++i) {
        const sim_car *car = &m->cars[i];
        best = b3MaxInt(best, car->score);
        float x = car->position.x - place[0], z = car->position.z - place[2];
        float far = x * x + z * z;
        if (!sim_is_out(car) && (nearest < 0 || far < nearest_far)) {
            nearest = i;
            nearest_far = far;
        }
    }
    return nearest >= 0 && best - m->cars[nearest].score >= FAR_BEHIND;
}

// Room for one more kind: what has the fewest rounds goes, but not what is chosen.
static void make_room(sim_car *car, int kind) {
    int kinds = 0, least = -1;
    for (int w = 0; w < SIM_WEAPONS; ++w) {
        if (car->ammo[w] == 0 || w == kind) {
            continue;
        }
        kinds += 1;
        if (w != car->weapon && (least < 0 || car->ammo[w] < car->ammo[least])) {
            least = w;
        }
    }
    if (kinds >= SIM_CARRIED && least >= 0) {
        car->ammo[least] = 0;
    }
}

static bool take(sim_car *car, uint8_t kind) {
    static const uint8_t GIVES[SIM_WEAPONS] = {
        [SIM_WEAPON_ROCKET] = 2,    [SIM_WEAPON_SEEKER] = 2, [SIM_WEAPON_PINBALL] = 2,
        [SIM_WEAPON_GUM] = 3,       [SIM_WEAPON_ZAPPER] = 2, [SIM_WEAPON_REMOTE] = 1,
        [SIM_WEAPON_SKYROCKET] = 1,
    };
    float whole = car_get_spec(car->kind)->health;
    if (kind < SIM_WEAPONS) {
        if (car->ammo[kind] >= 6) {
            return false;
        }
        make_room(car, kind);
        car->ammo[kind] = (uint8_t)b3MinInt(car->ammo[kind] + GIVES[kind], 6);
        car->weapon = car->weapon < 0 ? (int8_t)kind : car->weapon;
        return true;
    }
    if (kind == SIM_PICKUP_REPAIR) {
        if (car->health >= whole) {
            return false;
        }
        car->health = b3MinFloat(car->health + 0.45f * whole, whole);
    } else if (kind == SIM_PICKUP_TURBO) {
        if (car->turbo >= 1.0f) {
            return false;
        }
        car->turbo = 1.0f;
    } else {
        car->shield = SHIELD_TICKS;
    }
    return true;
}

static void hand_out(sim_match *m, sim_events *events) {
    const arena_spec *arena = arena_get_spec(m->arena);
    for (int p = 0; p < m->pickup_count; ++p) {
        sim_pickup *pickup = &m->pickups[p];
        const arena_pickup *place = &arena->pickups[p];
        if (pickup->wait > 0) {
            if (--pickup->wait == 0) {
                // Who is far behind finds a strong one every other time.
                bool good =
                    place->good || (is_for_the_last(m, place->position) && sim_random(m) < 0.5f);
                pickup->kind = draw_pickup(m, good);
            }
            continue;
        }
        // Whoever is nearest, so that no seat is first.
        int best = -1;
        float best_far = PICKUP_REACH * PICKUP_REACH;
        for (int i = 0; i < SIM_CARS; ++i) {
            const sim_car *car = &m->cars[i];
            float x = car->position.x - place->position[0];
            float y = car->position.y - place->position[1];
            float z = car->position.z - place->position[2];
            float far = x * x + z * z;
            if (!sim_is_out(car) && b3AbsFloat(y) < 2.2f && far < best_far) {
                best_far = far;
                best = i;
            }
        }
        bool taken =
            best >= 0 && (pickup->kind == SIM_PICKUP_JACKPOT ? jackpot_pull(m, best, events)
                                                             : take(&m->cars[best], pickup->kind));
        if (taken) {
            pickup->wait = place->good ? PICKUP_BACK_GOOD : PICKUP_BACK;
            sim_emit(
                m, events,
                (sim_event){.type = SIM_EVENT_PICKUP,
                            .car = (int8_t)best,
                            .other = (int16_t)pickup->kind,
                            .where = {place->position[0], place->position[1], place->position[2]}});
        }
    }
}

// ── All of it ──────────────────────────────────────────────────────────────

void fight_start(sim_match *m) {
    const arena_spec *arena = arena_get_spec(m->arena);
    m->pickup_count = b3MinInt(arena->pickup_count, SIM_PICKUPS);
    for (int p = 0; p < m->pickup_count; ++p) {
        m->pickups[p].kind = draw_pickup(m, arena->pickups[p].good);
    }
    for (int i = 0; i < SIM_CARS; ++i) {
        sim_car *car = &m->cars[i];
        car->health = car_get_spec(car->kind)->health;
        car->weapon = -1;
        car->last_by = -1;
        car->hooked = -1;
        car->meal = car->inside = -1;
        car->special = SPECIAL_START;
    }
}

void fight_move(sim_match *m, sim_events *events) {
    for (int i = 0; i < SIM_SHOTS; ++i) {
        if (m->shots[i].live) {
            move_shot(m, &m->shots[i], events);
        }
    }
    special_burn(m, events);
    special_roll(m, events);
    jackpot_step(m, events);
    hand_out(m, events);
}
