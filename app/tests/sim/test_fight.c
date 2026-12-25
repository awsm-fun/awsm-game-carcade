// test_fight.c — the rules of the fight, on the flat proving ground: what hurts,
// what counts, who comes back when.

#include <math.h>
#include <stdio.h>

#include "runtime/check.h"
#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/sim.h"
#include "sim/tuning.h"

static sim_input in[SIM_CARS];
static int seen[SIM_EVENT_TYPES]; // events so far, by type
static sim_event last[SIM_EVENT_TYPES];

static sim_match *match(void) {
    return (sim_match *)(uintptr_t)sim_get();
}

static sim_car *car(int i) {
    return &match()->cars[i];
}

static void run(int ticks) {
    sim_events events;
    for (int t = 0; t < ticks; ++t) {
        sim_step(in, &events);
        for (int i = 0; i < events.count; ++i) {
            seen[events.list[i].type] += 1;
            last[events.list[i].type] = events.list[i];
        }
    }
}

static void put(int i, float x, float z, float yaw) {
    car_place(car(i), (b3Vec3){x, 0.02f, z}, arena_yaw(yaw));
}

static void forget(void) {
    for (int i = 0; i < SIM_EVENT_TYPES; ++i) {
        seen[i] = 0;
    }
}

// Car 0 at the middle facing car 1, `apart` metres ahead; the others far away.
static void duel(float apart, uint32_t length) {
    sim_start(&(sim_setup){.arena = ARENA_PROVING, .seed = 3, .length = length});
    for (int i = 0; i < SIM_CARS; ++i) {
        in[i] = (sim_input){0};
    }
    put(0, 0.0f, 0.0f, 0.0f);
    put(1, 0.0f, apart, 0.0f);
    put(2, 100.0f, 0.0f, 0.0f);
    put(3, 100.0f, 80.0f, 0.0f);
    run(length > 0 ? (int)COUNTDOWN + 1 : 30);
    forget();
}

static void press(int i, uint16_t button) {
    in[i].buttons = button;
    run(1);
    in[i].buttons = 0;
    run(1);
}

static void arm(int i, sim_weapon weapon) {
    car(i)->ammo[weapon] = 2;
    car(i)->weapon = (int8_t)weapon;
}

static void test_gun(void) {
    duel(30.0f, 0);
    in[0].buttons = SIM_BUTTON_FIRE;
    run(60);
    CHECK_NEAR(100.0f - car(1)->health, 10.0f * GUN_DAMAGE, 0.1);
    run(400);
    CHECK(seen[SIM_EVENT_JAM] >= 1);
    CHECK(seen[SIM_EVENT_SHOT] < 60); // it stopped to cool
    in[0].buttons = 0;
    run(120);
    CHECK(!car(0)->jammed);
}

static void test_rocket_and_wall(void) {
    duel(30.0f, 0);
    arm(0, SIM_WEAPON_ROCKET);
    press(0, SIM_BUTTON_WEAPON);
    run(60);
    CHECK_NEAR(100.0f - car(1)->health, ROCKET_DAMAGE, 0.1);
    CHECK(car(0)->ammo[SIM_WEAPON_ROCKET] == 1);
    CHECK(car(0)->health == 100.0f);
    CHECK(b3Length(car(1)->velocity) > 0.5f || car(1)->position.z > 30.3f); // it was thrown

    // Behind a wall nobody is aimed at, and nothing goes through.
    duel(30.0f, 0);
    put(0, -200.0f, -15.0f, 0.0f);
    put(1, -200.0f, 15.0f, 0.0f);
    arm(0, SIM_WEAPON_ROCKET);
    run(10);
    press(0, SIM_BUTTON_WEAPON);
    run(60);
    CHECK(car(1)->health == 100.0f);
    CHECK(seen[SIM_EVENT_EXPLODE] == 1);
}

static void test_seeker(void) {
    duel(45.0f, 0);
    put(1, 22.0f, 40.0f, 1.57f);
    arm(0, SIM_WEAPON_SEEKER);
    press(0, SIM_BUTTON_WEAPON);
    run(180);
    CHECK_NEAR(100.0f - car(1)->health, SEEKER_DAMAGE, 0.1);
}

static void test_pinball(void) {
    duel(30.0f, 0);
    // At the wall, 45 degrees; the rival is where it goes after the bounce.
    put(0, -215.0f, -16.0f, 0.785f);
    put(1, -186.0f, -16.0f, 0.0f);
    arm(0, SIM_WEAPON_PINBALL);
    run(10);
    press(0, SIM_BUTTON_WEAPON);
    run(90);
    CHECK(seen[SIM_EVENT_BOUNCE] == 1);
    CHECK_NEAR(100.0f - car(1)->health, PINBALL_DAMAGE + PINBALL_GAIN, 0.1);
}

// However often it was parried, it doesn't fire a car into the sky.
static void test_pinball_after_a_rally(void) {
    duel(12.0f, 0);
    car(1)->shield = 0;
    arm(0, SIM_WEAPON_PINBALL);
    press(0, SIM_BUTTON_WEAPON);
    for (int i = 0; i < SIM_SHOTS; ++i) {
        match()->shots[i].damage = 700.0f;
    }
    float fastest = 0.0f;
    for (int t = 0; t < 60; ++t) {
        run(1);
        fastest = b3MaxFloat(fastest, b3Length(car(1)->velocity));
    }
    CHECK(car(1)->wrecked > 0);
    CHECK(fastest > 5.0f && fastest < 40.0f);
}

static void test_parry(void) {
    duel(40.0f, 0);
    arm(0, SIM_WEAPON_ROCKET);
    press(0, SIM_BUTTON_WEAPON);
    run(24);
    press(1, SIM_BUTTON_PARRY);
    run(90);
    CHECK(car(1)->health == 100.0f);
    CHECK(car(0)->health < 60.0f); // back to the sender, and harder
    // Too early is just missed, and gone for a while.
    duel(40.0f, 0);
    press(1, SIM_BUTTON_PARRY);
    arm(0, SIM_WEAPON_ROCKET);
    run(30);
    press(0, SIM_BUTTON_WEAPON);
    run(20);
    press(1, SIM_BUTTON_PARRY);
    run(60);
    CHECK(car(1)->health < 70.0f);
}

static void test_ram(void) {
    // Nose into a side: the one that was hit pays.
    duel(40.0f, 0);
    put(1, 0.0f, 45.0f, 1.5708f);
    in[0].drive = 127;
    run(180);
    printf("ram at full speed into a side: %.0f and %.0f\n", 100.0 - (double)car(0)->health,
           100.0 - (double)car(1)->health);
    CHECK(100.0f - car(1)->health > 25.0f);
    CHECK(100.0f - car(0)->health < 0.4f * (100.0f - car(1)->health));
    // Driving into a wall by yourself costs nothing.
    duel(40.0f, 0);
    put(0, -200.0f, -40.0f, 0.0f);
    in[0].drive = 127;
    run(200);
    CHECK(car(0)->health == 100.0f);
}

// Every car, from slightly different distances: what a ram does must not depend on
// which part of a sloping nose happens to touch first.
static void test_rams_are_fair(void) {
    for (int kind = 0; kind < CAR_KINDS; ++kind) {
        float least = 1000.0f, most = 0.0f, brushed = 0.0f;
        for (int i = 0; i < 24; ++i) {
            bool past = i >= 12;
            sim_start(&(sim_setup){
                .arena = ARENA_PROVING, .seed = 3, .length = 60 * SIM_HZ, .cars = {(uint8_t)kind}});
            in[0] = in[1] = (sim_input){0};
            float side = car_get_spec(kind)->half_width + car_get_spec(CAR_MARLIN)->half_width;
            put(0, past ? side + 0.05f : 0.0f, 0.0f, 0.0f);
            put(1, 0.0f, (past ? 0.0f : 10.0f) + 0.05f * (float)(i % 12), past ? 0.0f : 1.5708f);
            put(2, 150.0f, 0.0f, 0.0f);
            put(3, 150.0f, 80.0f, 0.0f);
            run(200); // the countdown
            // Straight at it, or scraping along its side.
            b3Body_SetLinearVelocity(car(0)->body, (b3Vec3){past ? -3.0f : 0.0f, 0.0f, 18.0f});
            run(60);
            float hurt = car_get_spec(CAR_MARLIN)->health - car(1)->health;
            if (past) {
                brushed = b3MaxFloat(brushed, hurt);
            } else {
                least = b3MinFloat(least, hurt);
                most = b3MaxFloat(most, hurt);
            }
        }
        printf("%s rams for %.0f to %.0f, scrapes past for %.0f\n", car_get_spec(kind)->name,
               (double)least, (double)most, (double)brushed);
        CHECK(least > 12.0f && most < 1.35f * least);
        CHECK(brushed < 1.0f);
    }
}

static void test_wreck_and_back(void) {
    duel(30.0f, 60 * SIM_HZ * 5);
    arm(0, SIM_WEAPON_ROCKET);
    car(1)->health = 20.0f;
    press(0, SIM_BUTTON_WEAPON);
    run(40);
    CHECK(car(1)->wrecked > 0);
    CHECK(car(0)->score == 100 && car(0)->wrecks == 1 && car(1)->deaths == 1);
    in[1].drive = 127;
    run(WRECKED - 60);
    CHECK(car(1)->wrecked > 0);
    CHECK(fabsf(car(1)->speed) < 12.0f); // a wreck doesn't drive
    in[1].drive = 0;
    run(70);
    CHECK(car(1)->wrecked == 0 && car(1)->health == 100.0f);
    CHECK(seen[SIM_EVENT_PLACED] == 1);
    CHECK(car(1)->shield > 0);
    fight_hurt(match(), 1, 0, 50.0f, SIM_BY_GUN, nullptr);
    CHECK(car(1)->health == 100.0f);
}

static void test_points(void) {
    duel(30.0f, 60 * SIM_HZ * 5);
    // Two quickly: the second counts twice. A ram brings 50 more.
    fight_wreck(match(), 1, 0, SIM_BY_GUN, nullptr);
    fight_wreck(match(), 2, 0, SIM_BY_RAM, nullptr);
    CHECK(car(0)->score == 100 + 2 * 150);
    // Helping: a third of the damage or more.
    fight_hurt(match(), 3, 1, 40.0f, SIM_BY_GUN, nullptr);
    run(6 * SIM_HZ + 1);
    fight_hurt(match(), 3, 0, 70.0f, SIM_BY_GUN, nullptr);
    CHECK(car(0)->score == 400 + 100 && car(1)->score == 40);
    // Pushed off: the last one to touch it gets it. By yourself: 50 less.
    run(WRECKED + 5);
    car(3)->shield = 0;
    fight_hurt(match(), 3, 1, 1.0f, SIM_BY_GUN, nullptr);
    fight_wreck(match(), 3, -1, SIM_BY_FALL, nullptr);
    CHECK(car(1)->score == 40 + 150);
    fight_wreck(match(), 2, -1, SIM_BY_FALL, nullptr);
    CHECK(car(2)->score == -50);
    CHECK(sim_leader(match()) == 0);
    // The end of a streak of three, in the last minute.
    match()->clock = DOUBLE_POINTS;
    fight_wreck(match(), 0, 1, SIM_BY_GUN, nullptr);
    CHECK(car(1)->score == 190 + 2 * 2 * 150); // again within six seconds

    // More for what takes driving than for a shot.
    for (int how = 0; how < SIM_HOWS; ++how) {
        bool driven = how == SIM_BY_RAM || how == SIM_BY_WALL || how == SIM_BY_FALL ||
                      how == SIM_BY_BALL || how == SIM_BY_WHEEL || how == SIM_BY_TRAM ||
                      how == SIM_BY_COMPACTOR;
        duel(30.0f, 60 * SIM_HZ * 5);
        fight_wreck(match(), 1, 0, (sim_how)how, nullptr);
        CHECK(car(0)->score == (driven ? 150 : 100));
    }
}

static void test_clock(void) {
    duel(30.0f, 120);
    CHECK(match()->phase == SIM_PHASE_PLAY);
    in[0].drive = 127;
    run(118);
    CHECK(match()->phase == SIM_PHASE_PLAY);
    run(2);
    CHECK(match()->phase == SIM_PHASE_OVER);
    CHECK(seen[SIM_EVENT_PHASE] == 1);
    int32_t score = car(0)->score;
    fight_hurt(match(), 1, 0, 500.0f, SIM_BY_GUN, nullptr);
    CHECK(car(0)->score == score && car(1)->wrecked == 0);
}

static void test_pickups(void) {
    sim_start(&(sim_setup){.arena = ARENA_BOARDWALK, .seed = 5});
    for (int i = 0; i < SIM_CARS; ++i) {
        in[i] = (sim_input){0};
    }
    forget();
    const float *at = arena_get_spec(ARENA_BOARDWALK)->pickups[0].position;
    match()->pickups[0].kind = SIM_WEAPON_SEEKER;
    put(0, at[0], at[2], 0.0f);
    run(2);
    CHECK(seen[SIM_EVENT_PICKUP] == 1);
    CHECK(car(0)->ammo[SIM_WEAPON_SEEKER] == 2 && car(0)->weapon == SIM_WEAPON_SEEKER);
    CHECK(match()->pickups[0].wait > 0);
    run(PICKUP_BACK / 2);
    CHECK(seen[SIM_EVENT_PICKUP] == 1); // not there again yet
    // Nobody takes a repair they don't need.
    match()->pickups[0] = (sim_pickup){.kind = SIM_PICKUP_REPAIR};
    run(2);
    CHECK(match()->pickups[0].wait == 0);
    car(0)->health = 30.0f;
    run(2);
    CHECK_NEAR(car(0)->health, 75.0f, 0.01);
    // A shield lets nothing through, for a while.
    match()->pickups[0] = (sim_pickup){.kind = SIM_PICKUP_SHIELD};
    run(2);
    CHECK(car(0)->shield > 100);
    fight_hurt(match(), 0, 1, 30.0f, SIM_BY_GUN, nullptr);
    CHECK_NEAR(car(0)->health, 75.0f, 0.01);
}

// How often of 400 a shield or a slot machine lies in a weak place that car 0 is nearest to.
// Only strong places have them, or places near somebody who is far behind.
static int strong_finds(int32_t mine, int32_t leaders) {
    sim_start(&(sim_setup){.arena = ARENA_BOARDWALK, .seed = 5});
    const arena_spec *arena = arena_get_spec(ARENA_BOARDWALK);
    int weak = 0;
    while (arena->pickups[weak].good) {
        ++weak;
    }
    const float *at = arena->pickups[weak].position;
    int strong = 0;
    for (int i = 0; i < 400; ++i) {
        put(0, at[0] + 4.0f, at[2], 0.0f); // near, but out of reach
        car(0)->score = mine;
        car(1)->score = leaders;
        match()->pickups[weak].wait = 1;
        run(1);
        uint8_t kind = match()->pickups[weak].kind;
        strong += kind == SIM_PICKUP_SHIELD || kind == SIM_PICKUP_JACKPOT ? 1 : 0;
    }
    return strong;
}

static void test_the_last_find_better_things(void) {
    CHECK(strong_finds(0, 0) == 0);
    CHECK(strong_finds(100, 300) == 0); // behind, but not far
    CHECK(strong_finds(900, 0) == 0);   // the leader never
    int found = strong_finds(0, 300);
    CHECK(found > 20 && found < 65); // about one in ten
}

// Car 1 comes at car 0, `beside` metres off its line. What car 0 gets for it, in turbo.
static float comes_by(float beside, float speed) {
    duel(20.0f, 0);
    put(1, beside, 20.0f, 0.0f);
    car(0)->turbo = car(1)->turbo = 0.0f;
    b3Body_SetLinearVelocity(car(1)->body, (b3Vec3){0.0f, 0.0f, -speed});
    car(1)->rotation = b3MakeQuatFromAxisAngle(b3Vec3_axisY, B3_PI);
    b3Body_SetTransform(car(1)->body, b3Body_GetPosition(car(1)->body), car(1)->rotation);
    run(90);
    return car(0)->turbo;
}

static void test_near_misses(void) {
    float rest = comes_by(9.0f, 28.0f); // that isn't near
    CHECK(seen[SIM_EVENT_CLOSE] == 0);
    float near = comes_by(2.8f, 28.0f);
    CHECK(seen[SIM_EVENT_CLOSE] == 2 && seen[SIM_EVENT_HIT] == 0); // both, and once
    CHECK_NEAR(near - rest, TURBO_CLOSE, 0.01f);
    comes_by(2.8f, 10.0f); // no art
    CHECK(seen[SIM_EVENT_CLOSE] == 0);
    comes_by(1.6f, 28.0f); // a scrape is no miss
    CHECK(seen[SIM_EVENT_HIT] > 0 && seen[SIM_EVENT_CLOSE] == 0);
}

// Both drive at each other, and one of them turns in at the last moment.
static void test_a_near_miss_in_a_turn(void) {
    int passes = 0;
    for (int turn = 20; turn < 60; ++turn) {
        for (int side = -1; side <= 1; side += 2) {
            duel(40.0f, 0);
            put(1, 3.0f, 40.0f, B3_PI);
            run(20);
            forget();
            b3Body_SetLinearVelocity(car(0)->body, (b3Vec3){0.0f, 0.0f, 12.0f});
            b3Body_SetLinearVelocity(car(1)->body, (b3Vec3){0.0f, 0.0f, -16.0f});
            in[0].drive = in[1].drive = 127;
            run(turn);
            in[0].steer = (int8_t)(127 * side);
            run(100 - turn);
            passes += seen[SIM_EVENT_CLOSE] > 0;
            CHECK(seen[SIM_EVENT_CLOSE] == 0 || seen[SIM_EVENT_CLOSE] == 2);
        }
    }
    CHECK(passes > 10);
}

// Nothing loose stands on a pickup: one would see neither.
static void test_pickups_stand_free(void) {
    const arena_spec *arena = arena_get_spec(ARENA_BOARDWALK);
    for (int i = 0; i < arena->pickup_count; ++i) {
        for (int k = 0; k < arena->prop_count; ++k) {
            const float *a = arena->pickups[i].position, *b = arena->props[k].place.position;
            float apart = b3Distance((b3Vec3){a[0], a[1], a[2]}, (b3Vec3){b[0], b[1], b[2]});
            if (apart < 2.5f)
                printf("prop %d is %.1f m from pickup %d\n", k, (double)apart, i);
            CHECK(apart >= 2.5f);
        }
    }
}

// The barge and the street are solid down into the water, or the camera looks into
// them from below.
static void test_nothing_hangs_in_the_air(void) {
    sim_start(&(sim_setup){.arena = ARENA_BOARDWALK, .seed = 5});
    for (float y = -1.0f; y > -9.0f; y -= 1.0f) {
        b3RayResult hit =
            b3World_CastRayClosest(match()->world, (b3Pos){0.0f, y, 70.0f},
                                   (b3Vec3){0.0f, 0.0f, 20.0f}, b3DefaultQueryFilter());
        CHECK(hit.hit);
        hit = b3World_CastRayClosest(match()->world, (b3Pos){20.0f, y, -36.0f},
                                     (b3Vec3){0.0f, 0.0f, -20.0f}, b3DefaultQueryFilter());
        CHECK(hit.hit);
    }
}

// What was pushed into the sea is back where it stood, once nobody is there.
static void test_loose_things_come_back(void) {
    sim_start(&(sim_setup){.arena = ARENA_BOARDWALK, .seed = 5});
    sim_prop *prop = &match()->props[0];
    const float *home = arena_get_spec(ARENA_BOARDWALK)->props[0].place.position;
    b3Body_SetTransform(prop->body, (b3Pos){90.0f, -20.0f, 90.0f}, b3Quat_identity);
    run(2);
    CHECK(prop->gone > 0);
    put(0, home[0] + 5.0f, home[2], 0.0f);
    run(PROP_BACK + 10);
    CHECK(prop->gone > 0); // somebody is in the way
    put(0, home[0] + 20.0f, home[2] + 10.0f, 0.0f);
    run(30);
    CHECK(prop->gone == 0);
    b3Vec3 at = b3ToVec3(b3Body_GetPosition(prop->body));
    CHECK(b3Distance(at, (b3Vec3){home[0], home[1], home[2]}) < 0.5f);
}

// Someone who can't get away is put elsewhere, and is still as damaged as before.
static void test_stuck_is_no_repair(void) {
    duel(60.0f, 0);
    car(0)->health = 20.0f;
    // As if held where it is: it tries both ways and never moves.
    for (int t = 0; t < 400 && seen[SIM_EVENT_PLACED] == 0; ++t) {
        in[0].drive = t % 200 < 100 ? 127 : -127;
        run(1);
        if (seen[SIM_EVENT_PLACED] == 0) {
            b3Body_SetTransform(car(0)->body, (b3Pos){0.0f, 0.02f, 0.0f}, arena_yaw(0.0f));
            b3Body_SetLinearVelocity(car(0)->body, b3Vec3_zero);
        }
    }
    CHECK(seen[SIM_EVENT_PLACED] == 1);
    CHECK(car(0)->health == 20.0f && car(0)->shield == 0);
    CHECK(car(0)->score == 0 && car(0)->deaths == 0);
}

static void test_choosing_a_weapon(void) {
    duel(30.0f, 0);
    arm(0, SIM_WEAPON_ROCKET);
    car(0)->ammo[SIM_WEAPON_SEEKER] = car(0)->ammo[SIM_WEAPON_PINBALL] = 1;
    static const sim_weapon ORDER[] = {SIM_WEAPON_SEEKER, SIM_WEAPON_PINBALL, SIM_WEAPON_ROCKET};
    for (int i = 0; i < 3; ++i) {
        press(0, SIM_BUTTON_NEXT);
        CHECK(car(0)->weapon == (int8_t)ORDER[i]);
    }
    press(0, SIM_BUTTON_PREVIOUS);
    CHECK(car(0)->weapon == SIM_WEAPON_PINBALL);
    // What is empty is passed over.
    car(0)->ammo[SIM_WEAPON_SEEKER] = 0;
    press(0, SIM_BUTTON_PREVIOUS);
    CHECK(car(0)->weapon == SIM_WEAPON_ROCKET);
    // By its number: the second of what it carries.
    press(0, SIM_BUTTON_FIRST << 1);
    CHECK(car(0)->weapon == SIM_WEAPON_PINBALL);
    press(0, SIM_BUTTON_FIRST << 2); // there is no third
    CHECK(car(0)->weapon == SIM_WEAPON_PINBALL);
    // The horn's bit comes right after them, and chooses nothing.
    for (int w = 0; w < SIM_WEAPONS; ++w) {
        car(0)->ammo[w] = 1;
    }
    press(0, SIM_BUTTON_HORN);
    CHECK(car(0)->weapon == SIM_WEAPON_PINBALL);
}

static int kinds(int i) {
    int n = 0;
    for (int w = 0; w < SIM_WEAPONS; ++w) {
        n += car(i)->ammo[w] > 0 ? 1 : 0;
    }
    return n;
}

// The proving ground has no pickups, so this one is on the pier.
static void test_three_kinds_at_most(void) {
    sim_start(&(sim_setup){.arena = ARENA_BOARDWALK, .seed = 5});
    const float *at = arena_get_spec(ARENA_BOARDWALK)->pickups[0].position;
    car(0)->ammo[SIM_WEAPON_ROCKET] = 1;
    car(0)->ammo[SIM_WEAPON_SEEKER] = 2;
    car(0)->ammo[SIM_WEAPON_PINBALL] = 3;
    car(0)->weapon = SIM_WEAPON_ROCKET;
    match()->pickups[0] = (sim_pickup){.kind = SIM_WEAPON_ZAPPER};
    car_place(car(0), (b3Vec3){at[0], at[1], at[2]}, b3Quat_identity);
    run(2);
    // The rockets are chosen, so the seekers had to go.
    CHECK(kinds(0) == SIM_CARRIED);
    CHECK(car(0)->ammo[SIM_WEAPON_ROCKET] == 1 && car(0)->ammo[SIM_WEAPON_ZAPPER] == 2);
    CHECK(car(0)->ammo[SIM_WEAPON_SEEKER] == 0 && car(0)->weapon == SIM_WEAPON_ROCKET);
}

// ── The other weapons ──────────────────────────────────────────────────────

static void test_gum(void) {
    duel(30.0f, 0);
    arm(0, SIM_WEAPON_GUM);
    press(0, SIM_BUTTON_WEAPON);
    run(40);
    CHECK(seen[SIM_EVENT_STICK] == 1 && last[SIM_EVENT_STICK].other == -1);
    b3Vec3 patch = last[SIM_EVENT_STICK].where;
    CHECK(patch.z < car(0)->position.z - 2.0f && b3AbsFloat(patch.y) < 0.1f); // behind it

    // Someone drives into it, and hardly gets on until it lets go.
    put(0, 60.0f, 60.0f, 0.0f);
    put(1, patch.x, patch.z - 12.0f, 0.0f);
    run(2);
    in[1].drive = 127;
    for (int t = 0; t < 120 && car(1)->gummed == 0; ++t) {
        run(1);
    }
    CHECK(car(1)->gummed > 0 && car(1)->last_by == 0);
    CHECK_NEAR(100.0f - car(1)->health, GUM_DAMAGE, 0.01);
    run(GUM_HOLDS / 2);
    CHECK(car(1)->speed < 6.0f);
    run(GUM_HOLDS / 2 + 1);
    CHECK(car(1)->gummed == 0 && seen[SIM_EVENT_SNAP] == 1);
    CHECK(car(1)->speed > 6.0f);
    // It is used up.
    forget();
    in[1].drive = 0;
    put(1, patch.x, patch.z, 0.0f);
    run(30);
    CHECK(car(1)->gummed == 0 && seen[SIM_EVENT_STICK] == 0);
}

static void test_gum_that_finds_no_place(void) {
    // It falls off the pier beside a car, say: nothing happens to the car.
    duel(30.0f, 0);
    match()->shots[0] = (sim_shot){.live = true,
                                   .kind = SIM_WEAPON_GUM,
                                   .owner = 0,
                                   .target = -1,
                                   .on = -1,
                                   .age = 1000,
                                   .damage = GUM_DAMAGE,
                                   .position = b3Add(car(1)->position, (b3Vec3){0.3f, 1.2f, 0.0f})};
    run(2);
    CHECK(!match()->shots[0].live);
    CHECK(car(1)->health == 100.0f && car(1)->wrecked == 0);
    CHECK(seen[SIM_EVENT_EXPLODE] == 0);
}

static void test_a_shield_and_gum(void) {
    duel(30.0f, 0);
    arm(0, SIM_WEAPON_GUM);
    press(0, SIM_BUTTON_WEAPON);
    run(70);
    b3Vec3 patch = last[SIM_EVENT_STICK].where;
    car(1)->shield = 100;
    put(1, patch.x, patch.z, 0.0f);
    run(20);
    CHECK(seen[SIM_EVENT_STICK] == 2);                               // the patch is used up,
    CHECK(car(1)->gummed == 0 && last[SIM_EVENT_STICK].other == -1); // but holds nobody
}

static void test_a_hop_gets_out_of_gum(void) {
    duel(30.0f, 0);
    car(1)->gummed = GUM_HOLDS;
    run(5);
    CHECK(car(1)->gummed > 0);
    press(1, SIM_BUTTON_HOP);
    run(8);
    CHECK(car(1)->gummed == 0 && seen[SIM_EVENT_SNAP] == 1);
}

static void test_zapper(void) {
    duel(20.0f, 0);
    put(2, 12.0f, 24.0f, 0.0f); // near the one that is hit
    put(3, 70.0f, 20.0f, 0.0f); // not near anyone
    run(5);
    car(1)->turbo = car(2)->turbo = car(3)->turbo = 1.0f;
    arm(0, SIM_WEAPON_ZAPPER);
    press(0, SIM_BUTTON_WEAPON);
    CHECK(seen[SIM_EVENT_ZAP] == 2);
    CHECK_NEAR(100.0f - car(1)->health, ZAPPER_DAMAGE, 0.01);
    CHECK_NEAR(100.0f - car(2)->health, ZAPPER_DAMAGE * ZAPPER_FADES, 0.01);
    CHECK(car(3)->health == 100.0f && car(0)->health == 100.0f);
    CHECK(car(1)->turbo < 0.5f && car(2)->turbo < 0.5f && car(3)->turbo > 0.9f);

    // Thrown back by a bumper.
    duel(20.0f, 0);
    arm(0, SIM_WEAPON_ZAPPER);
    in[1].buttons = SIM_BUTTON_PARRY;
    run(2);
    in[1].buttons = 0;
    press(0, SIM_BUTTON_WEAPON);
    CHECK(car(1)->health == 100.0f && car(0)->last_by == 1);
    CHECK_NEAR(100.0f - car(0)->health, ZAPPER_DAMAGE, 0.01);

    // Nobody there: only sparks.
    duel(90.0f, 0);
    arm(0, SIM_WEAPON_ZAPPER);
    press(0, SIM_BUTTON_WEAPON);
    CHECK(seen[SIM_EVENT_ZAP] == 1 && seen[SIM_EVENT_HURT] == 0);
}

static void test_remote(void) {
    duel(20.0f, 0);
    arm(0, SIM_WEAPON_REMOTE);
    car(0)->ammo[SIM_WEAPON_REMOTE] = 1;
    press(0, SIM_BUTTON_WEAPON);
    run(40);
    CHECK(seen[SIM_EVENT_STICK] == 1 && last[SIM_EVENT_STICK].other == 1);
    CHECK(car(1)->health == 100.0f);
    CHECK(car(0)->weapon == SIM_WEAPON_REMOTE); // still to be pressed
    // It rides along, and goes off when told to.
    put(1, 40.0f, 40.0f, 1.0f);
    put(2, 43.0f, 40.0f, 1.0f);
    run(30);
    CHECK(car(1)->health == 100.0f);
    press(0, SIM_BUTTON_WEAPON);
    CHECK(car(1)->health < 70.0f && car(2)->health < 95.0f && car(0)->health == 100.0f);
    CHECK(car(0)->weapon == -1);

    // By itself, after a while; also off a wall or the ground.
    duel(90.0f, 0);
    arm(0, SIM_WEAPON_REMOTE);
    press(0, SIM_BUTTON_WEAPON);
    run(120);
    CHECK(seen[SIM_EVENT_STICK] == 1 && seen[SIM_EVENT_EXPLODE] == 0);
    run(REMOTE_LASTS + 10);
    CHECK(seen[SIM_EVENT_EXPLODE] == 1);
}

// Being wrecked takes the weapons, but not the one that is out already.
static void test_a_remote_outlives_its_owner(void) {
    duel(20.0f, 0);
    arm(0, SIM_WEAPON_REMOTE);
    car(0)->ammo[SIM_WEAPON_REMOTE] = 1;
    press(0, SIM_BUTTON_WEAPON);
    run(40);
    fight_wreck(match(), 0, 1, SIM_BY_GUN, nullptr);
    run(WRECKED + 5);
    CHECK(car(0)->wrecked == 0 && car(0)->weapon == SIM_WEAPON_REMOTE);
    forget();
    press(0, SIM_BUTTON_WEAPON);
    CHECK(seen[SIM_EVENT_EXPLODE] == 1);
    CHECK(car(0)->weapon == -1);
}

// Tag: ram someone, and it is theirs.
static void test_a_remote_is_passed_on(void) {
    duel(20.0f, 0);
    arm(0, SIM_WEAPON_REMOTE);
    press(0, SIM_BUTTON_WEAPON);
    run(40);
    CHECK(last[SIM_EVENT_STICK].other == 1);
    put(1, 40.0f, 0.0f, 0.0f);
    put(2, 40.0f, 12.0f, 1.57f);
    run(5);
    b3Body_SetLinearVelocity(car(1)->body, (b3Vec3){0.0f, 0.0f, 20.0f});
    run(40);
    CHECK(seen[SIM_EVENT_STICK] == 2 && last[SIM_EVENT_STICK].other == 2);
}

static void test_skyrocket(void) {
    // It comes down around whoever stands still ahead.
    duel(50.0f, 0);
    arm(0, SIM_WEAPON_SKYROCKET);
    press(0, SIM_BUTTON_WEAPON);
    float top = 0.0f;
    for (int t = 0; t < 240; ++t) {
        run(1);
        for (int i = 0; i < SIM_SHOTS; ++i) {
            const sim_shot *shot = &match()->shots[i];
            top = shot->live ? b3MaxFloat(top, shot->position.y) : top;
        }
    }
    CHECK(top > 9.0f); // over the roofs
    CHECK(seen[SIM_EVENT_EXPLODE] == SKYROCKETS);
    CHECK(car(1)->health < 92.0f && car(1)->health > 20.0f);
    CHECK(car(0)->health == 100.0f);
}

// Next to an explosion hurts too, and most of all next to a car that blows up.
static void test_blasts(void) {
    duel(30.0f, 0);
    put(2, 3.5f, 30.0f, 0.0f);
    arm(0, SIM_WEAPON_ROCKET);
    press(0, SIM_BUTTON_WEAPON);
    run(60);
    float splash = 100.0f - car(2)->health;
    CHECK(splash > 1.0f && splash < 0.5f * ROCKET_DAMAGE);

    duel(30.0f, 0);
    put(2, 3.5f, 30.0f, 0.0f);
    run(2);
    fight_wreck(match(), 1, 0, SIM_BY_GUN, nullptr);
    CHECK(car(2)->health < 99.0f && car(2)->last_by == 0);
    CHECK(car(3)->health == 100.0f);
}

// Thrown into a wall by a rival hurts, and the rival did it.
static void test_thrown_at_a_wall(void) {
    for (int thrown = 0; thrown < 2; ++thrown) {
        duel(40.0f, 0);
        put(0, -200.0f, -12.0f, 0.0f);
        run(5);
        if (thrown) {
            car(0)->last_by = 1;
            car(0)->last_tick = match()->tick;
        }
        b3Body_SetLinearVelocity(car(0)->body, (b3Vec3){0.0f, 0.0f, 25.0f});
        run(40);
        CHECK(thrown ? car(0)->health < 95.0f : car(0)->health == 100.0f);
    }
}

static float ram_with(bool turbo, bool parry) {
    duel(40.0f, 0);
    put(1, 0.0f, 8.0f, 1.5708f);
    run(5);
    b3Body_SetLinearVelocity(car(0)->body, (b3Vec3){0.0f, 0.0f, 20.0f});
    car(0)->turbo = 1.0f;
    for (int t = 0; t < 30 && car(0)->ram_wait[1] == 0; ++t) {
        in[0].buttons = turbo ? SIM_BUTTON_TURBO : 0;
        in[1].buttons = parry && t % 2 == 0 ? SIM_BUTTON_PARRY : 0;
        in[0].drive = 127;
        run(1);
    }
    CHECK(car(0)->ram_wait[1] > 0);
    return 100.0f - car(1)->health;
}

static void test_turbo_and_parry_in_a_ram(void) {
    float plain = ram_with(false, false);
    CHECK(plain > 5.0f);
    CHECK(ram_with(true, false) > 1.2f * plain);
    CHECK(ram_with(false, true) == 0.0f); // the one that parries is unhurt...
    CHECK(seen[SIM_EVENT_PARRY] == 2);    // ... and wins
    CHECK(car(0)->health < 95.0f);
}

// A burnt-out hull hurts nobody, and whose it was gets nothing for it.
static void test_a_wreck_is_nobody(void) {
    duel(8.0f, 60 * SIM_HZ * 5);
    fight_wreck(match(), 1, 2, SIM_BY_GUN, nullptr);
    car(0)->last_by = -1;
    car(0)->shield = 0;
    forget();
    in[0].drive = 127;
    run(60);
    CHECK(seen[SIM_EVENT_HIT] >= 1);
    CHECK(car(0)->last_by == -1);
    fight_wreck(match(), 0, -1, SIM_BY_FALL, nullptr);
    CHECK(car(0)->score == -50 && car(1)->score == 0);
}

int main(void) {
    test_nothing_hangs_in_the_air();
    test_pickups_stand_free();
    test_loose_things_come_back();
    test_choosing_a_weapon();
    test_three_kinds_at_most();
    test_gum();
    test_gum_that_finds_no_place();
    test_a_shield_and_gum();
    test_a_hop_gets_out_of_gum();
    test_zapper();
    test_remote();
    test_a_remote_outlives_its_owner();
    test_a_remote_is_passed_on();
    test_skyrocket();
    test_blasts();
    test_thrown_at_a_wall();
    test_turbo_and_parry_in_a_ram();
    test_a_wreck_is_nobody();
    test_gun();
    test_rocket_and_wall();
    test_seeker();
    test_pinball();
    test_pinball_after_a_rally();
    test_parry();
    test_ram();
    test_rams_are_fair();
    test_wreck_and_back();
    test_points();
    test_stuck_is_no_repair();
    test_clock();
    test_pickups();
    test_the_last_find_better_things();
    test_near_misses();
    test_a_near_miss_in_a_turn();
    return check_report();
}
