// tram.c — see tram.h.

#include "sim/tram.h"

#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/tuning.h"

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
    return look_at_tick(&arena_get_spec(m->arena)->tram, m->tick, now);
}

void tram_start(sim_match *m) {
    const arena_tram *tram = &arena_get_spec(m->arena)->tram;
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
    b3BoxHull box = b3MakeBoxHull(tram->half[0], tram->half[1], tram->half[2]);
    b3CreateHullShape(m->tram, &shape, &box.base);
}

void tram_move(sim_match *m, sim_events *events) {
    const arena_tram *tram = &arena_get_spec(m->arena)->tram;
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

void tram_hit(sim_match *m, sim_events *events) {
    constexpr float FROM = 6.0f; // m/s faster than the car, or it only pushes
    const arena_tram *tram = &arena_get_spec(m->arena)->tram;
    tram_now now;
    if (!tram_look(m, &now) || !now.there) {
        return;
    }
    for (int i = 0; i < SIM_CARS; ++i) {
        sim_car *car = &m->cars[i];
        const car_spec *spec = car_get_spec(car->kind);
        if (car->wrecked > 0 || car->position.y > tram->above + 2.0f * tram->half[1] - 0.6f ||
            now.way * car->velocity.x > tram->speed - FROM) {
            continue;
        }
        // How far the car reaches along the rails and across, the way it stands.
        b3Vec3 along = b3RotateVector(car->rotation, (b3Vec3){0.0f, 0.0f, spec->half_length});
        b3Vec3 beside = b3RotateVector(car->rotation, (b3Vec3){spec->half_width, 0.0f, 0.0f});
        float x = b3AbsFloat(along.x) + b3AbsFloat(beside.x);
        float z = b3AbsFloat(along.z) + b3AbsFloat(beside.z);
        float ahead = now.way * (car->position.x - now.nose);
        if (ahead - x > 0.3f || ahead + x < -1.5f ||
            b3AbsFloat(car->position.z) - 0.8f * z > tram->half[2]) {
            continue;
        }
        float side = car->position.z < 0.0f ? -1.0f : 1.0f;
        b3Body_SetLinearVelocity(car->body,
                                 (b3Vec3){now.way * tram->speed * 0.9f, 7.0f, side * 9.0f});
        b3Body_SetAngularVelocity(car->body, (b3Vec3){side * 2.0f, 3.0f, -now.way * 3.0f});
        if (car->shield > 0) {
            sim_emit(m, events,
                     (sim_event){.type = SIM_EVENT_SAVED,
                                 .car = (int8_t)i,
                                 .other = -1,
                                 .where = car->position});
        } else {
            fight_wreck(m, i, -1, SIM_BY_TRAM, events);
        }
    }
}

bool tram_comes_by(const sim_match *m, float x, float after, float margin) {
    const arena_tram *tram = &arena_get_spec(m->arena)->tram;
    tram_now now;
    if (!tram_look(m, &now) || !now.announced) {
        return false;
    }
    // Seconds from then until its front is at x, and since its end was.
    float front = now.way * (x - now.nose) / tram->speed - after;
    return front < margin && front > -(2.0f * tram->half[0] + 2.0f) / tram->speed;
}
