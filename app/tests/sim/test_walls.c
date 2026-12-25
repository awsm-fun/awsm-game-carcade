// test_walls.c — nobody gets out of an arena over its walls: from every high place and
// every ramp near them, with a hop and a special move at any moment, and with as little
// gravity as the slot machine gives.

#include <stdio.h>
#include <string.h>

#include "runtime/check.h"
#include "sim/cars.h"
#include "sim/drive.h"
#include "sim/sim.h"
#include "sim/tuning.h"

typedef struct place {
    float x, y, z, yaw; // degrees
} place;

// Four cars at a time, far enough from each other.
typedef struct walls {
    uint8_t arena;
    float west, east, south, north;
    int count;
    place from[16];
} walls;

static const walls WALLS[] = {
    {
        .arena = ARENA_NEON_MILE,
        .west = -74.0f,
        .east = 88.0f,
        .south = -58.0f,
        .north = 58.0f,
        .count = 16,
        .from =
            {
                {-36.0f, 8.05f, -34.0f, -90.0f}, // the car park's roof, west
                {-10.0f, 6.05f, -46.0f, 90.0f},  // the skyway, off its end
                {-46.0f, 5.05f, 18.0f, 0.0f},    // the casino's roof, north
                {55.0f, 0.05f, -48.0f, 90.0f},   // up the bank in the east
                {-46.0f, 8.05f, -26.0f, 180.0f}, // the car park's roof, south
                {-40.0f, 0.05f, 46.0f, -90.0f},  // up the bank in the west
                {5.0f, 0.05f, -37.0f, 90.0f},    // the kicker
                {-46.0f, 5.05f, 34.0f, -90.0f},  // the casino's roof, west
                {-46.0f, 8.05f, -48.0f, 0.0f},   // the big ramp
                {-40.0f, 8.05f, -23.0f, -90.0f}, // the roof's west arm
                {60.0f, 0.05f, 0.0f, 0.0f},      // the street
                {-20.0f, 6.5f, -46.0f, 90.0f},   // the whole skyway
                {56.0f, 0.05f, 51.0f, 90.0f},    // the bank in the north-east
                {-45.0f, 0.05f, 40.0f, -90.0f},  // the bank in the west, from further off
                {56.0f, 0.05f, -20.0f, 90.0f},   // flat into the wall
                {70.0f, 0.05f, 0.0f, 0.0f},      // and into the one in the north
            },
    },
    {
        .arena = ARENA_DRYDOCK,
        .west = -82.0f,
        .east = 84.0f,
        .south = -60.0f,
        .north = 64.0f,
        .count = 16,
        .from =
            {
                {-13.0f, 5.85f, -45.2f, -90.0f}, // the third row, west
                {-20.0f, 6.45f, 25.0f, -90.0f},  // off the bow, over the dock
                {27.5f, 5.85f, -14.0f, 0.0f},    // from the first row onto the ship
                {40.0f, 0.05f, -30.0f, 90.0f},   // up the bank in the east
                {24.0f, 5.85f, -45.2f, 90.0f},   // the third row, east
                {-50.0f, 0.05f, 30.0f, -90.0f},  // up the bank in the west
                {-16.5f, 6.45f, 20.0f, 0.0f},    // the deck, north along the gangway
                {38.0f, 2.95f, -28.0f, 180.0f},  // up to the third row, and south
                {-28.0f, 2.95f, -26.5f, 180.0f}, // the same in the west
                {57.0f, 6.45f, 18.0f, 0.0f},     // the ship's stern, north
                {5.0f, 0.05f, 52.0f, 90.0f},     // the kicker on the north quay
                {-10.0f, 0.05f, -55.0f, -90.0f}, // the kicker in the south
                {40.0f, 0.05f, 53.0f, 90.0f},    // flat into the wall
                {70.0f, 0.05f, -42.0f, 90.0f},   // up the bank in the east, further south
                {77.0f, 0.05f, 10.0f, 0.0f},     // and into the one in the north
                {-74.0f, 0.05f, -20.0f, 180.0f}, // and in the south
            },
    },
    {
        .arena = ARENA_GLADEPORT,
        .west = -78.0f,
        .east = 72.0f,
        .south = -58.0f,
        .north = 58.0f,
        .count = 16,
        .from =
            {
                {27.6f, 0.05f, -38.0f, -20.0f},  // over the airliner's wings
                {6.6f, 8.0f, 19.5f, 160.0f},     // the same way back
                {-6.0f, 5.05f, 51.0f, 90.0f},    // off the hangar, east
                {-48.0f, 0.05f, 51.0f, 90.0f},   // up to it, and all along its roof
                {36.0f, 0.05f, 52.0f, 90.0f},    // over the pad, into the corner
                {65.0f, 0.05f, 24.0f, 0.0f},     // up to it the other way
                {34.0f, 0.05f, -45.0f, 90.0f},   // up the bank at the runway's end
                {-38.0f, 0.05f, -45.0f, -90.0f}, // and at the other one
                {-64.0f, 0.05f, 38.0f, 180.0f},  // over the terminal
                {-64.0f, 0.05f, -42.0f, 0.0f},   // the same way back
                {41.9f, 0.05f, -23.3f, 20.0f},   // the hills
                {66.0f, 0.05f, -18.0f, 0.0f},
                {66.0f, 0.05f, 22.0f, 180.0f},
                {32.0f, 0.05f, 45.0f, 0.0f},    // flat into the wall
                {-54.0f, 4.55f, 0.0f, 90.0f},   // the bridge for passengers
                {50.0f, 0.05f, -36.0f, 135.0f}, // into a corner
            },
    },
};

static void test_nobody_gets_out(const walls *w) {
    static const float GRAVITY[] = {1.0f, MOON_GRAVITY};
    int tries = 0, out = 0;
    float highest[2] = {0};
    for (int g = 0; g < 2; ++g) {
        for (int first = 0; first < w->count; first += SIM_CARS) {
            for (int kinds = 0; kinds < CAR_KINDS; ++kinds) {
                for (int hop = 0; hop <= 150; hop += 3) { // 0: none
                    sim_setup setup = {.arena = w->arena, .seed = 3};
                    for (int c = 0; c < SIM_CARS; ++c) {
                        setup.cars[c] = (uint8_t)((c + kinds) % CAR_KINDS);
                    }
                    sim_start(&setup);
                    sim_match *m = (sim_match *)(uintptr_t)sim_get();
                    b3World_SetGravity(m->world, (b3Vec3){0.0f, -SIM_GRAVITY * GRAVITY[g], 0.0f});
                    const arena_storm *storm = &arena_get_spec(w->arena)->storm;
                    if (storm->every > 0) { // it blows, one way or the other
                        m->tick = (uint32_t)(storm->every * (1 + hop % 2) - storm->blows);
                    }
                    bool left[SIM_CARS] = {0};
                    int special = 1 + hop * 13 % 120; // not always as long before the hop
                    for (int c = 0; c < SIM_CARS; ++c) {
                        const place *from = &w->from[first + c];
                        car_place(&m->cars[c], (b3Vec3){from->x, from->y, from->z},
                                  arena_yaw(from->yaw * B3_PI / 180.0f));
                        m->cars[c].special = 1.0f;
                    }
                    for (int t = 1; t <= (g == 0 ? 300 : 540); ++t) {
                        sim_input in[SIM_CARS];
                        sim_events events;
                        for (int c = 0; c < SIM_CARS; ++c) {
                            in[c] = (sim_input){
                                .drive = 127,
                                .buttons =
                                    (uint16_t)(SIM_BUTTON_TURBO | (t == hop ? SIM_BUTTON_HOP : 0) |
                                               (t == special ? SIM_BUTTON_SPECIAL : 0)),
                            };
                        }
                        sim_step(in, &events);
                        for (int c = 0; c < SIM_CARS; ++c) {
                            b3Vec3 at = m->cars[c].position;
                            highest[g] = b3MaxFloat(highest[g], at.y);
                            // The middle of its floor: on end against a wall it is a
                            // little further than the wall's face.
                            constexpr float FACE = 1.0f;
                            // A wreck that sank into the canal drifts on under the walls.
                            left[c] =
                                left[c] || (m->cars[c].wrecked == 0 &&
                                            (at.x < w->west - FACE || at.x > w->east + FACE ||
                                             at.z < w->south - FACE || at.z > w->north + FACE));
                        }
                    }
                    for (int c = 0; c < SIM_CARS; ++c) {
                        const place *from = &w->from[first + c];
                        tries += 1;
                        out += left[c];
                        if (left[c]) {
                            printf("%s from %.0f %.0f, hop at %d, gravity %.2f: out\n",
                                   car_get_spec(setup.cars[c])->name, (double)from->x,
                                   (double)from->z, hop, (double)GRAVITY[g]);
                        }
                    }
                }
            }
        }
    }
    printf("%s: %d of %d jumps ended outside; the highest reached %.0f m, and %.0f m with "
           "little gravity\n",
           arena_get_spec(w->arena)->name, out, tries, (double)highest[0], (double)highest[1]);
    CHECK(out == 0);
    // That is how high a jump goes. Whoever is higher has driven up a wall.
    CHECK(highest[0] < 45.0f && highest[1] < 130.0f);
}

int main(void) {
    for (size_t i = 0; i < sizeof WALLS / sizeof WALLS[0]; ++i) {
        test_nobody_gets_out(&WALLS[i]);
    }
    return check_report();
}
