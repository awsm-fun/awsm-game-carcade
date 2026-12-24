// test_special.c — the special moves, on the flat proving ground: the harpoon,
// the pips, the wrecking ball, the burning road, the wave,
// the whirlpool, the sunroof
// and the compactor.

#include <stdio.h>

#include "runtime/check.h"
#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/sim.h"
#include "sim/special.h"
#include "sim/tuning.h"

static sim_input in[SIM_CARS];
static int seen[SIM_EVENT_TYPES];
static sim_event last[SIM_EVENT_TYPES];
static float hurt[SIM_CARS]; // damage so far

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
            const sim_event *event = &events.list[i];
            seen[event->type] += 1;
            last[event->type] = *event;
            if (event->type == SIM_EVENT_HURT) {
                hurt[event->car] += event->value;
            }
        }
    }
}

static void put(int i, float x, float z, float yaw) {
    car_place(car(i), (b3Vec3){x, 0.02f, z}, arena_yaw(yaw));
}

// Car 0 and car 1, of these kinds, face to face; the others are far away.
static void meet(int kind, int rival, float apart) {
    sim_start(
        &(sim_setup){.arena = ARENA_PROVING, .seed = 3, .cars = {(uint8_t)kind, (uint8_t)rival}});
    for (int i = 0; i < SIM_CARS; ++i) {
        in[i] = (sim_input){0};
        hurt[i] = 0.0f;
    }
    put(0, 0.0f, 0.0f, 0.0f);
    put(1, 0.0f, apart, 0.0f);
    put(2, 150.0f, 0.0f, 0.0f);
    put(3, 150.0f, 80.0f, 0.0f);
    run(30);
    for (int i = 0; i < SIM_EVENT_TYPES; ++i) {
        seen[i] = 0;
    }
    car(0)->special = 1.0f;
}

static void duel(int kind, float apart) {
    meet(kind, CAR_MARLIN, apart);
}

static void press(int i, uint16_t button) {
    in[i].buttons |= button;
    run(1);
    in[i].buttons &= (uint16_t)~button;
}

static float between(int a, int b) {
    return b3Distance(car(a)->position, car(b)->position);
}

static void test_ready_again(void) {
    duel(CAR_MARLIN, 200.0f);
    car(0)->special = 0.9f;
    press(0, SIM_BUTTON_SPECIAL);
    CHECK(seen[SIM_EVENT_SPECIAL] == 0); // not yet
    car(0)->special = 0.0f;
    run((int)(SPECIAL_EVERY * 60.0f) - 20);
    CHECK(car(0)->special < 1.0f);
    run(40);
    CHECK(car(0)->special == 1.0f);
    // Sooner when it is hit.
    car(0)->special = 0.0f;
    fight_hurt(match(), 0, 1, 50.0f, SIM_BY_ROCKET, nullptr);
    CHECK_NEAR(car(0)->special, 50.0f * SPECIAL_HURT, 0.001);
}

static void test_harpoon(void) {
    duel(CAR_MARLIN, 25.0f);
    press(0, SIM_BUTTON_SPECIAL);
    run(25);
    CHECK(seen[SIM_EVENT_HOOK] == 1 && last[SIM_EVENT_HOOK].other == 1);
    CHECK(car(0)->hooked == 1);
    CHECK_NEAR(hurt[1], HOOK_DAMAGE, 0.1);
    // It pulls the two together, and drags the other along.
    run(150);
    CHECK(between(0, 1) < 14.0f);
    in[0].drive = -127;
    float from = car(1)->position.z;
    run(120);
    CHECK(car(1)->position.z < from - 5.0f);
    CHECK(between(0, 1) < car(0)->rope_length + 1.5f);
    // Pressed again, it lets go.
    press(0, SIM_BUTTON_SPECIAL);
    CHECK(car(0)->hooked == -1 && B3_IS_NULL(car(0)->rope));
    CHECK(seen[SIM_EVENT_LOOSE] == 1);
    float apart = between(0, 1);
    run(60);
    CHECK(between(0, 1) > apart + 3.0f);
    CHECK(car(0)->special < 0.2f);

    // By itself after a while.
    duel(CAR_MARLIN, 25.0f);
    press(0, SIM_BUTTON_SPECIAL);
    run((int)ROPE_LASTS + 40);
    CHECK(car(0)->hooked == -1);
    CHECK(seen[SIM_EVENT_LOOSE] == 1);
}

static void test_harpoon_misses(void) {
    duel(CAR_MARLIN, 200.0f);
    press(0, SIM_BUTTON_SPECIAL);
    run(60);
    CHECK(seen[SIM_EVENT_HOOK] == 1 && last[SIM_EVENT_HOOK].other == -1);
    CHECK(car(0)->hooked == -1);
    CHECK(car(0)->special >= HOOK_BACK); // that didn't cost everything

    // Nor does it hold a car with a shield, and it doesn't say so.
    duel(CAR_MARLIN, 25.0f);
    car(1)->shield = 200;
    press(0, SIM_BUTTON_SPECIAL);
    run(25);
    CHECK(seen[SIM_EVENT_HOOK] == 1 && last[SIM_EVENT_HOOK].other == -1);
    CHECK(car(0)->hooked == -1 && hurt[1] == 0.0f);
    CHECK(car(0)->special >= HOOK_BACK);

    // Sent back by a Repo, it meets nobody: that fills nothing for the Repo.
    meet(CAR_MARLIN, CAR_REPO, 40.0f);
    press(0, SIM_BUTTON_SPECIAL);
    run(12);
    press(1, SIM_BUTTON_PARRY);
    car(1)->special = 0.0f;
    put(0, 60.0f, 0.0f, 0.0f);
    run(60);
    CHECK(seen[SIM_EVENT_PARRY] >= 1);
    CHECK(seen[SIM_EVENT_HOOK] == 1 && last[SIM_EVENT_HOOK].other == -1);
    CHECK(car(1)->special < 0.2f);
}

static void hook(void) {
    duel(CAR_MARLIN, 16.0f);
    press(0, SIM_BUTTON_SPECIAL);
    run(20);
    CHECK(car(0)->hooked == 1);
}

// What the rope does to them is the work of whoever holds it.
static void test_harpoon_takes_the_blame(void) {
    hook();
    car(1)->last_by = -1;
    run(2);
    CHECK(car(1)->last_by == 0);
    match()->phase = SIM_PHASE_PLAY;
    match()->clock = 2 * DOUBLE_POINTS;
    fight_wreck(match(), 1, -1, SIM_BY_FALL, nullptr);
    CHECK(car(0)->score == 150 && car(1)->score == 0);
}

// The rope breaks when something comes between them, long before it would let go.
static void test_harpoon_round_a_corner(void) {
    hook();
    put(0, -200.0f, -8.0f, 0.0f); // the wall is between them now
    put(1, -200.0f, 8.0f, 0.0f);
    run(ROPE_HIDDEN / 2);
    CHECK(car(0)->hooked == 1);
    run(ROPE_HIDDEN);
    CHECK(car(0)->hooked == -1 && B3_IS_NULL(car(0)->rope));
    CHECK(seen[SIM_EVENT_LOOSE] == 1);
    CHECK(car(0)->special_left == 0);
}

// Both are held by columns that are too close together for a car, but not for the rope:
// it doesn't pull harder and harder until one of them shoots out.
static void test_harpoon_holds_back(void) {
    hook();
    float half = 0.5f * car(0)->rope_length;
    b3BodyDef def = b3DefaultBodyDef();
    b3BodyId columns = b3CreateBody(match()->world, &def);
    b3ShapeDef shape = b3DefaultShapeDef();
    shape.filter.categoryBits = SIM_CATEGORY_WORLD;
    for (int side = -1; side <= 1; side += 2) {
        for (int end = -1; end <= 1; end += 2) {
            b3BoxHull box = b3MakeOffsetBoxHull(
                0.4f, 2.0f, 0.4f, (b3Vec3){0.8f * (float)side, 2.0f, (half - 2.9f) * (float)end});
            b3CreateHullShape(columns, &shape, &box.base);
        }
    }
    put(0, 0.0f, -half, 0.0f);
    put(1, 0.0f, half, 3.14f);
    float fastest = 0.0f;
    int held = 0;
    for (int t = 0; t < ROPE_LASTS + 60; ++t) {
        run(1);
        held += car(0)->hooked == 1 ? 1 : 0;
        fastest =
            b3MaxFloat(fastest, b3MaxFloat(b3Length(car(0)->velocity), b3Length(car(1)->velocity)));
    }
    printf("held by columns: at most %.0f m/s\n", (double)fastest);
    CHECK(held > 250 && fastest < 20.0f);
}

// Nobody can get away, and is put somewhere else without a wreck.
static void strand(int i) {
    car(i)->anchor = car(i)->position;
    car(i)->tried_forward = car(i)->tried_back = 60000;
    in[i].drive = 127;
    run(1);
    in[i].drive = 0;
    CHECK(seen[SIM_EVENT_PLACED] == 1 && car(i)->wrecked == 0);
}

static void test_placed_back(void) {
    for (int who = 0; who < 2; ++who) {
        hook();
        strand(who);
        CHECK(car(0)->hooked == -1 && B3_IS_NULL(car(0)->rope));
    }
    duel(CAR_REPO, 60.0f);
    press(0, SIM_BUTTON_SPECIAL);
    run(30);
    strand(0);
    CHECK(B3_IS_NULL(car(0)->ball) && B3_IS_NULL(car(0)->rope));
}

// A Repo that swings its ball sends a hook back: the rope takes the ball's place.
static void test_parry_with_a_ball(void) {
    meet(CAR_MARLIN, CAR_REPO, 40.0f);
    car(1)->special = 1.0f;
    press(1, SIM_BUTTON_SPECIAL);
    CHECK(B3_IS_NON_NULL(car(1)->ball));
    press(0, SIM_BUTTON_SPECIAL);
    run(12);
    press(1, SIM_BUTTON_PARRY);
    run(40);
    CHECK(car(1)->hooked == 0 && B3_IS_NON_NULL(car(1)->rope));
    CHECK(B3_IS_NULL(car(1)->ball));
    run(ROPE_LASTS);
    CHECK(car(1)->hooked == -1 && B3_IS_NULL(car(1)->rope));
}

static void test_harpoon_and_the_end(void) {
    // Whoever is wrecked, or put somewhere else, is off the rope.
    for (int who = 0; who < 2; ++who) {
        duel(CAR_MARLIN, 25.0f);
        press(0, SIM_BUTTON_SPECIAL);
        run(25);
        CHECK(car(0)->hooked == 1);
        fight_wreck(match(), who, -1, SIM_BY_FALL, nullptr);
        CHECK(car(0)->hooked == -1 && B3_IS_NULL(car(0)->rope));
        run(400);
        CHECK(car(who)->wrecked == 0);
    }
    // Sent back, it holds the car that shot it.
    duel(CAR_MARLIN, 40.0f);
    press(0, SIM_BUTTON_SPECIAL);
    run(12);
    press(1, SIM_BUTTON_PARRY);
    run(40);
    CHECK(car(0)->hooked == -1);
    CHECK(car(1)->hooked == 0);
    CHECK(hurt[1] == 0.0f && hurt[0] > 0.0f);
}

static void test_pips(void) {
    duel(CAR_ZEST, 30.0f);
    put(2, 20.0f, 10.0f, 0.0f); // two in reach: some for each
    press(0, SIM_BUTTON_SPECIAL);
    run(1);
    int most = 0;
    for (int t = 0; t < 40; ++t) {
        int count = 0;
        for (int i = 0; i < SIM_SHOTS; ++i) {
            count += match()->shots[i].live && match()->shots[i].kind == SIM_SHOT_PIP ? 1 : 0;
        }
        most = count > most ? count : most;
        run(1);
    }
    CHECK(most >= 3);
    run(260);
    printf("pips: %.0f and %.0f\n", (double)hurt[1], (double)hurt[2]);
    CHECK(hurt[1] >= PIP_DAMAGE && hurt[2] >= PIP_DAMAGE);
    CHECK(hurt[1] + hurt[2] >= 4.0f * PIP_DAMAGE);
    CHECK(hurt[0] == 0.0f && hurt[3] == 0.0f);
}

static void test_ball(void) {
    duel(CAR_REPO, 60.0f);
    put(1, 2.6f, 30.0f, 1.57f);
    press(0, SIM_BUTTON_SPECIAL);
    CHECK(B3_IS_NON_NULL(car(0)->ball));
    // It hangs on: never much further than the chain is long.
    in[0].drive = 127;
    float furthest = 0.0f;
    for (int t = 0; t < 400; ++t) {
        in[0].steer = t / 60 % 2 == 0 ? 127 : -127;
        run(1);
        b3Vec3 at = b3ToVec3(b3Body_GetPosition(car(0)->ball));
        furthest = b3MaxFloat(furthest, b3Distance(at, car(0)->position));
    }
    printf("the ball: at most %.1f m away\n", (double)furthest);
    CHECK(furthest > 3.0f && furthest < BALL_CHAIN + 3.5f);
    run(BALL_LASTS);
    CHECK(B3_IS_NULL(car(0)->ball) && B3_IS_NULL(car(0)->rope));
    CHECK(car(0)->special_left == 0);

    // Hit by it hurts, and more than the one who swings it.
    duel(CAR_REPO, 60.0f);
    press(0, SIM_BUTTON_SPECIAL);
    run(30);
    b3Vec3 at = b3ToVec3(b3Body_GetPosition(car(0)->ball));
    put(1, at.x + 3.5f, at.z, 0.0f);
    b3Body_SetLinearVelocity(car(0)->ball, (b3Vec3){16.0f, 0.0f, 0.0f});
    run(30);
    CHECK(seen[SIM_EVENT_BALL] >= 1);
    printf("the ball at 16 m/s: %.0f\n", (double)hurt[1]);
    CHECK(hurt[1] > 12.0f && hurt[1] <= BALL_MOST);
    // A wreck has no ball.
    fight_wreck(match(), 0, 1, SIM_BY_GUN, nullptr);
    CHECK(B3_IS_NULL(car(0)->ball) && B3_IS_NULL(car(0)->rope));
    run(400);
    CHECK(car(0)->wrecked == 0);
}

static void test_afterburn(void) {
    duel(CAR_COMET, 200.0f);
    put(0, 0.0f, -100.0f, 0.0f);
    put(1, 30.0f, -40.0f, 0.0f);
    in[0].drive = 127;
    press(0, SIM_BUTTON_SPECIAL);
    float fastest = 0.0f;
    float left = special_get_left(car(0));
    CHECK(left > 0.9f);
    for (int t = 0; t < BURN_TICKS + 5; ++t) {
        run(1);
        fastest = b3MaxFloat(fastest, car(0)->speed);
        CHECK(special_get_left(car(0)) <= left); // the meter runs down
        left = special_get_left(car(0));
    }
    CHECK(left == 0.0f);
    printf("afterburn: %.0f m/s\n", (double)fastest);
    CHECK(fastest > car_get_spec(CAR_COMET)->turbo_speed);
    CHECK(hurt[0] == 0.0f); // not by its own fire
    int burning = 0;
    const sim_flame *some = nullptr;
    for (int i = 0; i < SIM_FLAMES; ++i) {
        if (match()->flames[i].left > 100) {
            burning += 1;
            some = &match()->flames[i];
        }
    }
    CHECK(burning > 12);
    if (some != nullptr) {
        put(1, some->position.x, some->position.z, 1.57f);
        run(61);
        CHECK_NEAR(hurt[1], 6.0f * FLAME_DAMAGE, FLAME_DAMAGE + 0.1f);
        CHECK(car(1)->last_by == 0);
    }
    run(FLAME_LASTS);
    hurt[1] = 0.0f;
    run(60);
    CHECK(hurt[1] == 0.0f); // it has gone out
}

// A Comet into the side of a rival: harder while it burns, and it feels it less.
static void test_afterburn_rams(void) {
    float dealt[2], taken[2];
    for (int burns = 0; burns < 2; ++burns) {
        duel(CAR_COMET, 200.0f);
        put(0, 0.0f, 0.0f, 0.0f);
        put(1, 0.0f, 12.0f, 1.57f);
        run(5);
        car(0)->special = 0.0f;
        b3Body_SetLinearVelocity(car(0)->body, (b3Vec3){0.0f, 0.0f, 15.0f});
        for (int t = 0; t < 60 && hurt[1] == 0.0f; ++t) {
            // Just before it hits, so that it isn't faster.
            if (burns == 1 && b3Distance(car(0)->position, car(1)->position) < 4.2f) {
                car(0)->special_left = 2;
            }
            run(1);
        }
        dealt[burns] = hurt[1];
        taken[burns] = hurt[0];
    }
    printf("a ram: %.0f and %.0f, burning %.0f and %.0f\n", (double)dealt[0], (double)taken[0],
           (double)dealt[1], (double)taken[1]);
    CHECK(dealt[0] > 5.0f && dealt[1] > 1.5f * dealt[0]);
    CHECK(taken[1] < taken[0]);
}

// Up it goes, and away from the wave's middle.
static void test_sunroof(void) {
    duel(CAR_STRETCH, 10.0f);
    put(2, -19.0f, 0.0f, 0.0f);
    press(0, SIM_BUTTON_SPECIAL);
    CHECK(seen[SIM_EVENT_SPECIAL] == 1 && last[SIM_EVENT_SPECIAL].other == CAR_SPECIAL_SUNROOF);
    int count = 0;
    unsigned sides = 0; // each of eight: something flew that way
    bool there[SIM_SHOTS] = {0};
    for (int t = 0; t < ROOF_SHOTS * ROOF_EVERY + 5; ++t) {
        CHECK(special_is_open(car(0)) == (car(0)->special_left > 0));
        run(1);
        for (int i = 0; i < SIM_SHOTS; ++i) {
            const sim_shot *shot = &match()->shots[i];
            bool fresh = shot->live && shot->kind == SIM_SHOT_STAR && shot->age <= 1;
            if (fresh && !there[i]) {
                b3Vec3 v = shot->velocity;
                count += 1;
                sides |= 1u << ((v.x > 0.0f ? 1 : 0) + (v.z > 0.0f ? 2 : 0) +
                                (b3AbsFloat(v.x) > b3AbsFloat(v.z) ? 4 : 0));
            }
            there[i] = fresh;
        }
    }
    CHECK(count == ROOF_SHOTS && sides == 0xff);
    CHECK(!special_is_open(car(0)));
    run(200);
    printf("the sunroof: %.0f and %.0f, and %.0f of its own\n", (double)hurt[1], (double)hurt[2],
           (double)hurt[0]);
    CHECK(hurt[1] + hurt[2] >= ROOF_DAMAGE && hurt[3] == 0.0f);
    CHECK(hurt[0] < 0.5f * ROOF_DAMAGE);

    // A wreck's roof is quiet, and so is one whose driver sent a hook back.
    duel(CAR_STRETCH, 10.0f);
    press(0, SIM_BUTTON_SPECIAL);
    fight_wreck(match(), 0, -1, SIM_BY_FALL, nullptr);
    CHECK(!special_is_open(car(0)));
    run(60);
    CHECK(seen[SIM_EVENT_EXPLODE] == 0 && hurt[1] == 0.0f);
    meet(CAR_MARLIN, CAR_STRETCH, 40.0f);
    press(0, SIM_BUTTON_SPECIAL);
    run(12);
    press(1, SIM_BUTTON_PARRY);
    run(40);
    CHECK(car(1)->hooked == 0 && !special_is_open(car(1)));
    run(ROPE_LASTS);
    CHECK(seen[SIM_EVENT_EXPLODE] == 0);
}

static void test_compactor(void) {
    // It drives up to one, swallows it, and spits it at the next.
    duel(CAR_MULCH, 6.0f);
    put(2, 0.0f, 24.0f, 0.0f);
    in[0].drive = 127;
    press(0, SIM_BUTTON_SPECIAL);
    CHECK(seen[SIM_EVENT_SPECIAL] == 1 && last[SIM_EVENT_SPECIAL].other == CAR_SPECIAL_COMPACTOR);
    for (int t = 0; t < GULP_TICKS && car(0)->meal < 0; ++t) {
        run(1);
    }
    CHECK(seen[SIM_EVENT_SWALLOW] == 1 && car(0)->meal == 1 && car(1)->inside == 0);
    in[0].drive = 0;
    in[1].drive = 127; // no way out, and nothing gets in
    run(CHEW_TICKS / 2);
    fight_hurt(match(), 1, 2, 50.0f, SIM_BY_GUN, nullptr);
    CHECK(hurt[1] == 0.0f && car(1)->health == car_get_spec(CAR_MARLIN)->health);
    CHECK(between(0, 1) < 4.0f && seen[SIM_EVENT_CHEW] >= 1 && car(1)->grounded == 0);
    in[1].drive = 0;
    float highest = 0.0f, fastest = 0.0f;
    for (int t = 0; t < CHEW_TICKS / 2 + 60; ++t) {
        run(1);
        highest = b3MaxFloat(highest, car(1)->position.y);
        fastest = b3MaxFloat(fastest, b3Length(car(1)->velocity));
    }
    printf("the compactor: %.0f, up to %.1f m, %.0f m/s; the next one %.0f\n", (double)hurt[1],
           (double)highest, (double)fastest, (double)hurt[2]);
    CHECK(seen[SIM_EVENT_SPIT] == 1 && car(0)->meal < 0 && car(1)->inside < 0);
    CHECK(hurt[1] >= SPIT_DAMAGE && hurt[2] >= SPAT_DAMAGE && hurt[0] < 5.0f);
    CHECK(highest > 2.5f && highest < 8.0f && fastest > 0.9f * SPIT_SPEED);
    CHECK(car(2)->last_by == 0); // the dustcart's hit, not the car's that flew
    run(120);
    CHECK(car(1)->grounded > 0); // and it drives on

    // Nobody there: it bites the air. A shield and a parry keep one out.
    duel(CAR_MULCH, 12.0f);
    press(0, SIM_BUTTON_SPECIAL);
    run(GULP_TICKS + 5);
    CHECK(seen[SIM_EVENT_SWALLOW] == 0 && car(0)->special_left == 0);
    duel(CAR_MULCH, 5.5f);
    car(1)->shield = 200;
    press(0, SIM_BUTTON_SPECIAL);
    run(GULP_TICKS + 5);
    CHECK(seen[SIM_EVENT_SWALLOW] == 0);

    // Wrecked with its mouth full, it lets go.
    duel(CAR_MULCH, 5.5f);
    press(0, SIM_BUTTON_SPECIAL);
    run(20);
    CHECK(car(1)->inside == 0);
    fight_wreck(match(), 0, -1, SIM_BY_FALL, nullptr);
    CHECK(car(1)->inside < 0 && car(0)->meal < 0);
    run(90);
    CHECK(seen[SIM_EVENT_SPIT] == 0 && car(1)->grounded > 0);

    // Two of them, mouth to mouth: one is quicker, and it ends well.
    meet(CAR_MULCH, CAR_MULCH, 6.0f);
    car(1)->special = 1.0f;
    in[0].buttons = in[1].buttons = SIM_BUTTON_SPECIAL;
    run(1);
    in[0].buttons = in[1].buttons = 0;
    run(GULP_TICKS + CHEW_TICKS + 120);
    CHECK(seen[SIM_EVENT_SWALLOW] == 1 && seen[SIM_EVENT_SPIT] == 1);
    CHECK(car(0)->inside < 0 && car(1)->inside < 0 && car(0)->meal < 0 && car(1)->meal < 0);
}

static void test_undertow(void) {
    // Three stand around it. Two are pulled in and thrown out again, one is too far off.
    duel(CAR_RIPTIDE, -11.0f);
    put(2, -13.0f, 0.0f, 0.0f);
    put(3, POOL_REACH + 4.0f, 0.0f, 0.0f);
    press(0, SIM_BUTTON_SPECIAL);
    CHECK(seen[SIM_EVENT_SPECIAL] == 1 && last[SIM_EVENT_SPECIAL].other == CAR_SPECIAL_UNDERTOW);
    float before = special_get_pool(car(0)), highest = 0.0f;
    int came = 0;
    in[0].drive = 127; // it stays where it began, and leaves its own car alone
    for (int t = 0; t < POOL_TICKS - 1; ++t) {
        run(1);
        came += special_get_pool(car(0)) > before ? 1 : 0;
        before = special_get_pool(car(0));
    }
    CHECK(came == POOL_TICKS - 1);
    CHECK(car(0)->position.z > 15.0f);
    b3Vec3 middle = car(0)->special_at;
    printf("the whirlpool: %.1f and %.1f m from its middle",
           (double)b3Distance(car(1)->position, middle),
           (double)b3Distance(car(2)->position, middle));
    CHECK(b3Distance(car(1)->position, middle) < 0.8f * POOL_BURST);
    CHECK(b3Distance(car(2)->position, middle) < 0.8f * POOL_BURST);
    CHECK(seen[SIM_EVENT_THROWN] == 0);
    for (int t = 0; t < 60; ++t) {
        run(1);
        highest = b3MaxFloat(highest, car(1)->position.y);
    }
    printf(", %.0f and %.0f, up to %.1f m\n", (double)hurt[1], (double)hurt[2], (double)highest);
    CHECK(seen[SIM_EVENT_BURST] == 1 && last[SIM_EVENT_BURST].car == 0);
    CHECK(seen[SIM_EVENT_THROWN] == 2);
    CHECK(hurt[1] >= 0.5f * POOL_DAMAGE && hurt[2] >= 0.5f * POOL_DAMAGE);
    CHECK(hurt[0] == 0.0f && hurt[3] == 0.0f && highest > 2.0f);
    CHECK(car(1)->last_by == 0);
    CHECK(b3Distance(car(3)->position, (b3Vec3){POOL_REACH + 4.0f, 0.0f, 0.0f}) < 0.5f);
    CHECK(special_get_pool(car(0)) == 0.0f && car(0)->special_left == 0);

    // Whoever floors it at once, away from its edge, gets out.
    duel(CAR_RIPTIDE, 10.0f);
    in[1].drive = 127;
    in[1].buttons = SIM_BUTTON_TURBO;
    press(0, SIM_BUTTON_SPECIAL);
    run(POOL_TICKS + 30);
    CHECK(seen[SIM_EVENT_BURST] == 1 && seen[SIM_EVENT_THROWN] == 0 && hurt[1] == 0.0f);

    // In the air when it bursts, one isn't thrown. (It still bumps into the buggy.)
    duel(CAR_RIPTIDE, 10.0f);
    press(0, SIM_BUTTON_SPECIAL);
    run(POOL_TICKS - 12);
    press(1, SIM_BUTTON_HOP);
    run(60);
    CHECK(seen[SIM_EVENT_BURST] == 1 && seen[SIM_EVENT_THROWN] == 0);
    CHECK(hurt[1] < 0.25f * POOL_DAMAGE);

    // Wrecking the buggy ends it, without a burst.
    duel(CAR_RIPTIDE, 10.0f);
    press(0, SIM_BUTTON_SPECIAL);
    run(20);
    fight_wreck(match(), 0, -1, SIM_BY_FALL, nullptr);
    run(POOL_TICKS + 30);
    CHECK(seen[SIM_EVENT_BURST] == 0 && seen[SIM_EVENT_THROWN] == 0);

    // A wreck lies where it is: nobody pulls it in, nobody throws it.
    duel(CAR_RIPTIDE, 10.0f);
    fight_wreck(match(), 1, -1, SIM_BY_FALL, nullptr);
    run(30);
    b3Vec3 lies = car(1)->position;
    press(0, SIM_BUTTON_SPECIAL);
    run(POOL_TICKS + 5);
    CHECK(car(1)->wrecked > 0 && b3Distance(car(1)->position, lies) < 0.5f);
    CHECK(seen[SIM_EVENT_BURST] == 1 && seen[SIM_EVENT_THROWN] == 0);

    // A hook that it sent back gives the buggy a rope, and no whirlpool.
    meet(CAR_MARLIN, CAR_RIPTIDE, 40.0f);
    press(0, SIM_BUTTON_SPECIAL);
    run(12);
    press(1, SIM_BUTTON_PARRY);
    run(40);
    CHECK(car(1)->hooked == 0);
    run(ROPE_LASTS);
    CHECK(seen[SIM_EVENT_BURST] == 0);
}

static void test_wipeout(void) {
    duel(CAR_KAHUNA, 12.0f);
    put(2, -20.0f, 0.0f, 0.0f);
    put(3, 60.0f, 0.0f, 0.0f); // it doesn't get that far
    press(0, SIM_BUTTON_SPECIAL);
    CHECK(seen[SIM_EVENT_SPECIAL] == 1 && last[SIM_EVENT_SPECIAL].other == CAR_SPECIAL_WIPEOUT);
    run(20);
    CHECK(hurt[1] == 0.0f); // it is on its way
    float reach = special_get_wave(car(0)), highest = 0.0f;
    CHECK(reach > 6.0f && reach < 12.0f);
    float left = special_get_left(car(0));
    in[0].drive = 127; // the wave stays where it began, whatever the car does
    in[0].steer = 127;
    for (int t = 0; t < 90; ++t) {
        run(1);
        highest = b3MaxFloat(highest, car(1)->position.y);
        CHECK(special_get_left(car(0)) <= left);
        left = special_get_left(car(0));
    }
    printf("the wave: %.0f and %.0f, up to %.1f m\n", (double)hurt[1], (double)hurt[2],
           (double)highest);
    CHECK(seen[SIM_EVENT_THROWN] == 2); // each of them once
    CHECK(hurt[1] > hurt[2] && hurt[2] > 0.4f * WAVE_DAMAGE);
    CHECK(hurt[0] == 0.0f && hurt[3] == 0.0f);
    CHECK(highest > 1.2f);
    CHECK(car(1)->position.z > 14.0f && car(2)->position.x < -22.0f);
    CHECK(car(1)->last_by == 0); // off the pier, that counts
    CHECK(special_get_wave(car(0)) == 0.0f && car(0)->special_left == 0);

    // Whoever hops at the right moment lets it roll through underneath.
    duel(CAR_KAHUNA, 15.0f);
    press(0, SIM_BUTTON_SPECIAL);
    run(22);
    press(1, SIM_BUTTON_HOP);
    run(80);
    CHECK(seen[SIM_EVENT_THROWN] == 0 && hurt[1] == 0.0f);

    // A hook that it sent back gives the van a rope, and no wave.
    meet(CAR_MARLIN, CAR_KAHUNA, 40.0f);
    press(0, SIM_BUTTON_SPECIAL);
    run(12);
    press(1, SIM_BUTTON_PARRY);
    run(40);
    CHECK(car(1)->hooked == 0);
    for (int t = 0; t < ROPE_LASTS; ++t) {
        run(1);
        CHECK(special_get_wave(car(1)) == 0.0f);
    }
    CHECK(seen[SIM_EVENT_THROWN] == 0);

    // It rolls past a wreck in its way.
    duel(CAR_KAHUNA, 12.0f);
    fight_wreck(match(), 1, -1, SIM_BY_FALL, nullptr);
    run(30);
    press(0, SIM_BUTTON_SPECIAL);
    run(WAVE_TICKS + 5);
    CHECK(car(1)->wrecked > 0 && seen[SIM_EVENT_THROWN] == 0);

    // A wreck's wave is gone, and the next one throws everybody again.
    duel(CAR_KAHUNA, 15.0f);
    press(0, SIM_BUTTON_SPECIAL);
    fight_wreck(match(), 0, -1, SIM_BY_FALL, nullptr);
    CHECK(special_get_wave(car(0)) == 0.0f);
    run(60);
    CHECK(seen[SIM_EVENT_THROWN] == 0);
    duel(CAR_KAHUNA, 15.0f);
    for (int n = 1; n <= 2; ++n) {
        put(1, 0.0f, 15.0f, 0.0f);
        car(0)->special = 1.0f;
        run(30);
        press(0, SIM_BUTTON_SPECIAL);
        run(WAVE_TICKS + 60);
        CHECK(seen[SIM_EVENT_THROWN] == n);
    }
}

int main(void) {
    test_ready_again();
    test_harpoon();
    test_harpoon_misses();
    test_harpoon_takes_the_blame();
    test_harpoon_round_a_corner();
    test_harpoon_holds_back();
    test_harpoon_and_the_end();
    test_placed_back();
    test_parry_with_a_ball();
    test_pips();
    test_ball();
    test_afterburn();
    test_afterburn_rams();
    test_wipeout();
    test_undertow();
    test_sunroof();
    test_compactor();
    return check_report();
}
