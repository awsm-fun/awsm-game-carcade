// bots.c — see bots.h. A bot thinks a few times a second: whom to go after, what
// to fetch, which way. In between it only steers, and shoots what it sees.

#include "sim/bots.h"

#include "sim/boss.h"
#include "sim/crane.h"
#include "sim/fight.h"
#include "sim/nav.h"
#include "sim/tram.h"
#include "sim/tuning.h"
#include "sim/wheel.h"

// How good they are: by skill, 1 .. 3.
static const struct {
    int think;    // ticks between thoughts
    int react;    // ticks before it shoots at what it sees
    int again;    // ticks between weapons, at least
    float wander; // how badly it steers, rad
    float cone;   // how well it must be lined up to shoot: cosine
    float parry;  // chance to parry, each tick that it could
    float rails;  // how long before the tram it leaves the rails, s
} SKILLS[4] = {
    {0},
    {34, 42, 330, 0.34f, 0.955f, 0.0f, 1.3f},
    {22, 22, 190, 0.18f, 0.970f, 0.025f, 1.8f},
    {13, 9, 110, 0.06f, 0.978f, 0.075f, 2.3f},
};

// What it counts on when it stops: twice the braking, m/s².
static constexpr float BOT_BRAKES = 18.0f;

void bots_start(sim_match *m) {
    for (int i = 0; i < SIM_CARS; ++i) {
        sim_bot *bot = &m->cars[i].bot;
        // All four are there, in other cars every time.
        bot->temper = (uint8_t)(((uint32_t)i + (m->random >> 8)) % SIM_TEMPERS);
        bot->rival = bot->pickup = -1;
        bot->node = -1;
        bot->think = (uint16_t)(1 + 5 * i); // not all in the same tick
        bot->aim = m->cars[i].position;
    }
}

static bool ground_at(b3Vec3 at) {
    float fraction;
    b3Vec3 normal;
    at.y += 2.0f;
    return sim_look(at, (b3Vec3){0.0f, -9.0f, 0.0f}, &fraction, &normal);
}

static int find_rival(sim_match *m, int index) {
    const sim_car *car = &m->cars[index];
    int leader = sim_leader(m), best = -1;
    float best_worth = 1e9f;
    for (int i = 0; i < SIM_CARS; ++i) {
        const sim_car *other = &m->cars[i];
        if (i == index || sim_is_out(other)) {
            continue;
        }
        float worth = b3Distance(other->position, car->position);
        worth *= 0.55f + 0.45f * other->health / car_get_spec(other->kind)->health;
        worth *= i == leader ? 0.8f : 1.0f;
        worth *= i == car->bot.rival ? 0.7f : 1.0f;                                 // sticks to one
        worth *= car->last_by == i && m->tick - car->last_tick < 240 ? 0.7f : 1.0f; // hits back
        if (worth < best_worth) {
            best_worth = worth;
            best = i;
        }
    }
    return best;
}

static int find_pickup(const sim_match *m, int index, float *far) {
    const sim_car *car = &m->cars[index];
    const arena_spec *arena = arena_get_spec(m->arena);
    bool weak = car->health < 0.45f * car_get_spec(car->kind)->health;
    bool armed = car->weapon >= 0;
    int best = -1;
    *far = 1e9f;
    for (int p = 0; p < m->pickup_count; ++p) {
        if (m->pickups[p].wait > 0) {
            continue;
        }
        const float *at = arena->pickups[p].position;
        float worth = b3Distance(car->position, (b3Vec3){at[0], at[1], at[2]});
        int kind = m->pickups[p].kind;
        if (kind == SIM_PICKUP_REPAIR) {
            worth *= weak ? 0.35f : 3.0f;
        } else if (kind == SIM_PICKUP_TURBO) {
            worth *= 1.6f;
        } else if (kind < SIM_WEAPONS && armed) {
            worth *= 1.8f;
        }
        if (worth < *far) {
            *far = worth;
            best = p;
        }
    }
    return best;
}

static b3Vec3 pickup_place(const sim_match *m, int p) {
    const float *at = arena_get_spec(m->arena)->pickups[p].position;
    return (b3Vec3){at[0], at[1], at[2]};
}

// If `goal` is across a jump that it is near: on to the straight way up to the edge, and
// once it goes along that fast enough, over it.
static bool find_leap(sim_match *m, int index, b3Vec3 goal) {
    constexpr float GAINS = 5.0f; // m/s², on the way there
    constexpr float WIDE = 14.0f; // m beside the way it still turns in from
    const arena_spec *arena = arena_get_spec(m->arena);
    sim_car *car = &m->cars[index];
    sim_bot *bot = &car->bot;
    b3Vec3 ahead = b3RotateVector(car->rotation, b3Vec3_axisZ);
    ahead.y = 0.0f; // it may climb
    ahead = b3Normalize(ahead);
    int before = bot->leap - 1;
    bot->leap = 0;
    for (int i = 0; i < arena->leap_count; ++i) {
        const arena_leap *leap = &arena->leaps[i];
        b3Vec3 edge = {leap->edge[0], leap->edge[1], leap->edge[2]};
        b3Vec3 there = {leap->there[0], leap->there[1], leap->there[2]};
        b3Vec3 way = b3Normalize((b3Vec3){there.x - edge.x, 0.0f, there.z - edge.z});
        b3Vec3 to = b3Sub(edge, car->position);
        float far = b3Dot(to, way), aside = b3AbsFloat(to.x * way.z - to.z * way.x);
        float speed = car->speed * car->speed + 2.0f * GAINS * far;
        bool lined_up = aside < 1.0f + 0.05f * far && b3Dot(ahead, way) > 0.94f;
        // Too close to stop: then it had better go on.
        bool bound = i == before && lined_up && far < 5.0f + car->speed * car->speed / BOT_BRAKES;
        if (far < 0.0f || far > leap->run || aside > WIDE || b3Dot(ahead, way) < 0.3f ||
            (!bound &&
             (b3Dot(b3Sub(goal, edge), way) < 4.0f || speed < leap->speed * leap->speed))) {
            continue;
        }
        // Where it wants to be next: on the line, a bit further along.
        float left = b3MaxFloat(far - 16.0f, 1.0f);
        b3Vec3 next = b3MulSub(edge, left, way);
        float fraction;
        b3Vec3 normal;
        next.y = 12.0f;
        if (!sim_look(next, (b3Vec3){0.0f, -14.0f, 0.0f}, &fraction, &normal)) {
            continue;
        }
        next.y -= 14.0f * fraction;
        if (!(lined_up && i == before) && !nav_straight(car->position, next)) {
            continue;
        }
        if (lined_up) {
            bot->leap = (uint8_t)(i + 1);
        } else if (far < 0.4f * leap->run) {
            continue; // too late to turn in
        }
        bot->aim = lined_up && far < 18.0f ? there : next;
        return true;
    }
    return false;
}

static void think(sim_match *m, int index) {
    sim_car *car = &m->cars[index];
    sim_bot *bot = &car->bot;
    const int every = SKILLS[bot->skill].think;
    bot->think = (uint16_t)(every + (int)(sim_random(m) * 8.0f));
    bot->wander = (sim_random(m) - 0.5f) * 2.0f * SKILLS[bot->skill].wander;

    bot->rival = (int8_t)find_rival(m, index);
    float far;
    int pickup = find_pickup(m, index, &far);
    bool weak = car->health < 0.45f * car_get_spec(car->kind)->health;
    bool armed = car->weapon >= 0;
    // How far it goes for something on the ground, by temper.
    static const float FETCH[SIM_TEMPERS] = {[SIM_TEMPER_HUNTER] = 28.0f,
                                             [SIM_TEMPER_COWARD] = 80.0f,
                                             [SIM_TEMPER_TRICKSTER] = 50.0f,
                                             [SIM_TEMPER_BRUTE] = 14.0f};
    float reach = FETCH[bot->temper] * (armed ? 0.5f : 1.5f) + (weak ? 60.0f : 0.0f);
    bot->pickup = (int8_t)(far < reach || bot->rival < 0 ? pickup : -1);

    b3Vec3 goal = car->position;
    if (bot->pickup >= 0) {
        goal = pickup_place(m, bot->pickup);
    } else if (bot->rival >= 0) {
        const sim_car *rival = &m->cars[bot->rival];
        goal = rival->position;
    }
    int node = nav_find(car->position);
    bot->node = (int16_t)(node >= 0 ? node : bot->node);
    if (bot->leap > 0 && car->grounded < 3 && car->speed > 5.0f) {
        // It flies, or is just leaving the edge: on to where it lands.
        const float *there = arena_get_spec(m->arena)->leaps[bot->leap - 1].there;
        bot->aim = (b3Vec3){there[0], there[1], there[2]};
        return;
    }
    if (find_leap(m, index, goal)) {
        bot->direct = false;
        return;
    }
    int there = nav_find(goal);
    bot->direct =
        b3DistanceSquared(goal, car->position) < 1600.0f && nav_straight(car->position, goal);
    if (bot->direct) {
        bot->aim = goal;
    } else if (!nav_next(car->position, bot->node, there, &bot->aim)) {
        // No way there (it is in the air, say): towards the middle meanwhile.
        bot->pickup = -1;
        int middle = nav_find(b3Vec3_zero);
        if (!nav_next(car->position, bot->node, middle, &bot->aim)) {
            bot->aim = b3Vec3_zero;
        }
    }
}

// Whether something would hit it in the next few ticks.
static bool in_danger(const sim_match *m, int index) {
    const sim_car *car = &m->cars[index];
    for (int i = 0; i < SIM_SHOTS; ++i) {
        const sim_shot *shot = &m->shots[i];
        if (!shot->live || shot->stuck || (shot->owner == index && shot->bounces == 0)) {
            continue;
        }
        b3Vec3 to = b3Sub(car->position, shot->position);
        float closing = b3Dot(b3Sub(shot->velocity, car->velocity), to);
        float far = b3Length(to);
        if (closing > 0.0f && far * far < closing * 0.2f + 6.0f) {
            return true;
        }
    }
    return false;
}

// Whether a rival is `near` to `far` metres away, and ahead (or behind, if `way` is -1).
static bool rival_there(const sim_match *m, int index, float near, float far, float way) {
    const sim_car *car = &m->cars[index];
    b3Vec3 ahead = b3RotateVector(car->rotation, b3Vec3_axisZ);
    for (int i = 0; i < SIM_CARS; ++i) {
        b3Vec3 to = b3Sub(m->cars[i].position, car->position);
        float length = b3Length(to);
        if (i != index && !sim_is_out(&m->cars[i]) && length > near && length < far &&
            way * b3Dot(to, ahead) > 0.8f * length) {
            return true;
        }
    }
    return false;
}

// Whether now is the moment for the weapon it has chosen. `seen`: whom it has had in
// its sights for a while, or -1.
static bool good_moment(const sim_match *m, int index, int seen) {
    const sim_car *car = &m->cars[index];
    b3Vec3 way;
    float range = seen >= 0 ? b3Distance(car->position, m->cars[seen].position) : 0.0f;
    switch ((sim_weapon)car->weapon) {
    case SIM_WEAPON_SEEKER:
        return range > 7.0f || fight_aim(m, index, 60.0f, 0.8f, &way) >= 0;
    case SIM_WEAPON_GUM:
        return car->speed > 8.0f && rival_there(m, index, 4.0f, 22.0f, -1.0f);
    case SIM_WEAPON_ZAPPER:
        return fight_aim(m, index, 0.85f * ZAPPER_RANGE, 0.86f, &way) >= 0;
    case SIM_WEAPON_SKYROCKET:
        return rival_there(m, index, 18.0f, 75.0f, 1.0f);
    case SIM_WEAPON_REMOTE: {
        const sim_shot *remote = fight_remote(m, index);
        if (remote == nullptr) {
            return range > 7.0f && range < 40.0f;
        }
        if (!remote->stuck || b3Distance(remote->position, car->position) < REMOTE_WIDE) {
            return false;
        }
        // Someone it isn't stuck to is near as well, or it has waited long enough.
        for (int i = 0; i < SIM_CARS; ++i) {
            if (i != index && i != remote->on && !sim_is_out(&m->cars[i]) &&
                b3Distance(m->cars[i].position, remote->position) < 0.6f * REMOTE_WIDE) {
                return true;
            }
        }
        return remote->on >= 0 && remote->age > 240;
    }
    default:
        return range > 7.0f;
    }
}

// Whether something that starts here and runs along the ground would catch a rival who
// is near, or two that are further off.
static bool would_catch(const sim_match *m, int index, float one, float two) {
    int near = 0, far = 0;
    for (int i = 0; i < SIM_CARS; ++i) {
        const sim_car *other = &m->cars[i];
        b3Vec3 to = b3Sub(other->position, m->cars[index].position);
        if (i == index || sim_is_out(other) || other->grounded == 0 ||
            b3AbsFloat(to.y) > 0.8f * WAVE_HIGH) {
            continue;
        }
        near += b3Length(to) < one ? 1 : 0;
        far += b3Length(to) < two ? 1 : 0;
    }
    return near > 0 || far > 1;
}

// Whether now is the moment for its special move.
static bool special_moment(const sim_match *m, int index) {
    const sim_car *car = &m->cars[index];
    b3Vec3 way;
    switch (car_get_spec(car->kind)->special) {
    case CAR_SPECIAL_HARPOON:
        return fight_aim(m, index, 0.8f * HOOK_RANGE, 0.95f, &way) >= 0;
    case CAR_SPECIAL_PIPS:
        return rival_there(m, index, 5.0f, 45.0f, 1.0f) ||
               rival_there(m, index, 5.0f, 30.0f, -1.0f);
    case CAR_SPECIAL_BALL:
        return rival_there(m, index, 0.0f, 16.0f, 1.0f) ||
               rival_there(m, index, 0.0f, 12.0f, -1.0f);
    case CAR_SPECIAL_WIPEOUT:
        // Whoever stands on the ground nearby, and best before they are out of the way.
        return car->grounded > 0 && would_catch(m, index, 13.0f, 24.0f);
    case CAR_SPECIAL_COMPACTOR:
        // Its mouth stays open for a moment: the faster it comes, the earlier.
        return car->grounded > 0 &&
               rival_there(m, index, 0.0f, 7.0f + 0.35f * b3AbsFloat(car->speed), 1.0f);
    case CAR_SPECIAL_SUNROOF:
        return would_catch(m, index, 14.0f, 30.0f);
    case CAR_SPECIAL_UNDERTOW:
        return car->grounded > 0 && would_catch(m, index, 0.6f * POOL_REACH, 0.95f * POOL_REACH);
    default:
        // Straight at someone, further off once it is fast, away from whoever is right
        // behind and gets the fire, or only to get along where the way is long and free.
        way = b3MulAdd(car->position, 50.0f, b3RotateVector(car->rotation, b3Vec3_axisZ));
        return car->grounded == SIM_WHEELS && b3AbsFloat(car->steer) < 0.35f &&
               ((car->speed > 10.0f && nav_straight(car->position, way)) ||
                fight_aim(m, index, car->speed > 12.0f ? 60.0f : 35.0f, 0.95f, &way) >= 0 ||
                (car->speed > 10.0f && rival_there(m, index, 6.0f, 25.0f, -1.0f)));
    }
}

// Off the rails when the tram comes, and not onto them. True: it does something else
// than it wanted.
static bool mind_the_tram(const sim_match *m, int index, float *steer, float *drive) {
    constexpr float CLEAR = 3.6f; // m from the middle of the rails
    const sim_car *car = &m->cars[index];
    float early = SKILLS[car->bot.skill].rails;
    b3Vec3 at = car->position, v = car->velocity;
    if (at.y > 3.0f || at.y < -1.0f) {
        return false; // over it, or under
    }
    if (b3AbsFloat(at.z) < CLEAR) {
        if (!tram_comes_by(m, at.x + 0.5f * v.x, 0.0f, early)) {
            return false;
        }
        // To the side it is going to, or else the nearer one.
        float side = b3AbsFloat(v.z) > 3.0f ? v.z : at.z;
        b3Vec3 out = {0.5f * v.x, 0.0f, side < 0.0f ? -7.0f : 7.0f};
        b3Vec3 to = b3InvRotateVector(car->rotation, out);
        float right = b3Atan2(-to.x, to.z);
        bool behind = b3AbsFloat(right) > 1.9f && car->speed < 6.0f;
        *drive = behind ? -1.0f : 1.0f;
        *steer = b3ClampFloat(right * 2.2f, -1.0f, 1.0f) * (behind ? -1.0f : 1.0f);
        return true;
    }
    // Where it is by the time it could stop.
    float moving = b3Length(v);
    float after = 0.25f + moving / BOT_BRAKES;
    float then = at.z + v.z * after;
    bool enters = at.z * then < 0.0f || b3AbsFloat(then) < CLEAR;
    if (!enters || !tram_comes_by(m, at.x + v.x * after, after, 0.9f)) {
        return false;
    }
    *drive = car->speed > 0.0f ? -1.0f : 1.0f;
    if (moving < 2.0f) {
        *drive = 0.0f;
    }
    return true;
}

// Whether all of a car can go that far that way.
static bool has_way(const sim_car *car, b3Vec3 way, float far) {
    far += car_get_spec(car->kind)->half_length;
    return nav_straight(car->position, b3MulAdd(car->position, far, way));
}

// The ways off a mark. Nose first or, 8 further on, tail first. From 1, 0 is none.
static b3Vec3 way_off(int leaves) {
    constexpr float S = 0.70710678f;
    static const float WAYS[8][2] = {{1.0f, 0.0f},  {S, S},   {0.0f, 1.0f},  {-S, S},
                                     {-1.0f, 0.0f}, {-S, -S}, {0.0f, -1.0f}, {S, -S}};
    const float *way = WAYS[(leaves - 1) % 8];
    return (b3Vec3){way[0], 0.0f, way[1]};
}

// How far it has to turn for that, to the right.
static float turn_for(const sim_car *car, int leaves) {
    b3Vec3 to = b3InvRotateVector(car->rotation, way_off(leaves));
    return leaves > 8 ? b3Atan2(-to.x, -to.z) : b3Atan2(-to.x, to.z);
}

// The quickest free way off the mark from how it stands, or 0.
static uint8_t find_way_off(const sim_car *car, b3Vec3 mark) {
    constexpr float OFF = CRANE_WIDE + 0.5f; // m from the middle of the mark
    constexpr float TURN = 5.0f;             // m of driving that a radian of turning is worth
    constexpr float BACK = 2.0f;             // and going backwards
    b3Vec3 at = b3Sub(car->position, mark);
    float least = 1e9f;
    int best = 0;
    for (int i = 1; i <= 16; ++i) {
        b3Vec3 way = way_off(i);
        float x = b3AbsFloat(way.x), z = b3AbsFloat(way.z);
        float far_x = x > 0.0f ? (OFF - at.x * way.x / x) / x : 1e9f;
        float far_z = z > 0.0f ? (OFF - at.z * way.z / z) / z : 1e9f;
        float far = b3MinFloat(far_x, far_z);
        float worth = far + TURN * b3AbsFloat(turn_for(car, i)) + (i > 8 ? BACK : 0.0f);
        if (worth < least && has_way(car, way, far)) {
            least = worth;
            best = i;
        }
    }
    return (uint8_t)best;
}

// Off a mark that is lit, and not onto one. True: it does something else than it wanted.
static bool mind_the_crane(sim_match *m, int index, float *steer, float *drive) {
    sim_car *car = &m->cars[index];
    sim_bot *bot = &car->bot;
    crane_now now;
    if (!crane_look(m, &now) || !now.warns || now.until > 0.6f + 0.5f * (float)bot->skill) {
        bot->leaves = 0;
        return false;
    }
    if (!crane_reaches(&now, car->position)) {
        bot->leaves = 0;
        // Where it is by the time it could stop: not on it, unless it is across by then.
        float moving = b3Length(car->velocity);
        float after = 0.45f + moving / BOT_BRAKES;
        if (!crane_reaches(&now, b3MulAdd(car->position, after, car->velocity)) ||
            moving * now.until > 4.0f * CRANE_WIDE) {
            return false;
        }
        *drive = moving < 1.0f ? 0.0f : car->speed > 0.0f ? -1.0f : 1.0f;
        return true;
    }
    if (bot->back != 0) {
        bot->leaves = 0; // it was stuck: another way, once it is free
        return false;
    }
    if (bot->leaves == 0) {
        bot->leaves = find_way_off(car, now.from);
    }
    if (bot->leaves == 0) {
        return false;
    }
    float turn = turn_for(car, bot->leaves), gear = bot->leaves > 8 ? -1.0f : 1.0f;
    // A wall ahead, or it already rolls the other way: then it turns on the way back.
    b3Vec3 ahead = b3RotateVector(car->rotation, (b3Vec3){0.0f, 0.0f, gear});
    if (b3AbsFloat(turn) > 0.5f && has_way(car, b3Neg(ahead), 1.0f) &&
        (car->speed * gear < -1.0f || !has_way(car, ahead, 1.0f))) {
        gear = -gear;
        turn = -turn;
    }
    *drive = gear;
    // The wheels turn it the other way for as long as it still rolls the other way.
    *steer = b3ClampFloat((car->speed * gear < -1.0f ? -2.2f : 2.2f) * turn, -1.0f, 1.0f);
    return true;
}

sim_input bots_drive(sim_match *m, int index) {
    sim_car *car = &m->cars[index];
    sim_bot *bot = &car->bot;
    sim_input input = {0};
    bool arrived = b3DistanceSquared(bot->aim, car->position) < 9.0f;
    if (bot->think == 0 || (arrived && bot->think < 60000 && car->grounded > 0)) {
        think(m, index);
    }
    bot->think -= bot->think > 0 ? 1 : 0;
    bot->wait -= bot->wait > 0 ? 1 : 0;
    if (bot->direct && bot->pickup < 0 && bot->rival >= 0) {
        // Straight at it, but not after it into the sea.
        const sim_car *rival = &m->cars[bot->rival];
        b3Vec3 there = b3MulAdd(rival->position, 0.3f, rival->velocity);
        if (!sim_is_out(rival) && b3AbsFloat(there.y - car->position.y) < 3.0f &&
            ground_at(there)) {
            bot->aim = there;
        }
    }

    // ── Steering ──
    b3Vec3 to = b3InvRotateVector(car->rotation, b3Sub(bot->aim, car->position));
    float right = b3Atan2(-to.x, to.z) + (bot->leap > 0 ? 0.25f : 1.0f) * bot->wander;
    float off = b3AbsFloat(right);
    float far = sqrtf(to.x * to.x + to.z * to.z);
    float steer = b3ClampFloat(right * 2.2f, -1.0f, 1.0f);
    float drive = 1.0f;
    if (off > 0.6f && car->speed > 13.0f) {
        drive = 0.0f;
    }
    if (off > 1.0f && off < 2.5f && car->speed > 11.0f) {
        input.buttons |= SIM_BUTTON_HANDBRAKE;
    }
    if (off > 2.0f && far < 9.0f && car->speed < 6.0f) {
        drive = -1.0f; // it is right behind: back up rather than circle
        steer = -steer;
    }
    // ── Stuck ──
    // On its wheels, or hung up on something with all of them in the air.
    bool hung = car->grounded == 0 && b3Length(car->velocity) < 0.5f;
    bool slow = car->grounded > 0 && b3AbsFloat(car->speed) < 1.2f;
    bot->stuck = slow || hung ? bot->stuck + 1 : 0;
    if (bot->stuck > 28) {
        bot->stuck = 0;
        // The other way than it is trying: only both together show that it can't get away.
        int ticks = 30 + (int)(sim_random(m) * 30.0f);
        bool backwards = bot->back > 0 || (bot->back == 0 && drive < 0.0f);
        bot->back = (int16_t)(backwards ? -ticks : ticks);
    }
    if (bot->back != 0) {
        drive = bot->back > 0 ? -1.0f : 1.0f;
        bot->back += bot->back > 0 ? -1 : 1;
        steer = steer > 0.0f ? -1.0f : 1.0f;
        input.buttons &= (uint16_t)~SIM_BUTTON_HANDBRAKE;
    }

    // ── The Ferris wheel, and the bosses ──
    b3Vec3 out;
    if (wheel_comes_by(m, b3MulAdd(car->position, 0.4f, car->velocity),
                       0.8f + 0.7f * (float)bot->skill, &out) ||
        boss_comes_by(m, b3MulAdd(car->position, 0.3f, car->velocity), &out)) {
        b3Vec3 aside = b3InvRotateVector(car->rotation, out);
        float turn = b3Atan2(-aside.x, aside.z);
        bool behind = b3AbsFloat(turn) > 1.9f && car->speed < 6.0f;
        drive = behind ? -1.0f : 1.0f;
        steer = b3ClampFloat(turn * 2.2f, -1.0f, 1.0f) * drive;
        off = 1.0f; // no turbo
        input.buttons &= (uint16_t)~SIM_BUTTON_HANDBRAKE;
    }

    // ── The edge ──
    // Looks as far ahead as it needs to stop. When there is nothing there it brakes,
    // and turns to where there is.
    float moving = b3Length(car->velocity);
    if (car->grounded >= 3 && moving > 1.0f && bot->leap == 0) {
        float reach = 3.0f + 0.25f * moving + moving * moving / BOT_BRAKES;
        b3Vec3 way = b3MulSV(reach / moving, car->velocity);
        b3Vec3 side = {0.6f * way.z, 0.0f, -0.6f * way.x}; // to the left
        bool ahead =
            ground_at(b3Add(car->position, way)) && ground_at(b3MulAdd(car->position, 0.5f, way));
        bool left = ground_at(b3Add(car->position, b3Add(b3MulSV(0.8f, way), side)));
        bool right_side = ground_at(b3Add(car->position, b3Sub(b3MulSV(0.8f, way), side)));
        bool forwards = car->speed > 0.0f;
        if (!ahead) {
            drive = forwards ? -1.0f : 1.0f;
            bot->back = forwards && moving < 4.0f ? 30 : 0;
            input.buttons &= (uint16_t)~SIM_BUTTON_HANDBRAKE;
        }
        if (forwards && left != right_side) {
            steer = left ? b3MinFloat(steer, -0.6f) : b3MaxFloat(steer, 0.6f);
        }
    }

    bool waits = mind_the_tram(m, index, &steer, &drive);
    if (waits) {
        bot->stuck = 0;
    }
    if (waits || mind_the_crane(m, index, &steer, &drive)) {
        input.buttons &= (uint16_t)~SIM_BUTTON_HANDBRAKE;
        off = 1.0f; // no turbo
    }

    // ── Turbo: to ram, or on a long way ──
    bool rams = bot->temper == SIM_TEMPER_BRUTE || bot->temper == SIM_TEMPER_HUNTER;
    b3Vec3 soon = b3MulAdd(car->position, 1.3f, car->velocity);
    if (off < 0.2f && drive > 0.9f && (ground_at(soon) || bot->leap > 0) &&
        car->turbo > (car->boosting ? 0.02f : 0.45f) &&
        (bot->leap > 0 || (rams && bot->direct && far > 10.0f && bot->pickup < 0) ||
         (far > 14.0f && bot->skill > 1))) {
        input.buttons |= SIM_BUTTON_TURBO;
    }

    // ── Shooting ──
    b3Vec3 way;
    int seen = fight_aim(m, index, 55.0f, SKILLS[bot->skill].cone, &way);
    bot->fire = seen >= 0 ? (uint16_t)b3MinInt(bot->fire + 1, 1000) : 0;
    if (bot->fire > SKILLS[bot->skill].react && car->heat < 0.92f) {
        input.buttons |= SIM_BUTTON_FIRE;
    }
    // Not at the first chance, and worse at seeing it when it is easy.
    if (car->special >= 1.0f && bot->think == 1 && sim_random(m) < 0.2f * (float)bot->skill &&
        special_moment(m, index)) {
        input.buttons |= SIM_BUTTON_SPECIAL;
    }
    if (bot->wait == 0 && car->weapon >= 0) {
        if (good_moment(m, index, bot->fire > SKILLS[bot->skill].react ? seen : -1)) {
            input.buttons |= SIM_BUTTON_WEAPON;
            bot->wait = (uint16_t)(SKILLS[bot->skill].again + (int)(sim_random(m) * 90.0f));
        } else if (bot->think == 1 && sim_random(m) < 0.25f) {
            input.buttons |= SIM_BUTTON_NEXT; // something else, then
        }
    }
    if (car->parry_wait == 0 && SKILLS[bot->skill].parry > 0.0f && in_danger(m, index) &&
        sim_random(m) < SKILLS[bot->skill].parry) {
        input.buttons |= SIM_BUTTON_PARRY;
    }

    input.steer = (int8_t)(steer * 127.0f);
    input.drive = (int8_t)(drive * 127.0f);
    return input;
}
