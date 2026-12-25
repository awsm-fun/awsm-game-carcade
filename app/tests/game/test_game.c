// test_game.c — the game around the match, with no browser: the runtime's
// headless.c plays the page and the renderer, the runtime steps, and the tests
// read back the state and what was sent.

#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "game/game.h"
#include "game/hud.h"
#include "game/tempo.h"
#include "runtime/bridge.h"
#include "runtime/check.h"
#include "runtime/headless.h"
#include "runtime/runtime.h"
#include "sim/boss.h"
#include "sim/crane.h"
#include "sim/drive.h"
#include "sim/lift.h"
#include "sim/runaway.h"
#include "sim/storm.h"
#include "sim/tram.h"
#include "sim/tuning.h"
#include "sim/wheel.h"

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

// Driving, alone: no bots, no clock.
static fixture *fixture_driving(void) {
    fixture *f = fixture_new();
    headless_menu(f->bridge, GAME_MENU_PLAY, 1);
    run(f, 0.1f);
    sim_start(&(sim_setup){.arena = ARENA_BOARDWALK, .seed = 1});
    f->runtime.game.follow.settled = false;
    run(f, 0.5f);
    return f;
}

// One of the numbers the page reads.
static float hud(const fixture *f, int index) {
    bridge_hud *block = (bridge_hud *)(void *)((unsigned char *)f->bridge + f->bridge->hud_offset);
    uint32_t bits = atomic_load(&block->words[index]);
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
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
    CHECK((int)f->outbox.spawns >=
          SIM_CARS * (1 + SIM_WHEELS) + match->prop_count + match->pickup_count);
    fixture_free(f);
    f = fixture_driving();
    run(f, 0.5f);
    for (int c = 0; c < SIM_CARS; ++c) {
        CHECK_NEAR(slot_position(f, SLOT_CARS + c).x, match->cars[c].position.x, 0.0);
        CHECK_NEAR(slot_position(f, SLOT_FITTINGS + c).x, match->cars[c].position.x, 0.0);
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

static void test_a_new_match_puts_the_old_one_away(void) {
    fixture *f = fixture_new();
    headless_menu(f->bridge, GAME_MENU_PLAY, 1);
    run(f, 0.1f);
    int shown = 0;
    for (int i = 0; i < GAME_SLOT_COUNT; ++i) {
        shown += runtime_get_slot(&f->runtime, (uint32_t)i)->active ? 1 : 0;
    }
    CHECK((int)f->outbox.spawns - (int)f->outbox.despawns == shown);
    fixture_free(f);
}

static void test_keys_and_sticks_drive(void) {
    fixture *f = fixture_driving();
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
    fixture *f = fixture_driving();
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
        // A car in the sea sinks, and the camera stays above the water.
        float fall = arena_get_spec(sim_get()->arena)->fall;
        CHECK(vec3_length(off) < 14.0f || at.y < fall);
        CHECK(camera->eye.y > fall + 2.0f);
        float fraction;
        b3Vec3 normal, head = {at.x, f->runtime.game.follow.height + 1.25f, at.z};
        b3Vec3 eye = {camera->eye.x, camera->eye.y, camera->eye.z};
        CHECK(!sim_look(head, b3Sub(eye, head), &fraction, &normal));
    }
    fixture_free(f);
}

static void test_screens(void) {
    fixture *f = fixture_new();
    // The title: four bots, no clock.
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_TITLE);
    CHECK(sim_get()->cars[0].bot.skill > 0);
    headless_key(f->bridge, BRIDGE_KEY_PAUSE, true); // nothing to pause
    headless_key(f->bridge, BRIDGE_KEY_PAUSE, false);
    run(f, 0.1f);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_TITLE);

    headless_menu(f->bridge, GAME_MENU_PLAY, 3);
    run(f, 0.1f);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_PLAY);
    CHECK((int)hud(f, GAME_HUD_PHASE) == SIM_PHASE_COUNTDOWN);
    CHECK(sim_get()->cars[0].bot.skill == 0 && sim_get()->cars[3].bot.skill == 3);
    run(f, 4.0f);
    CHECK((int)hud(f, GAME_HUD_PHASE) == SIM_PHASE_PLAY);

    // In a pause nothing moves, not even the scene's own clock.
    headless_key(f->bridge, BRIDGE_KEY_PAUSE, true);
    headless_key(f->bridge, BRIDGE_KEY_PAUSE, false);
    run(f, 0.1f);
    uint32_t tick = sim_get()->tick;
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_PAUSED);
    CHECK_NEAR(f->outbox.last_clock, 0.0, 0.0);
    run(f, 1.0f);
    CHECK(sim_get()->tick == tick);
    headless_menu(f->bridge, GAME_MENU_RESUME, 0);
    run(f, 1.0f);
    CHECK(sim_get()->tick > tick + 50);
    CHECK_NEAR(f->outbox.last_clock, 1.0, 0.0);

    // The end of the match, its boss, and the end of that; then the results, and another.
    for (int i = 0; i < 2; ++i) {
        sim_match *match = (sim_match *)(uintptr_t)sim_get();
        match->phase = SIM_PHASE_PLAY;
        match->clock = 30;
        run(f, 1.5f);
        CHECK((int)hud(f, GAME_HUD_PHASE) == SIM_PHASE_OVER);
        CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_PLAY);
        run(f, 2.0f);
    }
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_RESULTS);
    float before = hud(f, GAME_HUD_MATCH);
    headless_menu(f->bridge, GAME_MENU_RESTART, 0);
    run(f, 0.1f);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_PLAY);
    CHECK_NEAR(hud(f, GAME_HUD_MATCH), before + 1.0f, 0.0);
    fixture_free(f);
}

// Which scene the renderer was told to load, and its answer: `loads`, or none.
static void answer(fixture *f, const char *asked, const char *loads) {
    CHECK(strcmp(f->outbox.last_scene, asked) == 0);
    CHECK(!runtime_scene_ready(&f->runtime));
    headless_scene_begin(f->bridge, false, loads);
    headless_scene_ready(f->bridge, 0);
    run(f, 0.1f);
}

// Whoever is quicker than the scene doesn't have to press twice.
static void test_play_while_loading(void) {
    fixture *f = calloc(1, sizeof *f);
    f->bridge = bridge_create((float)APP_STEP_HZ);
    runtime_init(&f->runtime, f->bridge);
    run(f, 0.1f);
    headless_menu(f->bridge, GAME_MENU_PLAY, 3);
    run(f, 0.1f);
    CHECK(!runtime_scene_ready(&f->runtime));
    game_headless_scene(f->bridge, false);
    run(f, 0.1f);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_PLAY && sim_get()->cars[1].bot.skill == 3);
    CHECK((int)hud(f, GAME_HUD_STAGE) == 1 && (int)hud(f, GAME_HUD_STAGES) == 4); // a whole run
    // Only that once: the next scene opens on the title.
    headless_menu(f->bridge, GAME_MENU_TITLE, 0);
    run(f, 0.1f);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_TITLE);
    game_headless_scene(f->bridge, false);
    run(f, 0.1f);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_TITLE);
    fixture_free(f);
}

static void test_another_arena(void) {
    fixture *f = fixture_new();
    // Choosing loads nothing yet: the title goes on where it is.
    headless_menu(f->bridge, GAME_MENU_ARENA, ARENA_PROVING);
    headless_menu(f->bridge, GAME_MENU_TITLE, 0);
    run(f, 0.1f);
    CHECK(f->outbox.reloads == 0 && sim_get()->arena == ARENA_BOARDWALK);

    // Playing does, and the match starts when the scene is there.
    headless_menu(f->bridge, GAME_MENU_PLAY, 3);
    run(f, 0.1f);
    CHECK(f->outbox.reloads == 1);
    headless_menu(f->bridge, GAME_MENU_PLAY, 3); // impatient
    run(f, 0.5f);
    CHECK(f->outbox.reloads == 1);
    answer(f, "proving", "proving");
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_PLAY);
    CHECK(sim_get()->arena == ARENA_PROVING && sim_get()->cars[3].bot.skill == 3);
    CHECK(!runtime_get_slot(&f->runtime, SLOT_WHEEL)->active); // it stays on the pier

    // Again, and the title behind it: the same arena, and nothing to load.
    headless_menu(f->bridge, GAME_MENU_RESTART, 0);
    run(f, 0.1f);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_PLAY && sim_get()->arena == ARENA_PROVING);
    headless_menu(f->bridge, GAME_MENU_TITLE, 0);
    run(f, 0.1f);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_TITLE && sim_get()->arena == ARENA_PROVING);
    CHECK(f->outbox.reloads == 1);

    // And back.
    headless_menu(f->bridge, GAME_MENU_ARENA, ARENA_BOARDWALK);
    headless_menu(f->bridge, GAME_MENU_PLAY, 1);
    run(f, 0.1f);
    answer(f, "scene", "scene");
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_PLAY && sim_get()->arena == ARENA_BOARDWALK);
    CHECK(runtime_get_slot(&f->runtime, SLOT_WHEEL)->active);
    fixture_free(f);
}

// Ends the match with that many points for me, and waits for the results.
static void finish(fixture *f, int score) {
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    match->phase = SIM_PHASE_PLAY;
    match->clock = 1;
    for (int c = 0; c < SIM_CARS; ++c) {
        match->cars[c].health = 1.0e6f; // and nobody is wrecked in the last moment
        match->cars[c].score = c == f->runtime.game.me ? score : 0;
    }
    run(f, 3.0f);
}

static void check_stage(const fixture *f, int stage, int score, int next) {
    CHECK((int)hud(f, GAME_HUD_STAGE) == stage && (int)hud(f, GAME_HUD_STAGES) == 4);
    CHECK((int)hud(f, GAME_HUD_RUN_SCORE) == score && (int)hud(f, GAME_HUD_NEXT_ARENA) == next);
}

// How many of the arena's own things are drawn.
static int boss_parts(const fixture *f) {
    int count = 0;
    for (int i = 0; i < GAME_BOSS_PARTS; ++i) {
        count += runtime_get_slot(&f->runtime, (uint32_t)(SLOT_BOSS + i))->active ? 1 : 0;
    }
    return count;
}

// The Drydock's boss is its crane, with a cab, a shutter and three lamps.
static void test_the_lift(fixture *f) {
    CHECK((int)hud(f, GAME_HUD_BOSS) == SIM_BOSS_LIFT && boss_parts(f) == 0);
    CHECK(runtime_get_slot(&f->runtime, SLOT_CABIN)->active);
    finish(f, 150);
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    sim_boss *boss = &match->boss;
    CHECK(hud(f, GAME_HUD_BOSS_HERE) == 1.0f && boss->kind == SIM_BOSS_LIFT);
    CHECK(boss_parts(f) == 2);                                 // its lamps are behind the shutter
    CHECK(!runtime_get_slot(&f->runtime, SLOT_CABIN)->active); // it has its own
    CHECK(!runtime_get_slot(&f->runtime, SLOT_MARK)->active);
    // Its light goes where it goes, and the shutter rolls up when it opens.
    match->phase = SIM_PHASE_PLAY;
    run(f, 0.1f);
    const runtime_slot *shutter = runtime_get_slot(&f->runtime, SLOT_BOSS + 1);
    const runtime_slot *light = runtime_get_slot(&f->runtime, SLOT_BOSS + 2 + BOSS_LIVES);
    float shut = shutter->position.y;
    CHECK(light->active && fabsf(light->position.x - boss->at.x) < 0.01f);
    CHECK(fabsf(runtime_get_slot(&f->runtime, SLOT_MAGNET)->position.x - boss->at.x) < 0.01f);
    boss->shut = 0;
    run(f, 0.9f);
    CHECK(shutter->position.y > shut + 1.5f && boss_parts(f) == 2 + BOSS_LIVES + 1);
    // Who hangs from it is told where the lamps are, and nobody else.
    CHECK(hud(f, GAME_HUD_LAMP) == 0.0f);
    boss->holds = 0;
    boss->state = SIM_BOSS_CARRIES;
    boss->ticks = boss->whole = 100;
    boss->from = boss->to = boss->at;
    crane_take(match, 0, boss->at);
    run(f, 0.05f);
    CHECK(hud(f, GAME_HUD_LAMP) == 1.0f && !light->active);
    // To the right of the nose is more than 0, to the left less, as with every arrow.
    for (int side = -1; side <= 1; side += 2) {
        sim_car *me = &match->cars[0];
        b3Vec3 lamp = lift_lamp(boss, 1), to = b3Sub(lamp, me->position);
        // From straight ahead it is turned away by 1 rad, so the lamps are on the other side.
        car_place(me, me->position, arena_yaw(b3Atan2(to.x, to.z) + (float)side));
        run(f, 1.5f / (float)APP_STEP_HZ);
        b3Vec3 right = b3Cross(car_nose(me), b3Vec3_axisY);
        float there = b3Dot(right, b3Sub(lift_lamp(boss, 1), me->position));
        CHECK(there * (float)side > 1.0f && hud(f, GAME_HUD_LAMP_AT) * (float)side > 0.5f);
    }
    // A lamp that is broken is gone, and one that isn't comes back with a rewind.
    boss->hit = 2;
    run(f, 0.05f);
    CHECK(boss_parts(f) == 1 + BOSS_LIVES);
    boss->hit = 0;
    run(f, 0.05f);
    CHECK(boss_parts(f) == 2 + BOSS_LIVES);
    finish(f, 50);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_RESULTS);
}

// Arcade goes through all arenas, and the points add up.
static void test_arcade(void) {
    fixture *f = fixture_new();
    CHECK((int)hud(f, GAME_HUD_STAGE) == 0); // the title is no stage
    headless_menu(f->bridge, GAME_MENU_PLAY, 2);
    run(f, 0.1f);
    CHECK(sim_get()->length == 3 * 60 * SIM_HZ);
    check_stage(f, 1, 0, ARENA_DRYDOCK);
    headless_menu(f->bridge, GAME_MENU_NEXT, 0); // not before it is over
    run(f, 0.1f);
    check_stage(f, 1, 0, ARENA_DRYDOCK);

    // Then the Boardwalk's boss, with the same rivals, and what everyone has stays.
    CHECK((int)hud(f, GAME_HUD_BOSS) == SIM_BOSS_CLAW && hud(f, GAME_HUD_BOSS_HERE) == 0.0f);
    int kinds[SIM_CARS], tempers[SIM_CARS];
    for (int c = 0; c < SIM_CARS; ++c) {
        kinds[c] = sim_get()->cars[c].kind;
        tempers[c] = sim_get()->cars[c].bot.temper;
    }
    finish(f, 300);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_PLAY && hud(f, GAME_HUD_BOSS_HERE) == 1.0f);
    CHECK(sim_get()->boss.kind == SIM_BOSS_CLAW && sim_get()->length == 2 * 60 * SIM_HZ);
    CHECK(
        !runtime_get_slot(&f->runtime, SLOT_WHEEL)->active); // the sea has it, and what hung on it
    CHECK(!runtime_get_slot(&f->runtime, SLOT_GONDOLAS)->active);
    CHECK((int)hud(f, GAME_HUD_CARS + GAME_HUD_CAR_SCORE) == 300);
    CHECK((int)hud(f, GAME_HUD_LEADER) == 0 && sim_get()->cars[3].bot.skill == 1);
    for (int c = 0; c < SIM_CARS; ++c) {
        CHECK(sim_get()->cars[c].kind == kinds[c]);
        CHECK(c == 0 || sim_get()->cars[c].bot.temper == tempers[c]);
    }
    check_stage(f, 1, 0, ARENA_DRYDOCK);
    finish(f, 100);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_RESULTS);
    run(f, 1.0f);
    check_stage(f, 1, 400, ARENA_DRYDOCK); // counted once
    CHECK((int)hud(f, GAME_HUD_CARS + GAME_HUD_CAR_SCORE) == 400);
    CHECK(f->outbox.reloads == 0);
    headless_menu(f->bridge, GAME_MENU_NEXT, 0);
    run(f, 0.1f);
    // The page sends its settings again with each scene.
    headless_menu(f->bridge, GAME_MENU_ARENA, ARENA_BOARDWALK);
    answer(f, "drydock", "drydock");
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_PLAY && sim_get()->arena == ARENA_DRYDOCK);
    CHECK(sim_get()->cars[0].score == 0 && sim_get()->cars[3].bot.skill == 2);
    CHECK((int)hud(f, GAME_HUD_CARS + GAME_HUD_CAR_SCORE) == 0); // each stage from nothing
    check_stage(f, 2, 400, ARENA_GLADEPORT);

    test_the_lift(f);
    check_stage(f, 2, 600, ARENA_GLADEPORT);
    headless_menu(f->bridge, GAME_MENU_NEXT, 0);
    run(f, 0.1f);
    answer(f, "gladeport", "gladeport");
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_PLAY && sim_get()->arena == ARENA_GLADEPORT);
    check_stage(f, 3, 600, ARENA_NEON_MILE);

    // Nobody waits there: straight to the results, and on.
    CHECK((int)hud(f, GAME_HUD_BOSS) == SIM_BOSS_NONE && boss_parts(f) == 0);
    finish(f, 50);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_RESULTS);
    check_stage(f, 3, 650, ARENA_NEON_MILE);
    headless_menu(f->bridge, GAME_MENU_NEXT, 0);
    run(f, 0.1f);
    answer(f, "neon_mile", "neon_mile");
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_PLAY && sim_get()->arena == ARENA_NEON_MILE);
    check_stage(f, 4, 650, -1);

    // Here it is the front of the tram, and the signs that stop it.
    CHECK((int)hud(f, GAME_HUD_BOSS) == SIM_BOSS_RUNAWAY && hud(f, GAME_HUD_BOSS_HERE) == 0.0f);
    CHECK(boss_parts(f) == 0);
    finish(f, 250);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_PLAY && hud(f, GAME_HUD_BOSS_HERE) == 1.0f);
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    CHECK(match->boss.kind == SIM_BOSS_RUNAWAY && match->length == 2 * 60 * SIM_HZ);
    CHECK(boss_parts(f) == 1 + BOSS_LIVES);
    CHECK(!runtime_get_slot(&f->runtime, SLOT_TRAM)->active); // the other one doesn't come
    CHECK(fabsf(runtime_get_slot(&f->runtime, SLOT_GATES)->position.x) > 50.0f); // at the ends
    CHECK(fabsf(runtime_get_slot(&f->runtime, SLOT_GATES)->position.y) < 0.01f); // and shut
    // Its way lies on the street while it charges, and each sign is gone once it was hit.
    match->phase = SIM_PHASE_PLAY;
    match->boss.at = (b3Vec3){-60.0f, 0.0f, 0.0f};
    match->boss.to = (b3Vec3){-30.0f, 0.0f, 0.0f};
    match->boss.way = 0.5f * MATH3D_PI;
    match->boss.state = SIM_BOSS_CHARGES;
    match->boss.fast = 0.0f;
    match->boss.near = 0;
    run(f, 0.05f);
    CHECK(boss_parts(f) > 1 + BOSS_LIVES + 3);
    match->boss.hit = 1;
    boss_turn_to(&match->boss, SIM_BOSS_LIES, 100);
    run(f, 0.05f);
    CHECK(boss_parts(f) == BOSS_LIVES);
    finish(f, 50);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_RESULTS);
    check_stage(f, 4, 950, -1);
    headless_menu(f->bridge, GAME_MENU_NEXT, 0); // that was all
    run(f, 0.1f);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_RESULTS);

    // Again: from the first arena on, with nothing.
    headless_menu(f->bridge, GAME_MENU_RESTART, 0);
    run(f, 0.1f);
    answer(f, "scene", "scene");
    check_stage(f, 1, 0, ARENA_DRYDOCK);
    headless_menu(f->bridge, GAME_MENU_TITLE, 0);
    run(f, 0.1f);
    CHECK((int)hud(f, GAME_HUD_STAGE) == 0 && (int)hud(f, GAME_HUD_NEXT_ARENA) == -1);

    // It can begin with any.
    headless_menu(f->bridge, GAME_MENU_ARENA, ARENA_NEON_MILE);
    headless_menu(f->bridge, GAME_MENU_PLAY, 2);
    run(f, 0.1f);
    answer(f, "neon_mile", "neon_mile");
    check_stage(f, 1, 0, ARENA_BOARDWALK);
    fixture_free(f);
}

// Back to the title while the next stage loads, and Play again: that is a new run.
static void test_a_new_run_while_loading(void) {
    fixture *f = fixture_new();
    headless_menu(f->bridge, GAME_MENU_PLAY, 2);
    run(f, 0.1f);
    finish(f, 200);
    if (hud(f, GAME_HUD_BOSS_HERE) == 1.0f) {
        finish(f, 100);
    }
    headless_menu(f->bridge, GAME_MENU_NEXT, 0);
    run(f, 0.1f);
    headless_menu(f->bridge, GAME_MENU_TITLE, 0);
    headless_menu(f->bridge, GAME_MENU_PLAY, 1);
    run(f, 0.1f);
    answer(f, "drydock", "drydock");
    answer(f, "scene", "scene"); // where a run begins
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_PLAY);
    CHECK((int)hud(f, GAME_HUD_STAGE) == 1 && (int)hud(f, GAME_HUD_RUN_SCORE) == 0);
    CHECK(sim_get()->arena == ARENA_BOARDWALK);
    fixture_free(f);
}

// The next arena can't be downloaded: the stage is played on the Boardwalk, and nobody
// loses the points they have.
static void test_a_stage_that_does_not_load(void) {
    fixture *f = fixture_new();
    headless_menu(f->bridge, GAME_MENU_PLAY, 2);
    run(f, 0.1f);
    finish(f, 200);
    finish(f, 100); // its boss
    headless_menu(f->bridge, GAME_MENU_NEXT, 0);
    run(f, 0.1f);
    answer(f, "drydock", nullptr);
    answer(f, "scene", "scene");
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_PLAY && sim_get()->arena == ARENA_BOARDWALK);
    check_stage(f, 2, 300, ARENA_GLADEPORT);
    CHECK(f->outbox.reloads == 2);
    fixture_free(f);
}

// And if not even that comes, the run ends there: with the results, and what one has.
static void test_a_run_without_a_network(void) {
    for (int first = 0; first < 2; ++first) {
        fixture *f = fixture_new();
        if (first == 1) {
            headless_menu(f->bridge, GAME_MENU_ARENA, ARENA_NEON_MILE);
        }
        headless_menu(f->bridge, GAME_MENU_PLAY, 2);
        run(f, 0.1f);
        if (first == 1) {
            answer(f, "neon_mile", "neon_mile");
        }
        finish(f, 200);
        bool boss = hud(f, GAME_HUD_BOSS_HERE) == 1.0f;
        if (boss) {
            finish(f, 100);
        }
        int points = boss ? 300 : 200;
        CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_RESULTS);
        float match = hud(f, GAME_HUD_MATCH);
        headless_menu(f->bridge, GAME_MENU_NEXT, 0);
        run(f, 0.1f);
        if (first == 0) {
            answer(f, "drydock", nullptr);
        }
        answer(f, "scene", nullptr);
        run(f, 1.0f);
        CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_RESULTS);
        CHECK(hud(f, GAME_HUD_MATCH) != match); // or the page wouldn't show the new ones
        CHECK((int)hud(f, GAME_HUD_STAGE) == 1 && (int)hud(f, GAME_HUD_STAGES) == 1);
        CHECK((int)hud(f, GAME_HUD_RUN_SCORE) == points && hud(f, GAME_HUD_NEXT_ARENA) == -1.0f);
        CHECK((int)hud(f, GAME_HUD_CARS + GAME_HUD_CAR_SCORE) == points);
        fixture_free(f);
    }
}

// The network can fail in the middle.
static void test_an_arena_that_does_not_load(void) {
    fixture *f = fixture_new();
    headless_menu(f->bridge, GAME_MENU_ARENA, ARENA_PROVING);
    headless_menu(f->bridge, GAME_MENU_PLAY, 1);
    run(f, 0.1f);
    answer(f, "proving", nullptr);
    answer(f, "scene", "scene"); // back to the first one, and its title
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_TITLE && sim_get()->arena == ARENA_BOARDWALK);
    fixture_free(f);
}

// Nor does the first one: two tries, and no more. With each scene that begins, the page
// sends its settings again.
static void test_no_arena_loads(void) {
    fixture *f = fixture_new();
    headless_menu(f->bridge, GAME_MENU_ARENA, ARENA_PROVING);
    for (uint32_t play = 1; play <= 2; ++play) {
        headless_menu(f->bridge, GAME_MENU_PLAY, 1);
        run(f, 0.1f);
        headless_menu(f->bridge, GAME_MENU_ARENA, ARENA_PROVING);
        answer(f, "proving", nullptr);
        headless_menu(f->bridge, GAME_MENU_ARENA, ARENA_PROVING);
        answer(f, "scene", nullptr);
        run(f, 1.0f);
        CHECK(f->outbox.reloads == 2 * play);
        CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_TITLE);
    }
    // Online again: Play tries once more, and this time it works.
    headless_menu(f->bridge, GAME_MENU_PLAY, 1);
    run(f, 0.1f);
    answer(f, "proving", "proving");
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_PLAY && sim_get()->arena == ARENA_PROVING);
    fixture_free(f);
}

// The first one alone, when it is the one that was chosen.
static void test_the_first_arena_does_not_load(void) {
    fixture *f = calloc(1, sizeof *f);
    f->bridge = bridge_create((float)APP_STEP_HZ);
    runtime_init(&f->runtime, f->bridge);
    headless_scene_begin(f->bridge, false, nullptr);
    headless_scene_ready(f->bridge, 0);
    run(f, 0.5f);
    CHECK(f->outbox.reloads == 0 && (int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_TITLE);
    headless_menu(f->bridge, GAME_MENU_PLAY, 1);
    run(f, 0.1f);
    answer(f, "scene", nullptr);
    run(f, 1.0f);
    CHECK(f->outbox.reloads == 1 && (int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_TITLE);
    fixture_free(f);
}

// A new build of the game, put into a page that shows another arena.
static void test_a_new_app_stays_in_the_arena(void) {
    fixture *f = calloc(1, sizeof *f);
    f->bridge = bridge_create((float)APP_STEP_HZ);
    runtime_init(&f->runtime, f->bridge);
    headless_scene_begin(f->bridge, true, "proving");
    headless_scene_ready(f->bridge, 0);
    run(f, 0.1f);
    answer(f, "", "proving");
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_TITLE && sim_get()->arena == ARENA_PROVING);
    fixture_free(f);
}

// Up to 1 it fills, 1 is ready, and above that it runs: what is left of it, and 1.
static void test_special_meter(void) {
    fixture *f = fixture_driving();
    sim_car *car = &((sim_match *)(uintptr_t)sim_get())->cars[0];
    CHECK((int)hud(f, GAME_HUD_SPECIAL_KIND) == car_get_spec(car->kind)->special);
    car->special = 0.5f;
    run(f, 0.1f);
    CHECK_NEAR(hud(f, GAME_HUD_SPECIAL), 0.5, 0.02);
    car->special = 1.0f;
    run(f, 0.1f);
    CHECK(hud(f, GAME_HUD_SPECIAL) == 1.0f);
    headless_key(f->bridge, BRIDGE_KEY_SPECIAL, true);
    run(f, 0.1f);
    CHECK(f->outbox.cues_by_id[SIM_EVENT_SPECIAL] == 1);
    CHECK(hud(f, GAME_HUD_SPECIAL) < 0.1f); // the hook is on its way, and nothing runs yet
    headless_key(f->bridge, BRIDGE_KEY_SPECIAL, false);
    car->kind = CAR_COMET;
    car->special = 1.0f;
    run(f, 0.1f);
    headless_key(f->bridge, BRIDGE_KEY_SPECIAL, true);
    run(f, 0.2f);
    float left = hud(f, GAME_HUD_SPECIAL);
    CHECK(left > 1.5f && left < 2.0f);
    run(f, 0.2f);
    CHECK(hud(f, GAME_HUD_SPECIAL) < left && hud(f, GAME_HUD_SPECIAL) > 1.0f);
    fixture_free(f);
}

static void test_shooting(void) {
    fixture *f = fixture_driving();
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    match->cars[0].ammo[SIM_WEAPON_ROCKET] = 2;
    match->cars[0].weapon = SIM_WEAPON_ROCKET;
    run(f, 0.1f);
    CHECK_NEAR(hud(f, GAME_HUD_AMMO + SIM_WEAPON_ROCKET), 2.0, 0.0);
    headless_key(f->bridge, BRIDGE_KEY_WEAPON, true);
    run(f, 0.1f);
    CHECK_NEAR(hud(f, GAME_HUD_AMMO + SIM_WEAPON_ROCKET), 1.0, 0.0);
    CHECK(f->outbox.cues_by_id[SIM_EVENT_LAUNCH] == 1);
    int drawn = 0;
    for (uint32_t i = 0; i < SIM_SHOTS; ++i) {
        drawn += runtime_get_slot(&f->runtime, SLOT_SHOTS + i)->active ? 1 : 0;
    }
    CHECK(drawn == 1);
    // A click shorter than a step still shoots once.
    CHECK(f->outbox.cues_by_id[SIM_EVENT_SHOT] == 0);
    headless_click(f->bridge, 0.0f, 0.0f);
    run(f, 0.5f);
    CHECK(f->outbox.cues_by_id[SIM_EVENT_SHOT] == 1);
    // And everything that flew is gone again.
    run(f, 6.0f);
    for (uint32_t i = SLOT_SHOTS; i < SLOT_FITTINGS; ++i) {
        bool flies = i < SLOT_PICKUPS || i >= SLOT_EFFECTS;
        CHECK(!flies || !runtime_get_slot(&f->runtime, i)->active);
    }
    fixture_free(f);
}

// The arrow warns of what flies at me, unless I am where nothing can hit me.
static void test_warned_of_a_rocket(void) {
    fixture *f = fixture_driving();
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    for (int inside = 0; inside < 2; ++inside) {
        b3Vec3 from = b3Add(match->cars[0].position, (b3Vec3){0.0f, 3.0f, 30.0f});
        b3Vec3 way = b3Normalize(b3Sub(match->cars[0].position, from));
        match->shots[0] = (sim_shot){.live = true,
                                     .kind = SIM_WEAPON_ROCKET,
                                     .owner = 1,
                                     .target = -1,
                                     .on = -1,
                                     .position = from,
                                     .velocity = b3MulSV(25.0f, way)};
        match->cars[0].inside = inside == 1 ? 1 : -1;
        run(f, 0.1f);
        CHECK(match->shots[0].live && hud(f, GAME_HUD_THREAT) == (inside == 1 ? 0.0f : 1.0f));
        // The same for the claw above it.
        match->shots[0].live = false;
        match->boss = (sim_boss){.kind = SIM_BOSS_CLAW,
                                 .state = SIM_BOSS_AIMS,
                                 .ticks = 30,
                                 .holds = -1,
                                 .at = match->cars[0].position};
        match->boss.at.y = 20.0f;
        run(f, 0.1f);
        CHECK(hud(f, GAME_HUD_THREAT) == (inside == 1 ? 0.0f : 1.0f));
        match->boss = (sim_boss){.holds = -1};
    }
    fixture_free(f);
}

// What the page draws over each car is where the camera sees it.
static void test_marks_over_rivals(void) {
    fixture *f = fixture_driving();
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    headless_set_canvas(f->bridge, 1600, 900);
    const sim_car *mine = &match->cars[0];
    b3Vec3 ahead = b3RotateVector(mine->rotation, b3Vec3_axisZ);
    const int car1 = GAME_HUD_CARS + GAME_HUD_CAR_SIZE;
    car_place(&match->cars[1], b3MulAdd(mine->position, 20.0f, ahead), mine->rotation);
    run(f, 0.05f);
    CHECK_NEAR(hud(f, car1 + GAME_HUD_CAR_SEEN), 1.0, 0.0);
    CHECK_NEAR(hud(f, car1 + GAME_HUD_CAR_X), 0.0, 0.05);
    CHECK_NEAR(hud(f, car1 + GAME_HUD_CAR_FAR), 20.0, 0.5);
    // To the right of the nose: right in the picture, and to the right of it.
    b3Vec3 right = b3RotateVector(mine->rotation, (b3Vec3){-6.0f, 0.0f, 20.0f});
    car_place(&match->cars[1], b3Add(mine->position, right), mine->rotation);
    run(f, 0.05f);
    CHECK(hud(f, car1 + GAME_HUD_CAR_X) > 0.1f);
    CHECK(hud(f, car1 + GAME_HUD_CAR_ANGLE) > 0.1f);
    car_place(&match->cars[1], b3MulAdd(mine->position, -30.0f, ahead), mine->rotation);
    run(f, 0.05f);
    CHECK_NEAR(hud(f, car1 + GAME_HUD_CAR_SEEN), 0.0, 0.0);
    CHECK(fabsf(hud(f, car1 + GAME_HUD_CAR_ANGLE)) > 2.5f);
    fixture_free(f);
}

static void test_the_mouse_fights(void) {
    fixture *f = fixture_driving();
    sim_car *car = (sim_car *)(uintptr_t)me(f);
    car->ammo[SIM_WEAPON_ROCKET] = car->ammo[SIM_WEAPON_SEEKER] = car->ammo[SIM_WEAPON_PINBALL] = 2;
    car->weapon = SIM_WEAPON_ROCKET;
    headless_wheel(f->bridge, 100.0f);
    run(f, 0.1f);
    CHECK(car->weapon == SIM_WEAPON_SEEKER);
    headless_wheel(f->bridge, -100.0f);
    run(f, 0.1f);
    CHECK(car->weapon == SIM_WEAPON_ROCKET);
    headless_right_drag(f->bridge, 0.0f, 0.0f);
    run(f, 0.1f);
    CHECK(car->ammo[SIM_WEAPON_ROCKET] == 1);
    CHECK(f->outbox.cues_by_id[SIM_EVENT_SHOT] == 0);
    fixture_free(f);
}

// Low and fast, and looking back: nothing of the car itself in the way.
static void test_look_back(void) {
    fixture *f = fixture_driving();
    run(f, 0.5f);
    for (int kind = 0; kind < CAR_KINDS; ++kind) {
        const car_spec *spec = car_get_spec(kind);
        sim_car car = *me(f);
        car.kind = (uint8_t)kind;
        follow_camera follow = {.mode = FOLLOW_BONNET};
        view_camera camera = {0};
        follow_step(&follow, &camera, &car, 0.0f, true, 0.1f);
        b3Vec3 eye = {camera.eye.x, camera.eye.y, camera.eye.z};
        eye = b3InvRotateVector(car.rotation, b3Sub(eye, car.position));
        CHECK(eye.z < spec->cabin_back + 0.01f);
        CHECK(eye.y > spec->waist);
        CHECK(spec->crane == 0.0f || eye.z < -0.96f * spec->half_length || eye.y > spec->crane);
    }
    fixture_free(f);
}

// A hard hit holds time for a moment, and the last wreck is slow. Never without shaking.
static void test_tempo(void) {
    fixture *f = fixture_driving();
    game_state *game = &f->runtime.game;
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    CHECK(f->runtime.rate == 1.0f);
    sim_events none = {0}, hit = {.count = 1};
    hit.list[0] = (sim_event){.type = SIM_EVENT_HURT, .car = 1, .other = 0, .value = 30.0f};
    CHECK(tempo_step(game, &none) == 1.0f);
    for (int i = 0; i < 30; ++i) {
        tempo_step(game, &none);
    }
    CHECK(tempo_step(game, &hit) < 0.5f);
    CHECK(tempo_step(game, &hit) == 1.0f); // but not all the time
    hit.list[0].value = 3.0f;              // nor for the gun
    for (int i = 0; i < 30; ++i) {
        CHECK(tempo_step(game, &hit) == 1.0f);
    }
    // Somebody else's wreck, in the last seconds and in the middle of the match.
    sim_events wreck = {.count = 1};
    wreck.list[0] = (sim_event){
        .type = SIM_EVENT_WRECK, .car = 1, .other = 2, .where = match->cars[0].position};
    match->length = match->clock = 100 * SIM_HZ;
    CHECK(tempo_step(game, &wreck) == 1.0f);
    match->clock = 2 * SIM_HZ;
    int slow = 0;
    slow += tempo_step(game, &wreck) < 1.0f ? 1 : 0;
    for (int i = 0; i < 100; ++i) {
        slow += tempo_step(game, &none) < 1.0f ? 1 : 0;
    }
    CHECK(slow > 20 && slow < 60);
    // A boss falls: slow, however much time is left. Its other news is no reason.
    match->clock = 90 * SIM_HZ;
    sim_events boss = {.count = 1};
    boss.list[0] = (sim_event){.type = SIM_EVENT_BOSS, .car = -1, .other = SIM_BOSS_HURT};
    CHECK(tempo_step(game, &boss) == 1.0f);
    boss.list[0].other = SIM_BOSS_FALLS;
    CHECK(tempo_step(game, &boss) < 1.0f && tempo_step(game, &none) < 1.0f);
    game->shake = 0.0f;
    CHECK(tempo_step(game, &wreck) == 1.0f && tempo_step(game, &hit) == 1.0f);
    fixture_free(f);
}

// The same in a running match, and time is itself again wherever one leaves it.
static void test_tempo_in_a_match(void) {
    fixture *f = fixture_new();
    headless_menu(f->bridge, GAME_MENU_PLAY, 1);
    run(f, 0.1f);
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    match->phase = SIM_PHASE_PLAY;
    match->clock = 3 * SIM_HZ;
    run(f, 0.02f);
    CHECK(f->runtime.rate == 1.0f && f->outbox.last_clock == 1.0f);
    // Off the pier, in the last seconds: first held, then slow.
    car_place(&match->cars[0], (b3Vec3){0.0f, -30.0f, 0.0f}, b3Quat_identity);
    run(f, 0.04f);
    CHECK(match->cars[0].wrecked > 0);
    CHECK(f->runtime.rate < 0.5f && f->outbox.last_clock == f->runtime.rate);
    run(f, 0.2f);
    CHECK(f->runtime.rate < 0.5f && f->outbox.last_clock == f->runtime.rate);
    headless_menu(f->bridge, GAME_MENU_TITLE, 0);
    run(f, 0.1f);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_TITLE);
    CHECK(f->runtime.rate == 1.0f && f->outbox.last_clock == 1.0f);
    fixture_free(f);
}

// A tram drives over where the camera is: it looks from over the roof, not from inside.
static void test_over_the_tram(void) {
    sim_start(&(sim_setup){.arena = ARENA_NEON_MILE, .seed = 1, .boss = SIM_BOSS_RUNAWAY});
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    sim_car car = match->cars[0];
    car.position = (b3Vec3){match->boss.at.x, 0.1f, 0.0f};
    car.rotation = b3MakeQuatFromAxisAngle(b3Vec3_axisY, match->boss.way);
    b3Vec3 nose = b3RotateVector(car.rotation, b3Vec3_axisZ);
    car.position = b3MulAdd(car.position, RUNAWAY_HALF[2] + 3.0f, nose);
    follow_camera follow = {0};
    view_camera camera = {0};
    for (int i = 0; i < 30; ++i) {
        follow_step(&follow, &camera, &car, 0.0f, false, SIM_DT);
    }
    b3Vec3 eye = {camera.eye.x, camera.eye.y, camera.eye.z};
    CHECK(eye.y > RUNAWAY_ABOVE + 2.0f * RUNAWAY_HALF[1] + 0.5f);
    CHECK(tram_roof(match, eye, 0.0f) == 0.0f);
    car.position = b3MulAdd(car.position, 30.0f, nose); // and down again behind it
    for (int i = 0; i < 90; ++i) {
        follow_step(&follow, &camera, &car, 0.0f, false, SIM_DT);
    }
    CHECK(camera.eye.y < 3.4f);
}

// Where the camera stands behind a car that slides to its left, by the player's taste.
static view_camera tasted(follow_taste taste, float look_x) {
    sim_start(&(sim_setup){.arena = ARENA_PROVING, .seed = 1});
    sim_car car = sim_get()->cars[0];
    car.position = (b3Vec3){0.0f, 0.1f, 0.0f};
    car.rotation = b3Quat_identity;
    car.velocity = (b3Vec3){12.0f, 0.0f, 12.0f};
    car.speed = 12.0f;
    car.grounded = SIM_WHEELS;
    follow_camera follow = {.taste = taste};
    view_camera camera = {0};
    for (int i = 0; i < 240; ++i) {
        follow_step(&follow, &camera, &car, look_x, false, SIM_DT);
    }
    return camera;
}

// Whoever hangs from the crane aims by turning: then it looks where the car points, however
// the crane carries it, from a little lower, to see out under the magnet.
static void test_the_camera_on_the_ropes(void) {
    sim_start(&(sim_setup){.arena = ARENA_PROVING, .seed = 1});
    sim_car car = sim_get()->cars[0];
    car.position = (b3Vec3){0.0f, 20.0f, 0.0f};
    car.rotation = b3Quat_identity;
    car.velocity = (b3Vec3){12.0f, 0.0f, 3.0f};
    car.speed = 3.0f;
    car.grounded = 0;
    float beside[2], high[2];
    for (int i = 0; i < 2; ++i) {
        follow_camera follow = {.hangs = i == 1};
        view_camera camera = {0};
        for (int t = 0; t < 240; ++t) {
            follow_step(&follow, &camera, &car, 0.0f, false, SIM_DT);
        }
        beside[i] = fabsf(camera.eye.x);
        high[i] = camera.eye.y;
    }
    CHECK(beside[0] > 2.0f && beside[1] < 0.05f && high[1] < high[0] - 0.4f);
}

// The camera after two seconds in one place. Nothing is between it and the car, it isn't inside
// the car, and the car is in the picture.
static view_camera at_the_wall(follow_camera *follow, const sim_car *car, float look_x) {
    view_camera camera = {0};
    for (int t = 0; t < 2 * SIM_HZ; ++t) {
        follow_step(follow, &camera, car, look_x, false, SIM_DT);
    }
    b3Vec3 head = b3Add(car->position, (b3Vec3){0.0f, 1.25f, 0.0f}), normal;
    b3Vec3 eye = {camera.eye.x, camera.eye.y, camera.eye.z};
    float free;
    CHECK(!sim_look(head, b3Sub(eye, head), &free, &normal));
    const car_spec *spec = car_get_spec(car->kind);
    b3Vec3 at = b3InvRotateVector(car->rotation, b3Sub(eye, car->position));
    bool cabin = at.z < spec->cabin_front && at.z > spec->cabin_back;
    float top = cabin ? spec->roof : at.z < 0.0f ? fmaxf(spec->waist, spec->crane) : spec->waist;
    CHECK(fabsf(at.x) > spec->half_width || fabsf(at.z) > spec->half_length || at.y > top + 0.1f);
    b3Vec3 looks =
        b3Normalize(b3Sub((b3Vec3){camera.target.x, camera.target.y, camera.target.z}, eye));
    CHECK(b3Dot(looks, b3Normalize(b3Sub(head, eye))) > cosf(0.5f * camera.fov_y));
    return camera;
}

// Every car, with its tail or a side against a wall `wall` metres from `spot` along -Z, and
// the camera on that side.
static void check_the_cars_at(uint8_t arena, b3Vec3 spot, b3Quat turned, float wall) {
    sim_start(&(sim_setup){.arena = arena, .seed = 1});
    sim_car car = sim_get()->cars[0];
    car.grounded = SIM_WHEELS;
    for (int kind = 0; kind < CAR_KINDS; ++kind) {
        car.kind = (uint8_t)kind;
        const car_spec *spec = car_get_spec(kind);
        for (int side = -1; side <= 1; ++side) {
            float room = wall - 0.05f - (side == 0 ? spec->half_length : spec->half_width);
            car.position = b3Add(spot, b3RotateVector(turned, (b3Vec3){0.0f, 0.0f, -room}));
            car.rotation = b3MulQuat(
                turned, b3MakeQuatFromAxisAngle(b3Vec3_axisY, 0.5f * B3_PI * (float)side));
            for (follow_mode mode = FOLLOW_NEAR; mode <= FOLLOW_FAR; ++mode) {
                follow_camera follow = {.mode = mode};
                at_the_wall(&follow, &car, 0.5f * MATH3D_PI / 2.4f * (float)side);
            }
        }
    }
}

static void test_the_camera_at_a_wall(void) {
    // A stall one can look over, and walls that are too high for that.
    check_the_cars_at(ARENA_BOARDWALK, (b3Vec3){20.0f, 0.0f, -19.0f}, b3Quat_identity, 3.4f);
    b3Quat round = b3MakeQuatFromAxisAngle(b3Vec3_axisY, B3_PI);
    check_the_cars_at(ARENA_BOARDWALK, (b3Vec3){-14.6f, 0.0f, -54.0f}, round, 3.2f);
    check_the_cars_at(ARENA_NEON_MILE, (b3Vec3){-40.0f, 0.0f, 32.0f}, round, 3.2f);

    sim_start(&(sim_setup){.arena = ARENA_BOARDWALK, .seed = 1});
    sim_car car = sim_get()->cars[0];
    car.grounded = SIM_WHEELS;
    // A low car with its tail against the stall: there is room behind it.
    car.rotation = b3Quat_identity;
    car.position = (b3Vec3){20.0f, 0.0f, -19.9f};
    follow_camera follow = {0};
    view_camera camera = at_the_wall(&follow, &car, 0.0f);
    CHECK(camera.eye.z < car.position.z - 2.0f && camera.eye.y < 2.5f);
    // Out past the stall's corner, from where the camera has all the room again: it glides
    // back to where it belongs.
    float most = 0.0f, far = 0.0f;
    for (int t = 0; t < 2 * SIM_HZ; ++t) {
        car.position.x += 4.0f * SIM_DT;
        follow_step(&follow, &camera, &car, 0.0f, false, SIM_DT);
        float now = car.position.z - camera.eye.z;
        most = fmaxf(most, t > 0 ? now - far : 0.0f);
        far = now;
    }
    CHECK(most < 0.5f && far > 6.0f);
}

// Round and round, a few circles to each side: the camera turns along, and never takes the
// long way around the car.
static void test_circles(void) {
    sim_start(&(sim_setup){.arena = ARENA_PROVING, .seed = 1});
    for (int side = -1; side <= 1; side += 2) {
        sim_car car = sim_get()->cars[0];
        car.grounded = SIM_WHEELS;
        follow_camera follow = {0};
        view_camera camera = {0};
        float most = 0.0f, last = 0.0f;
        for (int t = 0; t < 20 * SIM_HZ; ++t) {
            float yaw = (float)side * 2.0f * (float)t * SIM_DT; // 2 rad/s
            car.rotation = b3MakeQuatFromAxisAngle(b3Vec3_axisY, yaw);
            car.velocity = b3RotateVector(car.rotation, (b3Vec3){0.0f, 0.0f, 12.0f});
            car.speed = 12.0f;
            follow_step(&follow, &camera, &car, 0.0f, false, SIM_DT);
            vec3 way = vec3_sub(camera.target, camera.eye);
            float now = atan2f(way.x, way.z);
            most = fmaxf(most, t > 0 ? fabsf(remainderf(now - last, 2.0f * MATH3D_PI)) : 0.0f);
            last = now;
        }
        CHECK(most < 1.2f * 2.0f * SIM_DT);
    }
}

static void test_the_cameras_taste(void) {
    float eye = 0.1f; // the height counts from the car
    view_camera made = tasted((follow_taste){0}, 0.0f);
    view_camera changed = tasted((follow_taste){.further = 0.4f, .higher = 0.4f}, 0.0f);
    float made_far = hypotf(made.eye.x, made.eye.z);
    CHECK_NEAR(hypotf(changed.eye.x, changed.eye.z), 1.4f * made_far, 0.05f);
    CHECK_NEAR(changed.eye.y - eye, 1.4f * (made.eye.y - eye), 0.05f);
    CHECK(made.eye.x < -1.0f); // it looks where the car goes
    CHECK_NEAR(tasted((follow_taste){.steady = true}, 0.0f).eye.x, 0.0f, 0.05f);
    view_camera left = tasted((follow_taste){.steady = true}, 0.5f);
    view_camera right = tasted((follow_taste){.steady = true, .reversed = true}, 0.5f);
    CHECK(fabsf(left.eye.x) > 1.0f);
    CHECK_NEAR(left.eye.x, -right.eye.x, 0.05f);

    // The menu sets them, and they outlive the scene.
    fixture *f = fixture_driving();
    headless_menu(f->bridge, GAME_MENU_DISTANCE, 140);
    headless_menu(f->bridge, GAME_MENU_HEIGHT, 80);
    headless_menu(f->bridge, GAME_MENU_STEADY, 1);
    headless_menu(f->bridge, GAME_MENU_REVERSED, 1);
    run(f, 0.1f);
    game_scene_begin(&f->runtime, &f->runtime.game);
    const follow_taste *taste = &f->runtime.game.follow.taste;
    CHECK_NEAR(taste->further, 0.4f, 0.001f);
    CHECK_NEAR(taste->higher, -0.2f, 0.001f);
    CHECK(taste->steady && taste->reversed);
    fixture_free(f);
}

// How many loose parts are in the picture.
static int loose_parts(const fixture *f) {
    int count = 0;
    for (int i = 0; i < GAME_BITS; ++i) {
        count += runtime_get_slot(&f->runtime, (uint32_t)(SLOT_BITS + i))->active ? 1 : 0;
    }
    return count;
}

// One can read from a car's body how it is doing, and what comes off lies about for a while.
static void test_a_beaten_car(void) {
    fixture *f = fixture_new();
    headless_menu(f->bridge, GAME_MENU_PLAY, 1);
    run(f, 0.1f);
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    match->phase = SIM_PHASE_COUNTDOWN; // nobody shoots
    match->clock = 60 * SIM_HZ;
    float whole = car_get_spec(match->cars[0].kind)->health;
    CHECK(f->runtime.game.shown_bodies[0] == GAME_BODY_WHOLE && loose_parts(f) == 0);
    match->cars[0].health = 0.45f * whole;
    run(f, 0.05f);
    CHECK(f->runtime.game.shown_bodies[0] == GAME_BODY_BEATEN && loose_parts(f) == 2);
    // They come down on the pier, and lie on it.
    run(f, 4.0f);
    for (int i = 0; i < 2; ++i) {
        const game_bit *bit = &f->runtime.game.bits[i];
        CHECK(bit->rests && bit->position.y > -0.2f && bit->position.y < 3.0f);
    }
    // Repaired: as new, and nothing comes off.
    match->cars[0].health = whole;
    run(f, 0.05f);
    CHECK(f->runtime.game.shown_bodies[0] == GAME_BODY_WHOLE && loose_parts(f) == 2);
    match->cars[0].wrecked = 1000; // it stays where it is
    run(f, 0.05f);
    CHECK(f->runtime.game.shown_bodies[0] == GAME_BODY_WRECK && loose_parts(f) == 8);
    CHECK(!runtime_get_slot(&f->runtime, SLOT_FITTINGS)->active); // burnt with the rest
    CHECK(runtime_get_slot(&f->runtime, SLOT_FITTINGS + 1)->active);
    // Its wheels end up on their sides, half their width above what they lie on.
    run(f, 4.5f);
    int wheels = 0;
    for (int i = 2; i < 8; ++i) {
        const game_bit *bit = &f->runtime.game.bits[i];
        if (!bit->round || !bit->rests) {
            continue;
        }
        wheels += 1;
        const runtime_slot *drawn = runtime_get_slot(&f->runtime, (uint32_t)(SLOT_BITS + i));
        vec3 axle = quat_rotate(drawn->rotation, (vec3){1.0f, 0.0f, 0.0f});
        float down = 1.0f;
        b3Vec3 up, from = {drawn->position.x, drawn->position.y, drawn->position.z};
        CHECK(sim_look(from, (b3Vec3){0.0f, -1.0f, 0.0f}, &down, &up));
        CHECK(fabsf(axle.x * up.x + axle.y * up.y + axle.z * up.z) > 0.999f);
        CHECK_NEAR(down * up.y, 0.5f * car_get_spec(match->cars[0].kind)->wheel_width, 0.01);
    }
    CHECK(wheels == 2);
    run(f, 9.0f);
    CHECK(loose_parts(f) == 0);
    // A new match starts clean.
    match->cars[0].wrecked = 0;
    match->cars[0].health = whole;
    run(f, 0.05f);
    match->cars[0].wrecked = 100;
    run(f, 0.05f);
    CHECK(loose_parts(f) > 0);
    headless_menu(f->bridge, GAME_MENU_RESTART, 0);
    run(f, 0.05f);
    CHECK(loose_parts(f) == 0);
    fixture_free(f);
}

// What comes off a car is heard where it bounces, each piece as what it is made of, and slower
// and slower until it lies there.
static void test_loose_parts_are_heard(void) {
    fixture *f = fixture_new();
    headless_menu(f->bridge, GAME_MENU_PLAY, 1);
    run(f, 0.1f);
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    match->phase = SIM_PHASE_COUNTDOWN; // nobody shoots
    match->clock = 60 * SIM_HZ;
    match->cars[0].wrecked = 1000;
    bridge_ring *ring = bridge_get_ring(f->bridge, BRIDGE_RING_APP_TO_DOM);
    int bounces[3] = {0};
    int late = 0;
    for (int i = 0; i < 6 * APP_STEP_HZ; ++i) {
        runtime_step(&f->runtime, 1.0f / (float)APP_STEP_HZ); // run() would throw them away
        bridge_record record;
        while (bridge_ring_pop(ring, &record)) {
            int made_of = record.type == BRIDGE_CUE && record.u[0] == GAME_CUE_BOUNCE
                              ? (int)record.f[5 + GAME_CUE_MADE_OF]
                              : -1;
            if (made_of < 0) {
                continue;
            }
            CHECK(made_of >= GAME_SOUND_OF_PANEL && made_of <= GAME_SOUND_OF_TYRE);
            CHECK(record.f[1] >= 1.0f && record.f[1] < 15.0f);
            CHECK(fabsf(record.f[2] - match->cars[0].position.x) < 25.0f);
            bounces[made_of - GAME_SOUND_OF_PANEL] += 1;
            late += i > 5 * APP_STEP_HZ ? 1 : 0;
        }
        headless_drain(f->bridge, &f->outbox);
    }
    printf("loose parts: %d panels, %d bumpers, %d wheels heard\n", bounces[0], bounces[1],
           bounces[2]);
    // Two of each came off.
    CHECK(bounces[0] >= 2 && bounces[1] >= 2 && bounces[2] >= 2);
    CHECK(bounces[0] + bounces[1] + bounces[2] < 60);
    CHECK(late == 0);
    fixture_free(f);
}

static void test_settings(void) {
    fixture *f = fixture_driving();
    run(f, 1.0f);
    float fov = runtime_get_camera(&f->runtime)->fov_y;
    headless_menu(f->bridge, GAME_MENU_WIDE, 120);
    run(f, 0.1f);
    CHECK_NEAR(runtime_get_camera(&f->runtime)->fov_y, 1.2f * fov, 0.01);
    headless_menu(f->bridge, GAME_MENU_CAMERA, FOLLOW_BONNET);
    run(f, 0.1f);
    CHECK(f->runtime.game.follow.mode == FOLLOW_BONNET);
    // The same bang, with the shaking turned off and on.
    for (int percent = 0; percent <= 100; percent += 100) {
        headless_menu(f->bridge, GAME_MENU_SHAKE, (uint32_t)percent);
        sim_car *car = (sim_car *)(uintptr_t)me(f);
        car->weapon = SIM_WEAPON_ROCKET;
        car->ammo[SIM_WEAPON_ROCKET] = 1;
        car->wrecked = 0;
        car_place(car, (b3Vec3){-14.0f, 0.02f, -40.0f}, arena_yaw(3.14159f)); // at the hall
        float most = 0.0f;
        headless_key(f->bridge, BRIDGE_KEY_WEAPON, true);
        for (int i = 0; i < 60; ++i) {
            run(f, 1.0f / (float)APP_STEP_HZ);
            most = fmaxf(most, f->runtime.game.follow.shake);
        }
        headless_key(f->bridge, BRIDGE_KEY_WEAPON, false);
        run(f, 1.0f);
        CHECK(percent == 0 ? most == 0.0f : most > 0.1f);
    }
    // Leaving a match goes back to the title.
    headless_menu(f->bridge, GAME_MENU_TITLE, 0);
    run(f, 0.1f);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_TITLE);
    fixture_free(f);
}

// Each car shows its move there, twice, on whichever arena is loaded. What it does really
// happens, nobody is wrecked by it, and nothing jumps while one can see it.
static void test_the_garage_shows_the_move(int arena) {
    static const int SEEN[CAR_KINDS] = {
        [CAR_MARLIN] = SIM_EVENT_HOOK,   [CAR_ZEST] = SIM_EVENT_HURT,
        [CAR_REPO] = SIM_EVENT_BALL,     [CAR_COMET] = SIM_EVENT_SPECIAL,
        [CAR_KAHUNA] = SIM_EVENT_THROWN, [CAR_RIPTIDE] = SIM_EVENT_THROWN,
        [CAR_STRETCH] = SIM_EVENT_HURT,  [CAR_MULCH] = SIM_EVENT_SPIT,
    };
    fixture *f = fixture_new();
    if (arena != ARENA_BOARDWALK) {
        headless_menu(f->bridge, GAME_MENU_ARENA, (uint32_t)arena);
        headless_menu(f->bridge, GAME_MENU_PLAY, 1);
        run(f, 0.1f);
        const char *scene = arena == ARENA_DRYDOCK     ? "drydock"
                            : arena == ARENA_GLADEPORT ? "gladeport"
                                                       : "neon_mile";
        answer(f, scene, scene);
    }
    headless_menu(f->bridge, GAME_MENU_GARAGE, 0);
    const game_state *game = &f->runtime.game;
    const uint32_t *cues = f->outbox.cues_by_id;
    for (int kind = 0; kind < CAR_KINDS; ++kind) {
        headless_menu(f->bridge, GAME_MENU_CAR, (uint32_t)kind);
        run(f, 1.0f / (float)APP_STEP_HZ);
        CHECK(sim_get()->arena == arena && me(f)->kind == kind && game->garage.tick < 3);
        vec3 home = runtime_get_slot(&f->runtime, SLOT_CARS)->position, was = home;
        vec3 eye = runtime_get_camera(&f->runtime)->eye;
        uint32_t wrecks = cues[SIM_EVENT_WRECK];
        float farthest = 0.0f;
        for (int round = 0; round < 2; ++round) {
            uint32_t moves = cues[SIM_EVENT_SPECIAL], seen = cues[SEEN[kind]];
            int ticks = 0;
            do {
                run(f, 1.0f / (float)APP_STEP_HZ);
                vec3 is = runtime_get_slot(&f->runtime, SLOT_CARS)->position;
                CHECK(vec3_length(vec3_sub(is, was)) < 1.0f || game->garage.away);
                vec3 look = runtime_get_camera(&f->runtime)->eye;
                CHECK(vec3_length(vec3_sub(look, eye)) < 0.5f);
                farthest = fmaxf(farthest, vec3_length(vec3_sub(is, home)));
                CHECK(!game->shown_crown);
                was = is;
                eye = look;
                // Someone who looks at a car for five seconds has seen it.
                CHECK(round > 0 || ticks != 5 * APP_STEP_HZ || cues[SEEN[kind]] > seen);
            } while (++ticks < 1500 && game->garage.tick > 0);
            CHECK(ticks < 1500 && cues[SIM_EVENT_SPECIAL] > moves && cues[SEEN[kind]] > seen);
            CHECK(vec3_length(vec3_sub(was, home)) < 0.1f); // it is back
        }
        CHECK(kind != CAR_COMET || farthest > 20.0f);
        CHECK(cues[SIM_EVENT_WRECK] == wrecks && game->follow.shake == 0.0f);
        CHECK(cues[SIM_EVENT_TRAM] == 0); // it starts again before one would come
        CHECK(cues[SIM_EVENT_CRANE] == 0 && cues[SIM_EVENT_GRAB] == 0);
    }
    // With less motion the camera is in one place or the other, and nowhere between.
    headless_menu(f->bridge, GAME_MENU_SHAKE, 0);
    headless_menu(f->bridge, GAME_MENU_CAR, CAR_MARLIN);
    run(f, 0.1f);
    vec3 eye = runtime_get_camera(&f->runtime)->eye;
    int moved = 0;
    for (int i = 0; i < 400; ++i) {
        run(f, 1.0f / (float)APP_STEP_HZ);
        vec3 look = runtime_get_camera(&f->runtime)->eye;
        moved += vec3_length(vec3_sub(look, eye)) > 0.001f;
        eye = look;
    }
    CHECK(moved == 2);
    fixture_free(f);
}

// In the garage nobody drives and my car turns before a camera that stands still. What I
// choose there is what I drive, and the bots take the other three.
static void test_the_garage(void) {
    fixture *f = fixture_new();
    headless_menu(f->bridge, GAME_MENU_GARAGE, 0);
    run(f, 0.2f);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_GARAGE);
    for (int kind = CAR_KINDS - 1; kind >= 0; --kind) {
        headless_menu(f->bridge, GAME_MENU_CAR, (uint32_t)kind);
        run(f, 0.2f);
        const car_spec *spec = car_get_spec(kind);
        CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_GARAGE);
        CHECK((int)hud(f, GAME_HUD_CARS + GAME_HUD_CAR_KIND) == kind);
        CHECK((int)hud(f, GAME_HUD_SPEED_MARKS) == spec->speed_marks);
        CHECK((int)hud(f, GAME_HUD_ARMOUR_MARKS) == spec->armour_marks);
        CHECK((int)hud(f, GAME_HUD_GRIP_MARKS) == spec->grip_marks);
        quat was = runtime_get_slot(&f->runtime, SLOT_CARS)->rotation;
        vec3 eye = runtime_get_camera(&f->runtime)->eye;
        run(f, 1.0f);
        quat is = runtime_get_slot(&f->runtime, SLOT_CARS)->rotation;
        CHECK(fabsf(was.x * is.x + was.y * is.y + was.z * is.z + was.w * is.w) < 0.98f);
        CHECK_NEAR(runtime_get_camera(&f->runtime)->eye.x, eye.x, 0.01);
        // What opens on it turns with it: a lid on a roof, a jaw at a nose.
        const runtime_slot *lid = runtime_get_slot(&f->runtime, SLOT_LIDS);
        CHECK(lid->active == (kind == CAR_STRETCH || kind == CAR_MULCH));
        if (lid->active) {
            quat r = lid->rotation;
            CHECK(fabsf(r.x * is.x + r.y * is.y + r.z * is.z + r.w * is.w) > 0.999f);
        }
        for (int c = 0; c < SIM_CARS; ++c) {
            CHECK(sim_get()->cars[c].bot.skill == 0);
            CHECK(b3Length(sim_get()->cars[c].velocity) < 0.2f);
        }
    }
    headless_menu(f->bridge, GAME_MENU_CAR, CAR_REPO);
    headless_menu(f->bridge, GAME_MENU_PLAY, 2);
    run(f, 0.2f);
    CHECK((int)hud(f, GAME_HUD_SCREEN) == GAME_SCREEN_PLAY);
    int seen = 0;
    for (int c = 0; c < SIM_CARS; ++c) {
        seen |= 1 << sim_get()->cars[c].kind;
    }
    CHECK(me(f)->kind == CAR_REPO && __builtin_popcount((unsigned)seen) == SIM_CARS);
    // Another one in the middle of a match is for the next match.
    uint32_t tick = sim_get()->tick;
    headless_menu(f->bridge, GAME_MENU_CAR, CAR_COMET);
    run(f, 0.2f);
    CHECK(me(f)->kind == CAR_REPO && sim_get()->tick > tick);
    fixture_free(f);
}

// Wrecked, one sees who did it for a moment, and then oneself again.
static void test_the_camera_looks_at_who_did_it(void) {
    fixture *f = fixture_driving();
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    match->cars[2].weapon = SIM_WEAPON_ROCKET;
    match->cars[2].ammo[SIM_WEAPON_ROCKET] = 1;
    match->cars[0].health = 1.0f;
    // Right behind me, with a rocket.
    b3Vec3 ahead = b3RotateVector(match->cars[0].rotation, b3Vec3_axisZ);
    car_place(&match->cars[2], b3MulAdd(match->cars[0].position, -10.0f, ahead),
              match->cars[0].rotation);
    match->cars[2].bot = (sim_bot){.skill = 3, .rival = 0, .pickup = -1, .node = -1};
    bool saw = false;
    for (int i = 0; i < 600 && !saw; ++i) {
        run(f, 1.0f / (float)APP_STEP_HZ);
        saw = f->runtime.game.watched == 2;
    }
    CHECK(match->cars[0].deaths == 1);
    CHECK(saw);
    run(f, 4.0f);
    CHECK(f->runtime.game.watched == 0);
    fixture_free(f);
}

static int shown(const fixture *f, int first, int count) {
    int n = 0;
    for (int i = first; i < first + count; ++i) {
        n += runtime_get_slot(&f->runtime, (uint32_t)i)->active ? 1 : 0;
    }
    return n;
}

static void test_a_slide_leaves_rubber(void) {
    fixture *f = fixture_driving();
    CHECK(shown(f, SLOT_SKIDS, GAME_SKIDS) == 0);
    car_place(&((sim_match *)(uintptr_t)sim_get())->cars[0], (b3Vec3){34.0f, 0.02f, -8.0f},
              arena_yaw(0.0f));
    headless_key(f->bridge, BRIDGE_KEY_FORWARD, true);
    run(f, 1.3f);
    CHECK(shown(f, SLOT_SKIDS, GAME_SKIDS) == 0); // rolling leaves nothing
    headless_key(f->bridge, BRIDGE_KEY_HANDBRAKE, true);
    headless_key(f->bridge, BRIDGE_KEY_RIGHT, true);
    run(f, 1.2f);
    int marks = shown(f, SLOT_SKIDS, GAME_SKIDS);
    CHECK(marks >= 4);
    // Every piece lies on the ground.
    for (uint32_t i = 0; i < GAME_SKIDS; ++i) {
        const runtime_slot *slot = runtime_get_slot(&f->runtime, SLOT_SKIDS + i);
        CHECK(!slot->active || fabsf(slot->position.y) < 0.2f);
    }
    headless_key(f->bridge, BRIDGE_KEY_FORWARD, false);
    headless_key(f->bridge, BRIDGE_KEY_HANDBRAKE, false);
    headless_key(f->bridge, BRIDGE_KEY_RIGHT, false);
    run(f, 30.0f);
    CHECK(shown(f, SLOT_SKIDS, GAME_SKIDS) == 0); // and is worn off in the end
    fixture_free(f);
}

static void test_damage_shows(void) {
    fixture *f = fixture_driving();
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    CHECK(shown(f, SLOT_BURNS, SIM_CARS) == 0);
    match->cars[1].health = 20.0f;
    run(f, 0.1f);
    CHECK(shown(f, SLOT_BURNS, SIM_CARS) == 1 && f->runtime.game.shown_burns[1] == 1);
    match->cars[1].wrecked = 100;
    run(f, 0.1f);
    CHECK(f->runtime.game.shown_burns[1] == 2);
    // In the sea it goes out.
    b3Body_SetTransform(match->cars[1].body, (b3Pos){90.0f, -8.0f, 90.0f}, b3Quat_identity);
    run(f, 0.1f);
    CHECK(shown(f, SLOT_BURNS, SIM_CARS) == 0);
    fixture_free(f);
}

// The shield is as long as the car, so it has to turn with it.
static void test_the_shield_turns_with_the_car(void) {
    fixture *f = fixture_driving();
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    car_place(&match->cars[1], (b3Vec3){20.0f, 0.02f, -30.0f}, arena_yaw(1.0f));
    match->cars[1].shield = 120;
    run(f, 0.5f);
    const runtime_slot *shield = runtime_get_slot(&f->runtime, SLOT_SHIELDS + 1);
    const runtime_slot *car = runtime_get_slot(&f->runtime, SLOT_CARS + 1);
    CHECK(shield->active);
    CHECK_NEAR(fabsf(shield->rotation.x * car->rotation.x + shield->rotation.y * car->rotation.y +
                     shield->rotation.z * car->rotation.z + shield->rotation.w * car->rotation.w),
               1.0, 0.001);
    fixture_free(f);
}

static void test_the_wheel_turns(void) {
    fixture *f = fixture_driving();
    quat horses = runtime_get_slot(&f->runtime, SLOT_CAROUSEL)->rotation;
    vec3 hub = slot_position(f, SLOT_WHEEL), before = slot_position(f, SLOT_GONDOLAS);
    run(f, 5.0f);
    for (int i = 0; i < GAME_GONDOLAS; ++i) {
        vec3 off = vec3_sub(slot_position(f, SLOT_GONDOLAS + i), hub);
        CHECK_NEAR(vec3_length(off), 11.0, 0.01);
        CHECK(slot_position(f, SLOT_GONDOLAS + i).y > 5.0f); // over the cars
    }
    CHECK(vec3_length(vec3_sub(slot_position(f, SLOT_GONDOLAS), before)) > 0.3f);
    CHECK(fabsf(runtime_get_slot(&f->runtime, SLOT_CAROUSEL)->rotation.y - horses.y) > 0.2f);
    fixture_free(f);
}

static void test_the_tram_is_drawn(void) {
    fixture *f = fixture_new();
    headless_menu(f->bridge, GAME_MENU_ARENA, ARENA_NEON_MILE);
    headless_menu(f->bridge, GAME_MENU_PLAY, 1);
    run(f, 0.1f);
    answer(f, "neon_mile", "neon_mile");
    CHECK(sim_get()->arena == ARENA_NEON_MILE);
    CHECK(!runtime_get_slot(&f->runtime, SLOT_TRAM)->active);
    CHECK(!runtime_get_slot(&f->runtime, SLOT_SIGNALS)->active);
    CHECK(slot_position(f, SLOT_GATES).y < 0.01f);
    // First the lamps and the gates, then the tram, where its body is.
    float warned = 0.0f;
    for (int i = 0; i < 300 && !runtime_get_slot(&f->runtime, SLOT_TRAM)->active; ++i) {
        warned += runtime_get_slot(&f->runtime, SLOT_SIGNALS)->active ? 0.1f : 0.0f;
        run(f, 0.1f);
    }
    CHECK(runtime_get_slot(&f->runtime, SLOT_TRAM)->active);
    CHECK(warned > 3.0f && slot_position(f, SLOT_GATES + 1).y > 4.0f);
    run(f, 1.0f);
    CHECK_NEAR(slot_position(f, SLOT_TRAM).x, b3Body_GetPosition(sim_get()->tram).x, 0.5);
    // And all of it goes away again.
    run(f, 9.0f);
    CHECK(!runtime_get_slot(&f->runtime, SLOT_TRAM)->active);
    CHECK(!runtime_get_slot(&f->runtime, SLOT_SIGNALS)->active);
    CHECK(slot_position(f, SLOT_GATES).y < 0.1f);
    fixture_free(f);
}

static void test_the_crane_is_drawn(void) {
    fixture *f = fixture_new();
    headless_menu(f->bridge, GAME_MENU_ARENA, ARENA_DRYDOCK);
    headless_menu(f->bridge, GAME_MENU_PLAY, 1);
    run(f, 0.1f);
    answer(f, "drydock", "drydock");
    CHECK(sim_get()->arena == ARENA_DRYDOCK);
    float marked = 0.0f, lowest = 100.0f;
    for (int i = 0; i < 400; ++i) { // twice to and fro
        crane_now now;
        run(f, 0.1f);
        CHECK(crane_look(sim_get(), &now));
        vec3 magnet = slot_position(f, SLOT_MAGNET), trolley = slot_position(f, SLOT_TROLLEY);
        CHECK_NEAR(b3Distance(now.magnet, (b3Vec3){magnet.x, magnet.y, magnet.z}), 0.0, 0.7);
        CHECK(trolley.x == magnet.x && trolley.z == magnet.z && trolley.y > magnet.y);
        CHECK(slot_position(f, SLOT_BRIDGE).x == magnet.x);
        lowest = fminf(lowest, magnet.y);
        // Its next mark can be seen for as long as it hasn't grabbed.
        const runtime_slot *mark = runtime_get_slot(&f->runtime, SLOT_MARK);
        CHECK(!now.warns || mark->active);
        CHECK(now.chosen || !mark->active);
        if (mark->active) {
            marked += 0.1f;
            CHECK_NEAR(mark->position.x, now.from.x, 0.01);
            CHECK_NEAR(mark->position.z, now.from.z, 0.01);
        }
    }
    CHECK(marked > 8.0f && marked < 32.0f && lowest < 10.0f);
    // Online a rewind can change where it goes after the mark is lit.
    crane_now now;
    while (crane_look(sim_get(), &now) && !now.warns) {
        run(f, 0.1f);
    }
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    match->crane_mark = match->crane_mark == 0 ? 1 : 0;
    float was = now.from.x;
    run(f, 0.1f);
    CHECK(crane_look(sim_get(), &now) && now.from.x != was);
    CHECK_NEAR(slot_position(f, SLOT_MARK).x, now.from.x, 0.01);
    CHECK_NEAR(slot_position(f, SLOT_MARK).z, now.from.z, 0.01);
    fixture_free(f);
}

// A minute of four bots, with a renderer that is always a tenth of a second behind.
static void test_the_other_weapons_are_drawn(void) {
    fixture *f = fixture_driving();
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    sim_car *car = &match->cars[0];
    int first = GAME_HUD_AMMO + SIM_WEAPON_REMOTE;
    // Gum lies on the road, and then under whoever drives into it.
    car->ammo[SIM_WEAPON_GUM] = 1;
    car->weapon = SIM_WEAPON_GUM;
    headless_key(f->bridge, BRIDGE_KEY_WEAPON, true);
    run(f, 1.0f);
    headless_key(f->bridge, BRIDGE_KEY_WEAPON, false);
    CHECK(shown(f, SLOT_SHOTS, SIM_SHOTS) == 1);
    CHECK(shown(f, SLOT_GUMMED, SIM_CARS) == 0);
    car->gummed = 60;
    run(f, 0.1f);
    CHECK(shown(f, SLOT_GUMMED, SIM_CARS) == 1);
    run(f, 1.5f);
    CHECK(shown(f, SLOT_GUMMED, SIM_CARS) == 0);
    // The page can tell a remote that waits from one that is still in the car.
    car->ammo[SIM_WEAPON_REMOTE] = 1;
    car->weapon = SIM_WEAPON_REMOTE;
    run(f, 0.1f);
    CHECK_NEAR(hud(f, first), 1.0, 0.0);
    headless_key(f->bridge, BRIDGE_KEY_WEAPON, true);
    run(f, 0.1f);
    CHECK_NEAR(hud(f, first), -1.0, 0.0);
    headless_key(f->bridge, BRIDGE_KEY_WEAPON, false);
    // Lightning is there at once, and soon gone.
    run(f, 3.0f);
    int before = shown(f, SLOT_EFFECTS, GAME_EFFECTS);
    car->ammo[SIM_WEAPON_ZAPPER] = 1;
    car->weapon = SIM_WEAPON_ZAPPER;
    headless_key(f->bridge, BRIDGE_KEY_WEAPON, true);
    run(f, 0.05f);
    CHECK(shown(f, SLOT_EFFECTS, GAME_EFFECTS) >= before + 3);
    fixture_free(f);
}

static void test_nothing_is_lost_on_the_way(void) {
    fixture *f = fixture_new();
    for (int i = 0; i < 600; ++i) {
        if (i == 590) { // everything goes and comes at once
            CHECK(shown(f, SLOT_SKIDS, GAME_SKIDS) > 20);
            headless_menu(f->bridge, GAME_MENU_RESTART, 0);
        }
        for (int step = 0; step < 6; ++step) {
            runtime_step(&f->runtime, 1.0f / (float)APP_STEP_HZ);
        }
        headless_drain(f->bridge, &f->outbox);
    }
    for (int i = 0; i < BRIDGE_RING_COUNT; ++i) {
        CHECK(atomic_load(&bridge_get_ring(f->bridge, i)->dropped) == 0);
    }
    fixture_free(f);
}

static float sound_of_car(const fixture *f, int index) {
    return hud(f, GAME_HUD_SOUND + GAME_SOUND_CARS + index);
}

// What the page's sound hears of a car that drives, and of one that slides on its roof.
static void test_sound_hears_the_car(void) {
    fixture *f = fixture_driving();
    CHECK_NEAR(sound_of_car(f, GAME_SOUND_CAR_SCRAPE), 0.0, 0.0);
    headless_key(f->bridge, BRIDGE_KEY_FORWARD, true);
    run(f, 1.0f);
    CHECK(sound_of_car(f, GAME_SOUND_CAR_SPEED) > 5.0f);
    CHECK(sound_of_car(f, GAME_SOUND_CAR_DRIVE) > 0.9f);
    CHECK_NEAR(sound_of_car(f, GAME_SOUND_CAR_WHEELS), 1.0, 0.0);
    CHECK_NEAR(sound_of_car(f, GAME_SOUND_CAR_AT), me(f)->position.x, 0.0);
    // Rolling, not spinning: the tread runs as fast as the ground.
    CHECK_NEAR(sound_of_car(f, GAME_SOUND_CAR_TREAD), me(f)->speed, 1.5);
    CHECK_NEAR(sound_of_car(f, GAME_SOUND_CAR_SCRAPE), 0.0, 0.0);
    headless_key(f->bridge, BRIDGE_KEY_FORWARD, false);

    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    b3Vec3 above = match->cars[0].position;
    above.y += 1.9f;
    car_place(&match->cars[0], above, b3MakeQuatFromAxisAngle(b3Vec3_axisZ, 3.14f));
    run(f, 0.1f);
    b3Body_SetLinearVelocity(match->cars[0].body, (b3Vec3){0.0f, -2.0f, 9.0f});
    float scrape = 0.0f;
    for (int i = 0; i < 30; ++i) {
        run(f, 1.0f / 60.0f);
        scrape = fmaxf(scrape, sound_of_car(f, GAME_SOUND_CAR_SCRAPE));
    }
    CHECK(scrape > 3.0f);
    CHECK_NEAR(sound_of_car(f, GAME_SOUND_CAR_WHEELS), 0.0, 0.0);
    fixture_free(f);
}

// The splash hangs on this: it has to be there in the step in which the car is lost.
static void test_sound_hears_a_car_fall_into_the_sea(void) {
    fixture *f = fixture_driving();
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    b3Vec3 over = match->cars[0].position;
    over.y = arena_get_spec(match->arena)->fall + 1.0f;
    car_place(&match->cars[0], over, b3Quat_identity);
    run(f, 1.0f / 60.0f);
    CHECK_NEAR(sound_of_car(f, GAME_SOUND_CAR_SUNK), 0.0, 0.0);
    int steps = 0;
    while (me(f)->wrecked == 0 && steps++ < 120) {
        CHECK_NEAR(sound_of_car(f, GAME_SOUND_CAR_SUNK), 0.0, 0.0);
        run(f, 1.0f / 60.0f);
    }
    CHECK(me(f)->wrecked > 0);
    CHECK_NEAR(sound_of_car(f, GAME_SOUND_CAR_SUNK), 1.0, 0.0);
    CHECK_NEAR(hud(f, GAME_HUD_CARS + GAME_HUD_CAR_HEALTH), 0.0, 0.0);
    fixture_free(f);
}

// The windsocks hang in a calm and stand out downwind in a storm. Lightning is drawn before
// it strikes and when it does.
static void test_the_storm_is_drawn(void) {
    fixture *f = fixture_new();
    headless_menu(f->bridge, GAME_MENU_ARENA, ARENA_GLADEPORT);
    headless_menu(f->bridge, GAME_MENU_PLAY, 1);
    run(f, 0.1f);
    answer(f, "gladeport", "gladeport");
    CHECK(sim_get()->arena == ARENA_GLADEPORT);
    int calm = 0, blown = 0, crackled = 0;
    for (int i = 0; i < 380; ++i) { // the first storm is over after 35 s
        run(f, 0.1f);
        storm_now now;
        CHECK(storm_look(sim_get(), &now));
        const runtime_slot *sock = runtime_get_slot(&f->runtime, SLOT_SOCKS);
        CHECK(sock->active);
        b3Quat turn = {{sock->rotation.x, sock->rotation.y, sock->rotation.z}, sock->rotation.w};
        b3Vec3 points = b3RotateVector(turn, b3Vec3_axisZ);
        calm += !now.warns && !now.blows && points.y < -0.8f;
        blown += now.blows && b3Dot(points, now.way) > 0.9f;
        bool zaps = false;
        for (int e = 0; e < GAME_EFFECTS; ++e) {
            const runtime_slot *effect =
                runtime_get_slot(&f->runtime, (uint32_t)(SLOT_EFFECTS + e));
            zaps |= effect->active && effect->position.y > 9.0f; // over the tower or a car
        }
        crackled += now.strikes >= 0.0f && zaps;
    }
    CHECK(calm > 100 && blown > 60 && crackled > 8);
    fixture_free(f);
}

// Whom the lightning is on can change after the fact when a match with others is played
// again. So the warning follows the match, and doesn't wait for an event.
static void test_the_lightning_warns_whom_it_is_on(void) {
    fixture *f = fixture_new();
    headless_menu(f->bridge, GAME_MENU_ARENA, ARENA_GLADEPORT);
    headless_menu(f->bridge, GAME_MENU_PLAY, 1);
    run(f, 0.1f);
    answer(f, "gladeport", "gladeport");
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    int me = f->runtime.game.me;
    CHECK(hud(f, GAME_HUD_BOLT) == 0.0f);
    match->tick = arena_get_spec(ARENA_GLADEPORT)->storm.every - 25u; // it has settled
    match->bolt = (int8_t)me;
    run(f, 0.05f);
    CHECK_NEAR(hud(f, GAME_HUD_BOLT), 0.36, 0.05);
    match->bolt = (int8_t)((me + 1) % SIM_CARS);
    run(f, 0.05f);
    CHECK(hud(f, GAME_HUD_BOLT) == 0.0f);
    match->bolt = (int8_t)me;
    run(f, 0.05f);
    CHECK(hud(f, GAME_HUD_BOLT) > 0.0f);
    run(f, 0.5f); // and after it has struck
    CHECK(hud(f, GAME_HUD_BOLT) == 0.0f);
    fixture_free(f);
}

// The whole sky lights up when it strikes, but not for whoever asked for less motion.
static void test_the_flash_can_be_turned_off(void) {
    fixture *f = fixture_new();
    headless_menu(f->bridge, GAME_MENU_ARENA, ARENA_GLADEPORT);
    headless_menu(f->bridge, GAME_MENU_PLAY, 1);
    run(f, 0.1f);
    answer(f, "gladeport", "gladeport");
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    uint32_t every = arena_get_spec(ARENA_GLADEPORT)->storm.every;
    for (uint32_t calm = 0; calm < 2; ++calm) {
        headless_menu(f->bridge, GAME_MENU_SHAKE, calm ? 0 : 100);
        run(f, 0.1f);
        uint32_t bolts = f->outbox.cues_by_id[SIM_EVENT_BOLT];
        match->tick = every * (calm + 1) - 10u;
        float brightest = 0.0f;
        for (int i = 0; i < 30; ++i) {
            run(f, 1.0f / (float)APP_STEP_HZ);
            brightest = fmaxf(brightest, f->runtime.game.flash);
        }
        CHECK(f->outbox.cues_by_id[SIM_EVENT_BOLT] == bolts + 1);
        CHECK(calm ? brightest == 0.0f : brightest > 0.9f);
        CHECK(f->runtime.game.flash == 0.0f); // and soon it is dark again
    }
    fixture_free(f);
}

// The dock is dry: a car that falls into it blows up and burns, and nothing splashes, to
// the ear or to the eye.
static void test_no_splash_in_the_dry_dock(void) {
    fixture *f = fixture_new();
    headless_menu(f->bridge, GAME_MENU_ARENA, ARENA_DRYDOCK);
    headless_menu(f->bridge, GAME_MENU_PLAY, 1);
    run(f, 0.1f);
    answer(f, "drydock", "drydock");
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    for (int i = 0; i < 100 && match->phase != SIM_PHASE_PLAY; ++i) {
        run(f, 0.1f);
    }
    car_place(&match->cars[0], (b3Vec3){-30.0f, -7.0f, 10.0f}, b3Quat_identity);
    bridge_ring *drawn = bridge_get_ring(f->bridge, BRIDGE_RING_APP_TO_RENDERER);
    int blasts = 0, splashes = 0, fires = 0;
    for (int i = 0; i < 180; ++i) {
        runtime_step(&f->runtime, 1.0f / (float)APP_STEP_HZ);
        bridge_record rec;
        while (bridge_ring_pop(drawn, &rec)) {
            if (rec.type != BRIDGE_CMD_SPAWN) {
                continue;
            }
            // The rivals may blow each other up, but not down there.
            bool deep = runtime_get_slot(&f->runtime, rec.u[0])->position.y < -5.0f;
            blasts += deep && rec.u[1] == bridge_hash("fx_blast");
            splashes += rec.u[1] == bridge_hash("fx_splash");
            fires += rec.u[0] == SLOT_BURNS && rec.u[1] == bridge_hash("fx_fire");
        }
        headless_drain(f->bridge, &f->outbox);
        CHECK_NEAR(sound_of_car(f, GAME_SOUND_CAR_SUNK), 0.0, 0.0);
    }
    CHECK(me(f)->wrecked > 0 && me(f)->position.y < -9.0f);
    // The explosion and the wreck itself, as on the ground.
    CHECK(blasts == 2 && splashes == 0 && fires == 1);
    fixture_free(f);
}

static void test_sound_hears_a_horn_as_long_as_it_is_pressed(void) {
    fixture *f = fixture_driving();
    CHECK_NEAR(sound_of_car(f, GAME_SOUND_CAR_HORN), 0.0, 0.0);
    headless_key(f->bridge, BRIDGE_KEY_HORN, true);
    run(f, 0.1f);
    CHECK_NEAR(sound_of_car(f, GAME_SOUND_CAR_HORN), 1.0, 0.0);
    run(f, 0.5f);
    CHECK_NEAR(sound_of_car(f, GAME_SOUND_CAR_HORN), 1.0, 0.0);
    headless_key(f->bridge, BRIDGE_KEY_HORN, false);
    run(f, 0.1f);
    CHECK_NEAR(sound_of_car(f, GAME_SOUND_CAR_HORN), 0.0, 0.0);
    fixture_free(f);
}

static float sound_of_shot(const fixture *f, int nth, int index) {
    return hud(f, GAME_HUD_SOUND + GAME_SOUND_SHOT + nth * GAME_SOUND_SHOT_SIZE + index);
}

// Two volleys at once are ten whistles. A rocket behind them is still heard, and a whistle.
static void test_sound_hears_the_rocket_behind_a_volley(void) {
    fixture *f = fixture_driving();
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    b3Vec3 here = me(f)->position;
    for (int i = 0; i <= 10; ++i) {
        bool rocket = i == 10;
        b3Vec3 off = {(float)i - 5.0f, rocket ? 40.0f : 12.0f, 0.0f};
        match->shots[i] = (sim_shot){.live = true,
                                     .on = -1,
                                     .target = -1,
                                     .kind = rocket ? SIM_WEAPON_ROCKET : SIM_WEAPON_SKYROCKET,
                                     .position = b3Add(here, off)};
    }
    run(f, 1.0f / 60.0f);
    CHECK(match->shots[0].live && match->shots[10].live);
    CHECK_NEAR(sound_of_shot(f, 0, GAME_SOUND_SHOT_KIND), (int)SIM_WEAPON_ROCKET + 1, 0.0);
    CHECK_NEAR(sound_of_shot(f, 5, GAME_SOUND_SHOT_KIND), (int)SIM_WEAPON_SKYROCKET + 1, 0.0);
    fixture_free(f);
}

// A remote says how soon it goes off by itself, also when it only sticks there.
static void test_sound_hears_a_remote_run_out(void) {
    fixture *f = fixture_driving();
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    match->shots[0] = (sim_shot){.live = true,
                                 .stuck = true,
                                 .on = -1,
                                 .target = -1,
                                 .owner = 1,
                                 .kind = SIM_WEAPON_REMOTE,
                                 .position = b3Add(me(f)->position, (b3Vec3){0.0f, 0.0f, 30.0f}),
                                 .normal = b3Vec3_axisY};
    run(f, 0.1f);
    CHECK_NEAR(sound_of_shot(f, 0, GAME_SOUND_SHOT_KIND), SIM_WEAPON_REMOTE + 1, 0.0);
    CHECK(sound_of_shot(f, 0, GAME_SOUND_SHOT_CLOSE) < 0.05f);
    match->shots[0].age = REMOTE_LASTS - 30;
    run(f, 0.1f);
    CHECK(sound_of_shot(f, 0, GAME_SOUND_SHOT_CLOSE) > 0.95f);
    fixture_free(f);
}

// Its pitch says how soon it goes off, so it mustn't change with how fast you drive.
static void test_sound_hears_a_remote_move_with_its_car(void) {
    fixture *f = fixture_driving();
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    headless_key(f->bridge, BRIDGE_KEY_FORWARD, true);
    run(f, 0.5f);
    match->shots[0] = (sim_shot){.live = true,
                                 .stuck = true,
                                 .on = 0,
                                 .target = -1,
                                 .owner = 1,
                                 .kind = SIM_WEAPON_REMOTE,
                                 .position = me(f)->position,
                                 .normal = {0.0f, 1.0f, 0.0f}}; // over its middle
    run(f, 0.5f);
    CHECK(match->shots[0].live && match->shots[0].on == 0);
    CHECK(b3Length(me(f)->velocity) > 5.0f);
    CHECK_NEAR(sound_of_shot(f, 0, GAME_SOUND_SHOT_KIND), SIM_WEAPON_REMOTE + 1, 0.0);
    const float *car = &me(f)->velocity.x;
    for (int i = 0; i < 3; ++i) {
        CHECK_NEAR(sound_of_shot(f, 0, GAME_SOUND_SHOT_VELOCITY + i), car[i], 0.001);
    }
    fixture_free(f);
}

// To the engine, the afterburner is a turbo. A rope that a parry gave to that car is not.
static void test_sound_hears_the_afterburner(void) {
    fixture *f = fixture_driving();
    sim_car *car = &((sim_match *)(uintptr_t)sim_get())->cars[2];
    static float out[GAME_SOUND_COUNT];
    const view_camera camera = {0};
    const float *boost = &out[GAME_SOUND_CARS + 2 * GAME_SOUND_CAR_SIZE + GAME_SOUND_CAR_BOOST];
    uint8_t kind = car->kind;
    car->kind = CAR_COMET;
    car->boosting = false;
    sound_step(out, &f->runtime.game, &camera);
    CHECK_NEAR(*boost, 0.0, 0.0);
    car->special_left = 50;
    sound_step(out, &f->runtime.game, &camera);
    CHECK_NEAR(*boost, 1.0, 0.0);
    car->hooked = 1;
    sound_step(out, &f->runtime.game, &camera);
    CHECK_NEAR(*boost, 0.0, 0.0);
    car->hooked = -1;
    car->special_left = 0;
    car->kind = kind;
    fixture_free(f);
}

// A burning road says where it burns, and for how long.
static void test_sound_hears_the_road_burn(void) {
    fixture *f = fixture_driving();
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    const int fire = GAME_HUD_SOUND + GAME_SOUND_FIRE;
    CHECK_NEAR(hud(f, fire + 3), 0.0, 0.0);
    b3Vec3 here = me(f)->position;
    for (int i = 0; i < 6; ++i) {
        match->flames[i] =
            (sim_flame){.owner = 1,
                        .left = 40,
                        .position = b3Add(here, (b3Vec3){0.0f, 0.0f, 20.0f + 3.0f * (float)i})};
    }
    run(f, 1.0f / 60.0f);
    CHECK_NEAR(hud(f, fire + 2), here.z + 20.0f, 0.01);
    float first = hud(f, fire + 3);
    CHECK(first > 0.3f && first <= 1.0f);
    run(f, 0.4f);
    CHECK(hud(f, fire + 3) < first && hud(f, fire + 3) > 0.0f);
    run(f, 0.4f);
    CHECK_NEAR(hud(f, fire + 3), 0.0, 0.0);
    fixture_free(f);
}

// The Ferris wheel says where it is, and rolls only while it is on the ground.
static void test_sound_hears_the_wheel(void) {
    fixture *f = fixture_driving();
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    const int wheel = GAME_HUD_SOUND + GAME_SOUND_WHEEL;
    run(f, 1.0f / 60.0f);
    CHECK_NEAR(hud(f, wheel + GAME_SOUND_WHEEL_THERE), 1.0, 0.0);
    CHECK_NEAR(hud(f, wheel + GAME_SOUND_WHEEL_AT + 1), WHEEL_HUB.y, 0.0);
    CHECK_NEAR(hud(f, wheel + GAME_SOUND_WHEEL_ROLLS), 0.0, 0.0);
    wheel_hurt(match, 0, 1000.0f, nullptr);
    float fastest = 0.0f;
    for (int i = 0; i < 1500 && match->wheel.state != SIM_WHEEL_GONE; ++i) {
        run(f, 1.0f / 60.0f);
        float rolls = hud(f, wheel + GAME_SOUND_WHEEL_ROLLS);
        fastest = fmaxf(fastest, rolls);
        if (match->wheel.state < SIM_WHEEL_OUT || match->wheel.rise != 0.0f) {
            CHECK_NEAR(rolls, 0.0, 0.0);
        }
    }
    CHECK(fastest > 14.0f);
    CHECK(match->wheel.state == SIM_WHEEL_GONE);
    run(f, 1.0f / 60.0f);
    CHECK_NEAR(hud(f, wheel + GAME_SOUND_WHEEL_THERE), 0.0, 0.0);
    fixture_free(f);
}

static void test_sound_hears_the_tram(void) {
    fixture *f = fixture_driving();
    const arena_tram *tram = &arena_get_spec(ARENA_NEON_MILE)->tram;
    const int at = GAME_HUD_SOUND + GAME_SOUND_TRAM;
    run(f, 1.0f / 60.0f);
    CHECK_NEAR(hud(f, GAME_HUD_SOUND + GAME_SOUND_ARENA), ARENA_BOARDWALK, 0.0);
    CHECK_NEAR(hud(f, at + GAME_SOUND_TRAM_SPEED), 0.0, 0.0);
    sim_start(&(sim_setup){.arena = ARENA_NEON_MILE,
                           .cars = {CAR_MARLIN, CAR_ZEST, CAR_REPO, CAR_COMET},
                           .length = 2 * 60 * SIM_HZ});
    bool came[2] = {false, false};
    for (int i = 0; i < 60 * 60; ++i) {
        run(f, 1.0f / 60.0f);
        tram_now now;
        CHECK(tram_look(sim_get(), &now));
        float speed = hud(f, at + GAME_SOUND_TRAM_SPEED);
        CHECK_NEAR(speed, now.announced ? now.way * tram->speed : 0.0f, 0.0);
        if (now.announced) {
            // Its end follows its front, and it comes from the gate.
            float nose = hud(f, at + GAME_SOUND_TRAM_NOSE);
            CHECK_NEAR(now.way * (nose - hud(f, at + GAME_SOUND_TRAM_TAIL)), 2.0f * tram->half[0],
                       0.01);
            float in = now.way * (nose - hud(f, at + GAME_SOUND_TRAM_GATE));
            CHECK_NEAR(in, -tram->speed * hud(f, at + GAME_SOUND_TRAM_UNTIL), 0.01);
            came[now.way > 0.0f] = true;
        }
    }
    CHECK(came[0] && came[1]);
    CHECK_NEAR(hud(f, GAME_HUD_SOUND + GAME_SOUND_ARENA), ARENA_NEON_MILE, 0.0);
    fixture_free(f);
}

// Where the crane's magnet is, when it grabs, and what hangs from it.
static void test_sound_hears_the_crane(void) {
    fixture *f = fixture_driving();
    const int at = GAME_HUD_SOUND + GAME_SOUND_CRANE;
    run(f, 1.0f / 60.0f);
    sim_start(&(sim_setup){.arena = ARENA_DRYDOCK,
                           .cars = {CAR_MARLIN, CAR_ZEST, CAR_REPO, CAR_COMET},
                           .length = 2 * 60 * SIM_HZ});
    bool warned = false;
    bool held[3] = {false, false, false};
    for (int i = 0; i < 40 * 60; ++i) {
        // One of them stands on its mark.
        sim_match *match = (sim_match *)(uintptr_t)sim_get();
        crane_now now;
        CHECK(crane_look(match, &now));
        if (now.warns && now.until > 0.1f && !crane_holds(match, 1)) {
            b3Vec3 mark = b3Add(now.from, (b3Vec3){0.0f, 1.0f, 0.0f});
            b3Body_SetTransform(match->cars[1].body, b3ToPos(mark), b3Quat_identity);
            b3Body_SetLinearVelocity(match->cars[1].body, b3Vec3_zero);
        }
        run(f, 1.0f / 60.0f);
        CHECK(crane_look(sim_get(), &now));
        for (int axis = 0; axis < 3; ++axis) {
            CHECK_NEAR(hud(f, at + GAME_SOUND_CRANE_AT + axis), (&now.magnet.x)[axis], 0.001);
        }
        CHECK_NEAR(hud(f, at + GAME_SOUND_CRANE_UNTIL), now.warns ? now.until : 0.0f, 0.001);
        const int holds = (int)hud(f, at + GAME_SOUND_CRANE_HOLDS);
        if (crane_holds(sim_get(), 1)) {
            CHECK(holds == 2);
        } else if (!now.carries) {
            CHECK(holds == 0);
        }
        held[holds] = true;
        warned = warned || now.warns;
    }
    CHECK(warned && held[0] && held[2]);
    fixture_free(f);
}

// Where a boss is, how fast, and how long until it strikes.
static void test_sound_hears_a_boss(void) {
    fixture *f = fixture_driving();
    const int at = GAME_HUD_SOUND + GAME_SOUND_BOSS;
    run(f, 1.0f);
    for (int i = 0; i < GAME_SOUND_COUNT - GAME_SOUND_BOSS; ++i) {
        CHECK_NEAR(hud(f, at + i), 0.0, 0.0);
    }
    static const struct {
        uint8_t arena, boss;
        float most, warns; // m/s, seconds
    } BOSSES[] = {{ARENA_BOARDWALK, SIM_BOSS_CLAW, 24.0f, 0.9f},
                  {ARENA_NEON_MILE, SIM_BOSS_RUNAWAY, 31.0f, 0.6f}};
    for (int b = 0; b < 2; ++b) {
        sim_start(&(sim_setup){.arena = BOSSES[b].arena,
                               .cars = {CAR_MARLIN, CAR_ZEST, CAR_REPO, CAR_COMET},
                               .length = 2 * 60 * SIM_HZ,
                               .boss = BOSSES[b].boss});
        const sim_boss *boss = &sim_get()->boss;
        float fastest = 0.0f, longest = 0.0f, left = 0.0f;
        int struck = 0;
        for (int i = 0; i < 40 * 60; ++i) {
            run(f, 1.0f / 60.0f);
            CHECK_NEAR(hud(f, at + GAME_SOUND_BOSS_STATE), boss->state, 0.0);
            CHECK_NEAR(hud(f, at + GAME_SOUND_BOSS_AT + 2), boss->at.z, 0.0);
            float x = hud(f, at + GAME_SOUND_BOSS_VELOCITY);
            float z = hud(f, at + GAME_SOUND_BOSS_VELOCITY + 2);
            fastest = fmaxf(fastest, sqrtf(x * x + z * z));
            float now = hud(f, at + GAME_SOUND_BOSS_LEFT);
            if (left > 0.0f) { // it runs down, and then it strikes
                CHECK_NEAR(now, left - 1.0f / 60.0f, 0.001);
                CHECK(now > 0.001f || boss->state != SIM_BOSS_AIMS);
                struck += now > 0.001f ? 0 : 1;
            }
            left = now > 0.001f ? now : 0.0f;
            longest = fmaxf(longest, now);
        }
        CHECK(struck >= 2);
        CHECK(fastest > 10.0f && fastest < BOSSES[b].most + 0.1f);
        CHECK_NEAR(longest, BOSSES[b].warns, 0.02);
        // The clock runs out while it aims or charges: nothing of that is heard for ever.
        static const uint8_t STATES[] = {SIM_BOSS_AIMS, SIM_BOSS_CHARGES, SIM_BOSS_BEATEN};
        for (int i = 0; i < 3; ++i) {
            sim_match *match = (sim_match *)(uintptr_t)sim_get();
            match->phase = SIM_PHASE_PLAY;
            match->clock = 1000;
            boss_turn_to(&match->boss, STATES[i], 30);
            run(f, 1.0f / 60.0f);
            CHECK_NEAR(hud(f, at + GAME_SOUND_BOSS_STATE), STATES[i], 0.0);
            CHECK((hud(f, at + GAME_SOUND_BOSS_LEFT) > 0.0f) == (i == 0));
            match->clock = 1;
            run(f, 0.2f);
            CHECK(sim_get()->phase == SIM_PHASE_OVER);
            // But when it is beaten, it stays so.
            int state = i == 2 ? SIM_BOSS_BEATEN : SIM_BOSS_LOOKS;
            CHECK_NEAR(hud(f, at + GAME_SOUND_BOSS_STATE), state, 0.0);
            CHECK_NEAR(hud(f, at + GAME_SOUND_BOSS_LEFT), 0.0, 0.0);
        }
    }
    fixture_free(f);
}

static void test_sound_hears_a_wave_and_a_whirlpool(void) {
    fixture *f = fixture_driving();
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    const int water = GAME_HUD_SOUND + GAME_SOUND_CARS + GAME_SOUND_CAR_WATER;
    run(f, 1.0f / 60.0f);
    CHECK_NEAR(hud(f, water), 0.0, 0.0);
    sim_car *car = &match->cars[0];
    const struct {
        uint8_t car;
        int lasts;
        float from, to; // one tick after it starts, and at its end
    } specials[] = {
        {CAR_KAHUNA, WAVE_TICKS, 0.4f, 32.0f},
        {CAR_RIPTIDE, POOL_TICKS + 1, -0.01f, -0.99f},
    };
    for (int s = 0; s < 2; ++s) {
        car->kind = specials[s].car;
        car->special_left = (uint16_t)specials[s].lasts;
        car->special_at = car->position;
        run(f, 1.0f / 60.0f);
        CHECK_NEAR(hud(f, water), specials[s].from, 0.05);
        float last = 0.0f;
        for (int i = 0; i < specials[s].lasts + 5; ++i) {
            run(f, 1.0f / 60.0f);
            float now = hud(f, water);
            CHECK(now == 0.0f || fabsf(now) >= fabsf(last));
            last = now != 0.0f ? now : last;
        }
        CHECK_NEAR(last, specials[s].to, 0.5);
        CHECK_NEAR(hud(f, water), 0.0, 0.0);
    }
    fixture_free(f);
}

static void test_sound_knows_what_was_hit(void) {
    fixture *f = fixture_driving();
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    b3Vec3 down = {0.0f, -1.0f, 0.0f}, at = me(f)->position;
    at.y += 5.0f;
    sim_event shot = {
        .type = SIM_EVENT_SHOT, .other = -1, .value = 5.0f, .where = at, .normal = down};
    CHECK(sound_of_event(&shot) == me(f)->wheels[0].surface);
    shot.normal.y = 1.0f; // into the sky
    CHECK(sound_of_event(&shot) == GAME_SOUND_OF_NOTHING);
    shot.other = 2;
    CHECK(sound_of_event(&shot) == GAME_SOUND_OF_CAR);
    sim_event hit = {.type = SIM_EVENT_HIT, .other = SIM_TAG_PROP};
    CHECK(sound_of_event(&hit) == GAME_SOUND_OF_PROP + match->props[0].kind);

    // A rocket in the air, and then none.
    const int first = GAME_HUD_SOUND + GAME_SOUND_SHOT;
    CHECK_NEAR(hud(f, first + GAME_SOUND_SHOT_KIND), 0.0, 0.0);
    match->cars[0].ammo[SIM_WEAPON_ROCKET] = 1;
    match->cars[0].weapon = SIM_WEAPON_ROCKET;
    headless_key(f->bridge, BRIDGE_KEY_WEAPON, true);
    run(f, 0.05f);
    CHECK_NEAR(hud(f, first + GAME_SOUND_SHOT_KIND), (int)SIM_WEAPON_ROCKET + 1, 0.0);
    run(f, 6.0f);
    CHECK_NEAR(hud(f, first + GAME_SOUND_SHOT_KIND), 0.0, 0.0);
    fixture_free(f);
}

// Gum lies around for a long time, but it doesn't take a rocket's place.
static void test_sound_hears_the_rocket_behind_the_gum(void) {
    fixture *f = fixture_driving();
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    for (int i = 0; i <= GAME_SOUND_SHOTS; ++i) {
        bool rocket = i == GAME_SOUND_SHOTS;
        b3Vec3 at = me(f)->position;
        at.y += rocket ? 30.0f : 0.05f;
        at.x += rocket ? 0.0f : (float)i - 12.0f;
        match->shots[i] = (sim_shot){.live = true,
                                     .stuck = !rocket,
                                     .kind = rocket ? SIM_WEAPON_ROCKET : SIM_WEAPON_GUM,
                                     .target = -1,
                                     .on = -1,
                                     .normal = b3Vec3_axisY,
                                     .velocity = {0.0f, 0.0f, rocket ? 30.0f : 0.0f},
                                     .position = at};
    }
    run(f, 1.0f / 60.0f);
    CHECK(match->shots[GAME_SOUND_SHOTS].live && match->shots[0].live);
    const int first = GAME_HUD_SOUND + GAME_SOUND_SHOT;
    CHECK_NEAR(hud(f, first + GAME_SOUND_SHOT_KIND), (int)SIM_WEAPON_ROCKET + 1, 0.0);
    fixture_free(f);
}

// Fireworks out of a sunroof come in swarms, and don't take a rocket's place either.
static void test_sound_hears_the_rocket_behind_the_fireworks(void) {
    fixture *f = fixture_driving();
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    for (int i = 0; i <= GAME_SOUND_SHOTS; ++i) {
        bool rocket = i == GAME_SOUND_SHOTS;
        b3Vec3 at = me(f)->position;
        at.y += rocket ? 40.0f : 10.0f;
        at.x += (float)i;
        match->shots[i] = (sim_shot){.live = true,
                                     .kind = rocket ? SIM_WEAPON_ROCKET : SIM_SHOT_STAR,
                                     .target = -1,
                                     .on = -1,
                                     .normal = b3Vec3_axisY,
                                     .velocity = {0.0f, 0.0f, 30.0f},
                                     .position = at};
    }
    run(f, 1.0f / 60.0f);
    CHECK(match->shots[GAME_SOUND_SHOTS].live && match->shots[0].live);
    const int first = GAME_HUD_SOUND + GAME_SOUND_SHOT;
    CHECK_NEAR(hud(f, first + GAME_SOUND_SHOT_KIND), (int)SIM_WEAPON_ROCKET + 1, 0.0);
    CHECK_NEAR(hud(f, first + GAME_SOUND_SHOT_SIZE + GAME_SOUND_SHOT_KIND), (int)SIM_SHOT_STAR + 1,
               0.0);
    fixture_free(f);
}

int main(void) {
    test_a_slide_leaves_rubber();
    test_damage_shows();
    test_the_shield_turns_with_the_car();
    test_the_wheel_turns();
    test_the_tram_is_drawn();
    test_the_crane_is_drawn();
    test_the_storm_is_drawn();
    test_the_flash_can_be_turned_off();
    test_the_lightning_warns_whom_it_is_on();
    test_the_other_weapons_are_drawn();
    test_nothing_is_lost_on_the_way();
    test_the_mouse_fights();
    test_look_back();
    test_tempo();
    test_tempo_in_a_match();
    test_over_the_tram();
    test_the_cameras_taste();
    test_the_camera_on_the_ropes();
    test_a_beaten_car();
    test_loose_parts_are_heard();
    test_circles();
    test_the_camera_at_a_wall();
    test_settings();
    test_the_garage();
    test_the_garage_shows_the_move(ARENA_BOARDWALK);
    test_the_garage_shows_the_move(ARENA_NEON_MILE);
    test_the_garage_shows_the_move(ARENA_DRYDOCK);
    test_the_garage_shows_the_move(ARENA_GLADEPORT);
    test_the_camera_looks_at_who_did_it();
    test_everything_that_moves_is_drawn();
    test_a_new_match_puts_the_old_one_away();
    test_keys_and_sticks_drive();
    test_the_camera_follows();
    test_screens();
    test_play_while_loading();
    test_a_new_run_while_loading();
    test_another_arena();
    test_arcade();
    test_a_stage_that_does_not_load();
    test_a_run_without_a_network();
    test_an_arena_that_does_not_load();
    test_no_arena_loads();
    test_the_first_arena_does_not_load();
    test_a_new_app_stays_in_the_arena();
    test_special_meter();
    test_warned_of_a_rocket();
    test_shooting();
    test_marks_over_rivals();
    test_sound_hears_the_car();
    test_sound_hears_a_car_fall_into_the_sea();
    test_no_splash_in_the_dry_dock();
    test_sound_hears_a_horn_as_long_as_it_is_pressed();
    test_sound_hears_the_rocket_behind_a_volley();
    test_sound_hears_a_remote_run_out();
    test_sound_hears_a_remote_move_with_its_car();
    test_sound_hears_the_afterburner();
    test_sound_hears_the_road_burn();
    test_sound_hears_the_wheel();
    test_sound_hears_the_tram();
    test_sound_hears_the_crane();
    test_sound_hears_a_boss();
    test_sound_hears_a_wave_and_a_whirlpool();
    test_sound_knows_what_was_hit();
    test_sound_hears_the_rocket_behind_the_gum();
    test_sound_hears_the_rocket_behind_the_fireworks();
    return check_report();
}
