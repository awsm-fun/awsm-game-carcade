// jackpot.c — see jackpot.h. The reels turn for a moment, so that everyone sees it
// coming, and then something happens to all four.

#include "sim/jackpot.h"

#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/tuning.h"

static void set_gravity(sim_match *m, float part) {
    b3World_SetGravity(m->world, (b3Vec3){0.0f, -SIM_GRAVITY * part, 0.0f});
}

bool jackpot_pull(sim_match *m, int index, sim_events *events) {
    static const uint8_t OFTEN[SIM_JACKPOTS] = {
        [SIM_JACKPOT_MOON] = 26,    [SIM_JACKPOT_SWAP] = 18, [SIM_JACKPOT_TURBO] = 22,
        [SIM_JACKPOT_ARSENAL] = 20, [SIM_JACKPOT_TILT] = 14,
    };
    if (m->jackpot != SIM_JACKPOT_NONE) {
        return false;
    }
    int left = (int)(sim_random(m) * 100.0f);
    m->jackpot = SIM_JACKPOT_TILT;
    for (uint8_t kind = SIM_JACKPOT_NONE + 1; kind < SIM_JACKPOTS; ++kind) {
        left -= OFTEN[kind];
        if (left < 0) {
            m->jackpot = kind;
            break;
        }
    }
    m->jackpot_by = (int8_t)index;
    m->jackpot_reels = REELS_TURN;
    m->jackpot_left = 0;
    sim_emit(m, events,
             (sim_event){.type = SIM_EVENT_REELS,
                         .car = (int8_t)index,
                         .other = m->jackpot,
                         .value = (float)REELS_TURN / (float)SIM_HZ,
                         .where = m->cars[index].position,
                         .normal = b3Vec3_axisY});
    return true;
}

// Everyone's weapons go to somebody else.
static void swap(sim_match *m) {
    uint8_t ammo[SIM_CARS][SIM_WEAPONS];
    int8_t chosen[SIM_CARS];
    for (int i = 0; i < SIM_CARS; ++i) {
        chosen[i] = m->cars[i].weapon;
        for (int w = 0; w < SIM_WEAPONS; ++w) {
            ammo[i][w] = m->cars[i].ammo[w];
        }
    }
    int by = 1 + (int)(sim_random(m) * (float)(SIM_CARS - 1));
    for (int i = 0; i < SIM_CARS; ++i) {
        sim_car *car = &m->cars[(i + by) % SIM_CARS];
        if (car->wrecked > 0) {
            continue; // a wreck has no use for them
        }
        car->weapon = chosen[i];
        for (int w = 0; w < SIM_WEAPONS; ++w) {
            car->ammo[w] = ammo[i][w];
        }
    }
}

static void fill_up(sim_match *m) {
    for (int i = 0; i < SIM_CARS; ++i) {
        sim_car *car = &m->cars[i];
        // Everyone gets the same, whatever they had.
        static const uint8_t ALL[SIM_CARRIED] = {SIM_WEAPON_ROCKET, SIM_WEAPON_SEEKER,
                                                 SIM_WEAPON_ZAPPER};
        for (int w = 0; w < SIM_WEAPONS; ++w) {
            car->ammo[w] = 0;
        }
        for (int k = 0; k < SIM_CARRIED && car->wrecked == 0; ++k) {
            car->ammo[ALL[k]] = 3;
        }
        car->weapon = car->wrecked == 0 ? (int8_t)SIM_WEAPON_ROCKET : -1;
    }
}

static void tilt(sim_match *m) {
    for (int i = 0; i < SIM_CARS; ++i) {
        sim_car *car = &m->cars[i];
        // The random numbers are drawn for a wreck too: always the same count.
        float x = 5.0f * (sim_random(m) - 0.5f), z = 5.0f * (sim_random(m) - 0.5f);
        if (car->wrecked > 0) {
            continue;
        }
        b3Body_SetLinearVelocity(car->body, b3Add(car->velocity, (b3Vec3){x, TILT_UP, z}));
        b3Body_SetAngularVelocity(car->body, b3Add(car->angular, (b3Vec3){z, 0.4f * x, -x}));
        if (i != m->jackpot_by) {
            // Who lands in the sea does so thanks to whoever pulled the lever.
            car->last_by = m->jackpot_by;
            car->last_tick = m->tick;
        }
    }
}

void jackpot_step(sim_match *m, sim_events *events) {
    if (m->jackpot == SIM_JACKPOT_NONE) {
        return;
    }
    if (m->jackpot_reels > 0) {
        if (--m->jackpot_reels > 0) {
            return;
        }
        m->jackpot_left = JACKPOT_LASTS;
        switch ((sim_jackpot)m->jackpot) {
        case SIM_JACKPOT_MOON:
            set_gravity(m, MOON_GRAVITY);
            break;
        case SIM_JACKPOT_SWAP:
            swap(m);
            break;
        case SIM_JACKPOT_ARSENAL:
            fill_up(m);
            break;
        case SIM_JACKPOT_TILT:
            tilt(m);
            break;
        default:
            break;
        }
        sim_emit(m, events,
                 (sim_event){.type = SIM_EVENT_JACKPOT,
                             .car = m->jackpot_by,
                             .other = m->jackpot,
                             .value = (float)JACKPOT_LASTS / (float)SIM_HZ,
                             .where = m->cars[m->jackpot_by].position,
                             .normal = b3Vec3_axisY});
        return;
    }
    if (m->jackpot == SIM_JACKPOT_TURBO) {
        for (int i = 0; i < SIM_CARS; ++i) {
            m->cars[i].turbo = 1.0f;
        }
    }
    if (--m->jackpot_left == 0) {
        if (m->jackpot == SIM_JACKPOT_MOON) {
            set_gravity(m, 1.0f);
        }
        m->jackpot = SIM_JACKPOT_NONE;
    }
}
