// YOUR GAME: start here
//
// test_game.c — tests for the game, with no browser: the runtime's headless.c
// plays the page and the renderer, the runtime steps, and the tests read back
// the state and what was sent.

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "game/game.h"
#include "runtime/bridge.h"
#include "runtime/check.h"
#include "runtime/headless.h"
#include "runtime/runtime.h"

constexpr float DT = 1.0f / (float)APP_STEP_HZ;
constexpr float REACH = ARENA_HALF - BOX_HALF;

typedef struct fixture {
    bridge_header *bridge;
    runtime_state runtime;
    headless_outbox outbox;
} fixture;

static void run(fixture *f, float seconds) {
    int steps = (int)(seconds * (float)APP_STEP_HZ + 0.5f);
    for (int i = 0; i < steps; ++i) {
        runtime_step(&f->runtime, DT);
        headless_drain(f->bridge, &f->outbox);
    }
}

static fixture *fixture_new(void) {
    fixture *f = calloc(1, sizeof *f);
    f->bridge = bridge_create((float)APP_STEP_HZ);
    runtime_init(&f->runtime, f->bridge, 1);
    game_headless_scene(f->bridge, false);
    run(f, 0.1f);
    return f;
}

static void fixture_free(fixture *f) {
    runtime_destroy(&f->runtime);
    bridge_destroy(f->bridge);
    free(f);
}

static void test_the_box_is_bound_and_rests(void) {
    fixture *f = fixture_new();
    CHECK(runtime_scene_ready(&f->runtime));
    CHECK(f->outbox.binds == 1);
    run(f, 1.0f);
    CHECK_NEAR(f->runtime.game.position.x, 0.0f, 0.0);
    CHECK_NEAR(f->runtime.game.position.z, 0.0f, 0.0);
    fixture_free(f);
}

static void test_keys_move_it_and_it_stops(void) {
    fixture *f = fixture_new();
    headless_key(f->bridge, BRIDGE_KEY_W, true); // up the screen: -z
    run(f, 0.5f);
    CHECK(f->runtime.game.position.z < -2.0f);
    CHECK_NEAR(f->runtime.game.velocity.z, -BOX_SPEED, 1e-4);
    // What the renderer is told is where the box is.
    CHECK_NEAR(f->runtime.bodies[SLOT_BOX].position.z, f->runtime.game.position.z, 0.0);
    headless_key(f->bridge, BRIDGE_KEY_W, false);
    run(f, 0.5f);
    CHECK_NEAR(f->runtime.game.velocity.z, 0.0f, 0.0);
    CHECK_NEAR(f->runtime.game.position.x, 0.0f, 0.0);
    fixture_free(f);
}

static void test_diagonals_are_no_faster(void) {
    fixture *f = fixture_new();
    headless_key(f->bridge, BRIDGE_KEY_D, true);
    headless_key(f->bridge, BRIDGE_KEY_DOWN, true);
    run(f, 0.5f);
    vec3 v = f->runtime.game.velocity;
    CHECK(v.x > 0.0f && v.z > 0.0f);
    CHECK_NEAR(v.x * v.x + v.z * v.z, BOX_SPEED * BOX_SPEED, 1e-2);
    fixture_free(f);
}

static void test_the_arena_holds_it_and_r_resets(void) {
    fixture *f = fixture_new();
    headless_stick(f->bridge, 1.0f, 0.0f); // the touch stick steers too
    run(f, 5.0f);
    CHECK_NEAR(f->runtime.game.position.x, REACH, 0.0);
    headless_stick(f->bridge, 0.0f, 0.0f);
    headless_key(f->bridge, BRIDGE_KEY_R, true);
    run(f, 0.1f);
    CHECK_NEAR(f->runtime.game.position.x, 0.0f, 0.0);
    fixture_free(f);
}

// The rule the whole game rests on: same start, same moves, same game.
static void test_same_moves_same_game(void) {
    static const uint32_t keys[] = {BRIDGE_KEY_W, BRIDGE_KEY_D, BRIDGE_KEY_S, BRIDGE_KEY_A};
    fixture *a = fixture_new();
    fixture *b = fixture_new();
    for (int i = 0; i < 200; ++i) {
        uint32_t key = keys[(i * 7 / 3) % 4];
        bool down = i % 3 != 0;
        headless_key(a->bridge, key, down);
        headless_key(b->bridge, key, down);
        run(a, 0.05f);
        run(b, 0.05f);
        CHECK(memcmp(&a->runtime.game, &b->runtime.game, sizeof(game_state)) == 0);
    }
    fixture_free(a);
    fixture_free(b);
}

int main(void) {
    test_the_box_is_bound_and_rests();
    test_keys_move_it_and_it_stops();
    test_diagonals_are_no_faster();
    test_the_arena_holds_it_and_r_resets();
    test_same_moves_same_game();
    return check_report();
}
