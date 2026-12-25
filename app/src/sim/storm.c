// storm.c — see storm.h.

#include "sim/storm.h"

#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/tuning.h"

enum { NOBODY = -1, NOT_YET = -2 };

static bool look_at_tick(const arena_storm *storm, uint32_t tick, storm_now *now) {
    if (storm->every == 0) {
        return false;
    }
    uint32_t run = tick / storm->every;
    int since = (int)(tick % storm->every);
    int starts = storm->every - storm->blows; // so it ends with the turn
    int left = storm->every - since;
    float way = run % 2 == 0 ? 1.0f : -1.0f;
    now->way = (b3Vec3){way * storm->way[0], 0.0f, way * storm->way[1]};
    now->until = (float)(starts - since) * SIM_DT;
    now->blows = since >= starts;
    now->warns = !now->blows && since >= starts - storm->warn;
    now->strikes = left <= STORM_CRACKLES ? (float)left * SIM_DT : -1.0f;
    return true;
}

bool storm_look(const sim_match *m, storm_now *now) {
    // In the garage it stays calm: it would announce a storm that never comes.
    return !m->crane_rests && look_at_tick(&arena_get_spec(m->arena)->storm, m->tick, now);
}

static int find_highest(const sim_match *m) {
    int best = NOBODY;
    float high = STORM_LOW;
    for (int i = 0; i < SIM_CARS; ++i) {
        const sim_car *car = &m->cars[i];
        if (!sim_is_out(car) && car->position.y > high) {
            high = car->position.y;
            best = i;
        }
    }
    return best;
}

int storm_target(const sim_match *m) {
    // Whoever is gone since it settled, also into somebody's mouth, is spared.
    return m->bolt < 0 || sim_is_out(&m->cars[m->bolt]) ? NOBODY : m->bolt;
}

void storm_blow(sim_match *m, sim_events *events) {
    storm_now now, before;
    if (!storm_look(m, &now)) {
        return;
    }
    look_at_tick(&arena_get_spec(m->arena)->storm, m->tick - 1, &before);
    if (now.warns && !before.warns) {
        sim_emit(m, events,
                 (sim_event){.type = SIM_EVENT_STORM,
                             .car = -1,
                             .other = -1,
                             .value = now.until,
                             .normal = now.way});
    }
    if (!now.blows) {
        return;
    }
    // One flies much longer when there is less gravity, so it pushes less then.
    float part = b3World_GetGravity(m->world).y / -SIM_GRAVITY;
    b3Vec3 push = b3MulSV(STORM_PUSH * part * SIM_DT, now.way);
    for (int i = 0; i < SIM_CARS; ++i) {
        const sim_car *car = &m->cars[i];
        if (car->grounded == 0 && car->air_ticks > STORM_AIR && car->down_ticks == 0) {
            b3Body_SetLinearVelocity(car->body, b3Add(b3Body_GetLinearVelocity(car->body), push));
        }
    }
}

void storm_strike(sim_match *m, sim_events *events) {
    storm_now now;
    if (!storm_look(m, &now) || now.strikes < 0.0f) {
        m->bolt = NOT_YET;
        return;
    }
    if (m->bolt == NOT_YET || now.strikes > STORM_SETTLES) {
        int highest = find_highest(m);
        if (highest >= 0 && highest != m->bolt) {
            sim_emit(m, events,
                     (sim_event){.type = SIM_EVENT_CHARGE,
                                 .car = (int8_t)highest,
                                 .other = -1,
                                 .value = now.strikes,
                                 .where = m->cars[highest].position});
        }
        m->bolt = (int8_t)highest;
    }
    if (now.strikes > 1.5f * SIM_DT) {
        return;
    }
    int target = storm_target(m);
    const float *tower = arena_get_spec(m->arena)->storm.tower;
    b3Vec3 at = target >= 0 ? m->cars[target].position : (b3Vec3){tower[0], tower[1], tower[2]};
    sim_emit(m, events,
             (sim_event){.type = SIM_EVENT_BOLT, .car = (int8_t)target, .other = -1, .where = at});
    if (target < 0) {
        return;
    }
    // It jumps over to whoever is near. That one is on the car that brought it.
    for (int i = 0; i < SIM_CARS; ++i) {
        if (i != target && b3Distance(m->cars[i].position, at) < STORM_JUMP) {
            fight_hurt(m, i, target, 0.5f * STORM_DAMAGE, SIM_BY_BOLT, events);
        }
    }
    // Whoever lives through it is charged.
    fight_hurt(m, target, NOBODY, STORM_DAMAGE, SIM_BY_BOLT, events);
    if (m->cars[target].wrecked == 0) {
        m->cars[target].special = 1.0f;
    }
}
