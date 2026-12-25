// crane.c — see crane.h.

#include "sim/crane.h"

#include "sim/cars.h"
#include "sim/drive.h"
#include "sim/tuning.h"

static float ease(float from, float to, float tick) {
    float t = b3ClampFloat((tick - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static b3Vec3 place(const float at[3]) {
    return (b3Vec3){at[0], at[1], at[2]};
}

static bool look_at_tick(const arena_crane *crane, uint32_t tick, int mark, crane_now *now) {
    if (crane->mark_count == 0) {
        return false;
    }
    uint32_t run = tick / CRANE_EVERY;
    float since = (float)(tick % CRANE_EVERY);
    b3Vec3 from = place(crane->marks[mark]);
    b3Vec3 to = place(crane->drops[run % (uint32_t)crane->drop_count]);
    b3Vec3 last = place(crane->marks[0]); // where it was the last time, or starts
    if (run > 0) {
        last = place(crane->drops[(run - 1) % (uint32_t)crane->drop_count]);
    }
    float came = ease(CRANE_CHOOSES, CRANE_COMES, since);
    float carried = ease(CRANE_CARRIES, CRANE_THERE, since);
    now->magnet.x = last.x + came * (from.x - last.x) + carried * (to.x - from.x);
    now->magnet.z = last.z + came * (from.z - last.z) + carried * (to.z - from.z);
    float high = crane->high, open = to.y + CRANE_DROP;
    now->magnet.y = high +
                    (from.y + CRANE_OVER - high) * (ease(CRANE_DOWN, CRANE_GRABS, since) -
                                                    ease(CRANE_GRABS, CRANE_UP, since)) +
                    (open - high) * (ease(CRANE_LOWERS, CRANE_OPENS, since) -
                                     ease(CRANE_OPENS + 20, CRANE_OPENS + 90, since));
    now->from = from;
    now->chosen = since >= CRANE_CHOOSES;
    now->to = to;
    now->until = ((float)CRANE_GRABS - since) * SIM_DT;
    now->warns = since >= CRANE_GRABS - CRANE_WARNS && since < CRANE_GRABS;
    now->carries = since >= CRANE_GRABS && since < CRANE_OPENS;
    return true;
}

// Not while it is the boss: that goes where it likes.
bool crane_look(const sim_match *m, crane_now *now) {
    if (m->boss.kind == SIM_BOSS_LIFT) {
        return false;
    }
    uint32_t tick = m->crane_rests ? 0 : m->tick;
    return look_at_tick(&arena_get_spec(m->arena)->crane, tick, m->crane_mark, now);
}

void crane_start(sim_match *m) {
    crane_now now;
    if (!look_at_tick(&arena_get_spec(m->arena)->crane, 0, 0, &now)) {
        return;
    }
    b3BodyDef def = b3DefaultBodyDef();
    def.type = b3_kinematicBody;
    def.position = b3ToPos(m->boss.kind == SIM_BOSS_LIFT ? m->boss.at : now.magnet);
    m->magnet = b3CreateBody(m->world, &def); // nothing touches it, things only hang from it
}

// ── What hangs from it ─────────────────────────────────────────────────────

static void open_one(sim_held *held) {
    if (b3Joint_IsValid(held->joint)) {
        b3DestroyJoint(held->joint, true);
    }
    *held = (sim_held){0};
}

static void say_loose(sim_match *m, int index, sim_events *events) {
    const sim_car *car = &m->cars[index];
    sim_emit(
        m, events,
        (sim_event){
            .type = SIM_EVENT_DROP, .car = (int8_t)index, .other = -1, .where = car->position});
}

static sim_held *held_car(sim_match *m, int index) {
    for (int i = 0; i < SIM_HELD; ++i) {
        if (m->held[i].tag == SIM_TAG_CAR + index) {
            return &m->held[i];
        }
    }
    return nullptr;
}

bool crane_holds(const sim_match *m, int index) {
    return held_car((sim_match *)(uintptr_t)m, index) != nullptr;
}

void crane_let_go(sim_match *m, int index, sim_events *events) {
    sim_held *held = held_car(m, index);
    if (held != nullptr) {
        open_one(held);
        say_loose(m, index, events);
    }
}

bool crane_reaches(const crane_now *now, b3Vec3 at) {
    b3Vec3 mark = now->from;
    return b3AbsFloat(at.x - mark.x) < CRANE_WIDE && b3AbsFloat(at.z - mark.z) < CRANE_WIDE &&
           at.y > mark.y - 1.0f && at.y < mark.y + CRANE_OVER;
}

static void take(sim_match *m, int tag, b3BodyId body, b3Vec3 grip, b3Vec3 magnet) {
    constexpr float PLATE = 1.4f; // half of the magnet
    for (int i = 0; i < SIM_HELD; ++i) {
        sim_held *held = &m->held[i];
        if (held->tag != 0) {
            continue;
        }
        b3Vec3 top = b3ToVec3(b3Body_GetWorldPoint(body, grip));
        b3Vec3 at = {b3ClampFloat(top.x - magnet.x, -PLATE, PLATE), 0.0f,
                     b3ClampFloat(top.z - magnet.z, -PLATE, PLATE)};
        held->tag = (uint8_t)tag;
        held->rope = b3MaxFloat(b3Distance(b3Add(magnet, at), top), CRANE_ROPE);
        b3DistanceJointDef def = b3DefaultDistanceJointDef();
        def.base.bodyIdA = m->magnet;
        def.base.bodyIdB = body;
        def.base.localFrameA.p = at;
        def.base.localFrameB.p = grip;
        def.length = held->rope;
        // A spring without force: only the greatest length holds.
        def.enableSpring = true;
        def.hertz = 0.0f;
        def.enableLimit = true;
        def.minLength = 0.0f;
        def.maxLength = held->rope;
        held->joint = b3CreateDistanceJoint(m->world, &def);
        b3Body_SetAwake(body, true);
        return;
    }
}

static void grab(sim_match *m, const crane_now *now, sim_events *events) {
    bool empty = true;
    for (int i = 0; i < SIM_CARS; ++i) {
        const sim_car *car = &m->cars[i];
        if (sim_is_out(car) || !crane_reaches(now, car->position)) {
            continue;
        }
        take(m, SIM_TAG_CAR + i, car->body, (b3Vec3){0.0f, car_get_spec(car->kind)->roof, 0.0f},
             now->magnet);
        empty = false;
        sim_emit(
            m, events,
            (sim_event){
                .type = SIM_EVENT_GRAB, .car = (int8_t)i, .other = -1, .where = car->position});
    }
    for (int i = 0; i < m->prop_count; ++i) {
        const sim_prop *prop = &m->props[i];
        if (prop->gone == 0 && crane_reaches(now, b3ToVec3(b3Body_GetPosition(prop->body)))) {
            take(m, SIM_TAG_PROP + i, prop->body, b3Vec3_zero, now->magnet);
        }
    }
    // Whoever is on it too didn't put anyone there.
    for (int i = 0; i < SIM_CARS; ++i) {
        int by = m->cars[i].last_by;
        if (crane_holds(m, i) && by >= 0 && crane_holds(m, by)) {
            m->cars[i].last_by = -1;
        }
    }
    if (empty) {
        sim_emit(m, events,
                 (sim_event){.type = SIM_EVENT_GRAB, .car = -1, .other = -1, .where = now->from});
    }
}

// Where the most cars are, the leader before others, and not the same twice.
static uint8_t choose_mark(const sim_match *m, const arena_crane *crane) {
    constexpr float NEAR = 20.0f; // m: from here on a car counts half
    int leader = sim_leader(m);
    int best = 0;
    float most = -1.0f;
    for (int i = 0; i < crane->mark_count; ++i) {
        float worth = 0.0f;
        for (int c = 0; c < SIM_CARS; ++c) {
            float far = b3DistanceSquared(m->cars[c].position, place(crane->marks[i]));
            float counts = sim_is_out(&m->cars[c]) ? 0.0f : c == leader ? 1.5f : 1.0f;
            worth += counts / (1.0f + far / (NEAR * NEAR));
        }
        if (i != m->crane_mark && worth > most) {
            most = worth;
            best = i;
        }
    }
    return (uint8_t)best;
}

static void open_all(sim_match *m, sim_events *events) {
    for (int i = 0; i < SIM_HELD; ++i) {
        int index = m->held[i].tag - SIM_TAG_CAR;
        if (m->held[i].tag == 0) {
            continue;
        }
        open_one(&m->held[i]);
        if (index < SIM_CARS) {
            say_loose(m, index, events);
        }
    }
}

// Returns how fast it goes, m/s.
static b3Vec3 move_magnet(sim_match *m, b3Vec3 before, b3Vec3 now) {
    b3Vec3 went = b3MulSV((float)SIM_HZ, b3Sub(now, before));
    b3Body_SetTransform(m->magnet, b3ToPos(before), b3Quat_identity);
    b3Body_SetLinearVelocity(m->magnet, went);
    return went;
}

void crane_carry(sim_match *m, b3Vec3 before, b3Vec3 now, sim_events *events) {
    b3Vec3 went = move_magnet(m, before, now);
    for (int i = 0; i < SIM_HELD; ++i) {
        sim_held *held = &m->held[i];
        if (held->tag == 0) {
            continue;
        }
        int index = held->tag - SIM_TAG_CAR;
        bool car = index < SIM_CARS;
        // Something solid holds this back.
        if (b3DistanceJoint_GetCurrentLength(held->joint) > held->rope + CRANE_TEARS) {
            open_one(held);
            if (car) {
                say_loose(m, index, events);
            }
            continue;
        }
        held->rope = b3MaxFloat(held->rope - CRANE_REEL * SIM_DT, CRANE_ROPE);
        b3DistanceJoint_SetLengthRange(held->joint, 0.0f, held->rope);
        b3BodyId body = b3Joint_GetBodyB(held->joint);
        b3Vec3 v = b3Body_GetLinearVelocity(body);
        // Down too: in low gravity it falls slower than the magnet comes down, and the
        // slack rope would throw it about.
        v = b3MulAdd(v, CRANE_CALM * SIM_DT, b3Sub(went, v));
        b3Body_SetLinearVelocity(body, v);
        // Whoever got it onto the mark still gets the points when it lands in the dock.
        if (car && m->cars[index].last_by >= 0 && m->tick - m->cars[index].last_tick < BLAME) {
            m->cars[index].last_tick = m->tick;
        }
    }
}

void crane_take(sim_match *m, int index, b3Vec3 magnet) {
    const sim_car *car = &m->cars[index];
    take(m, SIM_TAG_CAR + index, car->body, (b3Vec3){0.0f, car_get_spec(car->kind)->roof, 0.0f},
         magnet);
}

void crane_move(sim_match *m, sim_events *events) {
    const arena_crane *crane = &arena_get_spec(m->arena)->crane;
    crane_now before, now;
    if (m->crane_rests || m->boss.kind == SIM_BOSS_LIFT) {
        return;
    }
    if (crane->mark_count > 0 && m->tick % CRANE_EVERY == (uint32_t)CRANE_CHOOSES) {
        m->crane_mark = choose_mark(m, crane);
    }
    if (!look_at_tick(crane, m->tick - 1, m->crane_mark, &before)) {
        return;
    }
    look_at_tick(crane, m->tick, m->crane_mark, &now);
    move_magnet(m, before.magnet, now.magnet);
    if (now.warns && !before.warns) {
        sim_emit(m, events,
                 (sim_event){.type = SIM_EVENT_CRANE,
                             .car = -1,
                             .other = -1,
                             .value = now.until,
                             .where = now.from,
                             .normal = b3Vec3_axisY});
    }
    if (now.carries && !before.carries && m->phase != SIM_PHASE_COUNTDOWN) {
        grab(m, &now, events);
    }
    if (!now.carries && before.carries) {
        open_all(m, events);
    }
    crane_carry(m, before.magnet, now.magnet, events);
}
