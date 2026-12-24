// runaway.c — see runaway.h.

#include "sim/runaway.h"

#include "sim/boss.h"
#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/nav.h"
#include "sim/tuning.h"

// With each wall it gets quicker.
static constexpr float CHARGES[] = {25.0f, 28.0f, 31.0f}; // m/s
static constexpr uint16_t AIMS[] = {72, 63, 54};          // ticks from seeing to charging
static constexpr float PUSH = 70.0f;                      // m/s², how it gets going
static constexpr float HUNTS = 12.0f;                     // m/s, through the streets
static constexpr float HURRIES = 20.0f;                   // m/s, as long as everybody is far away
static constexpr float TURNS = 2.2f;                      // rad/s
static constexpr float SEES = 42.0f;                      // m
static constexpr float BEYOND = 11.0f;    // m that it goes on behind whom it charged at
static constexpr uint16_t RESTS = 60;     // ticks, before it hunts again
static constexpr uint16_t LIES = 100;     // after a wall
static constexpr uint16_t BACKS = 60;     // after each charge
static constexpr uint16_t PATIENCE = 300; // ticks near somebody without seeing them
static constexpr uint16_t THINKS = 12;    // ticks from one look at the map to the next
static constexpr float BACKS_AT = 6.0f;   // m/s
static constexpr float RAMS = 45.0f;      // damage: the third time in a row is the end
static constexpr float CAR_ROOF = 2.6f;   // over this a car is over it, not in front
static constexpr float SHOVES = 7.0f;     // m/s, whoever is beside it
static constexpr float HALF_WAY = 1.25f;  // of the free way that it needs
static constexpr float LONG = RUNAWAY_HALF[2];

static b3Vec3 ahead(float way) {
    b3CosSin turn = b3ComputeCosSin(way);
    return (b3Vec3){turn.sine, 0.0f, turn.cosine};
}

static b3Vec3 flat(b3Vec3 v) {
    return (b3Vec3){v.x, 0.0f, v.z};
}

static float turn_between(float from, float to) {
    return b3UnwindAngle(to - from);
}

void runaway_start(sim_match *m) {
    sim_boss *boss = &m->boss;
    boss->at = (b3Vec3){62.0f, 0.0f, 0.0f}; // on the rails, at the other end of the street
    boss->way = -0.5f * B3_PI;
    boss->to = boss->at;
    boss_turn_to(boss, SIM_BOSS_LOOKS, RESTS);

    b3BodyDef def = b3DefaultBodyDef();
    def.type = b3_kinematicBody;
    def.position = (b3Pos){boss->at.x, RUNAWAY_HALF[1] + RUNAWAY_ABOVE, boss->at.z};
    def.userData = (void *)(uintptr_t)SIM_TAG_TRAM;
    m->tram = b3CreateBody(m->world, &def);
    b3ShapeDef shape = b3DefaultShapeDef();
    shape.filter.categoryBits = SIM_CATEGORY_TRAM;
    for (int i = 0; i < SIM_CARS; ++i) {
        shape.filter.maskBits &= ~(SIM_CATEGORY_CAR << i);
    }
    shape.baseMaterial.friction = 0.3f;
    shape.baseMaterial.userMaterialId = ARENA_SURFACE_METAL;
    b3BoxHull box = b3MakeBoxHull(RUNAWAY_HALF[0], RUNAWAY_HALF[1], RUNAWAY_HALF[2]);
    b3CreateHullShape(m->tram, &shape, &box.base);
}

bool runaway_charges(const sim_boss *boss) {
    return boss->kind == SIM_BOSS_RUNAWAY &&
           (boss->state == SIM_BOSS_CHARGES ||
            (boss->state == SIM_BOSS_AIMS && boss->ticks <= RUNAWAY_LOCKED));
}

// How far its front gets from its middle, at most `far`, and what is there.
static float free_way(const sim_boss *boss, float far, bool *wall) {
    b3Vec3 way = ahead(boss->way), side = {way.z * HALF_WAY, 0.8f, -way.x * HALF_WAY};
    *wall = false;
    for (int i = -1; i <= 1; ++i) {
        b3Vec3 from = {boss->at.x + (float)i * side.x, boss->at.y + side.y,
                       boss->at.z + (float)i * side.z};
        float fraction;
        b3Vec3 normal;
        if (sim_look(from, b3MulSV(far, way), &fraction, &normal)) {
            far *= fraction;
            *wall = normal.y < 0.6f; // and not a ramp
        }
    }
    // It doesn't leave the ground for anybody.
    for (float d = LONG; d < far; d += 1.5f) {
        b3Vec3 at = b3MulAdd(boss->at, d + 1.5f, way);
        float fraction;
        b3Vec3 normal;
        at.y += 1.0f;
        if (!sim_look(at, (b3Vec3){0.0f, -1.6f, 0.0f}, &fraction, &normal) && d + 1.5f < far) {
            *wall = false;
            return d;
        }
    }
    return far;
}

static void make_up_its_mind(sim_match *m, int prey, sim_events *events) {
    sim_boss *boss = &m->boss;
    float far = LONG + BEYOND;
    if (prey >= 0) {
        far = BEYOND + b3MaxFloat(LONG, b3Length(flat(b3Sub(m->cars[prey].position, boss->at))));
    }
    bool wall;
    far = free_way(boss, far, &wall);
    boss->near = wall ? 1 : 0;
    boss->to = b3MulAdd(boss->at, far, ahead(boss->way));
    boss_tell(m, SIM_BOSS_WARNS, prey, (float)RUNAWAY_LOCKED * SIM_DT, events);
}

static void turn_towards(sim_boss *boss, b3Vec3 at) {
    b3Vec3 to = flat(b3Sub(at, boss->at));
    if (b3Length(to) > 0.5f) {
        float turn = turn_between(boss->way, b3Atan2(to.x, to.z));
        boss->way += b3ClampFloat(turn, -TURNS * SIM_DT, TURNS * SIM_DT);
    }
}

// And could get there, too.
static bool sees(const sim_match *m, int prey) {
    b3Vec3 at = m->cars[prey].position;
    b3Vec3 to = flat(b3Sub(at, m->boss.at));
    float far = b3Length(to);
    if (at.y > m->boss.at.y + CAR_ROOF || far > SEES ||
        !nav_straight(m->boss.at, (b3Vec3){at.x, m->boss.at.y, at.z})) {
        return false;
    }
    sim_boss looks = m->boss;
    looks.way = b3Atan2(to.x, to.z);
    bool wall;
    return free_way(&looks, far, &wall) > far - 2.0f;
}

static void hunt(sim_match *m) {
    sim_boss *boss = &m->boss;
    if (boss->ticks > 0) {
        boss->ticks -= 1;
        return;
    }
    int prey = boss_prey(m);
    if (prey < 0 || sim_is_out(&m->cars[prey])) {
        return;
    }
    // Somebody close by whom it can't get at, behind a corner, say: it loses patience.
    float far_off = b3Length(flat(b3Sub(m->cars[prey].position, boss->at)));
    boss->near = far_off < SEES ? boss->near + 1 : 0;
    if (sees(m, prey) || boss->near > PATIENCE) {
        b3Vec3 to = flat(b3Sub(m->cars[prey].position, boss->at));
        if (b3AbsFloat(turn_between(boss->way, b3Atan2(to.x, to.z))) > 0.35f) {
            turn_towards(boss, m->cars[prey].position); // on the spot, and only then it aims
            return;
        }
        boss_turn_to(boss, SIM_BOSS_AIMS, AIMS[b3MinInt(boss_hurts(boss), BOSS_LIVES - 1)]);
        return;
    }
    if (m->tick % THINKS == 0 || b3Length(flat(b3Sub(boss->to, boss->at))) < 1.0f) {
        b3Vec3 at = m->cars[prey].position;
        int here = nav_find(boss->at), there = nav_find((b3Vec3){at.x, 0.0f, at.z});
        if (!nav_next(boss->at, here, there, &boss->to)) {
            boss->to = boss->at;
        }
    }
    turn_towards(boss, boss->to);
    b3Vec3 to = flat(b3Sub(boss->to, boss->at));
    float far = b3Length(to);
    if (far > 0.01f) {
        // Slower while it turns. It goes where it wants to, and its body follows.
        float along = b3Dot(ahead(boss->way), to) / far;
        float most = far_off > SEES ? HURRIES : HUNTS;
        float fast = most * b3ClampFloat(along, 0.15f, 1.0f) * SIM_DT;
        b3Vec3 next = b3MulAdd(boss->at, b3MinFloat(fast, far) / far, to);
        float up = boss->to.y - boss->at.y;
        next.y = boss->at.y + b3ClampFloat(up, -0.1f, 0.1f);
        boss->at = next;
    }
}

static void aim(sim_match *m, sim_events *events) {
    sim_boss *boss = &m->boss;
    int prey = boss_prey(m);
    if (boss->ticks > RUNAWAY_LOCKED && prey >= 0 && m->cars[prey].inside < 0) {
        turn_towards(boss, m->cars[prey].position);
    }
    boss->ticks -= 1;
    if (boss->ticks == RUNAWAY_LOCKED) {
        make_up_its_mind(m, prey, events);
    } else if (boss->ticks == 0) {
        boss->state = SIM_BOSS_CHARGES; // `near` says what is at the end
        boss->fast = 0.0f;
        boss->rammed = 0;
    }
}

static void charge(sim_match *m, sim_events *events) {
    sim_boss *boss = &m->boss;
    float left = b3Length(flat(b3Sub(boss->to, boss->at))) - LONG;
    float most = CHARGES[b3MinInt(boss_hurts(boss), BOSS_LIVES - 1)];
    boss->fast = b3MinFloat(boss->fast + PUSH * SIM_DT, most);
    if (boss->near == 0) { // nothing there: it brakes in time
        boss->fast = b3MinFloat(boss->fast, sqrtf(2.0f * PUSH * b3MaxFloat(left, 0.0f)) + 0.5f);
    }
    float step = b3MinFloat(boss->fast * SIM_DT, left);
    if (step > 0.0f) {
        boss->at = b3MulAdd(boss->at, step, ahead(boss->way));
    }
    if (left - step > 0.02f) {
        return;
    }
    boss->fast = 0.0f;
    if (boss->near == 0) { // it backs off, so that nobody is stuck between it and a wall
        boss_turn_to(boss, SIM_BOSS_RISES, BACKS);
        return;
    }
    boss_turn_to(boss, SIM_BOSS_LIES, LIES);
    boss_tell(m, SIM_BOSS_SLAMS, -1, 0.0f, events);
    for (int i = 0; i < BOSS_LIVES; ++i) {
        float beside = b3Length(flat(b3Sub(boss->to, RUNAWAY_TARGET[i].at)));
        if (((boss->hit >> i) & 1) == 0 && beside < RUNAWAY_HITS) {
            boss_hurt(m, i, events);
            return;
        }
    }
}

void runaway_move(sim_match *m, sim_events *events) {
    sim_boss *boss = &m->boss;
    b3Vec3 before = boss->at;
    float way = boss->way;
    if (m->phase == SIM_PHASE_PLAY) {
        switch (boss->state) {
        case SIM_BOSS_LOOKS:
            hunt(m);
            break;
        case SIM_BOSS_AIMS:
            aim(m, events);
            break;
        case SIM_BOSS_CHARGES:
            charge(m, events);
            break;
        case SIM_BOSS_LIES:
            if (--boss->ticks == 0) {
                boss_turn_to(boss, SIM_BOSS_RISES, BACKS);
            }
            break;
        case SIM_BOSS_RISES: // back the way it came
            boss->at = b3MulAdd(boss->at, -BACKS_AT * SIM_DT, ahead(boss->way));
            if (--boss->ticks == 0) {
                boss->to = boss->at;
                boss_turn_to(boss, SIM_BOSS_LOOKS, RESTS);
            }
            break;
        default:
            break;
        }
    }
    b3Pos at = {before.x, before.y + RUNAWAY_HALF[1] + RUNAWAY_ABOVE, before.z};
    b3Body_SetTransform(m->tram, at, b3MakeQuatFromAxisAngle(b3Vec3_axisY, way));
    b3Body_SetLinearVelocity(m->tram, b3MulSV((float)SIM_HZ, b3Sub(boss->at, before)));
    b3Body_SetAngularVelocity(m->tram,
                              (b3Vec3){0.0f, turn_between(way, boss->way) * (float)SIM_HZ, 0.0f});
}

// Whoever it charged into flies. Only a shield keeps them whole.
static void ram(sim_match *m, int index, float side, sim_events *events) {
    sim_boss *boss = &m->boss;
    const sim_car *car = &m->cars[index];
    boss->rammed |= (uint8_t)(1u << index);
    b3Vec3 way = ahead(boss->way);
    b3Vec3 v = b3MulSV(0.9f * boss->fast, way);
    v = b3MulAdd(v, side < 0.0f ? -9.0f : 9.0f, (b3Vec3){way.z, 0.0f, -way.x});
    v.y = 7.0f;
    b3Body_SetLinearVelocity(car->body, v);
    b3Body_SetAngularVelocity(car->body, (b3Vec3){2.0f, 3.0f, side < 0.0f ? 3.0f : -3.0f});
    if (car->shield > 0) {
        sim_emit(m, events,
                 (sim_event){.type = SIM_EVENT_SAVED,
                             .car = (int8_t)index,
                             .other = -1,
                             .where = car->position});
    } else {
        fight_hurt(m, index, -1, RAMS, SIM_BY_TRAM, events);
    }
}

void runaway_hit(sim_match *m, sim_events *events) {
    const sim_boss *boss = &m->boss;
    b3Vec3 way = ahead(boss->way), beside = {way.z, 0.0f, -way.x};
    for (int i = 0; i < SIM_CARS; ++i) {
        const sim_car *car = &m->cars[i];
        const car_spec *spec = car_get_spec(car->kind);
        b3Vec3 off = b3Sub(car->position, boss->at);
        if (car->inside >= 0 || off.y > CAR_ROOF + 1.0f || off.y < -1.5f) {
            continue;
        }
        // How far the car reaches along it and across, the way it stands.
        b3Vec3 longs = b3RotateVector(car->rotation, (b3Vec3){0.0f, 0.0f, spec->half_length});
        b3Vec3 wides = b3RotateVector(car->rotation, (b3Vec3){spec->half_width, 0.0f, 0.0f});
        float along = b3Dot(off, way), across = b3Dot(off, beside);
        float long_room = LONG + b3AbsFloat(b3Dot(longs, way)) + b3AbsFloat(b3Dot(wides, way));
        float side_room =
            RUNAWAY_HALF[0] + b3AbsFloat(b3Dot(longs, beside)) + b3AbsFloat(b3Dot(wides, beside));
        float in_long = long_room - b3AbsFloat(along), in_side = side_room - b3AbsFloat(across);
        if (in_long <= 0.0f || in_side <= 0.0f) {
            continue;
        }
        if (b3Dot(car->velocity, way) > boss->fast - 5.0f && boss->fast > 8.0f && along > 0.0f) {
            continue; // it flies already
        }
        bool in_front = along > 0.0f && in_side > 0.25f;
        bool charges = boss->state == SIM_BOSS_CHARGES && boss->fast > 8.0f;
        // One charge hits a car once, also if a wall stops its flight.
        bool rammed = ((boss->rammed >> i) & 1) != 0;
        if (charges && in_front && car->wrecked == 0 && !rammed) {
            ram(m, i, across, events);
            continue;
        }
        // Out where it is nearest, but not on ahead of it into the wall.
        b3Vec3 out = in_side < in_long || (charges && in_front)
                         ? b3MulSV(across < 0.0f ? -1.0f : 1.0f, beside)
                         : b3MulSV(along < 0.0f ? -1.0f : 1.0f, way);
        float fast = b3Dot(car->velocity, out);
        if (fast < SHOVES) {
            b3Body_SetLinearVelocity(car->body, b3MulAdd(car->velocity, SHOVES - fast, out));
        }
    }
}

bool runaway_comes_by(const sim_match *m, b3Vec3 at, b3Vec3 *away) {
    const sim_boss *boss = &m->boss;
    if (!runaway_charges(boss)) {
        return false;
    }
    b3Vec3 way = ahead(boss->way), beside = {way.z, 0.0f, -way.x}, off = b3Sub(at, boss->at);
    float along = b3Dot(off, way), across = b3Dot(off, beside);
    float far = b3Length(flat(b3Sub(boss->to, boss->at)));
    if (along < -2.0f || along > far + 2.0f || b3AbsFloat(across) > RUNAWAY_HALF[0] + 2.5f ||
        off.y > CAR_ROOF) {
        return false;
    }
    *away = b3MulSV(across < 0.0f ? -1.0f : 1.0f, beside);
    return true;
}
