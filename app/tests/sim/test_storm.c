// test_storm.c — Gladeport's storm: it warns, it carries off whoever is in the air and
// nobody else, and its lightning finds the highest car.

#include <stdio.h>
#include <string.h>

#include "runtime/check.h"
#include "sim/cars.h"
#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/sim.h"
#include "sim/storm.h"
#include "sim/tuning.h"

static sim_input in[SIM_CARS];
static sim_events events;
static int seen[SIM_EVENT_TYPES];
static sim_event last[SIM_EVENT_TYPES];

static const float ROOF = 5.05f; // the hangar's

static sim_match *match(void) {
    return (sim_match *)(uintptr_t)sim_get();
}

static sim_car *car(int i) {
    return &match()->cars[i];
}

static const arena_storm *storm(void) {
    return &arena_get_spec(ARENA_GLADEPORT)->storm;
}

static void run(int ticks) {
    for (int t = 0; t < ticks; ++t) {
        sim_step(in, &events);
        for (int i = 0; i < events.count; ++i) {
            seen[events.list[i].type] += 1;
            last[events.list[i].type] = events.list[i];
        }
    }
}

// A match in which storm number `turn` ends in `left` ticks. The cars stand on the ground.
static void begin(int turn, int left) {
    sim_setup setup = {.arena = ARENA_GLADEPORT, .seed = 3};
    sim_start(&setup);
    memset(in, 0, sizeof in);
    match()->phase = SIM_PHASE_PLAY; // points count
    match()->clock = 100000;
    match()->tick = (uint32_t)(storm()->every * (turn + 1) - left);
    run(1);
    memset(seen, 0, sizeof seen);
}

static void put(int i, float x, float y, float z) {
    car_place(car(i), (b3Vec3){x, y, z}, arena_yaw(0.0f));
}

static void test_it_warns(void) {
    for (int turn = 0; turn < 2; ++turn) {
        begin(turn, storm()->every - 10);
        run(storm()->every - storm()->blows - storm()->warn - 20);
        storm_now now;
        CHECK(storm_look(match(), &now) && !now.warns && !now.blows);
        CHECK(seen[SIM_EVENT_STORM] == 0);
        run(20);
        CHECK(storm_look(match(), &now) && now.warns && !now.blows);
        CHECK(seen[SIM_EVENT_STORM] == 1);
        CHECK_NEAR(last[SIM_EVENT_STORM].value, storm()->warn * SIM_DT, 0.02);
        // One way, and the next time the other.
        float way = turn == 0 ? 1.0f : -1.0f;
        CHECK_NEAR(last[SIM_EVENT_STORM].normal.x, way * storm()->way[0], 0.001);
        CHECK_NEAR(last[SIM_EVENT_STORM].normal.z, way * storm()->way[1], 0.001);
        run(storm()->warn);
        CHECK(storm_look(match(), &now) && !now.warns && now.blows);
        run(storm()->blows);
        CHECK(storm_look(match(), &now) && !now.blows);
        CHECK(seen[SIM_EVENT_STORM] == 1 && seen[SIM_EVENT_BOLT] == 1);
    }
}

// How far it is carried along the wind in a second of falling.
static float drift(int turn, int left, float gravity) {
    begin(turn, left);
    b3World_SetGravity(match()->world, (b3Vec3){0.0f, -SIM_GRAVITY * gravity, 0.0f});
    put(0, -60.0f, 30.0f, -45.0f);
    b3Vec3 from = car(0)->position;
    run(60);
    CHECK(car(0)->grounded == 0);
    b3Vec3 went = b3Sub(car(0)->position, from);
    return went.x * storm()->way[0] + went.z * storm()->way[1];
}

static void test_it_carries_off_who_is_in_the_air(void) {
    float with = drift(0, 600, 1.0f), against = drift(1, 600, 1.0f);
    CHECK(with > 3.0f && with < 6.0f);
    CHECK_NEAR(against, -with, 0.2);
    CHECK_NEAR(drift(0, storm()->blows + 100, 1.0f), 0.0, 0.2); // before it blows
    float light = drift(0, 600, MOON_GRAVITY);
    CHECK(light > 0.5f && light < 0.5f * with);

    // On its wheels nothing moves a car.
    begin(0, 600);
    b3Vec3 from = car(0)->position;
    run(300);
    CHECK(b3Distance(car(0)->position, from) < 0.1f);
}

static void test_it_strikes_the_highest(void) {
    begin(0, 240);
    put(0, -10.0f, ROOF, 50.0f);
    put(1, 65.0f, 3.05f, 52.0f); // on the pad: high, but not the highest
    float health = car(0)->health, other = car(1)->health;
    run(1);
    CHECK(storm_target(match()) == -1); // it isn't there yet
    run(80);
    CHECK(storm_target(match()) == 0);
    run(180);
    CHECK(seen[SIM_EVENT_BOLT] == 1 && last[SIM_EVENT_BOLT].car == 0);
    CHECK_NEAR(car(0)->health, health - STORM_DAMAGE, 0.01);
    CHECK_NEAR(car(1)->health, other, 0.01);
    CHECK(car(0)->special >= 1.0f); // that is what one gets for it
    CHECK(car(0)->last_by == -1);

    // Nobody is up there: it strikes the tower.
    begin(0, 240);
    run(260);
    CHECK(seen[SIM_EVENT_BOLT] == 1 && last[SIM_EVENT_BOLT].car == -1);
    CHECK(seen[SIM_EVENT_HURT] == 0);
}

static void test_it_can_be_passed_on_until_it_settles(void) {
    begin(0, 240);
    put(0, -10.0f, ROOF, 50.0f);
    run(120);
    CHECK(storm_target(match()) == 0 && seen[SIM_EVENT_CHARGE] == 1);
    CHECK_NEAR(last[SIM_EVENT_CHARGE].value, STORM_CRACKLES * SIM_DT, 0.05);
    put(1, 4.2f, 8.6f, 18.0f); // on the wing: higher
    run(1);
    CHECK(storm_target(match()) == 1);
    CHECK(seen[SIM_EVENT_CHARGE] == 2 && last[SIM_EVENT_CHARGE].car == 1);
    put(1, 40.0f, 0.05f, 0.0f); // and down again
    run(1);
    CHECK(storm_target(match()) == 0 && seen[SIM_EVENT_CHARGE] == 3);
    run(100); // now it has settled
    put(1, 4.2f, 8.6f, 18.0f);
    put(0, 40.0f, 0.05f, 0.0f);
    run(1);
    CHECK(storm_target(match()) == 0);
    run(30);
    CHECK(seen[SIM_EVENT_BOLT] == 1 && last[SIM_EVENT_BOLT].car == 0);
}

static void test_it_jumps_to_who_is_near(void) {
    begin(0, 60);
    put(0, -10.0f, ROOF, 50.0f);
    put(1, -10.0f, 0.05f, 48.0f); // under the roof, right below
    put(2, -10.0f, 0.05f, 30.0f + 2.0f * STORM_JUMP);
    put(3, -4.0f, ROOF - 0.02f, 50.0f);
    car(3)->shield = 600;
    car(1)->health = 0.4f * STORM_DAMAGE;
    float whole = car(3)->health;
    run(80);
    // It is on whoever brought it there.
    CHECK(car(1)->deaths == 1 && last[SIM_EVENT_WRECK].other == 0);
    CHECK((int)last[SIM_EVENT_WRECK].value == SIM_BY_BOLT && car(0)->score > 0);
    CHECK_NEAR(car(3)->health, whole, 0.01); // a shield keeps it off
}

// Whoever is between a dustcart's teeth is not up there: the dustcart is.
static void test_it_spares_who_is_swallowed(void) {
    for (int late = 0; late < 2; ++late) {
        begin(0, 90);
        car(0)->kind = CAR_MULCH;
        car_place(car(0), (b3Vec3){-14.0f, ROOF, 48.0f}, arena_yaw(0.5f * B3_PI));
        car_place(car(1), (b3Vec3){-8.5f, ROOF, 48.0f}, arena_yaw(0.5f * B3_PI));
        run(20);
        car(0)->special = 1.0f;
        in[0].buttons = SIM_BUTTON_SPECIAL;
        run(1);
        in[0].buttons = 0;
        run(10);
        CHECK(car(1)->inside == 0 && car(1)->position.y > car(0)->position.y + 0.3f);
        CHECK(storm_target(match()) == 0);
        car(1)->special = 0.0f;
        float health = car(0)->health;
        run(30);
        if (late) { // it had settled on the one that is swallowed now
            match()->bolt = 1;
            CHECK(storm_target(match()) == -1);
        }
        run(30);
        CHECK(car(1)->inside == 0);
        CHECK(seen[SIM_EVENT_BOLT] == 1 && last[SIM_EVENT_BOLT].car == (late ? -1 : 0));
        CHECK_NEAR(car(0)->health, late ? health : health - STORM_DAMAGE, 0.01);
        CHECK(car(0)->last_by == -1 && car(1)->special == 0.0f);
    }
}

// In the garage one looks at a car, and no storm carries it off meanwhile.
static void test_it_rests_in_the_garage(void) {
    sim_setup setup = {.arena = ARENA_GLADEPORT, .seed = 3, .ready = true};
    sim_start(&setup);
    memset(seen, 0, sizeof seen);
    storm_now now;
    for (uint32_t t = 0; t <= storm()->every; ++t) {
        CHECK(!storm_look(match(), &now));
        run(1);
    }
    CHECK(seen[SIM_EVENT_STORM] == 0 && seen[SIM_EVENT_CHARGE] == 0 && seen[SIM_EVENT_BOLT] == 0);
}

int main(void) {
    test_it_warns();
    test_it_carries_off_who_is_in_the_air();
    test_it_strikes_the_highest();
    test_it_can_be_passed_on_until_it_settles();
    test_it_jumps_to_who_is_near();
    test_it_spares_who_is_swallowed();
    test_it_rests_in_the_garage();
    return check_report();
}
