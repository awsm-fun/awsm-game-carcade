// test_jackpot.c — the slot machine: what it does to everyone, and that it ends.

#include <stdio.h>
#include <stdlib.h>

#include "runtime/check.h"
#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/jackpot.h"
#include "sim/sim.h"
#include "sim/tuning.h"

static int seen[SIM_EVENT_TYPES];
static sim_event last[SIM_EVENT_TYPES];

static sim_match *match(void) {
    return (sim_match *)(uintptr_t)sim_get();
}

static sim_car *car(int i) {
    return &match()->cars[i];
}

static void run(int ticks) {
    sim_input none[SIM_CARS] = {0};
    sim_events events;
    for (int t = 0; t < ticks; ++t) {
        sim_step(none, &events);
        for (int i = 0; i < events.count; ++i) {
            seen[events.list[i].type] += 1;
            last[events.list[i].type] = events.list[i];
        }
    }
}

// Car 1 pulled, and the reels stopped at `kind`.
static void win(sim_jackpot kind) {
    sim_start(&(sim_setup){.arena = ARENA_PROVING, .seed = 5});
    for (int i = 0; i < SIM_EVENT_TYPES; ++i) {
        seen[i] = 0;
    }
    run(60);
    for (int i = 0; i < SIM_CARS; ++i) {
        car(i)->ammo[i] = (uint8_t)(i + 1);
        car(i)->weapon = (int8_t)i;
        car(i)->turbo = 0.0f;
    }
    CHECK(jackpot_pull(match(), 1, nullptr));
    match()->jackpot = (uint8_t)kind;
    CHECK(!jackpot_pull(match(), 2, nullptr)); // one at a time
    run(REELS_TURN - 1);
    CHECK(seen[SIM_EVENT_JACKPOT] == 0);
    run(1);
    CHECK(seen[SIM_EVENT_JACKPOT] == 1 && last[SIM_EVENT_JACKPOT].other == (int16_t)kind);
    CHECK(last[SIM_EVENT_JACKPOT].car == 1);
}

static float gravity(void) {
    return -b3World_GetGravity(match()->world).y;
}

// Drive over it, and the lever is pulled for everyone.
static void test_taken(void) {
    sim_start(&(sim_setup){.arena = ARENA_BOARDWALK, .seed = 5});
    match()->pickups[0] = (sim_pickup){.kind = SIM_PICKUP_JACKPOT};
    const float *at = arena_get_spec(ARENA_BOARDWALK)->pickups[0].position;
    car_place(car(2), (b3Vec3){at[0], at[1] + 0.02f, at[2]}, arena_yaw(0.0f));
    for (int i = 0; i < SIM_EVENT_TYPES; ++i) {
        seen[i] = 0;
    }
    run(2);
    CHECK(seen[SIM_EVENT_PICKUP] == 1 && last[SIM_EVENT_PICKUP].other == SIM_PICKUP_JACKPOT);
    CHECK(seen[SIM_EVENT_REELS] == 1 && last[SIM_EVENT_REELS].car == 2);
    CHECK(match()->jackpot != SIM_JACKPOT_NONE && match()->pickups[0].wait > 0);
    CHECK(car(2)->shield == 0);
}

int main(void) {
    test_taken();
    win(SIM_JACKPOT_MOON);
    CHECK_NEAR(gravity(), MOON_GRAVITY * SIM_GRAVITY, 0.01);
    // It is saved and rewound with the rest.
    unsigned char *kept = malloc(sim_save_size());
    CHECK(kept != nullptr && sim_save(kept, sim_save_size()) > 0);
    run(JACKPOT_LASTS);
    CHECK_NEAR(gravity(), SIM_GRAVITY, 0.01);
    CHECK(match()->jackpot == SIM_JACKPOT_NONE);
    sim_restore(kept);
    CHECK_NEAR(gravity(), MOON_GRAVITY * SIM_GRAVITY, 0.01);
    run(JACKPOT_LASTS);
    CHECK_NEAR(gravity(), SIM_GRAVITY, 0.01);
    free(kept);

    win(SIM_JACKPOT_SWAP);
    int moved = 0;
    for (int i = 0; i < SIM_CARS; ++i) {
        CHECK(car(i)->ammo[i] == 0 && car(i)->weapon != i);
        for (int w = 0; w < SIM_CARS; ++w) {
            moved += car(i)->ammo[w] == w + 1 && car(i)->weapon == w ? 1 : 0;
        }
    }
    CHECK(moved == SIM_CARS); // nothing is lost

    win(SIM_JACKPOT_TURBO);
    for (int t = 0; t < 5; ++t) {
        car(2)->turbo = 0.1f;
        run(1);
        CHECK(car(2)->turbo == 1.0f);
    }

    win(SIM_JACKPOT_ARSENAL);
    for (int i = 0; i < SIM_CARS; ++i) {
        int kinds = 0;
        for (int w = 0; w < SIM_WEAPONS; ++w) {
            kinds += car(i)->ammo[w] > 0 ? 1 : 0;
        }
        CHECK(kinds == SIM_CARRIED);
    }

    win(SIM_JACKPOT_TILT);
    run(30);
    for (int i = 0; i < SIM_CARS; ++i) {
        CHECK(car(i)->position.y > 2.0f);
        CHECK(car(i)->last_by == (i == 1 ? -1 : 1));
    }

    // Every result comes, and by itself none is thrown away.
    int count[SIM_JACKPOTS] = {0};
    sim_start(&(sim_setup){.arena = ARENA_PROVING, .seed = 9});
    for (int i = 0; i < 400; ++i) {
        CHECK(jackpot_pull(match(), 0, nullptr));
        count[match()->jackpot] += 1;
        match()->jackpot = SIM_JACKPOT_NONE;
    }
    for (int k = 1; k < SIM_JACKPOTS; ++k) {
        printf("%d ", count[k]);
        CHECK(count[k] > 20);
    }
    printf("\n");
    return check_report();
}
