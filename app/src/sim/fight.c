// fight.c — see fight.h. Rockets and the like are points that move in straight
// lines from tick to tick, not bodies: a ray tells what is in the way.

#include "sim/fight.h"

#include <math.h>

#include "sim/drive.h"
#include "sim/tuning.h"

float sim_random(sim_match *m) {
    uint32_t r = m->random;
    r ^= r << 13;
    r ^= r >> 17;
    r ^= r << 5;
    m->random = r;
    return (float)(r >> 8) / 16777216.0f;
}

static b3Vec3 middle(const sim_car *car) {
    return b3MulAdd(car->position, 0.7f, b3Vec3_axisY);
}

static b3Vec3 nose(const sim_car *car) {
    return b3RotateVector(car->rotation, b3Vec3_axisZ);
}

static b3Vec3 muzzle(const sim_car *car) {
    float ahead = car_get_spec(car->kind)->half_length + 0.2f;
    return b3Add(car->position, b3RotateVector(car->rotation, (b3Vec3){0.0f, 0.75f, ahead}));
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
    b3Vec3 from = muzzle(car), ahead = nose(car);
    int best = -1;
    *way = ahead;
    for (int i = 0; i < SIM_CARS; ++i) {
        const sim_car *other = &m->cars[i];
        if (i == index || other->wrecked > 0) {
            continue;
        }
        b3Vec3 to = b3Sub(middle(other), from);
        float far = b3Length(to);
        if (far > range || far < 0.5f) {
            continue;
        }
        to = b3MulSV(1.0f / far, to);
        float straight = b3Dot(to, ahead);
        if (straight > cosine && plain_view(from, middle(other))) {
            cosine = straight;
            best = i;
            *way = to;
        }
    }
    return best;
}

// ── Points ─────────────────────────────────────────────────────────────────

static void add_points(sim_match *m, int index, int points, int chain, sim_events *events) {
    if (m->phase != SIM_PHASE_PLAY) {
        return;
    }
    if (m->clock <= DOUBLE_POINTS && points > 0) {
        points *= 2;
    }
    m->cars[index].score += points;
    sim_emit(m, events,
             (sim_event){.type = SIM_EVENT_POINTS,
                         .car = (int8_t)index,
                         .other = (int16_t)chain,
                         .value = (float)points,
                         .where = m->cars[index].position});
}

static void count_wreck(sim_match *m, int victim, int by, sim_how how, sim_events *events) {
    sim_car *lost = &m->cars[victim];
    lost->deaths += 1;
    if (by == victim || by < 0) {
        add_points(m, victim, -50, 0, events);
    } else {
        sim_car *winner = &m->cars[by];
        int points = 100;
        if (how >= SIM_BY_RAM) {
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
        b3Vec3 away = b3Sub(middle(car), at);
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
    car->wrecked = WRECKED;
    car->health = 0.0f;
    car->shield = 0;
    car->parry = 0;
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
    if (how != SIM_BY_FALL) {
        b3Vec3 up = {0.0f, 7.0f * car_get_spec(car->kind)->mass, 0.0f};
        b3Pos at = b3OffsetPos(b3Body_GetWorldCenter(car->body),
                               b3RotateVector(car->rotation, (b3Vec3){0.5f, 0.0f, 0.6f}));
        b3Body_ApplyLinearImpulse(car->body, up, at, true);
        explode(m, middle(car), 6.0f, 12.0f, 7.0f, by, victim, SIM_BY_BLAST, events);
    }
}

void fight_hurt(sim_match *m, int victim, int by, float amount, sim_how how, sim_events *events) {
    sim_car *car = &m->cars[victim];
    if (car->wrecked > 0 || amount <= 0.0f || !in_play(m)) {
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

static void launch(sim_match *m, int index, sim_weapon kind, sim_events *events) {
    int free = -1;
    for (int i = 0; i < SIM_SHOTS && free < 0; ++i) {
        free = m->shots[i].live ? -1 : i;
    }
    sim_car *car = &m->cars[index];
    if (free < 0 || car->ammo[kind] == 0) {
        return;
    }
    car->ammo[kind] -= 1;
    car->weapon_wait = WEAPON_EVERY;

    b3Vec3 way;
    sim_shot *shot = &m->shots[free];
    *shot = (sim_shot){.live = true,
                       .kind = (uint8_t)kind,
                       .owner = (int8_t)index,
                       .target = -1,
                       .position = muzzle(car)};
    float along = b3MaxFloat(car->speed, 0.0f);
    float speed;
    if (kind == SIM_WEAPON_ROCKET) {
        fight_aim(m, index, GUN_RANGE, ROCKET_CONE, &way);
        speed = ROCKET_SPEED + along;
        shot->damage = ROCKET_DAMAGE;
    } else if (kind == SIM_WEAPON_SEEKER) {
        shot->target = (int8_t)fight_aim(m, index, 90.0f, SEEKER_CONE, &way);
        way = nose(car);
        speed = SEEKER_SPEED;
        shot->damage = SEEKER_DAMAGE;
    } else {
        way = nose(car);
        way.y = 0.0f;
        way = b3LengthSquared(way) > 0.01f ? b3Normalize(way) : b3Vec3_axisZ;
        speed = PINBALL_SPEED + 0.5f * along;
        shot->damage = PINBALL_DAMAGE;
    }
    shot->velocity = b3MulSV(speed, way);
    sim_emit(m, events,
             (sim_event){.type = SIM_EVENT_LAUNCH,
                         .car = (int8_t)index,
                         .other = (int16_t)kind,
                         .where = shot->position,
                         .normal = way});
}

static void end_shot(sim_match *m, sim_shot *shot, b3Vec3 at, int direct, sim_events *events) {
    shot->live = false;
    sim_how how = (sim_how)(SIM_BY_ROCKET + shot->kind);
    if (direct >= 0) {
        fight_hurt(m, direct, shot->owner, shot->damage, how, events);
    }
    if (shot->kind == SIM_WEAPON_PINBALL) {
        explode(m, at, 2.5f, 0.0f, 4.0f + 0.12f * shot->damage, shot->owner, -1, how, events);
    } else {
        // Whoever was hit has had its damage; the others get a part.
        bool rocket = shot->kind == SIM_WEAPON_ROCKET;
        explode(m, at, rocket ? 5.0f : 3.5f, 0.0f, rocket ? 8.0f : 5.0f, shot->owner, -1, how,
                events);
        for (int i = 0; i < SIM_CARS; ++i) {
            float far = b3Distance(middle(&m->cars[i]), at);
            if (i != direct && far < 5.0f) {
                float own = i == shot->owner ? 0.4f : 1.0f;
                fight_hurt(m, i, shot->owner, own * 0.5f * shot->damage * (1.0f - far / 5.0f), how,
                           events);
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
        if (car->wrecked > 0 || (i == shot->owner && shot->bounces == 0)) {
            continue;
        }
        b3Vec3 to = b3Sub(middle(car), shot->position);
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
    if (back != index && m->cars[back].wrecked == 0) {
        way = b3Normalize(b3Sub(middle(&m->cars[back]), middle(car)));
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
    shot->position = b3MulAdd(middle(car), 2.4f, way);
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
    b3Vec3 want = way;
    if (shot->target >= 0 && m->cars[shot->target].wrecked == 0) {
        want = b3Normalize(b3Sub(middle(&m->cars[shot->target]), shot->position));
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
        float turn = b3MinFloat(SEEKER_TURN * SIM_DT, size);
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

static void move_shot(sim_match *m, sim_shot *shot, sim_events *events) {
    static const uint16_t LIFE[SIM_WEAPONS] = {
        [SIM_WEAPON_ROCKET] = 150, [SIM_WEAPON_SEEKER] = 300, [SIM_WEAPON_PINBALL] = 420};
    shot->age += 1;
    if (shot->kind == SIM_WEAPON_SEEKER) {
        steer_seeker(m, shot);
    } else if (shot->kind == SIM_WEAPON_PINBALL) {
        shot->velocity.y -= SIM_GRAVITY * SIM_DT;
    }
    b3Vec3 step = b3MulSV(SIM_DT, shot->velocity);
    // A pinball has a size: its middle stops before the wall.
    float size = shot->kind == SIM_WEAPON_PINBALL ? 0.42f : 0.0f;
    float length = b3Length(step);
    b3Vec3 reach = b3MulSV((length + size) / b3MaxFloat(length, 0.001f), step);

    b3QueryFilter filter = b3DefaultQueryFilter();
    filter.maskBits = SIM_CATEGORY_WORLD | (size > 0.0f ? 0 : SIM_CATEGORY_PROP);
    b3RayResult ray = b3World_CastRayClosest(m->world, b3ToPos(shot->position), reach, filter);
    float part = ray.hit ? ray.fraction : 1.0f;
    int car = car_in_the_way(m, shot, step, &part);
    if (car >= 0) {
        if (!parried(m, shot, car, events)) {
            end_shot(m, shot, b3MulAdd(shot->position, part, step), car, events);
        }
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
    b3Vec3 way, from = muzzle(car);
    fight_aim(m, index, GUN_RANGE, GUN_CONE, &way);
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
    sim_emit(m, events, event);
    if (hurt >= 0) {
        fight_hurt(m, hurt, index, GUN_DAMAGE, SIM_BY_GUN, events);
    }
}

static void choose(sim_car *car, int by) {
    int from = car->weapon < 0 ? 0 : car->weapon;
    for (int i = by == 0 ? 0 : 1; i <= SIM_WEAPONS; ++i) {
        int w = (from + (by < 0 ? -i : i) + 2 * SIM_WEAPONS) % SIM_WEAPONS;
        if (car->ammo[w] > 0) {
            car->weapon = (int8_t)w;
            return;
        }
    }
    car->weapon = -1;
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
        choose(car, 1);
    }
    if (pressed & SIM_BUTTON_PREVIOUS) {
        choose(car, -1);
    }
    for (int w = 0; w < SIM_WEAPONS; ++w) {
        if ((pressed & (SIM_BUTTON_FIRST << w)) && car->ammo[w] > 0) {
            car->weapon = (int8_t)w;
        }
    }
    if ((pressed & SIM_BUTTON_WEAPON) && car->weapon >= 0 && car->weapon_wait == 0) {
        launch(m, index, (sim_weapon)car->weapon, events);
        if (car->ammo[car->weapon] == 0) {
            choose(car, 1);
        }
    }
    if ((pressed & SIM_BUTTON_PARRY) && car->parry_wait == 0) {
        car->parry = PARRY_TICKS;
        car->parry_wait = PARRY_WAIT;
        sim_emit(m, events,
                 (sim_event){.type = SIM_EVENT_PARRY,
                             .car = (int8_t)index,
                             .other = -1,
                             .where = car->position,
                             .normal = nose(car)});
    }
}

// ── Rams ───────────────────────────────────────────────────────────────────

// How much a hit there hurts: into the side most, on the nose least.
static float weak_spot(const sim_car *car, b3Vec3 towards) {
    float ahead = b3Dot(nose(car), towards);
    return ahead > 0.7f ? 0.6f : ahead < -0.7f ? 0.95f : 1.3f;
}

static void ram(sim_match *m, int a, int b, const b3Vec3 before[SIM_CARS], float closing,
                sim_events *events) {
    sim_car *cars[2] = {&m->cars[a], &m->cars[b]};
    if (cars[0]->ram_wait[b] > 0 || closing < RAM_FROM || cars[0]->wrecked > 0 ||
        cars[1]->wrecked > 0) {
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
        if (other->boosting) {
            damage *= 1.25f;
        }
        fight_hurt(m, i == 0 ? a : b, i == 0 ? b : a, b3MinFloat(damage, RAM_MOST), SIM_BY_RAM,
                   events);
    }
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

void fight_rams(sim_match *m, const b3Vec3 before[SIM_CARS], const sim_events *hits,
                sim_events *events) {
    for (int i = 0; i < hits->count; ++i) {
        const sim_event *hit = &hits->list[i];
        if (hit->type != SIM_EVENT_HIT) {
            continue;
        }
        int a = hit->car, b = hit->other - SIM_TAG_CAR;
        if (b >= 0 && b < SIM_CARS) {
            if (m->cars[a].wrecked > 0 || m->cars[b].wrecked > 0) {
                continue; // a burnt-out hull is only in the way
            }
            float closing = b3Distance(before[a], before[b]);
            // Any shove counts, if it ends in the sea.
            m->cars[a].last_by = (int8_t)b;
            m->cars[b].last_by = (int8_t)a;
            m->cars[a].last_tick = m->cars[b].last_tick = m->tick;
            ram(m, a, b, before, b3MinFloat(closing, hit->value * 1.5f), events);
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

// ── Pickups ────────────────────────────────────────────────────────────────

static uint8_t draw_pickup(sim_match *m, bool good) {
    float r = sim_random(m);
    if (good) {
        return r < 0.45f ? SIM_WEAPON_ROCKET : r < 0.80f ? SIM_PICKUP_REPAIR : SIM_PICKUP_SHIELD;
    }
    return r < 0.32f   ? SIM_WEAPON_SEEKER
           : r < 0.60f ? SIM_WEAPON_PINBALL
           : r < 0.78f ? SIM_WEAPON_ROCKET
           : r < 0.90f ? SIM_PICKUP_TURBO
                       : SIM_PICKUP_REPAIR;
}

static bool take(sim_car *car, uint8_t kind) {
    static const uint8_t GIVES[SIM_WEAPONS] = {
        [SIM_WEAPON_ROCKET] = 2, [SIM_WEAPON_SEEKER] = 2, [SIM_WEAPON_PINBALL] = 2};
    float whole = car_get_spec(car->kind)->health;
    if (kind < SIM_WEAPONS) {
        if (car->ammo[kind] >= 6) {
            return false;
        }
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
                pickup->kind = draw_pickup(m, place->good);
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
            if (car->wrecked == 0 && b3AbsFloat(y) < 2.2f && far < best_far) {
                best_far = far;
                best = i;
            }
        }
        if (best >= 0 && take(&m->cars[best], pickup->kind)) {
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
    }
}

void fight_move(sim_match *m, sim_events *events) {
    for (int i = 0; i < SIM_SHOTS; ++i) {
        if (m->shots[i].live) {
            move_shot(m, &m->shots[i], events);
        }
    }
    hand_out(m, events);
}
