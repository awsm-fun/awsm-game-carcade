// RUNTIME: shared by every game; your game goes in app/src/game/ and dom/game.js
//
// Tests for fixed_step.c and frame_clock.c: frame times in, whole steps out, each
// snapshot stamped with the moment its step stands for. No scene is ever described,
// so of your game's hooks only game_init runs: this holds whatever the game
// is.

#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>

#include "game/game.h"
#include "runtime/bridge.h"
#include "runtime/check.h"
#include "runtime/fixed_step.h"
#include "runtime/frame_clock.h"
#include "runtime/runtime.h"

// Snapshot `step`, as the renderer would find it: step N is in ring entry
// N & (count - 1).
static bridge_snapshot_header *snapshot_of(bridge_header *bridge, uint32_t step) {
    unsigned char *base = (unsigned char *)bridge + bridge->snapshot_offset;
    return (bridge_snapshot_header *)(void *)(base + (step & (bridge->snapshot_count - 1u)) *
                                                         bridge->snapshot_stride);
}

static void test_snapshot_times_follow_the_accumulator(void) {
    // Each snapshot carries the moment its step stands for: the newest one
    // of a burst `now - leftover`, the ones before it a step apart. Ten
    // seconds of 60 Hz frames must not let that drift against the frame
    // times by even one microsecond per frame.
    bridge_header *bridge = bridge_create((float)APP_STEP_HZ);
    runtime_state *runtime = calloc(1, sizeof *runtime); // large: not on the stack
    runtime_init(runtime, bridge);
    fixed_step clock_state = {0};
    const double start_ms = 4'294'000.0; // the clock wraps (at 2^32 µs) during the run
    const double frame_ms = 1000.0 / 60.0;
    const double step_us = 1e6 / (double)APP_STEP_HZ;
    const double steps_per_frame = (double)APP_STEP_HZ / 60.0;
    (void)fixed_step_advance(&clock_state, runtime, start_ms); // starts the clock
    for (int frame = 1; frame <= 600; ++frame) {
        double now_ms = start_ms + frame * frame_ms;
        uint32_t steps = fixed_step_advance(&clock_state, runtime, now_ms);
        CHECK_NEAR(steps, steps_per_frame, 1.0);
        if (runtime->step < 2) {
            continue; // nothing (or no pair) published yet
        }
        uint32_t now_us = (uint32_t)llround(now_ms * 1000.0);
        uint32_t newest = snapshot_of(bridge, atomic_load(&bridge->latest_step))->time_us;
        // `now - leftover`: behind the frame time by less than one step.
        int32_t behind = (int32_t)(now_us - newest);
        CHECK(behind >= 0 && behind <= (int32_t)(step_us + 1.0));
        CHECK_NEAR((double)behind, clock_state.accumulator_ms * 1000.0, 1.0);
        // The step before it, exactly one step earlier.
        uint32_t previous = snapshot_of(bridge, runtime->step - 1u)->time_us;
        CHECK_NEAR((double)(int32_t)(newest - previous), step_us, 1.0);
    }
    CHECK_NEAR(runtime->step, 10.0 * (double)APP_STEP_HZ, 1.0); // 10 s
    free(runtime);
    bridge_destroy(bridge);
}

// In slow motion there are fewer steps, further apart, and the moment the renderer draws
// (a step before the frame) is never later than the newest of them.
static void test_slow_motion(void) {
    bridge_header *bridge = bridge_create((float)APP_STEP_HZ);
    runtime_state *runtime = calloc(1, sizeof *runtime);
    runtime_init(runtime, bridge);
    fixed_step clock_state = {0};
    const double frame_ms = 1000.0 / 144.0, step_us = 1e6 / (double)APP_STEP_HZ;
    (void)fixed_step_advance(&clock_state, runtime, 1000.0);
    uint32_t steps[3] = {0};
    static const float RATES[3] = {1.0f, 0.25f, 1.0f};
    double now_ms = 1000.0;
    for (int part = 0; part < 3; ++part) {
        runtime_set_rate(runtime, RATES[part]);
        for (int frame = 0; frame < 288; ++frame) { // 2 s
            now_ms += frame_ms;
            steps[part] += fixed_step_advance(&clock_state, runtime, now_ms);
            if (runtime->step < 2) {
                continue;
            }
            uint32_t newest = snapshot_of(bridge, runtime->step)->time_us;
            uint32_t before = snapshot_of(bridge, runtime->step - 1u)->time_us;
            double drawn_us = now_ms * 1000.0 - step_us;
            CHECK((double)newest >= drawn_us - 1.0);
            CHECK((double)before <= drawn_us + 1.0);
        }
    }
    CHECK_NEAR(steps[0], 2.0 * (double)APP_STEP_HZ, 1.0);
    CHECK_NEAR(steps[1], 0.5 * (double)APP_STEP_HZ, 1.0);
    CHECK_NEAR(steps[2], 2.0 * (double)APP_STEP_HZ, 4.0);
    free(runtime);
    bridge_destroy(bridge);
}

// The renderer's frame times wrap every 71 minutes, and a tab can be hidden for any
// length of time: right after it the clock is right, and goes on.
static void test_the_clock_after_any_absence(void) {
    for (int minutes = 0; minutes <= 300; minutes += 3) {
        frame_clock clock = {.period_ms = 1000.0 / 60.0};
        const int64_t start = 1'782'000'000'000'000; // about now, in microseconds
        int64_t own = start;
        for (int frame = 0; frame < 120; ++frame) {
            own += 16'667;
            frame_clock_frame(&clock, (uint32_t)(own - 300), own);
        }
        CHECK(clock.now_us == own - 300);
        own += minutes * 60 * INT64_C(1'000'000);
        for (int frame = 0; frame < 3; ++frame) {
            own += 16'667;
            frame_clock_frame(&clock, (uint32_t)(own - 300), own);
            CHECK(clock.now_us == own - 300 && clock.frame_us == own - 300);
        }
        CHECK_NEAR(clock.period_ms, 16.667, 0.1);
        // Between frames it goes by this thread's own clock, and never back.
        frame_clock_advance(&clock, own + 5000);
        frame_clock_frame(&clock, (uint32_t)(own + 4000), own + 5100);
        CHECK(clock.now_us == own + 5000 && clock.frame_us == own + 4000);
    }
}

int main(void) {
    test_the_clock_after_any_absence();
    test_snapshot_times_follow_the_accumulator();
    test_slow_motion();
    return check_report();
}
