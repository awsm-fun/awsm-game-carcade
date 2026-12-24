// claw.c — see claw.h.

#include "sim/claw.h"

#include "sim/cars.h"
#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/special.h"
#include "sim/tuning.h"

// With each button it gets quicker.
static constexpr float FOLLOWS[] = {18.0f, 21.0f, 24.0f}; // m/s
static constexpr uint16_t WARNS[] = {54, 46, 39};         // ticks that the ring is red
static constexpr float NEAR = 3.0f;                       // m; this near, for NEAR_FOR ticks,
static constexpr uint16_t NEAR_FOR = 24;                  // is near enough,
static constexpr uint16_t PATIENCE = 360;                 // and after this it comes down anyway
static constexpr uint16_t FALLS = 8;                      // ticks from up there to the ground
static constexpr uint16_t LIES = 120, RISES = 60;         // after a miss
static constexpr uint16_t LIFTS = 40;                     // with a car
static constexpr uint16_t CARRIES_FOR = 180;              // and then it lets go, wherever it is
static constexpr float CARRIES = 24.0f;                   // m/s
static constexpr float RAIL_X = 37.0f;                    // how far its rails let it go
static constexpr float RAIL_FROM = -40.0f, RAIL_TO = 56.0f;
static constexpr int A_BUTTON = 100, ALL_BUTTONS = 1000, A_SECOND = 10; // points

static float flat_distance(b3Vec3 a, b3Vec3 b) {
    return b3Length((b3Vec3){a.x - b.x, 0.0f, a.z - b.z});
}

static int pressed(const sim_boss *boss) {
    int count = 0;
    for (int i = 0; i < CLAW_BUTTONS; ++i) {
        count += (boss->hit >> i) & 1;
    }
    return count;
}

static void tell(sim_match *m, sim_boss_news news, int car, float value, sim_events *events) {
    b3Vec3 where = m->boss.at;
    where.y = 0.0f;
    sim_emit(m, events,
             (sim_event){.type = SIM_EVENT_BOSS,
                         .car = (int8_t)car,
                         .other = (int16_t)news,
                         .value = value,
                         .where = where,
                         .normal = b3Vec3_axisY});
}

static void turn_to(sim_boss *boss, sim_boss_state state, uint16_t ticks) {
    boss->state = (uint8_t)state;
    boss->ticks = ticks;
    boss->near = 0;
}

void claw_start(sim_match *m) {
    m->boss.at = (b3Vec3){0.0f, CLAW_HIGH, 30.0f};
    m->boss.holds = -1;
    turn_to(&m->boss, SIM_BOSS_LOOKS, 0);
}

bool claw_holds(const sim_match *m, int index) {
    return m->boss.kind == SIM_BOSS_CLAW && m->boss.holds == index;
}

// Whoever plays. The bots only get in its way.
static int prey(const sim_match *m) {
    for (int i = 0; i < SIM_CARS; ++i) {
        if (m->cars[i].bot.skill == 0) {
            return i;
        }
    }
    return -1;
}

static void look(sim_match *m, sim_events *events) {
    sim_boss *boss = &m->boss;
    int after = prey(m);
    if (after < 0 || m->cars[after].wrecked > 0) {
        boss->ticks = 0;
        boss->near = 0;
        return;
    }
    int step = b3MinInt(pressed(boss), CLAW_BUTTONS - 1);
    b3Vec3 at = m->cars[after].position;
    b3Vec3 to = {b3ClampFloat(at.x, -RAIL_X, RAIL_X) - boss->at.x, 0.0f,
                 b3ClampFloat(at.z, RAIL_FROM, RAIL_TO) - boss->at.z};
    float far = b3Length(to), way = b3MinFloat(far, FOLLOWS[step] * SIM_DT);
    if (far > 0.001f) {
        boss->at = b3MulAdd(boss->at, way / far, to);
    }
    boss->near = flat_distance(boss->at, m->cars[after].position) < NEAR ? boss->near + 1 : 0;
    boss->ticks += 1;
    if (boss->near >= NEAR_FOR || boss->ticks >= PATIENCE) {
        turn_to(boss, SIM_BOSS_AIMS, WARNS[step]);
        tell(m, SIM_BOSS_WARNS, after, (float)WARNS[step] * SIM_DT, events);
    }
}

static void press(sim_match *m, sim_events *events) {
    sim_boss *boss = &m->boss;
    for (int i = 0; i < CLAW_BUTTONS; ++i) {
        if (((boss->hit >> i) & 1) != 0 || flat_distance(boss->at, CLAW_BUTTON[i]) > CLAW_PRESSES) {
            continue;
        }
        boss->hit |= (uint8_t)(1u << i);
        int count = pressed(boss), by = prey(m);
        tell(m, SIM_BOSS_HURT, by, (float)count, events);
        if (by >= 0) {
            fight_give(m, by, A_BUTTON, events);
        }
        if (count < CLAW_BUTTONS) {
            return;
        }
        turn_to(boss, SIM_BOSS_BEATEN, 0);
        tell(m, SIM_BOSS_FALLS, by, (float)m->clock * SIM_DT, events);
        if (by >= 0) {
            fight_give(m, by, ALL_BUTTONS + A_SECOND * (int)(m->clock / SIM_HZ), events);
        }
        m->clock = m->clock < BOSS_ENDS ? m->clock : BOSS_ENDS;
        return;
    }
}

// It is down. The nearest car in it is caught; the others, and whoever has a shield,
// are pushed aside.
static void slam(sim_match *m, sim_events *events) {
    sim_boss *boss = &m->boss;
    int caught = -1;
    float nearest = CLAW_REACH;
    for (int i = 0; i < SIM_CARS; ++i) {
        const sim_car *car = &m->cars[i];
        float far = flat_distance(car->position, boss->at);
        if (car->wrecked == 0 && car->shield == 0 && car->position.y < 4.0f && far < nearest) {
            nearest = far;
            caught = i;
        }
    }
    tell(m, SIM_BOSS_SLAMS, caught, 0.0f, events);
    for (int i = 0; i < SIM_CARS; ++i) {
        sim_car *car = &m->cars[i];
        b3Vec3 out = b3Sub(car->position, boss->at);
        out.y = 0.0f;
        if (i == caught || b3Length(out) > CLAW_REACH + 1.5f || car->position.y > 4.0f) {
            continue;
        }
        b3Vec3 push = b3MulSV(9.0f, b3Normalize(out));
        push.y = 4.0f;
        b3Body_SetLinearVelocity(car->body, b3Add(b3MulSV(0.3f, car->velocity), push));
    }
    press(m, events);
    if (boss->state == SIM_BOSS_BEATEN) {
        return;
    }
    if (caught < 0) {
        turn_to(boss, SIM_BOSS_LIES, LIES);
        return;
    }
    special_drop(m, caught, events);
    boss->holds = (int8_t)caught;
    // The nearest water that isn't the lower deck: through the gap in the east, or off
    // the end of the pier, on either side of the big ramp.
    bool east = boss->at.x > -9.0f && boss->at.z < 36.0f;
    boss->to = east ? (b3Vec3){44.0f, CLAW_HIGH, b3ClampFloat(boss->at.z, -22.0f, 18.0f)}
                    : (b3Vec3){boss->at.x < 0.0f ? -30.0f : 30.0f, CLAW_HIGH, 63.0f};
    turn_to(boss, SIM_BOSS_LIFTS, LIFTS);
}

static void let_go(sim_match *m, sim_events *events) {
    if (m->boss.holds >= 0) {
        tell(m, SIM_BOSS_DROPS, m->boss.holds, 0.0f, events);
    }
    m->boss.holds = -1;
}

// What it holds goes where it goes, and still turns a little: it hangs.
static void hold(sim_match *m) {
    const sim_boss *boss = &m->boss;
    sim_car *car = &m->cars[boss->holds];
    b3Vec3 goal = {boss->at.x, boss->at.y + 0.3f, boss->at.z};
    b3Vec3 v = b3MulSV(12.0f, b3Sub(goal, car->position));
    float speed = b3Length(v);
    if (speed > 40.0f) {
        v = b3MulSV(40.0f / speed, v);
    }
    b3Body_SetAwake(car->body, true);
    b3Body_SetLinearVelocity(car->body, v);
    b3Body_SetAngularVelocity(car->body, b3MulSV(0.96f, b3Body_GetAngularVelocity(car->body)));
    // Up there it is not stuck, and what it fell from is nobody's work.
    car->anchor = car->position;
    car->tried_forward = car->tried_back = 0;
    car->last_by = -1;
}

static void carry(sim_match *m, sim_events *events) {
    sim_boss *boss = &m->boss;
    if (boss->state == SIM_BOSS_LIFTS) {
        float up = 1.0f - (float)boss->ticks / (float)LIFTS;
        boss->at.y = CLAW_HIGH * up * up * (3.0f - 2.0f * up);
        if (--boss->ticks == 0) {
            turn_to(boss, SIM_BOSS_CARRIES, CARRIES_FOR);
        }
    } else {
        b3Vec3 to = b3Sub(boss->to, boss->at);
        float far = b3Length(to), fast = CARRIES * SIM_DT;
        // Gently at both ends, or the car would fly on.
        fast *= b3MinFloat(1.0f, (float)(CARRIES_FOR - boss->ticks + 6) / 40.0f);
        fast = b3MinFloat(fast, 5.0f * SIM_DT * far + 0.02f);
        boss->at = far > fast ? b3MulAdd(boss->at, fast / far, to) : boss->to;
        if (--boss->ticks == 0 || far <= fast) {
            let_go(m, events);
            turn_to(boss, SIM_BOSS_LOOKS, 0);
            return;
        }
    }
    if (m->cars[boss->holds].wrecked > 0) { // shot while it hung there
        let_go(m, events);
        turn_to(boss, SIM_BOSS_RISES, RISES);
        return;
    }
    hold(m);
}

void claw_move(sim_match *m, sim_events *events) {
    sim_boss *boss = &m->boss;
    if (m->phase != SIM_PHASE_PLAY) {
        if (boss->holds >= 0) {
            let_go(m, events);
        }
        return;
    }
    switch (boss->state) {
    case SIM_BOSS_LOOKS:
        look(m, events);
        break;
    case SIM_BOSS_AIMS:
        if (--boss->ticks == 0) {
            slam(m, events);
        }
        // It starts to fall while the ring is still red, and is down when it isn't.
        boss->at.y = boss->state != SIM_BOSS_AIMS
                         ? 0.0f
                         : CLAW_HIGH * b3MinFloat(1.0f, (float)boss->ticks / (float)FALLS);
        break;
    case SIM_BOSS_LIES:
        if (--boss->ticks == 0) {
            turn_to(boss, SIM_BOSS_RISES, RISES);
        }
        break;
    case SIM_BOSS_RISES:
        boss->at.y =
            b3MaxFloat(boss->at.y, CLAW_HIGH * (1.0f - (float)(boss->ticks - 1) / (float)RISES));
        if (--boss->ticks == 0) {
            turn_to(boss, SIM_BOSS_LOOKS, 0);
        }
        break;
    case SIM_BOSS_LIFTS:
    case SIM_BOSS_CARRIES:
        carry(m, events);
        break;
    default:
        break;
    }
}

bool claw_comes_by(const sim_match *m, b3Vec3 at, b3Vec3 *away) {
    const sim_boss *boss = &m->boss;
    if (boss->kind != SIM_BOSS_CLAW || boss->state != SIM_BOSS_AIMS) {
        return false;
    }
    b3Vec3 out = b3Sub(at, boss->at);
    out.y = 0.0f;
    float far = b3Length(out);
    if (far > CLAW_REACH + 2.5f) {
        return false;
    }
    *away = far > 0.1f ? b3MulSV(1.0f / far, out) : b3Vec3_axisX;
    return true;
}
