// lift.c — see lift.h.

#include "sim/lift.h"

#include "sim/arena.h"
#include "sim/cars.h"
#include "sim/crane.h"
#include "sim/drive.h"
#include "sim/special.h"
#include "sim/tuning.h"

// With each lamp it gets quicker, and reaches a little further.
static constexpr float FOLLOWS[] = {17.0f, 20.0f, 23.0f}; // m/s
static constexpr uint16_t WARNS[] = {66, 56, 47};         // ticks that its light is red
static constexpr float REACH[] = {3.2f, 3.6f, 4.0f};      // m
static constexpr uint8_t SHUTS[] = {1, 1, 2};             // slams, before one sees its lamps
static constexpr uint16_t CARRIES_FOR = 290;              // ticks, past its lamps
static constexpr uint16_t HURRIES = 130;                  // with its shutters down
static constexpr float NEAR = 3.0f;                       // m; this near, for NEAR_FOR ticks,
static constexpr uint16_t NEAR_FOR = 24;                  // is near enough,
static constexpr uint16_t PATIENCE = 360;                 // and after this it comes anyway
static constexpr uint16_t FALLS = 27;                     // ticks, down to the ground
static constexpr uint16_t LIES = 70, RISES = 60;          // after a miss
static constexpr uint16_t RESTS = 110;                    // the same, over whom it set down
static constexpr uint16_t LIFTS = 75;                     // with a car
static constexpr uint16_t SETS_DOWN = 100;                // on the quay, or from far away
static constexpr float CALMLY = 5.0f;                     // ticks a metre, or it swings too far
static constexpr uint16_t TOPPLES = 45;                   // into the dock, at the end, or longer
static constexpr float LOWEST = -4.0f;                 // the low road: nobody drives further down
static constexpr float OVER = 3.0f;                    // the magnet over what it grabs
static constexpr float TURNS = 2.2f, STEADIES = 9.0f;  // rad/s, 1/s: whoever hangs there
static constexpr float LINGERS = 0.35f, CREEPS = 0.8f; // rad, rad/s
static constexpr float LAMP_HEALTH = 14.0f;            // most of a second of the gun
static constexpr float RAIL_X[2] = {-78.0f, 78.0f}, RAIL_Z[2] = {-57.0f, 61.0f};
// X: beside the magnet's. Y: one sees them between the magnet and one's own car.
static constexpr float CAB_X = 6.0f, CAB_Z = 25.0f, CAB_Y = 21.4f;

// Open sky over both: walkways cross the dock elsewhere. Where it is deepest, and open road.
static constexpr float DOCK_X[2][6] = {{-38.0f, -24.0f, -11.0f, 16.0f, 40.0f, 58.0f},  // at z 12
                                       {-38.0f, -28.0f, -10.0f, 16.0f, 36.0f, 58.0f}}; // at z 38
static constexpr float DOCK_Z[2] = {12.0f, 38.0f};
static constexpr float QUAY_X[2][7] = {{-66.0f, -48.0f, -28.0f, -6.0f, 14.0f, 42.0f, 66.0f},
                                       {-66.0f, -48.0f, -30.0f, 4.0f, 28.0f, 46.0f, 66.0f}};
static constexpr float QUAY_Z[2] = {-4.0f, 53.0f};

static int step_of(const sim_boss *boss) {
    return b3MinInt(boss_hurts(boss), BOSS_LIVES - 1);
}

float lift_reach(const sim_boss *boss) {
    return REACH[step_of(boss)];
}

// Beaten, and it has let go of whom it had: its magnet falls, or lies in the dock.
static bool topples(const sim_boss *boss) {
    return boss->state == SIM_BOSS_BEATEN && boss->holds < 0;
}

b3Vec3 lift_cab(const sim_boss *boss) {
    // Without its magnet the bridge stands still.
    return (b3Vec3){(topples(boss) ? boss->from.x : boss->at.x) + CAB_X, CAB_Y, CAB_Z};
}

b3Vec3 lift_lamp(const sim_boss *boss, int which) {
    return b3Add(lift_cab(boss), (b3Vec3){1.7f * (float)(which - 1), 0.0f, 0.0f});
}

bool lift_is_torn(const sim_match *m) {
    return m->boss.kind == SIM_BOSS_LIFT && topples(&m->boss);
}

static float flat_distance(b3Vec3 a, b3Vec3 b) {
    return b3Length((b3Vec3){a.x - b.x, 0.0f, a.z - b.z});
}

static float ease(float t) {
    t = b3ClampFloat(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static float ground_under(b3Vec3 at) {
    float fraction;
    b3Vec3 normal;
    b3Vec3 from = {at.x, LIFT_HIGH, at.z}, down = {0.0f, -40.0f, 0.0f};
    return sim_look(from, down, &fraction, &normal) ? LIFT_HIGH - 40.0f * fraction : 0.0f;
}

void lift_start(sim_match *m) {
    m->boss.at = (b3Vec3){0.0f, LIFT_HIGH, -4.0f};
    m->boss.shut = SHUTS[0];
    boss_turn_to(&m->boss, SIM_BOSS_LOOKS, 0);
}

static void look(sim_match *m, sim_events *events) {
    sim_boss *boss = &m->boss;
    int after = boss_prey(m);
    if (after < 0 || sim_is_out(&m->cars[after])) {
        boss->ticks = 0;
        boss->near = 0;
        return;
    }
    b3Vec3 at = m->cars[after].position;
    b3Vec3 to = {b3ClampFloat(at.x, RAIL_X[0], RAIL_X[1]) - boss->at.x, 0.0f,
                 b3ClampFloat(at.z, RAIL_Z[0], RAIL_Z[1]) - boss->at.z};
    float far = b3Length(to), way = b3MinFloat(far, FOLLOWS[step_of(boss)] * SIM_DT);
    if (far > 0.001f) {
        boss->at = b3MulAdd(boss->at, way / far, to);
    }
    boss->near = flat_distance(boss->at, at) < NEAR ? boss->near + 1 : 0;
    boss->ticks += 1;
    if (boss->near >= NEAR_FOR || boss->ticks >= PATIENCE) {
        uint16_t warns = WARNS[step_of(boss)];
        boss->to =
            (b3Vec3){boss->at.x, b3MaxFloat(ground_under(boss->at), LOWEST) + OVER, boss->at.z};
        boss_turn_to(boss, SIM_BOSS_AIMS, warns);
        boss_tell(m, SIM_BOSS_WARNS, after, (float)warns * SIM_DT, events);
    }
}

// Whoever it is after, if that is on it, or else the nearest.
static int find_caught(const sim_match *m) {
    const sim_boss *boss = &m->boss;
    int caught = -1;
    float nearest = lift_reach(boss);
    for (int i = 0; i < SIM_CARS; ++i) {
        const sim_car *car = &m->cars[i];
        float far = flat_distance(car->position, boss->at);
        if (sim_is_out(car) || car->shield > 0 || far > lift_reach(boss) ||
            b3AbsFloat(car->position.y - boss->at.y) > 1.5f * OVER) {
            continue;
        }
        if (car->bot.skill == 0) {
            return i;
        }
        if (far < nearest) {
            nearest = far;
            caught = i;
        }
    }
    return caught;
}

static float nearest_of(const float *list, int count, float x) {
    float best = list[0];
    for (int i = 1; i < count; ++i) {
        best = b3AbsFloat(list[i] - x) < b3AbsFloat(best - x) ? list[i] : best;
    }
    return best;
}

// Both on the side of the cab where it is.
static b3Vec3 over_the_dock(b3Vec3 at) {
    int side = at.z < CAB_Z ? 0 : 1;
    return (b3Vec3){nearest_of(DOCK_X[side], 6, at.x), LIFT_HIGH, DOCK_Z[side]};
}

static b3Vec3 over_a_quay(b3Vec3 at) {
    int side = at.z < CAB_Z ? 0 : 1;
    return (b3Vec3){nearest_of(QUAY_X[side], 7, at.x), CRANE_DROP, QUAY_Z[side]};
}

// It goes from boss.from to boss.to while `ticks` run out.
static void sets_off(sim_boss *boss, sim_boss_state state, uint16_t ticks, b3Vec3 to) {
    boss_turn_to(boss, state, ticks);
    boss->from = boss->at;
    boss->to = to;
    boss->whole = ticks;
}

static void sets_down(sim_boss *boss, sim_boss_state state) {
    b3Vec3 to = over_a_quay(boss->at);
    float calmly = CALMLY * flat_distance(boss->at, to);
    sets_off(boss, state, (uint16_t)b3MaxFloat(calmly, SETS_DOWN), to);
}

static void go_on(sim_boss *boss) {
    boss->ticks -= 1;
    float part = ease(1.0f - (float)boss->ticks / (float)boss->whole);
    boss->at = b3Lerp(boss->from, boss->to, part);
}

static void slam(sim_match *m, sim_events *events) {
    sim_boss *boss = &m->boss;
    int caught = find_caught(m);
    boss_tell(m, SIM_BOSS_SLAMS, caught, boss->shut == 0 ? 1.0f : 0.0f,
              events); // 1: its lamps are lit
    if (caught < 0) {
        boss_turn_to(boss, SIM_BOSS_LIES, LIES);
        return;
    }
    special_drop(m, caught, events); // a dustcart lets go of whom it has, too
    boss->holds = (int8_t)caught;
    crane_take(m, caught, boss->at);
    sets_off(boss, SIM_BOSS_LIFTS, LIFTS, (b3Vec3){boss->at.x, LIFT_HIGH, boss->at.z});
}

static void let_go(sim_match *m, sim_events *events) {
    sim_boss *boss = &m->boss;
    if (boss->holds >= 0) {
        crane_let_go(m, boss->holds, events);
        boss_tell(m, SIM_BOSS_DROPS, boss->holds, 0.0f, events);
    }
    boss->holds = -1;
}

// Whether what `by` shoots can break a lamp now.
static bool in_danger(const sim_match *m, int by) {
    const sim_boss *boss = &m->boss;
    return boss->kind == SIM_BOSS_LIFT && boss->shut == 0 && by >= 0 && boss->holds == by &&
           m->cars[by].bot.skill == 0 &&
           (boss->state == SIM_BOSS_LIFTS || boss->state == SIM_BOSS_CARRIES);
}

// How far car `index` has to turn to the nearest lamp that is left, rad.
static float off_the_lamps(const sim_match *m, int index) {
    b3Vec3 nose = car_nose(&m->cars[index]);
    float least = B3_PI;
    for (int i = 0; i < BOSS_LIVES; ++i) {
        b3Vec3 to = b3Sub(lift_lamp(&m->boss, i), m->cars[index].position);
        float off = b3Atan2(nose.x * to.z - nose.z * to.x, nose.x * to.x + nose.z * to.z);
        least = ((m->boss.hit >> i) & 1) != 0 ? least : b3MinFloat(least, b3AbsFloat(off));
    }
    return least;
}

// The ropes let it turn for as long as it steers, and no longer: up there one aims. And more
// slowly while a lamp is nearly in its sights, or whoever keeps the key down turns past it.
static void steady(sim_match *m, int index) {
    sim_car *car = &m->cars[index];
    b3Vec3 spin = b3Body_GetAngularVelocity(car->body);
    float turns = in_danger(m, index) && off_the_lamps(m, index) < LINGERS ? CREEPS : TURNS;
    spin.y += STEADIES * SIM_DT * (-car->steer * turns - spin.y);
    b3Body_SetAngularVelocity(car->body, spin);
}

static void carry(sim_match *m, sim_events *events) {
    sim_boss *boss = &m->boss;
    if (!crane_holds(m, boss->holds)) { // shot, or torn off
        let_go(m, events);
        sets_off(boss, SIM_BOSS_RISES, RISES, (b3Vec3){boss->at.x, LIFT_HIGH, boss->at.z});
        return;
    }
    steady(m, boss->holds);
    go_on(boss);
    if (boss->ticks > 0) {
        return;
    }
    if (boss->state == SIM_BOSS_LIFTS) {
        if (m->cars[boss->holds].bot.skill > 0) { // the wrong one
            sets_down(boss, SIM_BOSS_SETS_DOWN);
        } else {
            sets_off(boss, SIM_BOSS_CARRIES, boss->shut > 0 ? HURRIES : CARRIES_FOR,
                     over_the_dock(boss->at));
        }
        return;
    }
    uint16_t rises = boss->state == SIM_BOSS_SETS_DOWN ? RESTS : RISES;
    let_go(m, events);
    sets_off(boss, SIM_BOSS_RISES, rises, (b3Vec3){boss->at.x, LIFT_HIGH, boss->at.z});
}

// Blind, it still sets down whom it has. Then its magnet swings out, and falls into the dock.
static void give_up(sim_match *m, sim_events *events) {
    sim_boss *boss = &m->boss;
    if (boss->ticks == 0) {
        return;
    }
    go_on(boss);
    if (topples(boss)) { // over the edge first, then down
        float part = 1.0f - (float)boss->ticks / (float)boss->whole;
        boss->at.y = b3LerpFloat(boss->from.y, boss->to.y, part * part);
        if (boss->ticks == 0) {
            boss_tell(m, SIM_BOSS_SLAMS, -1, 0.0f, events);
        }
    } else if (boss->ticks == 0) {
        let_go(m, events);
        b3Vec3 to = over_the_dock(boss->at);
        to.y = ground_under(to);
        float far = 2.2f * flat_distance(boss->at, to);
        sets_off(boss, SIM_BOSS_BEATEN, (uint16_t)b3MaxFloat(far, TOPPLES), to);
    } else if (crane_holds(m, boss->holds)) {
        steady(m, boss->holds);
    }
}

void lift_move(sim_match *m, sim_events *events) {
    sim_boss *boss = &m->boss;
    b3Vec3 was = boss->at;
    // When the time is up it lets go. But once it is beaten, it still comes to its end.
    if (m->phase != SIM_PHASE_PLAY && boss->state != SIM_BOSS_BEATEN) {
        if (boss->holds >= 0) {
            let_go(m, events);
        }
        crane_carry(m, was, was, events);
        return;
    }
    switch (boss->state) {
    case SIM_BOSS_LOOKS:
        look(m, events);
        break;
    case SIM_BOSS_AIMS:
        // It starts to fall while its light is still red, and is down when it isn't.
        boss->ticks -= 1;
        if (boss->ticks < FALLS) {
            boss->at.y = b3LerpFloat(boss->to.y, LIFT_HIGH, (float)boss->ticks / (float)FALLS);
        }
        if (boss->ticks == 0) {
            was = boss->at; // it is down before it takes hold, or the rope would tear
            slam(m, events);
        }
        break;
    case SIM_BOSS_LIES:
        if (--boss->ticks == 0) {
            sets_off(boss, SIM_BOSS_RISES, RISES, (b3Vec3){boss->at.x, LIFT_HIGH, boss->at.z});
        }
        break;
    case SIM_BOSS_RISES:
        go_on(boss);
        if (boss->ticks == 0) {
            boss_turn_to(boss, SIM_BOSS_LOOKS, 0);
            if (boss->shut > 0 && --boss->shut == 0) {
                boss_tell(m, SIM_BOSS_OPENS, -1, 0.0f, events);
            }
        }
        break;
    case SIM_BOSS_LIFTS:
    case SIM_BOSS_CARRIES:
    case SIM_BOSS_SETS_DOWN:
        carry(m, events);
        break;
    case SIM_BOSS_BEATEN:
        give_up(m, events);
        break;
    default:
        break;
    }
    crane_carry(m, was, boss->at, events);
}

bool lift_comes_by(const sim_match *m, b3Vec3 at, b3Vec3 *away) {
    const sim_boss *boss = &m->boss;
    if (boss->kind != SIM_BOSS_LIFT || boss->state != SIM_BOSS_AIMS) {
        return false;
    }
    b3Vec3 out = b3Sub(at, boss->at);
    out.y = 0.0f;
    float far = b3Length(out);
    if (far > lift_reach(boss) + 2.5f) {
        return false;
    }
    *away = far > 0.1f ? b3MulSV(1.0f / far, out) : b3Vec3_axisX;
    return true;
}

int lift_aim(const sim_match *m, int index, b3Vec3 from, float range, b3Vec3 *way) {
    float cosine = LIFT_CONE; // seen from above
    if (!in_danger(m, index)) {
        return -1;
    }
    b3Vec3 nose = car_nose(&m->cars[index]);
    nose.y = 0.0f;
    float ahead = b3Length(nose);
    int best = -1;
    for (int i = 0; i < BOSS_LIVES; ++i) {
        if (((m->boss.hit >> i) & 1) != 0 || ahead < 0.3f) {
            continue;
        }
        b3Vec3 to = b3Sub(lift_lamp(&m->boss, i), from), flat = {to.x, 0.0f, to.z};
        float far = b3Length(to), beside = b3Length(flat);
        if (far > range || beside < 0.5f) {
            continue;
        }
        float straight = b3Dot(flat, nose) / (beside * ahead), part;
        b3Vec3 normal;
        bool wall = sim_look(from, to, &part, &normal);
        if (straight > cosine && !wall) {
            cosine = straight;
            best = i;
            *way = b3MulSV(1.0f / far, to);
        }
    }
    return best;
}

bool lift_find(const sim_match *m, int by, b3Vec3 from, b3Vec3 *lamp) {
    float nearest = 1e9f;
    for (int i = 0; i < BOSS_LIVES && in_danger(m, by); ++i) {
        b3Vec3 at = lift_lamp(&m->boss, i);
        if (((m->boss.hit >> i) & 1) == 0 && b3Distance(from, at) < nearest) {
            nearest = b3Distance(from, at);
            *lamp = at;
        }
    }
    return nearest < 1e9f;
}

int lift_in_the_way(const sim_match *m, int by, b3Vec3 from, b3Vec3 step) {
    if (!in_danger(m, by)) {
        return -1;
    }
    float length = b3LengthSquared(step);
    for (int i = 0; i < BOSS_LIVES; ++i) {
        b3Vec3 to = b3Sub(lift_lamp(&m->boss, i), from);
        float t = length > 0.0f ? b3ClampFloat(b3Dot(to, step) / length, 0.0f, 1.0f) : 0.0f;
        if (((m->boss.hit >> i) & 1) == 0 &&
            b3DistanceSquared(to, b3MulSV(t, step)) < LIFT_LAMP_SIZE * LIFT_LAMP_SIZE) {
            return i;
        }
    }
    return -1;
}

void lift_hurt(sim_match *m, int which, float amount, sim_events *events) {
    sim_boss *boss = &m->boss;
    boss->harm += amount;
    if (boss->harm < LAMP_HEALTH) {
        return;
    }
    boss->harm = 0.0f;
    boss_hurt(m, which, events);
    boss->shut = SHUTS[step_of(boss)] + 1; // the way home isn't one
    sets_down(boss, boss->state == SIM_BOSS_BEATEN ? SIM_BOSS_BEATEN : SIM_BOSS_SETS_DOWN);
}
