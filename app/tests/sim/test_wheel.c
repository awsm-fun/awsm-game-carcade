// test_wheel.c — the Ferris wheel: how it breaks loose, where it rolls, and whom it
// catches.

#include <stdio.h>

#include "runtime/check.h"
#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/sim.h"
#include "sim/tuning.h"
#include "sim/wheel.h"

static int news[8], wrecks, saved, points;
static sim_event last_news[8], last_wreck;

static sim_match *match(void) {
    return (sim_match *)(uintptr_t)sim_get();
}

static sim_car *car(int i) {
    return &match()->cars[i];
}

static void run(int ticks, const sim_input inputs[SIM_CARS]) {
    static const sim_input NONE[SIM_CARS];
    sim_events events;
    for (int t = 0; t < ticks; ++t) {
        sim_step(inputs != nullptr ? inputs : NONE, &events);
        for (int i = 0; i < events.count; ++i) {
            const sim_event *event = &events.list[i];
            if (event->type == SIM_EVENT_WHEEL) {
                news[event->other] += 1;
                last_news[event->other] = *event;
            } else if (event->type == SIM_EVENT_WRECK) {
                wrecks += 1;
                last_wreck = *event;
            } else if (event->type == SIM_EVENT_SAVED) {
                saved += 1;
            } else if (event->type == SIM_EVENT_POINTS) {
                points += (int)event->value;
            }
        }
    }
}

// Everyone stands where the wheel never comes, unless a test puts them elsewhere.
static void start(uint32_t length) {
    sim_start(&(sim_setup){.arena = ARENA_BOARDWALK,
                           .cars = {CAR_MARLIN, CAR_ZEST, CAR_REPO, CAR_COMET},
                           .seed = 5,
                           .length = length});
    for (int i = 0; i < SIM_CARS; ++i) {
        car_place(car(i), (b3Vec3){20.0f + 5.0f * (float)i, 0.02f, 10.0f}, arena_yaw(0.0f));
    }
    for (int i = 0; i < 8; ++i) {
        news[i] = 0;
    }
    wrecks = saved = points = 0;
    run(length > 0 ? (int)COUNTDOWN + 1 : 30, nullptr);
}

static void roll_until(int state) {
    for (int t = 0; t < 2000 && match()->wheel.state < state; ++t) {
        run(1, nullptr);
    }
    CHECK(match()->wheel.state == state);
}

// One faces the wheel and holds the trigger, from the ground.
static void test_gun(void) {
    start(0);
    car_place(car(1), (b3Vec3){0.0f, 0.02f, -38.0f}, arena_yaw(0.0f));
    sim_input fire[SIM_CARS] = {[1] = {.buttons = SIM_BUTTON_FIRE}};
    run(60, fire);
    CHECK(news[SIM_WHEEL_HURT] > 5 && news[SIM_WHEEL_BREAKS] == 0);
    CHECK(last_news[SIM_WHEEL_HURT].value < 0.9f && last_news[SIM_WHEEL_HURT].car == 1);
    run(420, fire);
    CHECK(news[SIM_WHEEL_BREAKS] == 1 && last_news[SIM_WHEEL_BREAKS].car == 1);
    CHECK(news[SIM_WHEEL_LANDS] >= 1);

    // Not from under it, not with the back to it, and not when somebody is in the way.
    static const struct {
        float x, z, yaw;
    } FROM[] = {{0.0f, 0.0f, 0.0f}, {0.0f, -38.0f, 180.0f}, {0.0f, -38.0f, 20.0f}};
    for (int i = 0; i < 3; ++i) {
        start(0);
        car_place(car(1), (b3Vec3){FROM[i].x, 0.02f, FROM[i].z},
                  arena_yaw(FROM[i].yaw * B3_PI / 180.0f));
        run(60, fire);
        CHECK(news[SIM_WHEEL_HURT] == 0);
    }
    start(0);
    car_place(car(1), (b3Vec3){0.0f, 0.02f, -38.0f}, arena_yaw(0.0f));
    car_place(car(2), (b3Vec3){0.0f, 0.02f, -24.0f}, arena_yaw(0.0f));
    run(60, fire);
    CHECK(news[SIM_WHEEL_HURT] == 0 && car(2)->health < car_get_spec(car(2)->kind)->health);
}

static void test_rocket(void) {
    start(0);
    car_place(car(3), (b3Vec3){0.0f, 0.02f, -38.0f}, arena_yaw(0.0f));
    car(3)->ammo[SIM_WEAPON_ROCKET] = 3;
    car(3)->weapon = SIM_WEAPON_ROCKET;
    sim_input press[SIM_CARS] = {[3] = {.buttons = SIM_BUTTON_WEAPON}};
    for (int i = 0; i < 3; ++i) {
        CHECK(news[SIM_WHEEL_BREAKS] == 0);
        run(1, press);
        run(90, nullptr);
    }
    CHECK(news[SIM_WHEEL_BREAKS] == 1 && last_news[SIM_WHEEL_BREAKS].car == 3);
}

static bool found(b3ShapeId shape, void *context) {
    (void)shape;
    *(bool *)context = true;
    return false;
}

// The whole of it, lifted a little, and whether anything solid is inside.
static bool in_a_wall(void) {
    enum { SIDES = 20 };
    wheel_now now = wheel_look(match());
    b3Vec3 rim[2 * SIDES], up = b3Cross(now.ahead, now.axle);
    for (int i = 0; i < SIDES; ++i) {
        b3CosSin turn = b3ComputeCosSin(2.0f * B3_PI * ((float)i / (float)SIDES - 0.5f));
        b3Vec3 on = b3Add(b3MulSV(10.9f * turn.cosine, up), b3MulSV(10.9f * turn.sine, now.ahead));
        rim[2 * i] = b3MulAdd(on, 1.3f, now.axle);
        rim[2 * i + 1] = b3MulAdd(on, -1.3f, now.axle);
    }
    b3ShapeProxy proxy = {.points = rim, .count = 2 * SIDES};
    b3QueryFilter filter = b3DefaultQueryFilter();
    filter.maskBits = SIM_CATEGORY_WORLD;
    bool hit = false;
    b3World_OverlapShape(match()->world, b3ToPos(b3Add(now.hub, (b3Vec3){0.0f, 0.5f, 0.0f})),
                         &proxy, filter, found, &hit);
    return hit;
}

// It falls, rolls to the shore and into the sea, and through nothing on its way.
static void test_route(void) {
    start(0);
    wheel_hurt(match(), 2, 1000.0f, nullptr);
    CHECK(match()->wheel.state == SIM_WHEEL_CREAKS);
    int ticks = 0, inside = 0;
    float west = 0.0f, shore = 0.0f;
    while (match()->wheel.state != SIM_WHEEL_GONE && ticks < 2000) {
        run(1, nullptr);
        ticks += 1;
        if (!wheel_is_loose(match())) {
            continue;
        }
        wheel_now now = wheel_look(match());
        west = b3MinFloat(west, now.hub.x);
        shore = b3MinFloat(shore, now.hub.z);
        if (in_a_wall()) {
            inside += 1;
            printf("  in a wall at %.1f %.1f %.1f\n", (double)now.hub.x, (double)now.hub.y,
                   (double)now.hub.z);
        }
    }
    CHECK(inside == 0);
    CHECK(ticks > 600 && ticks < 1300);
    CHECK(shore < -48.0f && west < -70.0f);
    CHECK(news[SIM_WHEEL_CRASHES] == 1 && news[SIM_WHEEL_SPLASHES] == 1);
    CHECK(wrecks == 0);
    // Once in a match.
    wheel_hurt(match(), 2, 1000.0f, nullptr);
    CHECK(match()->wheel.state == SIM_WHEEL_GONE);
}

// Cars all along the way, facing every way: each is a wreck, thrown aside, and nobody
// is shot through the arena. With a shield they get away with it.
static void test_whom_it_hits(void) {
    static const float PLACES[][3] = {
        {0.0f, 0.02f, 4.0f},     {0.5f, 0.02f, -18.0f},   {-1.0f, 0.02f, -30.0f},
        {0.0f, 0.02f, -48.0f},   {0.0f, 0.02f, -54.0f},   {-5.5f, 0.02f, -22.0f},
        {-26.0f, 0.02f, -17.0f}, {-39.0f, 0.02f, -17.0f}, {-52.0f, -3.18f, -17.0f},
    };
    float most = 0.0f;
    for (int p = 0; p < 9; ++p) {
        for (int turn = 0; turn < 4; ++turn) {
            for (int kind = 0; kind < SIM_CARS; ++kind) {
                for (int shield = 0; shield < 2; ++shield) {
                    start(0);
                    match()->wheel.health = 1.0f;
                    b3Vec3 at = {PLACES[p][0], PLACES[p][1], PLACES[p][2]};
                    car_place(car(kind), at, arena_yaw(0.8f * (float)turn));
                    car(kind)->shield = shield == 1 ? 5000 : 0;
                    wheel_hurt(match(), kind == 0 ? 1 : 0, 5.0f, nullptr);
                    for (int t = 0; t < 1000; ++t) {
                        run(1, nullptr);
                        if (car(kind)->position.y > -4.0f) { // not on its way into the sea
                            most = b3MaxFloat(most, b3Length(car(kind)->velocity));
                        }
                    }
                    if (wrecks != 1 - shield) {
                        printf("  place %d turn %d car %d shield %d: %d wrecks, by %d\n", p, turn,
                               kind, shield, wrecks, (int)last_wreck.value);
                    }
                    CHECK(wrecks == 1 - shield); // and nobody with a shield falls into the sea
                    // Not said in every tick that it is pushed. The wheel can catch it twice: it
                    // comes back from the shore, and round the bend.
                    CHECK(shield == 0 ? saved == 0 : saved == 1 || saved == 2);
                    CHECK(shield == 1 || (last_wreck.value == (float)SIM_BY_WHEEL &&
                                          last_wreck.other == (kind == 0 ? 1 : 0)));
                }
            }
        }
    }
    printf("  the fastest it threw anybody: %.1f m/s\n", (double)most);
    CHECK(most < 30.0f);
}

// Not the one that a dustcart beside its way has in its mouth: that one isn't in the world.
static void test_not_the_one_inside(void) {
    start(0);
    car(0)->kind = CAR_MULCH;
    match()->wheel.health = 1.0f;
    wheel_hurt(match(), 2, 5.0f, nullptr);
    b3Vec3 away;
    for (int t = 0; t < 2000 && !wheel_comes_by(match(), (b3Vec3){0.0f, 0.0f, -30.0f}, 0.2f, &away);
         ++t) {
        run(1, nullptr);
    }
    car_place(car(0), (b3Vec3){-4.8f, 0.02f, -30.0f}, arena_yaw(0.5f * B3_PI));
    car_place(car(1), (b3Vec3){-2.0f, 0.02f, -30.0f}, arena_yaw(0.5f * B3_PI));
    car(0)->special = 1.0f;
    sim_input press[SIM_CARS] = {[0] = {.buttons = SIM_BUTTON_SPECIAL}};
    run(1, press);
    bool passed = false;
    for (int t = 0; t < 60; ++t) {
        run(1, nullptr);
        wheel_now now = wheel_look(match());
        passed |= car(1)->inside == 0 && b3Distance(now.hub, car(1)->position) < 13.0f;
    }
    CHECK(passed && wrecks == 0);
}

// Whoever shot it gets the points of a wreck with the arena.
static void test_points(void) {
    start(7200);
    car_place(car(2), (b3Vec3){0.0f, 0.02f, -30.0f}, arena_yaw(0.0f));
    wheel_hurt(match(), 3, 1000.0f, nullptr);
    roll_until(SIM_WHEEL_GONE);
    CHECK(wrecks == 1 && points == 150 && car(3)->score == 150);
}

// With a shield it is only thrown. If it falls into the sea all the same, that is due to
// whoever shot the wheel loose.
static void test_fall_after_it(void) {
    start(7200);
    car_place(car(2), (b3Vec3){0.0f, 0.02f, -30.0f}, arena_yaw(0.0f));
    car(2)->shield = 5000;
    wheel_hurt(match(), 3, 1000.0f, nullptr);
    for (int t = 0; t < 1000 && saved == 0; ++t) {
        run(1, nullptr);
    }
    CHECK(saved > 0);
    car_place(car(2), (b3Vec3){0.0f, -8.9f, -200.0f}, arena_yaw(0.0f));
    run(30, nullptr);
    CHECK(wrecks == 1 && last_wreck.value == (float)SIM_BY_FALL && last_wreck.other == 3);
    CHECK(car(3)->score == 150 && car(2)->score == 0);
}

// Whoever comes back does so at the place furthest from the others, but not where the
// wheel is about to be.
static void test_coming_back(void) {
    const float *shore = arena_get_spec(ARENA_BOARDWALK)->starts[7].position;
    CHECK(shore[0] == 0.0f && shore[2] < -40.0f); // the one on its route
    for (int comes = 0; comes < 2; ++comes) {
        start(0);
        // The others are far from there, and nearer to every other place.
        car_place(car(1), (b3Vec3){-40.0f, 0.02f, -10.0f}, arena_yaw(0.0f));
        car_place(car(2), (b3Vec3){36.0f, 0.02f, -10.0f}, arena_yaw(0.0f));
        car_place(car(3), (b3Vec3){-10.0f, 0.02f, 40.0f}, arena_yaw(0.0f));
        if (comes == 1) {
            wheel_hurt(match(), 1, 1000.0f, nullptr);
            roll_until(SIM_WHEEL_OUT);
            run(60, nullptr);
        }
        fight_wreck(match(), 0, -1, SIM_BY_GUN, nullptr);
        car(0)->wrecked = 1;
        run(1, nullptr);
        CHECK(car(0)->wrecked == 0);
        bool there = b3AbsFloat(car(0)->position.x) < 1.0f && car(0)->position.z < -40.0f;
        printf("  back at %.0f %.0f\n", (double)car(0)->position.x, (double)car(0)->position.z);
        CHECK(there == (comes == 0));
    }
}

// Nobody shot at it: it goes by itself when the last minute begins, and it is
// nobody's fault.
static void test_last_minute(void) {
    start(DOUBLE_POINTS + 60);
    run(50, nullptr);
    CHECK(match()->wheel.state == SIM_WHEEL_UP);
    run(20, nullptr);
    CHECK(news[SIM_WHEEL_BREAKS] == 1 && last_news[SIM_WHEEL_BREAKS].car == -1);
    CHECK(match()->wheel.state == SIM_WHEEL_CREAKS);
    // In the countdown and after the end, nobody can shoot it down.
    sim_start(&(sim_setup){.arena = ARENA_BOARDWALK, .seed = 5, .length = 600});
    wheel_hurt(match(), 0, 1000.0f, nullptr);
    CHECK(match()->wheel.state == SIM_WHEEL_UP);
    // And there is none elsewhere.
    sim_start(&(sim_setup){.arena = ARENA_PROVING, .seed = 5});
    CHECK(match()->wheel.state == SIM_WHEEL_NONE && !wheel_is_loose(match()));
}

// What it says of where it will be is true, for whoever wants to get out of its way.
static void test_warning(void) {
    start(0);
    wheel_hurt(match(), 0, 1000.0f, nullptr);
    roll_until(SIM_WHEEL_OUT);
    b3Vec3 away;
    CHECK(wheel_comes_by(match(), (b3Vec3){0.0f, 0.0f, -20.0f}, 3.0f, &away));
    CHECK(!wheel_comes_by(match(), (b3Vec3){12.0f, 0.0f, -20.0f}, 3.0f, &away));
    CHECK(wheel_comes_by(match(), (b3Vec3){2.0f, 0.0f, -20.0f}, 3.0f, &away) && away.x > 0.9f);
    CHECK(wheel_comes_by(match(), (b3Vec3){-2.0f, 0.0f, -20.0f}, 3.0f, &away) && away.x < -0.9f);
    CHECK(!wheel_comes_by(match(), (b3Vec3){-30.0f, 0.0f, -17.0f}, 3.0f, &away));
    CHECK(wheel_comes_by(match(), (b3Vec3){-30.0f, 0.0f, -17.0f}, 15.0f, &away));
}

int main(void) {
    test_gun();
    test_rocket();
    test_route();
    test_whom_it_hits();
    test_not_the_one_inside();
    test_points();
    test_fall_after_it();
    test_coming_back();
    test_last_minute();
    test_warning();
    return check_report();
}
