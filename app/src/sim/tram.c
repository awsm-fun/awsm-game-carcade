// tram.c — see tram.h.

#include "sim/tram.h"

#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/runaway.h"
#include "sim/tuning.h"

static constexpr float EXIT = 12.0f;  // m before the wall: room for two cars and a hop
static constexpr float PASSED = 9.0f; // m behind its front: aside by then
static constexpr float ASIDE = 9.0f;  // m/s

// Its timetable. There is none when the last one runs around loose (runaway.h).
static const arena_tram *timetable(const sim_match *m) {
    static const arena_tram NONE = {0};
    return m->boss.kind == SIM_BOSS_RUNAWAY ? &NONE : &arena_get_spec(m->arena)->tram;
}

static bool look_at_tick(const arena_tram *tram, uint32_t tick, tram_now *now) {
    if (tram->every == 0) {
        return false;
    }
    // The first one comes when half the time is over.
    uint32_t shifted = tick + tram->every / 2;
    uint32_t run = shifted / tram->every, since = shifted % tram->every;
    float length = 2.0f * tram->half[0];
    float across = tram->to - tram->from;
    float gone = ((float)since - (float)tram->warn) * SIM_DT * tram->speed; // m its front is in
    bool over = gone > across + length;
    if (over) { // it's about the next one
        run += 1;
        gone = ((float)since - (float)tram->every - (float)tram->warn) * SIM_DT * tram->speed;
    }
    now->way = run % 2 == 0 ? 1.0f : -1.0f;
    now->nose = (now->way > 0.0f ? tram->from : tram->to) + now->way * gone;
    now->middle = now->nose - now->way * tram->half[0];
    now->until = -gone / tram->speed;
    now->announced = !over;
    now->there = !over && gone > -4.0f;
    return true;
}

bool tram_look(const sim_match *m, tram_now *now) {
    return look_at_tick(timetable(m), m->tick, now);
}

// Is this between its front and the wall that it leaves through, or was it just now?
static bool is_cornered(const arena_tram *tram, const tram_now *now, float x) {
    float wall = now->way > 0.0f ? tram->to : tram->from;
    return now->way * (wall - x) < EXIT && now->way * (now->nose - x) < PASSED;
}

// Nothing is pressed against the wall that it leaves through: that would throw it far
// away. The physics asks this about everything that touches the tram.
static bool presses(b3ShapeId a, b3ShapeId b, b3Pos point, b3Vec3 normal, void *context) {
    (void)point;
    (void)normal;
    const sim_match *m = context;
    tram_now now;
    b3BodyId body = b3Shape_GetBody(a);
    if (B3_ID_EQUALS(body, m->tram)) {
        body = b3Shape_GetBody(b);
    }
    return !tram_look(m, &now) ||
           !is_cornered(timetable(m), &now, (float)b3Body_GetPosition(body).x);
}

void tram_start(sim_match *m) {
    const arena_tram *tram = timetable(m);
    if (tram->every == 0) {
        return;
    }
    b3BodyDef def = b3DefaultBodyDef();
    def.type = b3_kinematicBody;
    def.isEnabled = false;
    def.userData = (void *)(uintptr_t)SIM_TAG_TRAM;
    m->tram = b3CreateBody(m->world, &def);
    b3ShapeDef shape = b3DefaultShapeDef();
    shape.filter.categoryBits = SIM_CATEGORY_TRAM;
    shape.baseMaterial.friction = 0.3f;
    shape.baseMaterial.userMaterialId = ARENA_SURFACE_METAL;
    shape.enablePreSolveEvents = true;
    b3World_SetPreSolveCallback(m->world, presses, m);
    b3BoxHull box = b3MakeBoxHull(tram->half[0], tram->half[1], tram->half[2]);
    b3CreateHullShape(m->tram, &shape, &box.base);
}

void tram_move(sim_match *m, sim_events *events) {
    const arena_tram *tram = timetable(m);
    tram_now before, now;
    if (!look_at_tick(tram, m->tick - 1, &before)) {
        return;
    }
    look_at_tick(tram, m->tick, &now);
    if (now.announced != before.announced && now.announced) {
        sim_emit(m, events,
                 (sim_event){.type = SIM_EVENT_TRAM,
                             .car = -1,
                             .other = -1,
                             .value = now.until,
                             .where = {now.way > 0.0f ? tram->from : tram->to, 0.0f, 0.0f},
                             .normal = {now.way, 0.0f, 0.0f}});
    }
    if (now.there != b3Body_IsEnabled(m->tram)) {
        if (now.there) {
            b3Body_Enable(m->tram);
        } else {
            b3Body_Disable(m->tram);
        }
    }
    if (now.there) {
        b3Body_SetTransform(m->tram, (b3Pos){before.middle, tram->half[1] + tram->above, 0.0f},
                            b3Quat_identity);
        b3Body_SetLinearVelocity(m->tram, (b3Vec3){now.way * tram->speed, 0.0f, 0.0f});
    }
}

static void hit_by_it(sim_match *m, int index, sim_events *events) {
    const sim_car *car = &m->cars[index];
    if (car->shield > 0) {
        sim_emit(m, events,
                 (sim_event){.type = SIM_EVENT_SAVED,
                             .car = (int8_t)index,
                             .other = -1,
                             .where = car->position});
    } else {
        fight_wreck(m, index, -1, SIM_BY_TRAM, events);
    }
}

// Out of its way, before the wall that it leaves through.
static void push_aside(b3BodyId body, float z) {
    float y = b3Body_GetLinearVelocity(body).y;
    b3Vec3 v = {0.0f, b3MaxFloat(y, 2.0f), z < 0.0f ? -ASIDE : ASIDE};
    b3Body_SetLinearVelocity(body, v);
}

void tram_hit(sim_match *m, sim_events *events) {
    constexpr float FROM = 6.0f; // m/s faster than the car, or it only pushes
    const arena_tram *tram = timetable(m);
    tram_now now;
    if (!tram_look(m, &now) || !now.there) {
        return;
    }
    for (int i = 0; i < SIM_CARS; ++i) {
        sim_car *car = &m->cars[i];
        const car_spec *spec = car_get_spec(car->kind);
        if (car->inside >= 0 || car->position.y > tram->above + 2.0f * tram->half[1] - 0.6f) {
            continue;
        }
        // How far the car reaches along the rails and across, the way it stands.
        b3Vec3 along = b3RotateVector(car->rotation, (b3Vec3){0.0f, 0.0f, spec->half_length});
        b3Vec3 beside = b3RotateVector(car->rotation, (b3Vec3){spec->half_width, 0.0f, 0.0f});
        float x = b3AbsFloat(along.x) + b3AbsFloat(beside.x);
        float z = b3AbsFloat(along.z) + b3AbsFloat(beside.z);
        float ahead = now.way * (car->position.x - now.nose);
        bool there = ahead - x <= 0.3f && b3AbsFloat(car->position.z) - 0.8f * z <= tram->half[2];
        if (there && is_cornered(tram, &now, car->position.x) &&
            b3AbsFloat(car->velocity.z) < 0.7f * ASIDE) {
            push_aside(car->body, car->position.z);
            if (car->wrecked == 0 && ahead + x >= -1.5f) {
                hit_by_it(m, i, events);
            }
            continue;
        }
        if (!there || car->wrecked > 0 || ahead + x < -1.5f ||
            now.way * car->velocity.x > tram->speed - FROM) {
            continue;
        }
        float side = car->position.z < 0.0f ? -1.0f : 1.0f;
        b3Body_SetLinearVelocity(car->body,
                                 (b3Vec3){now.way * tram->speed * 0.9f, 7.0f, side * 9.0f});
        b3Body_SetAngularVelocity(car->body, (b3Vec3){side * 2.0f, 3.0f, -now.way * 3.0f});
        hit_by_it(m, i, events);
    }
    for (int i = 0; i < m->prop_count; ++i) {
        b3BodyId body = m->props[i].body;
        b3Vec3 at = b3ToVec3(b3Body_GetPosition(body));
        if (m->props[i].gone == 0 && is_cornered(tram, &now, at.x) &&
            now.way * (at.x - now.nose) < 1.0f && b3AbsFloat(at.z) < tram->half[2] + 0.6f &&
            at.y < tram->above + 2.0f * tram->half[1]) {
            push_aside(body, at.z);
        }
    }
}

bool tram_comes_by(const sim_match *m, float x, float after, float margin) {
    const arena_tram *tram = timetable(m);
    tram_now now;
    if (!tram_look(m, &now) || !now.announced) {
        return false;
    }
    // Seconds from then until its front is at x, and since its end was.
    float front = now.way * (x - now.nose) / tram->speed - after;
    return front < margin && front > -(2.0f * tram->half[0] + 2.0f) / tram->speed;
}

float tram_roof(const sim_match *m, b3Vec3 at, float margin) {
    if (B3_IS_NULL(m->tram)) {
        return 0.0f;
    }
    const arena_tram *tram = &arena_get_spec(m->arena)->tram;
    b3Vec3 half = {tram->half[0], tram->half[1], tram->half[2]};
    if (m->boss.kind == SIM_BOSS_RUNAWAY) {
        half = (b3Vec3){RUNAWAY_HALF[0], RUNAWAY_HALF[1], RUNAWAY_HALF[2]};
    }
    b3Vec3 in = b3Body_GetLocalPoint(m->tram, (b3Pos){at.x, at.y, at.z});
    if (b3AbsFloat(in.x) > half.x + margin || b3AbsFloat(in.y) > half.y + margin ||
        b3AbsFloat(in.z) > half.z + margin) {
        return 0.0f;
    }
    return at.y - in.y + half.y;
}
