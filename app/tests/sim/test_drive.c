// test_drive.c — what driving feels like, in numbers: how fast it gets going, how
// tight it turns, how a slide opens, how it lands. The limits are what the game
// wants of a car, so a change to cars.c or tuning.h that breaks the feel shows
// here. It prints the numbers either way.

#include <math.h>
#include <stdio.h>

#include "runtime/check.h"
#include "sim/drive.h"
#include "sim/sim.h"

// What the game wants of each car. The Marlin is the measure; the others leave it in the
// direction that makes them who they are, and no further than is fun.
typedef struct limits {
    float start;   // to 15 m/s within these seconds
    float stop;    // from flat out within these metres
    float quarter; // a quarter turn, sliding, within these seconds
    float open;    // rad, a slide opens no further
    float around;  // a handbrake turn within these seconds
    float along;   // m/s, never slower while it glances off a wall
    float away;    // from a wall, nose first, within these seconds
} limits;

static const limits WANTED[CAR_KINDS] = {
    [CAR_MARLIN] = {1.6f, 24.0f, 1.25f, 1.35f, 2.16f, 9.0f, 2.5f},
    [CAR_ZEST] = {1.0f, 22.0f, 0.75f, 1.40f, 1.30f, 9.0f, 3.0f},
    [CAR_REPO] = {1.8f, 24.0f, 1.40f, 1.20f, 2.30f, 8.0f, 2.8f},
    [CAR_COMET] = {1.2f, 30.0f, 1.20f, 1.40f, 2.10f, 9.0f, 2.5f},
    [CAR_KAHUNA] = {1.7f, 24.0f, 1.35f, 1.25f, 2.20f, 8.0f, 2.8f},
    [CAR_RIPTIDE] = {1.4f, 24.0f, 1.00f, 1.35f, 1.60f, 9.0f, 2.8f},
    [CAR_STRETCH] = {1.7f, 26.0f, 1.55f, 1.15f, 2.70f, 7.0f, 3.2f},
    [CAR_MULCH] = {1.9f, 21.0f, 1.70f, 1.15f, 2.20f, 7.0f, 3.2f},
};

// And what came out, to compare them.
typedef struct measures {
    float start, top, turbo, stop, turn, around, air;
} measures;

static measures found[CAR_KINDS];

static sim_input in[SIM_CARS];
static sim_events events;

static const sim_car *me(void) {
    return &sim_get()->cars[0];
}

static void begin(int kind) {
    sim_start(&(sim_setup){.arena = ARENA_PROVING, .cars = {(uint8_t)kind}, .seed = 1});
    for (int i = 0; i < SIM_CARS; ++i) {
        in[i] = (sim_input){0};
    }
    for (int i = 0; i < 60; ++i) {
        sim_step(in, &events);
    }
}

static void put(float x, float z, float yaw) {
    sim_match *m = (sim_match *)(uintptr_t)sim_get();
    car_place(&m->cars[0], (b3Vec3){x, 0.02f, z}, arena_yaw(yaw));
}

static float ground_speed(void) {
    b3Vec3 v = me()->velocity;
    return sqrtf(v.x * v.x + v.z * v.z);
}

static float nose(void) {
    b3Vec3 f = b3RotateVector(me()->rotation, b3Vec3_axisZ);
    return atan2f(f.x, f.z);
}

static float slide(void) {
    b3Vec3 v = me()->velocity;
    return ground_speed() < 1.0f ? 0.0f : b3UnwindAngle(atan2f(v.x, v.z) - nose());
}

static float tilt(void) {
    return b3RotateVector(me()->rotation, b3Vec3_axisY).y;
}

static float seconds_to(float speed, int most) {
    for (int t = 1; t <= most; ++t) {
        sim_step(in, &events);
        if (me()->speed >= speed) {
            return (float)t / (float)SIM_HZ;
        }
    }
    return 99.0f;
}

static void run(int ticks) {
    for (int i = 0; i < ticks; ++i) {
        sim_step(in, &events);
    }
}

static void test_straight(const car_spec *spec, int kind) {
    begin(kind);
    CHECK(me()->grounded == 4);
    CHECK_NEAR(me()->position.y, 0.0, 0.06);
    in[0].drive = 127;
    float t15 = seconds_to(15.0f, 300);
    float most = seconds_to(0.95f * spec->speed, 600);
    run(120);
    float top = me()->speed;
    in[0].buttons = SIM_BUTTON_TURBO;
    ((sim_match *)(uintptr_t)sim_get())->cars[0].turbo = 1.0f;
    float peak = 0.0f;
    for (int i = 0; i < 150; ++i) {
        run(1);
        peak = fmaxf(peak, me()->speed);
    }
    in[0].buttons = 0;
    run(180);
    in[0].drive = -127;
    float from = me()->speed, z = me()->position.z;
    while (me()->speed > 0.5f) {
        run(1);
    }
    float stop = me()->position.z - z;
    run(120);
    printf("%s: 15 m/s in %.2f s, nearly flat out after %.2f s more; top %.1f, turbo %.1f, "
           "stops from %.1f in %.1f m, reverse %.1f\n",
           spec->name, t15, most, top, peak, from, stop, me()->speed);
    CHECK(t15 < WANTED[kind].start);
    CHECK_NEAR(top, spec->speed, 0.06 * spec->speed);
    CHECK(peak > spec->speed * 1.2f);
    CHECK(stop < WANTED[kind].stop);
    found[kind].start = t15;
    found[kind].top = top;
    found[kind].turbo = peak;
    found[kind].stop = stop;
    CHECK(me()->speed < -0.6f * spec->reverse);
    CHECK(fabsf(me()->position.x) < 0.5f); // straight is straight
}

static void test_turning(const car_spec *spec, int kind) {
    float speeds[] = {8.0f, 16.0f, 0.93f * spec->speed};
    for (int i = 0; i < 3; ++i) {
        begin(kind);
        in[0].drive = 127;
        seconds_to(speeds[i], 600);
        in[0].steer = 127;
        run(25);
        float n0 = nose(), most = 0.0f;
        float turned = 0.0f, went = 0.0f;
        for (int t = 0; t < 60; ++t) {
            in[0].drive = me()->speed < speeds[i] ? 127 : 0;
            run(1);
            turned += b3UnwindAngle(n0 - nose());
            n0 = nose();
            went += ground_speed() / (float)SIM_HZ;
            most = fmaxf(most, fabsf(slide()));
        }
        printf("%s at %4.1f m/s: %.0f degrees a second, radius %.1f m, nose off by %.0f, up %.2f\n",
               spec->name, speeds[i], turned * 57.3f, went / turned, most * 57.3f, tilt());
        found[kind].turn = turned; // the last one, at speed
        CHECK(turned > 0.5f);      // right is right, and it turns
        CHECK(most < 0.40f);       // it grips
        CHECK(tilt() > 0.85f);     // and stays on its wheels
        CHECK(ground_speed() > 0.6f * speeds[i]);
    }
}

static void test_slide(const car_spec *spec, int kind) {
    begin(kind);
    in[0].drive = 127;
    float from = fminf(24.0f, 0.95f * spec->speed);
    seconds_to(from, 600);
    in[0].steer = 127;
    in[0].buttons = SIM_BUTTON_HANDBRAKE;
    float turbo = me()->turbo, n0 = nose(), turned = 0.0f;
    int quarter = 0;
    float most = 0.0f;
    for (int t = 1; t <= 120; ++t) {
        if (t == 30) {
            in[0].buttons = 0; // held with throttle and steering alone
        }
        run(1);
        turned += b3UnwindAngle(n0 - nose());
        n0 = nose();
        most = fmaxf(most, slide());
        if (quarter == 0 && turned > 1.57f) {
            quarter = t;
        }
    }
    float kept = ground_speed(), gained = me()->turbo - turbo, held = slide();
    printf("%s slide: a quarter turn in %.2f s, opens to %.0f degrees, %.0f after 2 s, "
           "%.0f%% of its speed left, turbo +%.0f%%\n",
           spec->name, (float)quarter / (float)SIM_HZ, most * 57.3f, held * 57.3f,
           kept / from * 100.0f, gained * 100.0f);
    CHECK(quarter > 0 && (float)quarter < WANTED[kind].quarter * (float)SIM_HZ);
    CHECK(most > 0.45f && most < WANTED[kind].open); // sideways, but it doesn't spin round
    CHECK(kept > 0.5f * from);
    CHECK(gained > 0.2f);
    // Let go, and it straightens by itself.
    in[0].steer = 0;
    run(55);
    printf("  let go: %.0f degrees after 0.9 s at %.1f m/s\n", slide() * 57.3f, ground_speed());
    CHECK(fabsf(slide()) < 0.12f);
    CHECK(!me()->drifting);
}

static void test_flick(const car_spec *spec, int kind) {
    // The handbrake turn: round to face the other way.
    begin(kind);
    in[0].drive = 127;
    seconds_to(17.0f, 600);
    in[0].steer = -127;
    in[0].drive = 0;
    in[0].buttons = SIM_BUTTON_HANDBRAKE;
    float n0 = nose(), turned = 0.0f;
    int half = 0;
    for (int t = 1; t < 240 && half == 0; ++t) {
        run(1);
        turned += b3UnwindAngle(nose() - n0);
        n0 = nose();
        half = turned > 2.6f ? t : 0;
    }
    printf("%s handbrake turn: %.2f s\n", spec->name, (float)half / (float)SIM_HZ);
    CHECK(half > 0 && (float)half < WANTED[kind].around * (float)SIM_HZ);
    found[kind].around = (float)half / (float)SIM_HZ;
}

static void test_jump(const car_spec *spec, int kind) {
    begin(kind);
    put(200.0f, -70.0f, 0.0f);
    in[0].drive = 127;
    float highest = 0.0f, worst = 1.0f;
    int air = 0, after = 0;
    for (int t = 0; t < 420; ++t) {
        run(1);
        if (me()->grounded == 0) {
            air += 1;
            highest = fmaxf(highest, me()->position.y);
        } else if (air > 20) {
            after += 1;
        }
        if (after > 0 && after < 60) {
            worst = fminf(worst, tilt());
        }
    }
    printf("%s jump: %.1f s in the air, %.1f m up, lands and drives on at %.1f m/s, up %.2f\n",
           spec->name, (float)air / (float)SIM_HZ, highest, me()->speed, worst);
    CHECK(air > 30);
    found[kind].air = highest;
    CHECK(worst > 0.8f);
    CHECK(me()->speed > 0.8f * spec->speed);
}

static void test_hop_and_roll(const car_spec *spec, int kind) {
    begin(kind);
    in[0].buttons = SIM_BUTTON_HOP;
    float highest = 0.0f;
    for (int t = 0; t < 90; ++t) {
        run(1);
        in[0].buttons = 0;
        highest = fmaxf(highest, me()->position.y);
    }
    CHECK(highest > 0.8f && highest < 2.2f);
    // On its roof.
    sim_match *m = (sim_match *)(uintptr_t)sim_get();
    car_place(&m->cars[0], (b3Vec3){0.0f, 1.6f, 0.0f},
              b3MakeQuatFromAxisAngle(b3Vec3_axisZ, B3_PI));
    int up = 0;
    for (int t = 1; t < 360 && up == 0; ++t) {
        run(1);
        up = tilt() > 0.95f && me()->grounded == 4 ? t : 0;
    }
    printf("%s: hops %.1f m, back on its wheels after %.1f s\n", spec->name, highest,
           (float)up / (float)SIM_HZ);
    CHECK(up > 0 && up < 210);
}

static void test_wall(const car_spec *spec, int kind) {
    // Along a wall at 20 degrees: it glances off and goes on.
    begin(kind);
    put(-228.0f, -13.0f, 1.2f);
    in[0].drive = 127;
    float slowest = 99.0f;
    int hits = 0;
    for (int t = 0; t < 200; ++t) {
        run(1);
        for (int i = 0; i < events.count; ++i) {
            hits += events.list[i].type == SIM_EVENT_HIT && events.list[i].car == 0;
        }
        if (hits > 0) {
            slowest = fminf(slowest, ground_speed());
        }
    }
    printf("%s glances off a wall %d times, never under %.1f m/s, up %.2f\n", spec->name, hits,
           slowest, tilt());
    CHECK(hits > 0);
    CHECK(slowest > WANTED[kind].along);
    CHECK(tilt() > 0.8f);
}

// Nose first into a wall: throttle and steering alone get it away again.
static void test_stuck(const car_spec *spec, int kind) {
    begin(kind);
    put(-200.0f, -12.0f, 0.0f);
    in[0].drive = 127;
    run(180);
    float held = ground_speed();
    in[0].steer = 127;
    int ticks = 0;
    while (ground_speed() < 8.0f && ticks < 600) {
        run(1);
        ticks += 1;
    }
    printf("%s nose first in a wall: %.1f m/s, away after %.1f s of steering\n", spec->name, held,
           (float)ticks / (float)SIM_HZ);
    CHECK(held < 1.0f);
    CHECK((float)ticks < WANTED[kind].away * (float)SIM_HZ);
}

// What someone tries who is stuck: back, forward, both ways round, hops, turbo.
static sim_input try_everything(int tick) {
    static const sim_input TRY[] = {
        {.drive = -127},
        {.drive = 127},
        {.drive = -127, .steer = -127},
        {.drive = -127, .steer = 127},
        {.drive = 127, .steer = -127},
        {.drive = 127, .steer = 127},
        {.drive = 127, .buttons = SIM_BUTTON_TURBO},
    };
    sim_input input = TRY[(tick / 180) % 7];
    input.buttons |= tick % 130 < 5 ? SIM_BUTTON_HOP : 0;
    return input;
}

// Drives into a place that holds a car, then tries to get out of it.
static void gets_out(uint8_t arena, float x, float y, float z, float yaw, uint16_t buttons,
                     int ticks) {
    sim_start(&(sim_setup){.arena = arena, .seed = 1});
    for (int i = 0; i < SIM_CARS; ++i) {
        in[i] = (sim_input){0};
    }
    run(30);
    sim_match *m = (sim_match *)(uintptr_t)sim_get();
    car_place(&m->cars[0], (b3Vec3){x, y, z}, arena_yaw(yaw * B3_PI / 180.0f));
    m->cars[0].turbo = 1.0f;
    in[0] = (sim_input){.drive = 127, .buttons = buttons};
    run(ticks);
    in[0] = (sim_input){0};
    run(120);
    b3Vec3 rest = me()->position;
    int tried = 0;
    while (b3Distance(rest, me()->position) < 3.0f && tried < 1200) {
        in[0] = try_everything(tried);
        run(1);
        tried += 1;
    }
    printf("from (%.0f, %.0f): out after %.1f s\n", (double)x, (double)z, tried / 60.0);
    CHECK(tried < 600);
}

// Four cars driven at random for ten minutes. Whoever has got nowhere for ten
// seconds tries everything, and always gets away.
static void test_nobody_is_stuck_for_good(uint8_t arena) {
    enum { MINUTES = 10, WAIT = 600, TRYING = 1200 };
    sim_start(&(sim_setup){.arena = arena, .seed = 7});
    const sim_match *m = sim_get();
    b3Vec3 from[SIM_CARS];
    int still[SIM_CARS] = {0};
    int worst = 0;
    for (int c = 0; c < SIM_CARS; ++c) {
        from[c] = m->cars[c].position;
    }
    uint32_t dice = 99;
    for (int t = 0; t < MINUTES * 60 * SIM_HZ; ++t) {
        for (int c = 0; c < SIM_CARS; ++c) {
            if (still[c] > WAIT) {
                in[c] = try_everything(still[c] - WAIT);
            } else if ((t + 9 * c) % 37 == 0) {
                dice ^= dice << 13;
                dice ^= dice >> 17;
                dice ^= dice << 5;
                in[c].steer = (int8_t)((int)(dice % 255) - 127);
                in[c].drive = (dice >> 8 & 7) != 0 ? 127 : -127;
                in[c].buttons = (uint16_t)((dice >> 12 & 7) == 0 ? SIM_BUTTON_TURBO : 0);
            }
        }
        run(1);
        for (int c = 0; c < SIM_CARS; ++c) {
            still[c] += 1;
            if (b3Distance(m->cars[c].position, from[c]) > 3.0f) {
                from[c] = m->cars[c].position;
                still[c] = 0;
            }
            worst = still[c] > worst ? still[c] : worst;
        }
    }
    printf("ten minutes at random in %s: never more than %.1f s in one place\n",
           arena_get_spec(arena)->name, worst / 60.0);
    CHECK(worst < WAIT + TRYING);
}

// Pushing against something without giving up is not being stuck.
static void test_pushing_is_not_stuck(void) {
    begin(CAR_MARLIN);
    put(-200.0f, -12.0f, 0.0f);
    in[0].drive = 127;
    run(180);
    b3Vec3 at = me()->position;
    run(900);
    CHECK(b3Distance(at, me()->position) < 2.0f);

    // Nor with the front wheels lifted, on a bin that is pushed into the shops.
    sim_start(&(sim_setup){.arena = ARENA_BOARDWALK, .seed = 1});
    in[0] = (sim_input){0};
    run(30);
    sim_match *m = (sim_match *)(uintptr_t)sim_get();
    car_place(&m->cars[0], (b3Vec3){0.0f, 0.05f, -38.0f}, arena_yaw(B3_PI));
    in[0].drive = 127;
    for (int t = 0; t < 600; ++t) {
        run(1);
        for (int i = 0; i < events.count; ++i) {
            CHECK(events.list[i].type != SIM_EVENT_PLACED || events.list[i].car != 0);
        }
    }
    b3Vec3 held = me()->position;
    in[0].drive = -127; // and it backs out by itself
    for (int t = 0; t < 120; ++t) {
        run(1);
        for (int i = 0; i < events.count; ++i) {
            CHECK(events.list[i].type != SIM_EVENT_PLACED || events.list[i].car != 0);
        }
    }
    CHECK(b3Distance(held, me()->position) > 5.0f);
}

// Nobody starts a match, or comes back into one, facing a wall.
static void test_every_start_has_open_road(uint8_t which) {
    sim_start(&(sim_setup){.arena = which, .seed = 1});
    const arena_spec *arena = arena_get_spec(which);
    for (int i = 0; i < arena->start_count; ++i) {
        const arena_place *start = &arena->starts[i];
        b3Quat turn = arena_yaw(start->yaw);
        b3Vec3 at = {start->position[0], start->position[1], start->position[2]};
        for (int side = -1; side <= 1; ++side) {
            b3Vec3 from = b3Add(at, b3RotateVector(turn, (b3Vec3){(float)side * 1.3f, 0.8f, 0.0f}));
            b3Vec3 along = b3RotateVector(turn, (b3Vec3){0.0f, 0.0f, 26.0f});
            float fraction = 1.0f;
            b3Vec3 normal;
            if (sim_look(from, along, &fraction, &normal) && normal.y < 0.7f) {
                fprintf(stderr, "%s, start %d: something is %.1f m ahead\n", arena->name, i,
                        26.0 * (double)fraction);
                CHECK(false);
            }
            b3Vec3 down = {0.0f, -2.0f, 0.0f};
            CHECK(sim_look(from, down, &fraction, &normal)); // and stands on something
        }
    }
}

// Each is another way to drive: nobody should have to read the name to tell.
static void test_no_two_are_alike(void) {
    const measures *marlin = &found[CAR_MARLIN], *zest = &found[CAR_ZEST];
    const measures *repo = &found[CAR_REPO], *comet = &found[CAR_COMET];
    CHECK(comet->top > 1.1f * marlin->top && repo->top < 0.9f * marlin->top);
    CHECK(comet->turbo > 1.1f * marlin->turbo && repo->turbo < 0.9f * marlin->turbo);
    CHECK(zest->start < 0.9f * marlin->start && repo->start > 1.15f * marlin->start);
    CHECK(zest->turn > 1.15f * marlin->turn && repo->turn < 0.9f * marlin->turn);
    CHECK(zest->around < 0.85f * marlin->around && repo->around > 1.15f * marlin->around);
    CHECK(comet->stop > 1.15f * marlin->stop); // so much speed has to go somewhere
    CHECK(repo->air < 0.95f * marlin->air && comet->air > 1.05f * marlin->air);
    // Any two differ clearly in at least two things.
    for (int a = 0; a < CAR_KINDS; ++a) {
        for (int b = 0; b < a; ++b) {
            const float *one = &found[a].start, *other = &found[b].start;
            int differ = 0;
            for (size_t i = 0; i < sizeof(measures) / sizeof(float); ++i) {
                float more = fmaxf(one[i], other[i]), less = fminf(one[i], other[i]);
                differ += more > 1.1f * less;
            }
            CHECK(differ >= 2);
        }
    }
    // The bars in the garage put them in the same order.
    for (int a = 0; a < CAR_KINDS; ++a) {
        for (int b = 0; b < CAR_KINDS; ++b) {
            const car_spec *one = car_get_spec(a), *other = car_get_spec(b);
            CHECK(one->speed_marks <= other->speed_marks || one->speed > other->speed);
            CHECK(one->armour_marks <= other->armour_marks || one->health > other->health);
            CHECK(one->grip_marks <= other->grip_marks || one->grip > other->grip);
        }
    }
}

int main(void) {
    gets_out(ARENA_BOARDWALK, -61.0f, 3.1f, -57.0f, 195.0f, 0, 60); // off the end of the west bank
    // Under the roof ramp.
    gets_out(ARENA_BOARDWALK, 4.0f, 0.05f, -46.0f, 180.0f, SIM_BUTTON_TURBO, 120);
    test_nobody_is_stuck_for_good(ARENA_BOARDWALK);
    test_nobody_is_stuck_for_good(ARENA_NEON_MILE);
    test_nobody_is_stuck_for_good(ARENA_DRYDOCK);
    test_nobody_is_stuck_for_good(ARENA_GLADEPORT);
    test_pushing_is_not_stuck();
    for (int kind = 0; kind < CAR_KINDS; ++kind) {
        const car_spec *spec = car_get_spec(kind);
        test_straight(spec, kind);
        test_turning(spec, kind);
        test_slide(spec, kind);
        test_flick(spec, kind);
        test_jump(spec, kind);
        test_hop_and_roll(spec, kind);
        test_wall(spec, kind);
        test_stuck(spec, kind);
    }
    test_no_two_are_alike();
    test_every_start_has_open_road(ARENA_BOARDWALK);
    test_every_start_has_open_road(ARENA_NEON_MILE);
    test_every_start_has_open_road(ARENA_DRYDOCK);
    test_every_start_has_open_road(ARENA_GLADEPORT);
    return check_report();
}
