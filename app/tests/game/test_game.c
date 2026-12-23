// test_game.c — the game around the match, with no browser: the runtime's
// headless.c plays the page and the renderer, the runtime steps, and the tests
// read back the state and what was sent.

#include <math.h>
#include <stdint.h>
#include <stdlib.h>

#include "game/game.h"
#include "runtime/bridge.h"
#include "runtime/check.h"
#include "runtime/headless.h"
#include "runtime/runtime.h"

typedef struct fixture {
    bridge_header *bridge;
    runtime_state runtime;
    headless_outbox outbox;
} fixture;

static void run(fixture *f, float seconds) {
    int steps = (int)(seconds * (float)APP_STEP_HZ + 0.5f);
    for (int i = 0; i < steps; ++i) {
        runtime_step(&f->runtime, 1.0f / (float)APP_STEP_HZ);
        headless_drain(f->bridge, &f->outbox);
    }
}

static fixture *fixture_new(void) {
    fixture *f = calloc(1, sizeof *f);
    f->bridge = bridge_create((float)APP_STEP_HZ);
    runtime_init(&f->runtime, f->bridge);
    game_headless_scene(f->bridge, false);
    run(f, 0.5f);
    return f;
}

static void fixture_free(fixture *f) {
    bridge_destroy(f->bridge);
    free(f);
}

static const sim_car *me(const fixture *f) {
    return &sim_get()->cars[f->runtime.game.me];
}

static vec3 slot_position(const fixture *f, int slot) {
    return runtime_get_slot(&f->runtime, (uint32_t)slot)->position;
}

static void test_everything_that_moves_is_drawn(void) {
    fixture *f = fixture_new();
    const sim_match *match = sim_get();
    CHECK((int)f->outbox.spawns == SIM_CARS * (1 + SIM_WHEELS) + match->prop_count);
    run(f, 0.5f);
    for (int c = 0; c < SIM_CARS; ++c) {
        CHECK_NEAR(slot_position(f, SLOT_CARS + c).x, match->cars[c].position.x, 0.0);
        for (int w = 0; w < SIM_WHEELS; ++w) {
            // Standing still, the bottom of a wheel is where the ground is.
            const car_spec *spec = car_get_spec(match->cars[c].kind);
            float bottom =
                slot_position(f, SLOT_WHEELS + c * SIM_WHEELS + w).y - spec->wheel_radius;
            CHECK_NEAR(bottom, match->cars[c].wheels[w].contact.y, 0.03);
        }
    }
    fixture_free(f);
}

static void test_keys_and_sticks_drive(void) {
    fixture *f = fixture_new();
    headless_key(f->bridge, BRIDGE_KEY_FORWARD, true);
    run(f, 0.7f);
    CHECK(me(f)->speed > 5.0f);
    headless_key(f->bridge, BRIDGE_KEY_FORWARD, false);
    headless_key(f->bridge, BRIDGE_KEY_BACK, true);
    run(f, 1.5f);
    CHECK(me(f)->speed < -2.0f);
    headless_key(f->bridge, BRIDGE_KEY_BACK, false);
    headless_stick(f->bridge, -1.0f, 1.0f); // a gamepad: left, full throttle
    run(f, 0.3f);
    CHECK(me(f)->steer < -0.9f);
    CHECK(me(f)->drive > 0.9f);
    fixture_free(f);
}

// Behind the car, looking its way, and never inside a wall or under the deck.
static void test_the_camera_follows(void) {
    fixture *f = fixture_new();
    headless_key(f->bridge, BRIDGE_KEY_FORWARD, true);
    uint32_t s = 9;
    for (int i = 0; i < 240; ++i) {
        s = s * 1664525u + 1013904223u;
        headless_stick(f->bridge, (float)(s >> 24) / 127.5f - 1.0f, 0.0f);
        run(f, 0.25f);
        const view_camera *camera = runtime_get_camera(&f->runtime);
        b3Vec3 at = me(f)->position;
        vec3 off = vec3_sub(camera->eye, (vec3){at.x, at.y, at.z});
        CHECK(isfinite(off.x) && isfinite(off.y) && isfinite(off.z));
        CHECK(vec3_length(off) < 14.0f);
        float fraction;
        b3Vec3 normal, head = {at.x, f->runtime.game.follow.height + 1.25f, at.z};
        b3Vec3 eye = {camera->eye.x, camera->eye.y, camera->eye.z};
        CHECK(!sim_look(head, b3Sub(eye, head), &fraction, &normal));
    }
    fixture_free(f);
}

int main(void) {
    test_everything_that_moves_is_drawn();
    test_keys_and_sticks_drive();
    test_the_camera_follows();
    return check_report();
}
