// test_runaway.c — Neon Mile's boss: that it wrecks who stands in its way, and that
// whoever knows how makes it wreck itself.

#include <stdio.h>

#include "driver.h"
#include "runtime/check.h"
#include "sim/arena.h"
#include "sim/boss.h"
#include "sim/cars.h"
#include "sim/drive.h"
#include "sim/runaway.h"
#include "sim/sim.h"
#include "sim/tram.h"
#include "sim/tuning.h"

static constexpr uint32_t LENGTH = 120 * SIM_HZ;

static int news[8], wrecks, by_it, saved;
static float fastest, highest;

static sim_match *match(void) {
    return (sim_match *)(uintptr_t)sim_get();
}

static sim_car *car(int i) {
    return &match()->cars[i];
}

static void step(sim_input mine) {
    sim_events events;
    sim_step((sim_input[SIM_CARS]){mine}, &events);
    for (int i = 0; i < SIM_CARS; ++i) {
        fastest = b3MaxFloat(fastest, b3Length(car(i)->velocity));
    }
    highest = b3MaxFloat(highest, match()->boss.at.y);
    for (int i = 0; i < events.count; ++i) {
        const sim_event *event = &events.list[i];
        if (event->type == SIM_EVENT_BOSS) {
            news[event->other] += 1;
        } else if (event->type == SIM_EVENT_WRECK && event->car == 0) {
            wrecks += 1;
            by_it += (int)event->value == SIM_BY_TRAM ? 1 : 0;
        } else if (event->type == SIM_EVENT_SAVED && event->car == 0) {
            saved += 1;
        }
    }
}

static void start(int kind, uint32_t seed, int bots) {
    uint8_t b = (uint8_t)bots;
    sim_start(&(sim_setup){.arena = ARENA_NEON_MILE,
                           .cars = {(uint8_t)kind, CAR_ZEST, CAR_REPO, CAR_COMET},
                           .bots = {0, b, b, b},
                           .seed = seed,
                           .length = LENGTH,
                           .boss = SIM_BOSS_RUNAWAY});
    for (int i = 0; i < 8; ++i) {
        news[i] = 0;
    }
    wrecks = by_it = saved = 0;
    fastest = highest = 0.0f;
    for (uint32_t t = 0; t <= COUNTDOWN; ++t) {
        step((sim_input){0});
    }
}

// It stands on the rails and looks east; car 0 stands `far` in front of it.
static void face_it(float far) {
    sim_boss *boss = &match()->boss;
    boss->at = (b3Vec3){-60.0f, 0.0f, 0.0f};
    boss->way = 0.5f * B3_PI;
    boss_turn_to(boss, SIM_BOSS_LOOKS, 0);
    car_place(car(0), (b3Vec3){-60.0f + far, 0.02f, 0.0f}, arena_yaw(0.0f));
}

static void test_a_charge(void) {
    start(CAR_MARLIN, 3, 0);
    for (int i = 1; i < SIM_CARS; ++i) {
        car_place(car(i), (b3Vec3){70.0f, 0.02f, -10.0f * (float)i}, arena_yaw(0.0f));
    }
    CHECK(!tram_look(match(), &(tram_now){0})); // no other one while this one is loose
    // Whoever stays is thrown and hurt, and the third charge is the end of them.
    float health = car(0)->health;
    for (int hit = 1; hit <= 3; ++hit) {
        CHECK(wrecks == 0);
        car(0)->shield = 0;
        face_it(24.0f);
        for (int t = 0; t < 200 && wrecks == 0 && car(0)->health == health; ++t) {
            step((sim_input){0});
        }
        CHECK(car(0)->health < health && news[SIM_BOSS_WARNS] == hit);
        health = car(0)->health;
    }
    CHECK(wrecks == 1 && by_it == 1);
    CHECK(match()->boss.hit == 0); // there was no wall
    CHECK(car(0)->score == -50);
    // With a shield: thrown aside, and saved once.
    while (car(0)->wrecked > 0) {
        step((sim_input){0});
    }
    car(0)->shield = 400;
    face_it(24.0f);
    for (int t = 0; t < 200; ++t) {
        step((sim_input){0});
    }
    CHECK(wrecks == 1 && saved == 1 && fastest < 60.0f);
    // Whoever leaves in time is safe.
    car(0)->shield = 0;
    face_it(24.0f);
    for (int t = 0; t < 200; ++t) {
        b3Vec3 away;
        bool comes = boss_comes_by(match(), car(0)->position, &away);
        step((sim_input){.drive = comes ? 127 : 0, .buttons = comes ? SIM_BUTTON_TURBO : 0});
        if (match()->boss.state == SIM_BOSS_LOOKS && t > 100) {
            break;
        }
    }
    CHECK(wrecks == 1);
}

// Car `who` has `whom` in its mouth.
static void swallow(int who, int whom) {
    car(who)->meal = (int8_t)whom;
    car(whom)->inside = (int8_t)who;
    car(who)->special_left = CHEW_TICKS;
    b3Body_Disable(car(whom)->body);
}

static void test_a_mouthful(void) {
    // Whoever is swallowed isn't there for it: not hunted...
    sim_boss *boss = &match()->boss;
    start(CAR_MARLIN, 3, 0);
    for (int i = 1; i < SIM_CARS; ++i) {
        car_place(car(i), (b3Vec3){70.0f, 0.02f, -10.0f * (float)i}, arena_yaw(0.0f));
    }
    face_it(24.0f);
    swallow(1, 0);
    for (int t = 0; t < 100; ++t) {
        step((sim_input){0});
    }
    CHECK(boss->state == SIM_BOSS_LOOKS && boss->at.x == -60.0f);
    // ...not aimed at...
    float way = boss->way = 0.0f;
    boss_turn_to(boss, SIM_BOSS_AIMS, 60);
    for (int t = 0; t < 20; ++t) {
        step((sim_input){0});
    }
    CHECK(boss->state == SIM_BOSS_AIMS && boss->way == way);
    // ...and not rammed.
    start(CAR_MARLIN, 3, 0);
    for (int i = 1; i < SIM_CARS; ++i) {
        car_place(car(i), (b3Vec3){70.0f, 0.02f, -10.0f * (float)i}, arena_yaw(0.0f));
    }
    face_it(24.0f);
    for (int t = 0; t < 200 && boss->state != SIM_BOSS_CHARGES; ++t) {
        step((sim_input){0});
    }
    swallow(1, 0);
    for (int t = 0; t < 100 && boss->state == SIM_BOSS_CHARGES; ++t) {
        step((sim_input){0});
    }
    CHECK(boss->state == SIM_BOSS_RISES && boss->rammed == 0);
    CHECK(b3Length(b3Body_GetLinearVelocity(car(0)->body)) == 0.0f);

    // It rams a dustcart that chews: only the dustcart is hurt, and keeps its mouthful.
    start(CAR_MULCH, 3, 0);
    for (int i = 2; i < SIM_CARS; ++i) {
        car_place(car(i), (b3Vec3){70.0f, 0.02f, -10.0f * (float)i}, arena_yaw(0.0f));
    }
    float health[2] = {car(0)->health, car(1)->health};
    face_it(24.0f);
    for (int t = 0; t < 200 && boss->state != SIM_BOSS_CHARGES; ++t) {
        step((sim_input){0});
    }
    swallow(0, 1);
    for (int t = 0; t < CHEW_TICKS - 10 && car(0)->health == health[0]; ++t) {
        step((sim_input){0});
    }
    CHECK(car(0)->health < health[0] && car(1)->health == health[1]);
    CHECK(car(0)->meal == 1 && car(1)->inside == 0 && boss->rammed == 1);
}

// It charges at `at` from `far` away, and car 0 is gone in time.
static void charge_at(b3Vec3 at, float way, float far) {
    sim_boss *boss = &match()->boss;
    b3Vec3 out = {b3Sin(way), 0.0f, b3Cos(way)}, along = {out.z, 0.0f, -out.x};
    boss->at = b3MulAdd(at, far, out);
    boss->way = way + B3_PI;
    boss_turn_to(boss, SIM_BOSS_LOOKS, 0);
    int slams = news[SIM_BOSS_SLAMS];
    for (int t = 0; t < 400 && news[SIM_BOSS_SLAMS] == slams; ++t) {
        b3Vec3 stands =
            b3MulAdd(b3MulAdd(at, 3.0f, out), runaway_charges(boss) ? 12.0f : 0.0f, along);
        stands.y = 0.02f;
        car(0)->shield = 100;
        car_place(car(0), stands, arena_yaw(0.0f));
        step((sim_input){0});
    }
    CHECK(news[SIM_BOSS_SLAMS] == slams + 1);
    // Up to the wall, not into it.
    CHECK_NEAR(b3Dot(b3Sub(boss->at, at), out), RUNAWAY_HALF[2], 0.3f);
}

// Right where one has to stand, one charge takes a part of the health, not all of it. And
// it doesn't leave anybody between it and the wall.
static void test_one_charge_hits_once(void) {
    int most = 0, tries = 0, stuck = 0;
    for (int kind = 0; kind < CAR_KINDS; ++kind) {
        for (int target = 0; target < BOSS_LIVES; ++target) {
            for (float before = 2.6f; before < 9.0f; before += 0.8f) {
                start(kind, 3, 0);
                for (int i = 1; i < SIM_CARS; ++i) {
                    car_place(car(i), (b3Vec3){-70.0f, 0.02f, -10.0f + 5.0f * (float)i},
                              arena_yaw(0.0f));
                }
                b3Vec3 at = RUNAWAY_TARGET[target].at;
                float way = RUNAWAY_TARGET[target].way;
                b3Vec3 out = {b3Sin(way), 0.0f, b3Cos(way)};
                b3Vec3 stands = b3MulAdd(at, before, out);
                stands.y = 0.02f;
                sim_boss *boss = &match()->boss;
                boss->at = b3MulAdd(at, target == 1 ? 14.0f : 20.0f, out);
                boss->way = way + B3_PI;
                boss_turn_to(boss, SIM_BOSS_LOOKS, 0);
                car(0)->shield = 0;
                car_place(car(0), stands, arena_yaw(0.0f));
                int hits = 0;
                float health = car(0)->health;
                for (int t = 0; t < 400 && news[SIM_BOSS_SLAMS] == 0; ++t) {
                    step((sim_input){0});
                    hits += car(0)->health < health ? 1 : 0;
                    health = car(0)->health;
                }
                most = hits > most ? hits : most;
                CHECK(wrecks == 0);
                // It backs off again, and then nothing is in the way.
                for (int t = 0; t < 200; ++t) {
                    step((sim_input){0});
                }
                b3Vec3 off = b3Sub(car(0)->position, boss->at);
                stuck += b3AbsFloat(b3Dot(off, out)) < RUNAWAY_HALF[2] &&
                                 b3AbsFloat(out.z * off.x - out.x * off.z) < RUNAWAY_HALF[0] &&
                                 b3AbsFloat(off.y) < 2.0f
                             ? 1
                             : 0;
                tries += 1;
            }
        }
    }
    printf("before a wall: at most %d hits in a charge, %d of %d still under it\n", most, stuck,
           tries);
    CHECK(most == 1 && stuck == 0);
}

// After every charge it backs off, whether a wall stopped it or not.
static void test_it_backs_off(void) {
    start(CAR_MARLIN, 3, 0);
    sim_boss *boss = &match()->boss;
    charge_at((b3Vec3){-74.0f, 0.0f, 12.0f}, 0.5f * B3_PI, 20.0f);
    b3Vec3 stood = boss->at;
    for (int t = 0; t < 400 && boss->state != SIM_BOSS_LOOKS; ++t) {
        car_place(car(0), (b3Vec3){60.0f, 0.02f, 0.0f}, arena_yaw(0.0f));
        step((sim_input){0});
    }
    CHECK(boss->state == SIM_BOSS_LOOKS && b3Length(b3Sub(boss->at, stood)) > 3.0f);
}

static void test_the_targets(void) {
    start(CAR_MARLIN, 3, 0);
    sim_boss *boss = &match()->boss;
    charge_at((b3Vec3){-74.0f, 0.0f, 12.0f}, 0.5f * B3_PI, 20.0f); // just a wall
    CHECK(boss->hit == 0 && boss->state == SIM_BOSS_LIES);
    charge_at(RUNAWAY_TARGET[0].at, RUNAWAY_TARGET[0].way, 20.0f);
    charge_at(RUNAWAY_TARGET[0].at, RUNAWAY_TARGET[0].way, 20.0f); // twice counts once
    CHECK(boss->hit == 1 && car(0)->score == 100);
    charge_at(RUNAWAY_TARGET[2].at, RUNAWAY_TARGET[2].way, 20.0f);
    CHECK(boss->hit == 5 && boss->state == SIM_BOSS_LIES);
    int left = (int)(match()->clock / SIM_HZ);
    charge_at(RUNAWAY_TARGET[1].at, RUNAWAY_TARGET[1].way, 14.0f);
    CHECK(boss->state == SIM_BOSS_BEATEN && news[SIM_BOSS_FALLS] == 1);
    CHECK(car(0)->score > 1300 + 10 * (left - 6));
    for (uint32_t t = 0; t < BOSS_ENDS; ++t) {
        step((sim_input){0});
    }
    CHECK(match()->phase == SIM_PHASE_OVER);
}

// Whoever knows how waits in front of a target, and leaves when it comes.
static sim_input knows(void) {
    const sim_boss *boss = &match()->boss;
    b3Vec3 at = car(0)->position, away;
    static int i = 0;
    if (((boss->hit >> i) & 1) != 0 || car(0)->wrecked > 0) { // on to the nearest
        float nearest = 1e9f;
        for (int t = 0; t < BOSS_LIVES; ++t) {
            float far = b3Distance(at, RUNAWAY_TARGET[t].at);
            if (((boss->hit >> t) & 1) == 0 && far < nearest) {
                nearest = far;
                i = t;
            }
        }
    }
    const runaway_target *target = &RUNAWAY_TARGET[i];
    b3Vec3 out = {b3Sin(target->way), 0.0f, b3Cos(target->way)}, along = {out.z, 0.0f, -out.x};
    float beside = b3Dot(b3Sub(at, target->at), along);
    b3Vec3 stands = b3MulAdd(target->at, 3.6f, out);
    if (runaway_comes_by(match(), at, &away)) {
        if (b3Distance(at, stands) > 9.0f) { // on the way: out of its lane, and on
            b3Vec3 v = b3Normalize(car(0)->velocity);
            bool crosses = car(0)->speed > 8.0f && b3AbsFloat(b3Dot(v, away)) > 0.5f;
            sim_input input = drive_to(crosses ? stands : b3MulAdd(at, 12.0f, away), false);
            input.buttons = SIM_BUTTON_TURBO;
            return input;
        }
        // Along the wall, the way the car looks.
        b3Vec3 looks = b3RotateVector(car(0)->rotation, b3Vec3_axisZ);
        float side = b3Dot(looks, along) < 0.0f ? -1.0f : 1.0f;
        sim_input input = drive_to(b3MulAdd(b3MulAdd(at, 14.0f * side, along), 1.5f, out), false);
        input.buttons = SIM_BUTTON_TURBO;
        input.drive = 127;
        return input;
    }
    // To and fro in front of it, so that the car stands along the wall.
    static float side = 1.0f;
    side = beside > 1.8f ? -1.0f : beside < -1.8f ? 1.0f : side;
    if (b3AbsFloat(beside) < 6.0f && b3Distance(at, stands) < 7.0f) {
        b3Vec3 looks = b3RotateVector(car(0)->rotation, b3Vec3_axisZ);
        bool across = b3AbsFloat(b3Dot(looks, along)) < 0.8f;
        if (!across) {
            float goes = b3Dot(looks, along) * side > 0.0f ? 1.0f : -1.0f;
            float want = 3.0f * goes;
            return (sim_input){
                .drive =
                    (int8_t)(127.0f * b3ClampFloat(0.4f * (want - car(0)->speed), -1.0f, 1.0f))};
        }
        return drive_to(b3MulAdd(stands, 5.0f * side, along), false);
    }
    return drive_to(stands, true);
}

static void play(const char *who, bool clever, int *won, int *all, float *mean) {
    int each[BOSS_LIVES] = {0}, hurts = 0, wrecked = 0, bad = 0, warned = 0;
    float took = 0.0f, wild = 0.0f, high = 0.0f;
    *won = *all = 0;
    for (int kind = 0; kind < CAR_KINDS; ++kind) {
        for (uint32_t seed = 1; seed <= 6; ++seed) {
            int next = 0;
            start(kind, seed, 1);
            uint32_t ticks = 0;
            for (; match()->phase == SIM_PHASE_PLAY && match()->boss.state != SIM_BOSS_BEATEN;
                 ++ticks) {
                step(clever ? knows() : knows_nothing(&next));
            }
            bool beaten = match()->boss.state == SIM_BOSS_BEATEN;
            *all += 1;
            *won += beaten ? 1 : 0;
            took += beaten ? (float)ticks * SIM_DT : 0.0f;
            hurts += boss_hurts(&match()->boss);
            warned += news[SIM_BOSS_WARNS];
            wrecked += wrecks;
            for (int t = 0; t < BOSS_LIVES; ++t) {
                each[t] += (match()->boss.hit >> t) & 1;
            }
            bad += by_it;
            wild = b3MaxFloat(wild, fastest);
            high = b3MaxFloat(high, highest);
        }
    }
    printf("each target: %d %d %d\n", each[0], each[1], each[2]);
    *mean = took / (float)(*won > 0 ? *won : 1);
    printf("%s: beaten %d of %d after %.0f s; %.1f charges and %.1f targets a match, %.1f wrecks, "
           "%.1f of them by it; fastest car %.0f m/s; it got %.1f m high\n",
           who, *won, *all, *mean, (float)warned / (float)*all, (float)hurts / (float)*all,
           (float)wrecked / (float)*all, (float)bad / (float)*all, wild, high);
}

static void test_who_beats_it(void) {
    int won, all;
    float mean;
    play("knows how", true, &won, &all, &mean);
    // This driver is a simple one, and is hit on its way from sign to sign: it wins about
    // 60 of 100: most often in Repo and Mulch, least in Stretch. It has to be more than half.
    CHECK(won > all / 2 && mean < 90.0f);
    play("knows nothing", false, &won, &all, &mean);
    CHECK(won <= all / 4);
}

int main(void) {
    test_a_charge();
    test_a_mouthful();
    test_one_charge_hits_once();
    test_it_backs_off();
    test_the_targets();
    test_who_beats_it();
    return check_report();
}
