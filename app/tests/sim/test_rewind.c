// test_rewind.c — the promise the whole game rests on: the match can go back to
// an earlier moment and be played again, and comes out the same to the last bit,
// in every browser.
//
// It plays a match with random inputs straight through. Then it plays it again,
// but keeps running ahead on wrong guesses of what the rivals do, going back, and
// playing the truth, as a game over the network does all the time. Every tick must
// match the straight run. And both must end in the hash below, which native and
// wasm builds share.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "runtime/check.h"
#include "sim/arena.h"
#include "sim/cars.h"
#include "sim/drive.h"
#include "sim/sim.h"

// Changes whenever the game step does. If you meant to change the game, put in
// the new one that the test prints; native and wasm must agree on it.
static const struct {
    uint8_t arena, cars[SIM_CARS];
    uint64_t hash;
    uint8_t boss;
} EXPECTED[] = {
    {ARENA_BOARDWALK, {0}, 0x7f5b29c9f4aa14f4ull, SIM_BOSS_NONE},
    // And with one of each car.
    {ARENA_BOARDWALK,
     {CAR_MARLIN, CAR_ZEST, CAR_REPO, CAR_COMET},
     0x9773662fb71e7633ull,
     SIM_BOSS_NONE},
    // The other cars.
    {ARENA_BOARDWALK,
     {CAR_KAHUNA, CAR_RIPTIDE, CAR_KAHUNA, CAR_RIPTIDE},
     0x527b22552f70f2e6ull,
     SIM_BOSS_NONE},
    {ARENA_BOARDWALK,
     {CAR_STRETCH, CAR_KAHUNA, CAR_STRETCH, CAR_STRETCH},
     0xa8542563c4ce5d2eull,
     SIM_BOSS_NONE},
    {ARENA_BOARDWALK,
     {CAR_MULCH, CAR_STRETCH, CAR_STRETCH, CAR_MULCH},
     0x53beca277722f96full,
     SIM_BOSS_NONE},
    {ARENA_NEON_MILE,
     {CAR_MARLIN, CAR_ZEST, CAR_REPO, CAR_COMET},
     0x1335a09d56a902e2ull,
     SIM_BOSS_NONE},
    {ARENA_DRYDOCK,
     {CAR_MARLIN, CAR_ZEST, CAR_REPO, CAR_COMET},
     0x0ull,
     SIM_BOSS_NONE},
    // And with a boss there. No match with others has one, but the promise is for all.
    {ARENA_BOARDWALK,
     {CAR_MARLIN, CAR_ZEST, CAR_REPO, CAR_COMET},
     0x5425ec4b32c79901ull,
     SIM_BOSS_CLAW},
    {ARENA_NEON_MILE,
     {CAR_MARLIN, CAR_ZEST, CAR_REPO, CAR_COMET},
     0xa4050ca9d74e77d4ull,
     SIM_BOSS_RUNAWAY},
};

enum {
    TICKS = 60 * 90,
    DEEPEST = 30, // half a second
    MEAL = 600,   // when Mulch gets one served
};

static uint32_t next(uint32_t *s) {
    *s ^= *s << 13;
    *s ^= *s >> 17;
    *s ^= *s << 5;
    return *s;
}

// Presses keys the way a wild player does: something new every few ticks.
static sim_input input_at(int tick, int car, uint32_t salt) {
    uint32_t s = (uint32_t)(tick / 11 * 7919 + car * 104729) + salt * 31337u + 1u;
    for (int i = 0; i < 4; ++i) {
        next(&s);
    }
    sim_input in = {.buttons = (uint16_t)(next(&s) & next(&s))};
    in.steer = (int8_t)((int)(next(&s) % 255) - 127);
    in.drive = (next(&s) & 7) != 0 ? 127 : -127;
    if ((s >> 5 & 3) == 0) {
        in.steer = 0;
    }
    return in;
}

static int swallowed; // cars that were taken out of the world for a while

static void play(int tick, bool guess) {
    sim_input in[SIM_CARS];
    for (int c = 0; c < SIM_CARS; ++c) {
        in[c] = input_at(tick, c, guess && c > 0 ? 99 : 1);
    }
    // Wild driving seldom swallows anybody, so once it is made sure of.
    sim_match *m = (sim_match *)(uintptr_t)sim_get();
    if (m->cars[0].kind == CAR_MULCH && tick == MEAL) {
        car_place(&m->cars[0], (b3Vec3){0.0f, 0.02f, 0.0f}, arena_yaw(0.0f));
        car_place(&m->cars[1], (b3Vec3){0.0f, 0.02f, 5.5f}, arena_yaw(0.0f));
        m->cars[0].special = 1.0f;
        in[0].buttons = 0;
    } else if (m->cars[0].kind == CAR_MULCH && tick == MEAL + 1) {
        in[0].buttons = SIM_BUTTON_SPECIAL;
    }
    sim_events events;
    sim_step(in, &events);
    for (int i = 0; i < events.count; ++i) {
        swallowed += events.list[i].type == SIM_EVENT_SWALLOW ? 1 : 0;
    }
}

static void test_match(uint8_t arena, const uint8_t cars[SIM_CARS], uint8_t boss,
                       uint64_t expected) {
    static uint64_t truth[TICKS + 1];
    // Two of them bots, and a clock: everything there is takes part.
    sim_setup setup = {
        .arena = arena, .seed = 7, .bots = {0, 0, 2, 3}, .length = TICKS - 400, .boss = boss};
    memcpy(setup.cars, cars, sizeof setup.cars);

    sim_start(&setup);
    double driven = 0.0;
    for (int t = 0; t < TICKS; ++t) {
        play(t, false);
        truth[t + 1] = sim_hash();
        for (int c = 0; c < SIM_CARS; ++c) {
            driven += (double)b3Length(sim_get()->cars[c].velocity) / (double)SIM_HZ;
        }
    }
    CHECK(driven > 1000.0); // it really was a match

    size_t room = sim_save_size() * 2;
    void *saved = malloc(room);
    sim_start(&setup);
    uint32_t s = 12345;
    int rewinds = 0, wrong = 0;
    for (int t = 0; t < TICKS;) {
        int depth = 1 + (int)(next(&s) % DEEPEST);
        if (t + depth > TICKS) {
            depth = TICKS - t;
        }
        CHECK(sim_save(saved, room) > 0);
        for (int k = 0; k < depth; ++k) {
            play(t + k, true);
        }
        sim_restore(saved);
        rewinds += 1;
        for (int k = 0; k < depth; ++k) {
            play(t + k, false);
            wrong += sim_hash() != truth[t + k + 1];
        }
        t += depth;
    }
    CHECK(rewinds > 100);
    CHECK(wrong == 0);

    printf("%d ticks, %d rewinds, %d different; the cars drove %.0f m; a save is %.2f MB\n", TICKS,
           rewinds, wrong, driven, (double)sim_save_size() / 1048576.0);
    if (sim_hash() != expected) {
        printf("the match in arena %d with boss %d now ends in 0x%016llxull\n", arena, boss,
               (unsigned long long)sim_hash());
        CHECK(sim_hash() == expected);
    }
    free(saved);
}

int main(void) {
    for (size_t i = 0; i < sizeof EXPECTED / sizeof EXPECTED[0]; ++i) {
        test_match(EXPECTED[i].arena, EXPECTED[i].cars, EXPECTED[i].boss, EXPECTED[i].hash);
    }
    CHECK(swallowed > 0);
    printf("swallowed %d times, the rewound ones included\n", swallowed);
    return check_report();
}
