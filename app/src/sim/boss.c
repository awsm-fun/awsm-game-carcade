// boss.c — see boss.h.

#include "sim/boss.h"

#include "sim/claw.h"
#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/lift.h"
#include "sim/runaway.h"
#include "sim/tuning.h"

static constexpr int A_HURT = 100, BEATEN = 1000, A_SECOND = 10; // points

void boss_start(sim_match *m, int kind) {
    m->boss = (sim_boss){.kind = (uint8_t)kind, .holds = -1};
    if (kind == SIM_BOSS_CLAW) {
        claw_start(m);
    } else if (kind == SIM_BOSS_RUNAWAY) {
        runaway_start(m);
    } else if (kind == SIM_BOSS_LIFT) {
        lift_start(m);
    }
}

void boss_move(sim_match *m, sim_events *events) {
    if (m->boss.kind == SIM_BOSS_CLAW) {
        claw_move(m, events);
    } else if (m->boss.kind == SIM_BOSS_RUNAWAY) {
        runaway_move(m, events);
    } else if (m->boss.kind == SIM_BOSS_LIFT) {
        lift_move(m, events);
    }
}

void boss_hit(sim_match *m, sim_events *events) {
    if (m->boss.kind == SIM_BOSS_RUNAWAY) {
        runaway_hit(m, events);
    }
}

bool boss_comes_by(const sim_match *m, b3Vec3 at, b3Vec3 *away) {
    return claw_comes_by(m, at, away) || runaway_comes_by(m, at, away) ||
           lift_comes_by(m, at, away);
}

int boss_prey(const sim_match *m) {
    for (int i = 0; i < SIM_CARS; ++i) {
        if (m->cars[i].bot.skill == 0) {
            return i;
        }
    }
    return -1;
}

int boss_hurts(const sim_boss *boss) {
    int count = 0;
    for (int i = 0; i < BOSS_LIVES; ++i) {
        count += (boss->hit >> i) & 1;
    }
    return count;
}

void boss_turn_to(sim_boss *boss, sim_boss_state state, uint16_t ticks) {
    boss->state = (uint8_t)state;
    boss->ticks = ticks;
    boss->near = 0;
}

void boss_tell(sim_match *m, sim_boss_news news, int car, float value, sim_events *events) {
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

void boss_hurt(sim_match *m, int which, sim_events *events) {
    sim_boss *boss = &m->boss;
    boss->hit |= (uint8_t)(1u << which);
    int count = boss_hurts(boss), by = boss_prey(m);
    boss_tell(m, SIM_BOSS_HURT, by, (float)count, events);
    if (by >= 0) {
        fight_give(m, by, A_HURT, events);
    }
    if (count < BOSS_LIVES) {
        return;
    }
    boss_turn_to(boss, SIM_BOSS_BEATEN, 0);
    boss_tell(m, SIM_BOSS_FALLS, by, (float)m->clock * SIM_DT, events);
    if (by >= 0) {
        fight_give(m, by, BEATEN + A_SECOND * (int)(m->clock / SIM_HZ), events);
    }
    m->clock = m->clock < BOSS_ENDS ? m->clock : BOSS_ENDS;
}
