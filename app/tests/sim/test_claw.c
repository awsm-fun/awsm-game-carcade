// test_claw.c — the Boardwalk's boss: that it can be beaten by whoever knows how, and
// what it does to whoever doesn't.

#include <stdio.h>

#include "runtime/check.h"
#include "sim/arena.h"
#include "sim/cars.h"
#include "sim/claw.h"
#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/nav.h"
#include "sim/sim.h"
#include "sim/tuning.h"

static constexpr uint32_t LENGTH = 120 * SIM_HZ;

static int news[8], wrecks, pressed_at[CLAW_BUTTONS];
static int longest_held, held;

static sim_match *match(void) {
    return (sim_match *)(uintptr_t)sim_get();
}

static sim_car *car(int i) {
    return &match()->cars[i];
}

static void step(sim_input mine) {
    sim_events events;
    sim_step((sim_input[SIM_CARS]){mine}, &events);
    held = match()->boss.holds >= 0 ? held + 1 : 0;
    longest_held = held > longest_held ? held : longest_held;
    for (int i = 0; i < events.count; ++i) {
        const sim_event *event = &events.list[i];
        if (event->type == SIM_EVENT_BOSS) {
            news[event->other] += 1;
            if (event->other == SIM_BOSS_HURT) {
                pressed_at[(int)event->value - 1] = (int)match()->tick;
            }
        } else if (event->type == SIM_EVENT_WRECK && event->car == 0) {
            wrecks += 1;
        }
    }
}

static void start(int kind, uint32_t seed, int bots) {
    uint8_t b = (uint8_t)bots;
    sim_start(&(sim_setup){.arena = ARENA_BOARDWALK,
                           .cars = {(uint8_t)kind, CAR_ZEST, CAR_REPO, CAR_COMET},
                           .bots = {0, b, b, b},
                           .seed = seed,
                           .length = LENGTH,
                           .boss = SIM_BOSS_CLAW});
    for (int i = 0; i < 8; ++i) {
        news[i] = 0;
    }
    wrecks = longest_held = held = 0;
    for (uint32_t t = 0; t <= COUNTDOWN; ++t) {
        step((sim_input){0});
    }
}

// Drives to `to` by the bots' map, and stops there if told to. Backs out when stuck.
static sim_input drive_to(b3Vec3 to, bool stops) {
    static int stuck, back;
    const sim_car *me = car(0);
    b3Vec3 next = to;
    if (!nav_straight(me->position, to)) {
        int here = nav_find(me->position), there = nav_find(to);
        if (here < 0 || !nav_next(me->position, here, there, &next)) {
            next = to;
        }
    }
    b3Vec3 way = b3Sub(next, me->position);
    way.y = 0.0f;
    float far = b3Length(b3Sub(to, me->position));
    b3Vec3 local = b3InvRotateVector(me->rotation, way);
    float turn = b3Atan2(-local.x, local.z);
    bool there = stops && far < 1.2f;
    stuck = !there && b3AbsFloat(me->speed) < 1.0f ? stuck + 1 : 0;
    if (stuck > 40) {
        stuck = 0;
        back = 45;
    }
    float want = stops ? b3MinFloat(1.1f * far, 20.0f) : 20.0f;
    float drive = b3ClampFloat(0.3f * (want - me->speed), -1.0f, 1.0f);
    if (there) {
        drive = b3ClampFloat(-0.5f * me->speed, -1.0f, 1.0f);
    }
    float steer = b3ClampFloat(2.0f * turn, -1.0f, 1.0f);
    if (back > 0) {
        back -= 1;
        drive = -1.0f;
        steer = -steer;
    }
    return (sim_input){.steer = (int8_t)(127.0f * steer), .drive = (int8_t)(127.0f * drive)};
}

// Whoever knows how stands on a button, and leaves when the ring turns red.
static sim_input knows(void) {
    const sim_boss *boss = &match()->boss;
    static const b3Vec3 AWAY[CLAW_BUTTONS] = {
        {0.0f, 0.0f, 13.0f}, {24.0f, 0.0f, -22.0f}, {-14.0f, 0.0f, 49.0f}};
    for (int i = 0; i < CLAW_BUTTONS; ++i) {
        if (((boss->hit >> i) & 1) != 0) {
            continue;
        }
        b3Vec3 out;
        if (claw_comes_by(match(), car(0)->position, &out)) {
            sim_input input = drive_to(AWAY[i], false);
            input.buttons = SIM_BUTTON_TURBO;
            input.drive = 127;
            return input;
        }
        return drive_to(CLAW_BUTTON[i], true);
    }
    return (sim_input){0};
}

// Whoever knows nothing drives around, from one pickup to the next.
static sim_input knows_nothing(int *next) {
    const sim_match *m = match();
    const float *p = arena_get_spec(m->arena)->pickups[*next].position;
    b3Vec3 to = {p[0], p[1], p[2]};
    if (b3Distance(car(0)->position, to) < 3.0f || m->tick % 480 == 0) {
        *next = (*next + 5) % m->pickup_count;
    }
    return drive_to(to, false);
}

// Lets it come down on `at` while car 0 stands `beside` that, and says whom it caught.
static int slam_at(b3Vec3 at, float beside) {
    sim_boss *boss = &match()->boss;
    boss->at = (b3Vec3){at.x, CLAW_HIGH, at.z};
    boss->state = SIM_BOSS_AIMS;
    boss->ticks = 20;
    boss->holds = -1;
    car_place(car(0), (b3Vec3){at.x + beside, 0.02f, at.z}, arena_yaw(0.0f));
    for (int t = 0; t < 20; ++t) {
        step((sim_input){0});
    }
    return boss->holds;
}

static void test_what_a_slam_does(void) {
    constexpr b3Vec3 OPEN = {0.0f, 0.0f, -22.0f};
    start(CAR_MARLIN, 3, 0);
    for (int i = 1; i < SIM_CARS; ++i) {
        car_place(car(i), (b3Vec3){-30.0f + 5.0f * (float)i, 0.02f, -45.0f}, arena_yaw(0.0f));
    }
    // In the ring: caught, carried up, and dropped into the sea. Nobody gets points for it.
    CHECK(slam_at(OPEN, 1.0f) == 0 && news[SIM_BOSS_SLAMS] == 1 && match()->boss.hit == 0);
    float highest = 0.0f;
    for (int t = 0; t < 600 && wrecks == 0; ++t) {
        step((sim_input){0});
        highest = b3MaxFloat(highest, car(0)->position.y);
    }
    CHECK(highest > 4.5f && wrecks == 1 && news[SIM_BOSS_DROPS] == 1);
    CHECK(car(0)->score == -50 && car(1)->score == 0);
    // Beside it: nothing. With a shield: pushed aside.
    while (car(0)->wrecked > 0) {
        step((sim_input){0});
    }
    car(0)->shield = 0;
    CHECK(slam_at(OPEN, 5.5f) == -1 && match()->boss.state == SIM_BOSS_LIES);
    car(0)->shield = 200;
    CHECK(slam_at(OPEN, 1.0f) == -1 && car(0)->velocity.y > 1.0f);
}

// When the time is up it lets go, wherever it is. And its last minute counts no double.
static void test_the_end_of_its_time(void) {
    start(CAR_MARLIN, 3, 0);
    match()->clock = 30 * SIM_HZ;
    fight_wreck(match(), 1, 0, SIM_BY_GUN, nullptr);
    CHECK(car(0)->score == 100);
    CHECK(slam_at((b3Vec3){0.0f, 0.0f, -22.0f}, 1.0f) == 0);
    for (int t = 0; t < 60; ++t) {
        step((sim_input){0});
    }
    CHECK(match()->boss.holds == 0);
    match()->clock = 1;
    step((sim_input){0});
    CHECK(match()->phase == SIM_PHASE_OVER && match()->boss.holds < 0);
}

static void test_the_buttons(void) {
    start(CAR_MARLIN, 3, 0);
    CHECK(match()->wheel.state == SIM_WHEEL_GONE);
    slam_at((b3Vec3){12.0f, 0.0f, -30.0f}, 8.0f); // beside all buttons
    CHECK(match()->boss.hit == 0);
    slam_at(CLAW_BUTTON[1], 6.0f);
    slam_at(CLAW_BUTTON[1], 6.0f); // twice counts once
    CHECK(match()->boss.hit == 2 && car(0)->score == 100);
    slam_at(CLAW_BUTTON[0], 6.0f);
    CHECK(match()->boss.state != SIM_BOSS_BEATEN && match()->clock > 100 * SIM_HZ);
    int left = (int)((match()->clock - 20) / SIM_HZ);
    slam_at(CLAW_BUTTON[2], 6.0f);
    CHECK(match()->boss.state == SIM_BOSS_BEATEN && news[SIM_BOSS_FALLS] == 1);
    CHECK(car(0)->score >= 300 + 1000 + 10 * left && car(0)->score <= 1310 + 10 * left);
    for (uint32_t t = 0; t < BOSS_ENDS; ++t) {
        step((sim_input){0});
    }
    CHECK(match()->phase == SIM_PHASE_OVER);
}

// Beaten with time to spare by whoever knows the answer, in any car, among bots.
static void test_it_can_be_beaten(void) {
    int beaten = 0, wrecked = 0, all = 0;
    float took = 0.0f;
    for (int kind = 0; kind < 4; ++kind) {
        for (uint32_t seed = 1; seed <= 8; ++seed) {
            start(kind, seed, 1);
            while (match()->phase == SIM_PHASE_PLAY) {
                step(knows());
            }
            bool won = match()->boss.state == SIM_BOSS_BEATEN;
            all += 1;
            wrecked += wrecks;
            beaten += won ? 1 : 0;
            took += won ? (float)pressed_at[CLAW_BUTTONS - 1] * SIM_DT : 0.0f;
            CHECK(!won || car(0)->score > 700);
        }
    }
    printf("beaten %d times of %d, after %.0f s; %.1f wrecks a match\n", beaten, all,
           took / (float)beaten, (float)wrecked / (float)all);
    CHECK(beaten >= 24);
    CHECK(took / (float)beaten < 90.0f);
}

// Nobody has to beat it: the clock runs out. And nobody hangs from it for long.
static void test_it_ends_by_itself(void) {
    int slams = 0, drops = 0;
    for (uint32_t seed = 1; seed <= 8; ++seed) {
        int next = 0;
        start((int)seed % 4, seed, 1);
        uint32_t ticks = 0;
        for (; match()->phase == SIM_PHASE_PLAY; ++ticks) {
            step(knows_nothing(&next));
        }
        CHECK(match()->boss.state == SIM_BOSS_BEATEN || ticks >= LENGTH - 1);
        CHECK(match()->boss.holds < 0);
        CHECK(longest_held <= 4 * SIM_HZ);
        slams += news[SIM_BOSS_SLAMS];
        drops += news[SIM_BOSS_DROPS];
    }
    printf("knowing nothing: %d slams, %d caught, in eight matches\n", slams, drops);
}

int main(void) {
    test_what_a_slam_does();
    test_the_end_of_its_time();
    test_the_buttons();
    test_it_can_be_beaten();
    test_it_ends_by_itself();
    return check_report();
}
