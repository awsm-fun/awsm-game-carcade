// test_crane.c — the crane of the Drydock: it warns, it takes what stands on its mark
// where it said it would, and it is fair about who gets the points.

#include <stdio.h>
#include <string.h>

#include "runtime/check.h"
#include "sim/cars.h"
#include "sim/crane.h"
#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/sim.h"
#include "sim/special.h"
#include "sim/tuning.h"

static sim_input in[SIM_CARS];
static sim_events events;
static int seen[SIM_EVENT_TYPES];
static sim_event last[SIM_EVENT_TYPES];

static sim_match *match(void) {
    return (sim_match *)(uintptr_t)sim_get();
}

static sim_car *car(int i) {
    return &match()->cars[i];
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

static const float *mark_of(int turn) {
    const arena_crane *crane = &arena_get_spec(ARENA_DRYDOCK)->crane;
    return crane->marks[turn % crane->mark_count];
}

static const float *drop_of(int turn) {
    const arena_crane *crane = &arena_get_spec(ARENA_DRYDOCK)->crane;
    return crane->drops[turn % crane->drop_count];
}

// Nothing but the dock's floor is under it.
static bool over_the_dock(int turn) {
    const float *to = drop_of(turn);
    float fraction;
    b3Vec3 normal;
    return !sim_look((b3Vec3){to[0], to[1] + 1.0f, to[2]}, (b3Vec3){0.0f, -6.0f, 0.0f}, &fraction,
                     &normal);
}

static int a_turn_over(bool dock) {
    int turn = 0;
    while (over_the_dock(turn) != dock) {
        turn += 1;
    }
    return turn;
}

// The crane's turn number `turn`, a moment before it grabs. The cars are out of the way.
static void begin(int turn, int kind, uint8_t skill) {
    sim_setup setup = {.arena = ARENA_DRYDOCK, .seed = 3};
    memset(setup.cars, kind, sizeof setup.cars);
    memset(setup.bots, skill, sizeof setup.bots);
    sim_start(&setup);
    memset(in, 0, sizeof in);
    match()->phase = SIM_PHASE_PLAY; // points count
    match()->clock = 100000;
    match()->tick = (uint32_t)turn * CRANE_EVERY + 400;
    match()->crane_mark = (uint8_t)(turn % arena_get_spec(ARENA_DRYDOCK)->crane.mark_count);
    run(1);
    memset(seen, 0, sizeof seen);
}

static void put_on_mark(int turn, int i, float x, float z, float yaw) {
    const float *mark = mark_of(turn);
    car_place(car(i), (b3Vec3){mark[0] + x, mark[1] + 0.05f, mark[2] + z}, arena_yaw(yaw));
}

static void test_it_warns(void) {
    sim_start(&(sim_setup){.arena = ARENA_DRYDOCK, .seed = 3});
    memset(seen, 0, sizeof seen);
    int before = -1;
    for (int turn = 0; turn < 5; ++turn) {
        while (seen[SIM_EVENT_CRANE] == turn) {
            run(1);
        }
        const sim_event *said = &last[SIM_EVENT_CRANE];
        const float *mark = mark_of(match()->crane_mark);
        CHECK(said->value > 3.9f);
        CHECK(said->where.x == mark[0] && said->where.z == mark[2]);
        CHECK(match()->crane_mark != before); // never the same twice
        before = match()->crane_mark;
        // Then it comes down there, when it said, and not before.
        int wait = (int)(said->value * (float)SIM_HZ + 0.5f);
        while (seen[SIM_EVENT_GRAB] == turn) {
            run(1);
            wait -= 1;
        }
        CHECK(wait == 0);
        b3Vec3 magnet = b3ToVec3(b3Body_GetPosition(match()->magnet));
        CHECK_NEAR(magnet.x, said->where.x, 0.05);
        CHECK_NEAR(magnet.z, said->where.z, 0.05);
        crane_now now;
        CHECK(crane_look(match(), &now) && now.carries && !now.warns);
    }
    sim_start(&(sim_setup){.arena = ARENA_BOARDWALK, .seed = 3});
    crane_now now;
    CHECK(!crane_look(match(), &now));
}

// Also while it chooses its first mark: it has weight, and one sees it from the start.
static void test_it_never_jumps(void) {
    for (uint32_t seed = 1; seed < 7; ++seed) {
        sim_start(&(sim_setup){.arena = ARENA_DRYDOCK, .seed = seed, .bots = {2, 2, 2, 2}});
        memset(in, 0, sizeof in);
        crane_now now;
        CHECK(crane_look(match(), &now));
        float most = 0.0f;
        for (uint32_t t = 0; t < 3 * CRANE_EVERY; ++t) {
            b3Vec3 before = now.magnet;
            run(1);
            CHECK(crane_look(match(), &now));
            most = b3MaxFloat(most, b3Distance(before, now.magnet));
        }
        CHECK(most > 0.1f && most < 1.0f);
    }
}

// Every pair of a mark and a drop, every car, from the middle and a corner of the mark,
// and in low gravity.
static void test_every_ride_ends_where_it_should(void) {
    const arena_crane *crane = &arena_get_spec(ARENA_DRYDOCK)->crane;
    int rides = 0, docks = 0;
    float worst = 0.0f, fastest = 0.0f;
    for (int turn = 0; turn < crane->mark_count * crane->drop_count; ++turn) {
        for (int kind = 0; kind < CAR_KINDS; ++kind) {
            for (int way = 0; way < 3; ++way) {
                begin(turn, kind, 0);
                bool dock = over_the_dock(turn);
                float aside = way == 1 ? 0.6f * CRANE_WIDE : 0.0f;
                put_on_mark(turn, 0, aside, turn % 2 == 0 ? aside : -aside, (float)turn);
                if (way == 2) {
                    b3World_SetGravity(match()->world, (b3Vec3){0.0f, -0.28f * SIM_GRAVITY, 0.0f});
                }
                const float *to = drop_of(turn);
                bool torn = false;
                float swings = 0.0f; // sideways, when it opens
                for (int t = 0; t < 780 && seen[SIM_EVENT_WRECK] == 0; ++t) {
                    run(1);
                    crane_now now;
                    crane_look(match(), &now);
                    torn = torn || (now.carries && !crane_holds(match(), 0));
                    if (now.carries) {
                        b3Vec3 v = car(0)->velocity;
                        swings = sqrtf(v.x * v.x + v.z * v.z);
                    }
                    // On its wheels, and not on a barrel that falls with it.
                    if (seen[SIM_EVENT_DROP] == 1 && car(0)->grounded >= 2 &&
                        car(0)->position.y < to[1] + 1.0f) {
                        break;
                    }
                }
                b3Vec3 at = car(0)->position;
                float miss = b3Length((b3Vec3){at.x - to[0], 0.0f, at.z - to[2]});
                bool good = !torn && seen[SIM_EVENT_GRAB] == 1 && seen[SIM_EVENT_DROP] == 1 &&
                            (seen[SIM_EVENT_WRECK] == 1) == dock;
                good = good && (dock || (miss < 4.0f && b3AbsFloat(at.y - to[1]) < 1.0f));
                if (!good) {
                    printf("turn %d, %s, way %d: torn %d, wrecked %d, %.1f m off at height %.1f\n",
                           turn, car_get_spec(kind)->name, way, torn, seen[SIM_EVENT_WRECK],
                           (double)miss, (double)at.y);
                }
                CHECK(good);
                fastest = b3MaxFloat(fastest, swings);
                worst = dock ? worst : b3MaxFloat(worst, miss);
                rides += 1;
                docks += dock;
            }
        }
    }
    printf("%d rides, %d of them into the dock; the others came down %.1f m off at most, let go "
           "at %.1f m/s sideways at most\n",
           rides, docks, (double)worst, (double)fastest);
    CHECK(fastest < 2.5f); // it hangs nearly still by then, in low gravity too
    CHECK(docks > 0 && docks < rides / 2);
}

// It goes where the most cars are, to the leader before others, and somewhere else each time.
static void test_it_goes_where_the_cars_are(void) {
    int marks = arena_get_spec(ARENA_DRYDOCK)->crane.mark_count;
    for (int from = 0; from < marks; ++from) {
        for (int to = 0; to < marks; ++to) {
            begin(from, CAR_MARLIN, 0);
            for (int i = 0; i < SIM_CARS; ++i) { // two here, two there
                put_on_mark(i < 2 ? to : from, i, i % 2 == 0 ? -1.5f : 1.5f, 6.0f, 0.0f);
            }
            car(0)->score = 100;
            match()->tick = CRANE_EVERY + (uint32_t)CRANE_CHOOSES - 1;
            CHECK(match()->crane_mark == from);
            run(1);
            CHECK((match()->crane_mark == to) == (from != to));
            CHECK(match()->crane_mark != from);
        }
    }
    // Two alone against the leader and one more: the leader draws it.
    begin(3, CAR_MARLIN, 0);
    for (int i = 0; i < SIM_CARS; ++i) {
        put_on_mark(i < 2 ? 0 : 7, i, i % 2 == 0 ? -1.5f : 1.5f, 0.0f, 0.0f);
    }
    for (int leader = 0; leader < SIM_CARS; leader += 2) {
        for (int i = 0; i < SIM_CARS; ++i) {
            car(i)->score = i == leader ? 100 : 0;
        }
        match()->crane_mark = 3;
        match()->tick = CRANE_EVERY + (uint32_t)CRANE_CHOOSES - 1;
        run(1);
        CHECK(match()->crane_mark == (leader == 0 ? 0 : 7));
    }
}

static void test_only_on_the_mark(void) {
    begin(0, CAR_MARLIN, 0);
    put_on_mark(0, 0, CRANE_WIDE + 1.5f, 0.0f, 0.0f);
    put_on_mark(0, 1, 0.0f, 0.0f, 0.0f);
    car(1)->wrecked = WRECKED; // a wreck stays where it is
    run(120);
    CHECK(!crane_holds(match(), 0) && !crane_holds(match(), 1));
    CHECK(seen[SIM_EVENT_GRAB] == 1 && last[SIM_EVENT_GRAB].car == -1);
}

static void test_one_can_fight_up_there(void) {
    begin(0, CAR_MARLIN, 0);
    put_on_mark(0, 0, 0.0f, 0.0f, 0.0f);
    run(260);
    CHECK(crane_holds(match(), 0) && car(0)->position.y > 8.0f);
    // It turns where it steers,
    in[0].steer = 127;
    b3Vec3 before = b3RotateVector(car(0)->rotation, b3Vec3_axisZ);
    run(30);
    CHECK(b3Dot(before, b3RotateVector(car(0)->rotation, b3Vec3_axisZ)) < 0.95f);
    in[0].steer = 0;
    // shoots,
    in[0].buttons = SIM_BUTTON_FIRE;
    run(20);
    CHECK(seen[SIM_EVENT_SHOT] > 0);
    in[0].buttons = 0;
    // can't get off,
    in[0].buttons = SIM_BUTTON_HOP;
    run(2);
    in[0].buttons = 0;
    CHECK(crane_holds(match(), 0));
    // and is hurt and wrecked like on the ground. Then it falls off.
    car(0)->shield = 0;
    fight_hurt(match(), 0, 1, 10.0f, SIM_BY_ROCKET, nullptr);
    CHECK(car(0)->health < car_get_spec(CAR_MARLIN)->health && crane_holds(match(), 0));
    fight_hurt(match(), 0, 1, 500.0f, SIM_BY_ROCKET, nullptr);
    CHECK(car(0)->wrecked > 0 && !crane_holds(match(), 0));
}

// Turns the time on until it has been in the dock.
static void ride(void) {
    for (int t = 0; t < 780 && seen[SIM_EVENT_WRECK] == 0; ++t) {
        run(1);
    }
}

static void test_who_gets_the_points(void) {
    int dock = a_turn_over(true), ground = a_turn_over(false);
    // Nobody: an own goal.
    begin(dock, CAR_MARLIN, 0);
    put_on_mark(dock, 0, 0.0f, 0.0f, 0.0f);
    ride();
    CHECK(seen[SIM_EVENT_WRECK] == 1 && last[SIM_EVENT_WRECK].other == -1);
    CHECK((int)last[SIM_EVENT_WRECK].value == SIM_BY_FALL && car(0)->score < 0);
    CHECK(seen[SIM_EVENT_EXPLODE] == 1); // the dock is dry

    // Whoever pushed it there, however long the ride is. A push, not a hit that hurts.
    begin(dock, CAR_MARLIN, 0);
    put_on_mark(dock, 0, 0.0f, 0.0f, 0.0f);
    put_on_mark(dock, 1, 0.0f, -CRANE_WIDE - 2.0f, 0.0f);
    b3Body_SetLinearVelocity(car(1)->body, (b3Vec3){0.0f, 0.0f, 4.0f});
    in[1].drive = 60;
    for (int t = 0; t < 60 && car(0)->last_by < 0; ++t) {
        run(1);
    }
    in[1].drive = -127;
    CHECK(car(0)->last_by == 1 && car(0)->health == car_get_spec(CAR_MARLIN)->health);
    ride();
    CHECK(seen[SIM_EVENT_WRECK] == 1 && last[SIM_EVENT_WRECK].car == 0);
    CHECK(last[SIM_EVENT_WRECK].other == 1 && car(1)->score > 0);

    // Two that hang there together didn't put each other there.
    begin(dock, CAR_MARLIN, 0);
    put_on_mark(dock, 0, -1.3f, 0.0f, 0.0f);
    put_on_mark(dock, 1, 1.3f, 0.0f, 0.0f);
    car(0)->last_by = 1;
    car(1)->last_by = 0;
    car(0)->last_tick = car(1)->last_tick = match()->tick;
    run(200);
    memset(seen, 0, sizeof seen);
    for (int t = 0; t < 40; ++t) { // not even when they swing into each other up there
        b3Vec3 way = b3Normalize(b3Sub(car(1)->position, car(0)->position));
        for (int i = 0; i < 2; ++i) {
            b3BodyId body = car(i)->body;
            b3Vec3 push = b3MulSV(i == 0 ? 1.0f : -1.0f, way);
            b3Body_SetLinearVelocity(body, b3Add(b3Body_GetLinearVelocity(body), push));
        }
        run(1);
    }
    CHECK(seen[SIM_EVENT_HIT] > 0 && crane_holds(match(), 0) && crane_holds(match(), 1));
    ride();
    run(60);
    CHECK(seen[SIM_EVENT_WRECK] == 2);
    CHECK(car(0)->score < 0 && car(1)->score < 0);

    // Set down on the ground it costs nothing, whoever it was.
    begin(ground, CAR_MARLIN, 0);
    put_on_mark(ground, 0, 0.0f, 0.0f, 0.0f);
    car(0)->last_by = 1;
    car(0)->last_tick = match()->tick;
    run(780);
    CHECK(seen[SIM_EVENT_DROP] == 1 && seen[SIM_EVENT_WRECK] == 0);
    CHECK(car(0)->health == car_get_spec(CAR_MARLIN)->health);
}

// Rides up with a rope or a ball, and says how fast anybody got.
static float ride_calmly(int ticks) {
    float fastest = 0.0f;
    for (int t = 0; t < ticks; ++t) {
        run(1);
        for (int i = 0; i < 2; ++i) {
            fastest = b3MaxFloat(fastest, b3Length(b3Body_GetLinearVelocity(car(i)->body)));
        }
    }
    return fastest;
}

// Tied to someone on the ground, whoever threw the harpoon: that one comes along, and
// where they fall is the work of whoever threw it.
static void test_a_rope_comes_along(void) {
    float lowest = 100.0f, fastest = 0.0f;
    for (int turn = 0; turn < 28; ++turn) {
        for (int thrower = 0; thrower < 2; ++thrower) {
            begin(turn, CAR_MARLIN, 0);
            put_on_mark(turn, 0, 0.0f, 0.0f, 0.0f);
            put_on_mark(turn, 1, turn % 2 == 0 ? 7.0f : -7.0f, 0.0f, 0.0f);
            run(85);
            CHECK(crane_holds(match(), 0) && !crane_holds(match(), 1));
            car(0)->shield = 0; // from what lies on the mark
            special_hook(match(), thrower, 1 - thrower, car(1 - thrower)->position, nullptr);
            CHECK(car(thrower)->hooked == 1 - thrower);
            float highest = car(1)->position.y;
            for (int t = 0; t < 150; ++t) {
                fastest = b3MaxFloat(fastest, ride_calmly(1));
                highest = b3MaxFloat(highest, car(1)->position.y);
            }
            CHECK(crane_holds(match(), 0) && car(thrower)->hooked == 1 - thrower);
            CHECK(car(1 - thrower)->last_by == thrower);
            lowest = b3MinFloat(lowest, highest - mark_of(turn)[1]);
        }
    }
    printf("on a rope: lifted %.1f m at least, %.0f m/s at most\n", (double)lowest,
           (double)fastest);
    CHECK(lowest > 3.0f && fastest < 50.0f);
}

// Its ball hangs below it, and swings.
static void test_a_ball_comes_along(void) {
    float furthest = 0.0f, fastest = 0.0f;
    for (int turn = 0; turn < 28; ++turn) {
        begin(turn, CAR_REPO, 0);
        put_on_mark(turn, 0, 0.0f, 0.0f, 0.0f);
        run(85);
        car(0)->special = 1.0f;
        in[0].buttons = SIM_BUTTON_SPECIAL;
        run(1);
        in[0].buttons = 0;
        CHECK(B3_IS_NON_NULL(car(0)->ball));
        float below = 0.0f;
        for (int t = 0; t < 250; ++t) {
            fastest = b3MaxFloat(fastest, ride_calmly(1));
            b3Vec3 ball = b3ToVec3(b3Body_GetPosition(car(0)->ball));
            below = b3MaxFloat(below, car(0)->position.y - ball.y);
            furthest = b3MaxFloat(furthest, b3Distance(ball, car(0)->position));
        }
        CHECK(crane_holds(match(), 0) && below > 2.0f);
    }
    printf("a ball: %.1f m away at most, the car %.0f m/s\n", (double)furthest, (double)fastest);
    CHECK(furthest < BALL_CHAIN + 3.5f && fastest < 50.0f);
}

// A remote that sticks to it rides along, and goes off up there.
static void test_a_remote_rides_along(void) {
    begin(0, CAR_MARLIN, 0);
    put_on_mark(0, 0, 0.0f, 0.0f, 0.0f);
    put_on_mark(0, 1, 16.0f, 0.0f, -0.5f * B3_PI);
    car(1)->weapon = SIM_WEAPON_REMOTE;
    car(1)->ammo[SIM_WEAPON_REMOTE] = 1;
    in[1].buttons = SIM_BUTTON_WEAPON;
    run(1);
    in[1].buttons = 0;
    run(240);
    CHECK(seen[SIM_EVENT_STICK] == 1 && last[SIM_EVENT_STICK].other == 0);
    CHECK(crane_holds(match(), 0) && car(0)->position.y > 8.0f);
    float health = car(0)->health;
    in[1].buttons = SIM_BUTTON_WEAPON;
    run(1);
    in[1].buttons = 0;
    CHECK(seen[SIM_EVENT_EXPLODE] == 1 && last[SIM_EVENT_EXPLODE].where.y > 8.0f);
    CHECK(car(0)->health < health - 20.0f && car(0)->last_by == 1);
}

// Something solid is in the way: it lets go rather than pull a car through it.
static void test_it_does_not_pull_through_things(void) {
    begin(0, CAR_REPO, 0);
    put_on_mark(0, 0, 0.0f, 0.0f, 0.0f);
    run(100);
    CHECK(crane_holds(match(), 0));
    for (int t = 0; t < 120 && crane_holds(match(), 0); ++t) {
        b3Body_SetLinearVelocity(car(0)->body, (b3Vec3){0.0f, -30.0f, 0.0f});
        b3Body_SetTransform(car(0)->body, b3ToPos((b3Vec3){-10.0f, 0.1f, -4.0f}), b3Quat_identity);
        run(1);
    }
    CHECK(!crane_holds(match(), 0) && seen[SIM_EVENT_DROP] == 1);
}

// Back to before the grab, from after a wreck in the air: the same as without.
static void test_it_rewinds(void) {
    static uint8_t save[2 << 20];
    int turn = a_turn_over(false);
    begin(turn, CAR_COMET, 0);
    put_on_mark(turn, 0, 0.5f, 0.5f, 1.0f);
    size_t size = sim_save(save, sizeof save);
    CHECK(size > 0);
    run(500);
    uint64_t straight = sim_hash();
    CHECK(seen[SIM_EVENT_GRAB] == 1);
    for (int guess = 100; guess < 500; guess += 90) {
        sim_restore(save);
        run(guess);
        fight_hurt(match(), 0, 1, 500.0f, SIM_BY_ROCKET, nullptr);
        run(20);
        sim_restore(save);
        CHECK(!crane_holds(match(), 0));
        run(500);
        CHECK(sim_hash() == straight);
    }
}

// Who is between a dustcart's teeth isn't there to be taken, but goes along with it. And
// a dustcart doesn't eat what hangs on the crane.
static void test_not_the_one_inside(void) {
    int turn = a_turn_over(false);
    begin(turn, CAR_MULCH, 0);
    match()->tick += 40; // it chews for longer than the crane still needs
    put_on_mark(turn, 0, 0.0f, -3.0f, 0.0f);
    put_on_mark(turn, 1, 0.0f, 2.9f, 0.0f);
    car(0)->special = 1.0f;
    in[0].buttons = SIM_BUTTON_SPECIAL;
    run(1); // the mouth opens
    in[0].buttons = 0;
    run(1); // and bites
    CHECK(seen[SIM_EVENT_SWALLOW] == 1 && car(1)->inside == 0);
    float ground = car(0)->position.y, highest = 0.0f;
    while (seen[SIM_EVENT_GRAB] == 0) {
        run(1);
    }
    CHECK(crane_holds(match(), 0) && !crane_holds(match(), 1) && car(1)->inside == 0);
    while (car(1)->inside == 0) {
        highest = b3MaxFloat(highest, car(1)->position.y - ground);
        run(1);
    }
    CHECK(seen[SIM_EVENT_GRAB] == 1 && highest > 1.0f);

    begin(turn, CAR_MULCH, 0);
    put_on_mark(turn, 1, 0.0f, 0.0f, 0.0f);
    while (seen[SIM_EVENT_GRAB] == 0) {
        run(1);
    }
    b3Vec3 at = car(1)->position;
    car_place(car(0), (b3Vec3){at.x, at.y, at.z - 4.8f}, arena_yaw(0.0f));
    car(0)->special = 1.0f;
    in[0].buttons = SIM_BUTTON_SPECIAL;
    run(1);
    in[0].buttons = 0;
    run(20);
    CHECK(seen[SIM_EVENT_SWALLOW] == 0 && crane_holds(match(), 1));
}

// Whether a car fits where it is: not in a crate, nor in a wall.
static bool fits(int i) {
    const car_spec *spec = car_get_spec(car(i)->kind);
    b3Vec3 at = b3Add(car(i)->position, (b3Vec3){0.0f, 0.8f, 0.0f});
    for (int p = 0; p < match()->prop_count; ++p) {
        b3Vec3 prop = b3ToVec3(b3Body_GetPosition(match()->props[p].body));
        b3Vec3 off = b3InvRotateVector(car(i)->rotation, b3Sub(prop, at));
        if (b3AbsFloat(off.x) < spec->half_width + 0.8f && b3AbsFloat(off.y) < 2.0f &&
            b3AbsFloat(off.z) < spec->half_length + 0.8f) {
            return false;
        }
    }
    for (int c = 0; c < 4; ++c) {
        b3Vec3 corner = {c & 1 ? spec->half_width : -spec->half_width, 0.0f,
                         c & 2 ? spec->half_length : -spec->half_length};
        float fraction;
        b3Vec3 normal;
        if (sim_look(at, b3RotateVector(car(i)->rotation, corner), &fraction, &normal)) {
            return false;
        }
    }
    return true;
}

// Wherever they stand on it, whatever is beside it, standing or driving across. The better
// they are, the sooner they leave.
static void test_bots_leave_a_lit_mark(void) {
    enum { STARTS = 128 };
    int caught[4] = {0}, stayed[4] = {0};
    for (uint8_t skill = 1; skill <= 3; ++skill) {
        for (int i = 0, tries = 0; i < STARTS; ++tries) {
            begin(i, i % CAR_KINDS, skill);
            match()->tick = (uint32_t)i * CRANE_EVERY + 300; // three seconds before
            put_on_mark(i, 0, 0.5f * (float)(tries * 5 % 13 - 6),
                        0.5f * (float)(tries * 8 % 13 - 6), 0.7f * (float)tries);
            if (!fits(0)) {
                continue;
            }
            b3Vec3 ahead = b3RotateVector(car(0)->rotation, b3Vec3_axisZ);
            b3Body_SetLinearVelocity(car(0)->body, b3MulSV(i / 4 % 2 == 0 ? 0.0f : 8.0f, ahead));
            crane_now now;
            while (crane_look(match(), &now) && now.until > 0.0f) {
                stayed[skill] += crane_reaches(&now, car(0)->position);
                run(1);
            }
            run(2);
            caught[skill] += crane_holds(match(), 0);
            i += 1;
        }
        printf("skill %d: the crane caught %d of %d bots that were on its mark; they left after "
               "%.2f s\n",
               skill, caught[skill], STARTS, (double)stayed[skill] / (double)(STARTS * SIM_HZ));
    }
    // Of ten times as many it caught 7%, and 17% when they don't mind it: 27 and 65 here.
    CHECK(caught[1] + caught[2] + caught[3] < 45);
    CHECK(caught[3] < caught[1] && stayed[3] < stayed[1]);
}

int main(void) {
    test_it_warns();
    test_it_never_jumps();
    test_it_goes_where_the_cars_are();
    test_every_ride_ends_where_it_should();
    test_only_on_the_mark();
    test_one_can_fight_up_there();
    test_who_gets_the_points();
    test_a_rope_comes_along();
    test_a_ball_comes_along();
    test_a_remote_rides_along();
    test_it_does_not_pull_through_things();
    test_it_rewinds();
    test_not_the_one_inside();
    test_bots_leave_a_lit_mark();
    return check_report();
}
