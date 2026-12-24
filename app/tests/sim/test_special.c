// test_special.c — the special moves, on the flat proving ground: the harpoon,
// the pips, the wrecking ball and the burning road.

#include <stdio.h>

#include "runtime/check.h"
#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/sim.h"
#include "sim/special.h"
#include "sim/tuning.h"

static sim_input in[SIM_CARS];
static int seen[32];
static sim_event last[32];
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
    for (int i = 0; i < 32; ++i) {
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

int main(void) {
    test_ready_again();
    test_harpoon();
    test_harpoon_misses();
    test_harpoon_takes_the_blame();
    test_harpoon_round_a_corner();
    test_harpoon_and_the_end();
    test_placed_back();
    test_parry_with_a_ball();
    test_pips();
    test_ball();
    test_afterburn();
    test_afterburn_rams();
    return check_report();
}
