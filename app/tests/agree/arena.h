// arena.h — a tiny game for the match tests to play: four cars, a few rocks,
// homing missiles. It is not carcade, and only exists here. Its results are
// known to the last bit (tests/golden/step.h).

#ifndef TESTS_ARENA_H
#define TESTS_ARENA_H

#include <stdint.h>

enum { ARENA_CARS = 4, ARENA_MISSILES = 8 };

// What can be pressed.
enum {
    PRESS_FORWARD = 1,
    PRESS_BACK = 2,
    PRESS_LEFT = 4,
    PRESS_RIGHT = 8,
    PRESS_FIRE = 16,
    PRESS_TURBO = 32,
};

typedef struct arena_car {
    double x, y, vx, vy, health, turbo;
    int32_t angle, reload, dead, hit, safe, by, score;
} arena_car;

typedef struct arena_missile {
    double x, y;
    int32_t angle, owner, ticks_left;
} arena_missile;

typedef struct arena {
    arena_car cars[ARENA_CARS];
    int32_t missile_count;
    arena_missile missiles[ARENA_MISSILES];
} arena;

// What a cheat, or a browser that calculates differently, does to its own copy.
typedef struct arena_flaws {
    int cheat; // this car is fast and never damaged; -1 for none
    double rub;
} arena_flaws;
constexpr arena_flaws ARENA_FAIR = {.cheat = -1, .rub = 0.97};

void arena_start(arena *s);
void arena_new_car(arena *s, int car);
void arena_step(arena *s, const uint8_t pressed[ARENA_CARS], arena_flaws flaws);
uint64_t arena_hash(const arena *s);

// A computer driver.
typedef struct arena_driver {
    uint32_t clock, think;
    int stuck;
    uint32_t luck; // set it to something that differs between drivers
    uint8_t last;
} arena_driver;
uint8_t arena_drive(arena_driver *d, const arena *s, int me);

#endif
