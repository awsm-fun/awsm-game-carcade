// test_replay.c — a match in which the truth about the others comes late, and is not
// what was guessed: in the end it is the same match, and each thing was said once.

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "game/game.h"
#include "game/hud.h"
#include "game/replay.h"
#include "game/rivals.h"
#include "game/said.h"
#include "runtime/bridge.h"
#include "runtime/check.h"
#include "runtime/headless.h"
#include "runtime/runtime.h"
#include "sim/tuning.h"

enum { TICKS = 1500, CUES_MAX = 20000, LIST_MAX = 20000 };

typedef struct fixture {
    bridge_header *bridge;
    runtime_state runtime;
} fixture;

// ── What really happened ───────────────────────────────────────────────────

static sim_input truth[TICKS][SIM_CARS];
static sim_event events[LIST_MAX]; // everything that is worth a cue
static int event_count;
static uint64_t last_hash;

// How often a car got worse, by what it is then: beaten, or a wreck.
typedef struct worse {
    int beaten, wrecks;
} worse;
static worse real;

static game_body body_of(int car) {
    const sim_car *is = &sim_get()->cars[car];
    return is->wrecked > 0                                      ? GAME_BODY_WRECK
           : is->health < 0.5f * car_get_spec(is->kind)->health ? GAME_BODY_BEATEN
                                                                : GAME_BODY_WHOLE;
}

static void begin(void) {
    sim_start(&(sim_setup){.arena = ARENA_BOARDWALK, .seed = 5});
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    for (int c = 0; c < SIM_CARS; ++c) {
        // So that there are wrecks, but nobody is beaten yet.
        match->cars[c].health = 0.6f * car_get_spec(match->cars[c].kind)->health;
        // Everyone has three kinds, and all kinds are there.
        match->cars[c].weapon = SIM_WEAPON_ROCKET;
        match->cars[c].ammo[SIM_WEAPON_ROCKET] = 3;
        match->cars[c].ammo[c % 2 == 0 ? SIM_WEAPON_GUM : SIM_WEAPON_SKYROCKET] = 5;
        match->cars[c].ammo[c < 2 ? SIM_WEAPON_ZAPPER : SIM_WEAPON_REMOTE] = 5;
    }
}

static bool light(const sim_event *event) {
    return (event->type == SIM_EVENT_PROP || event->type == SIM_EVENT_HIT) && event->value < 2.0f;
}

static void play_the_truth(void) {
    begin();
    event_count = 0;
    real = (worse){0};
    game_body before[SIM_CARS];
    for (int c = 0; c < SIM_CARS; ++c) {
        before[c] = body_of(c);
    }
    for (uint32_t t = 0; t < TICKS; ++t) {
        for (int c = 0; c < SIM_CARS; ++c) {
            // The last second is all quiet, so that everything can settle.
            truth[t][c] = t < TICKS - 60 ? rival_plays(c, t) : (sim_input){0};
        }
        sim_events now;
        sim_step(truth[t], &now);
        for (int i = 0; i < now.count; ++i) {
            if (!light(&now.list[i])) {
                events[event_count++] = now.list[i];
            }
        }
        for (int c = 0; c < SIM_CARS; ++c) {
            game_body is = body_of(c);
            real.wrecks += is > before[c] && is == GAME_BODY_WRECK ? 1 : 0;
            real.beaten += is > before[c] && is == GAME_BODY_BEATEN ? 1 : 0;
            before[c] = is;
        }
    }
    last_hash = sim_hash();
}

// ── What the player is shown ───────────────────────────────────────────────

typedef struct cue {
    uint32_t type, tick; // the tick that was newest when it came
    float value, car, other;
} cue;
static cue cues[CUES_MAX];
static int cue_count;
static worse shown_worse; // how often parts came off

static void collect(fixture *f, uint32_t tick) {
    bridge_record rec;
    while (bridge_ring_pop(bridge_get_ring(f->bridge, BRIDGE_RING_APP_TO_DOM), &rec)) {
        if (rec.type == BRIDGE_CUE && cue_count < CUES_MAX) {
            cues[cue_count++] = (cue){rec.u[0], tick, rec.f[1], rec.f[5], rec.f[6]};
        }
    }
    while (bridge_ring_pop(bridge_get_ring(f->bridge, BRIDGE_RING_APP_TO_RENDERER), &rec)) {
    }
}

static fixture *fixture_new(void) {
    fixture *f = calloc(1, sizeof *f);
    f->bridge = bridge_create((float)APP_STEP_HZ);
    runtime_init(&f->runtime, f->bridge);
    game_headless_scene(f->bridge, false);
    runtime_step(&f->runtime, 1.0f / (float)APP_STEP_HZ);
    CHECK(replay_prepare());
    begin();
    replay_begin();
    collect(f, 0);
    cue_count = 0;
    shown_worse = (worse){0};
    return f;
}

static void fixture_free(fixture *f) {
    bridge_destroy(f->bridge);
    free(f);
}

typedef struct network {
    uint32_t delay, jitter; // ticks until the others' moves are here
    bool clever;            // guesses are always right, but played again all the same
} network;

// Plays the match as online.c does, with what the network has brought so far.
// Returns the ticks that were played again.
static uint32_t play(fixture *f, network net) {
    static uint32_t due[TICKS][SIM_CARS];
    static sim_input used[TICKS][SIM_CARS];
    uint32_t saved[REPLAY_SAVES]; // 1 + the tick of each save, or 0
    memset(saved, 0, sizeof saved);
    uint32_t random = 77, again = 0, game = 0, settled = 0;
    for (uint32_t t = 0; t < TICKS; ++t) {
        for (int c = 0; c < SIM_CARS; ++c) {
            random = random * 1664525u + 1013904223u;
            due[t][c] = c == 0 ? t : t + net.delay + (random >> 16) % (net.jitter + 1u);
        }
    }
    for (uint32_t now = 1; settled < TICKS; ++now) {
        uint32_t target = now < TICKS ? now : TICKS;
        while (settled < target) {
            bool here = true;
            for (int c = 0; c < SIM_CARS; ++c) {
                here = here && due[settled][c] <= now;
            }
            if (!here) {
                break;
            }
            settled += 1;
        }
        // The first tick that was played with something that turned out wrong.
        uint32_t from = settled > 60 ? settled - 60 : 0;
        uint32_t wrong = target;
        sim_input best[SIM_CARS], known[SIM_CARS] = {0};
        for (uint32_t t = from; t < target; ++t) {
            for (int c = 0; c < SIM_CARS; ++c) {
                bool here = due[t][c] <= now;
                known[c] = here ? truth[t][c] : known[c];
                best[c] = here || net.clever ? truth[t][c] : known[c];
            }
            if (t < game && memcmp(best, used[t], sizeof best) != 0 && t < wrong) {
                wrong = t;
            }
        }
        if (net.clever && now % 7 == 0 && game > 12) {
            wrong = game - 12; // for nothing
        }
        if (wrong < game) {
            uint32_t slot = 0, newest = 0;
            for (uint32_t i = 0; i < REPLAY_SAVES; ++i) {
                if (saved[i] <= wrong + 1 && saved[i] > newest) {
                    newest = saved[i];
                    slot = i;
                }
            }
            CHECK(newest > 0);
            replay_restore(slot);
            again += game - (newest - 1);
            game = newest - 1;
        }
        memset(known, 0, sizeof known);
        for (uint32_t t = from < game ? from : game; t < target; ++t) {
            for (int c = 0; c < SIM_CARS; ++c) {
                bool here = due[t][c] <= now;
                known[c] = here ? truth[t][c] : known[c];
                best[c] = here || net.clever ? truth[t][c] : known[c];
            }
            if (t < game) {
                continue;
            }
            if (t % 4 == 0) {
                saved[t / 4 % REPLAY_SAVES] = t + 1;
                replay_save(t / 4 % REPLAY_SAVES);
            }
            memcpy(used[t], best, sizeof best);
            replay_step(&f->runtime, best);
            game = t + 1;
        }
        // A picture now and then, as on a slow or an uneven display.
        if (now % 5 != 2 || now >= TICKS) {
            f->runtime.step += 1;
            const game_state *drawn = &f->runtime.game;
            uint8_t before[SIM_CARS];
            memcpy(before, drawn->shed, sizeof before);
            int bit = drawn->next_bit;
            replay_show(&f->runtime, &f->runtime.game, settled);
            collect(f, game);
            int parts = (drawn->next_bit - bit + GAME_BITS) % GAME_BITS;
            for (int c = 0; c < SIM_CARS; ++c) {
                // Not from a car that is better: that throws nothing.
                bool worse_now = drawn->shed[c] > before[c];
                shown_worse.wrecks += worse_now && drawn->shed[c] == GAME_BODY_WRECK ? 1 : 0;
                shown_worse.beaten += worse_now && drawn->shed[c] == GAME_BODY_BEATEN ? 1 : 0;
                parts -= !worse_now ? 0 : drawn->shed[c] == GAME_BODY_WRECK ? 6 : 2;
            }
            CHECK(parts == 0);
        }
    }
    CHECK(!replay_failed());
    return again;
}

static int count_events(uint32_t type) {
    int count = 0;
    for (int i = 0; i < event_count; ++i) {
        count += events[i].type == type ? 1 : 0;
    }
    return count;
}

// What isn't said before it is certain.
static constexpr uint64_t SETTLED = 1ull << SIM_EVENT_WRECK | 1ull << SIM_EVENT_POINTS;
// All that the match says itself. A GAME_CUE_BOUNCE is none of that.
static constexpr uint64_t EVENTS = (1ull << SIM_EVENT_TYPES) - 1;

// The cues of these types are exactly the events, in order.
static void check_exactly(uint64_t mask) {
    int next = 0, wrong = 0;
    for (int i = 0; i < event_count; ++i) {
        const sim_event *event = &events[i];
        if ((mask >> event->type & 1u) == 0) {
            continue;
        }
        while (next < cue_count && (mask >> cues[next].type & 1u) == 0) {
            next += 1;
        }
        bool same = next < cue_count && cues[next].type == event->type &&
                    cues[next].value == event->value && cues[next].car == (float)event->car &&
                    cues[next].other == (float)event->other;
        wrong += same ? 0 : 1;
        next += 1;
    }
    while (next < cue_count && (mask >> cues[next].type & 1u) == 0) {
        next += 1;
    }
    CHECK(wrong == 0);
    CHECK(next >= cue_count);
}

// Parts come off once for each time a car really got worse.
static void check_the_parts(void) {
    CHECK(real.beaten > 2 && real.wrecks > 2);
    CHECK(shown_worse.beaten == real.beaten && shown_worse.wrecks == real.wrecks);
    // And they land once, however often the match is played again: a few bounces each.
    int parts = 2 * real.beaten + 6 * real.wrecks, bounces = 0;
    for (int i = 0; i < cue_count; ++i) {
        bounces += cues[i].type == GAME_CUE_BOUNCE ? 1 : 0;
    }
    printf("%d parts came off, %d bounces were heard\n", parts, bounces);
    CHECK(bounces > parts / 2 && bounces < 8 * parts);
}

// The guesses are right, and everything is still played again all the time: the
// player doesn't notice.
static void test_nothing_is_said_twice(void) {
    fixture *f = fixture_new();
    uint32_t again = play(f, (network){.delay = 6, .clever = true});
    CHECK(again > TICKS);
    CHECK(sim_hash() == last_hash);
    check_exactly(EVENTS & ~SETTLED);
    check_exactly(SETTLED); // these come a little later than the rest
    check_the_parts();
    fixture_free(f);
}

static void test_wrong_guesses(network net) {
    fixture *f = fixture_new();
    uint32_t again = play(f, net);
    CHECK(again > TICKS / 4);
    // The same match in the end...
    CHECK(sim_hash() == last_hash);
    // ...the same wrecks and points, and not a single one that wasn't...
    check_exactly(SETTLED);
    check_the_parts();
    // ...and everything else that happened was said, too. A little more than that
    // was: what was guessed wrong can't be taken back.
    int extra = 0;
    for (uint32_t type = 0; type <= SIM_EVENT_SNAP; ++type) {
        for (int car = -1; car < SIM_CARS; ++car) {
            int happened = 0, said = 0;
            for (int i = 0; i < event_count; ++i) {
                happened += events[i].type == type && events[i].car == car ? 1 : 0;
            }
            for (int i = 0; i < cue_count; ++i) {
                said += cues[i].type == type && cues[i].car == (float)car ? 1 : 0;
            }
            CHECK(said >= happened);
            extra += said - happened;
        }
    }
    printf("delay %u to %u ticks: %d events, %d said for nothing, %u ticks played again\n",
           net.delay, net.delay + net.jitter, event_count, extra, again);
    CHECK(extra < event_count / 2);
    // The picture is that of the match, once the corrections have faded.
    for (int c = 0; c < SIM_CARS; ++c) {
        vec3 at = runtime_get_slot(&f->runtime, (uint32_t)(SLOT_CARS + c))->position;
        CHECK_NEAR(at.x, sim_get()->cars[c].position.x, 0.003);
        CHECK_NEAR(at.z, sim_get()->cars[c].position.z, 0.003);
    }
    fixture_free(f);
}

// Nobody reads of a wreck before it is certain.
static void test_wrecks_wait_until_settled(void) {
    fixture *f = fixture_new();
    play(f, (network){.delay = 20});
    int wrecks = 0;
    for (int i = 0; i < cue_count; ++i) {
        if (cues[i].type != SIM_EVENT_WRECK) {
            continue;
        }
        for (int e = 0, nth = 0; e < event_count; ++e) {
            if (events[e].type == SIM_EVENT_WRECK && nth++ == wrecks) {
                CHECK(cues[i].tick >= events[e].tick + 19u);
            }
        }
        wrecks += 1;
    }
    CHECK(wrecks == count_events(SIM_EVENT_WRECK) && wrecks > 2);
    fixture_free(f);
}

// ── One event at a time ────────────────────────────────────────────────────

static said_state said;
static sim_events draw, tell;

static void hear(uint32_t tick, uint8_t type, int car, int other) {
    sim_events now = {.count = 1};
    now.list[0] = (sim_event){
        .tick = tick, .type = type, .car = (int8_t)car, .other = (int16_t)other, .value = 5.0f};
    said_hear(&said, &now);
}

static void test_events_one_by_one(void) {
    said_begin(&said);
    hear(100, SIM_EVENT_EXPLODE, 1, 2);
    hear(101, SIM_EVENT_HIT, 1, 2);
    said_take(&said, 101, 90, false, &draw, &tell);
    CHECK(draw.count == 2 && tell.count == 2);
    // Played again: one comes a little later, the other is with somebody else.
    said_rewind(&said, 95);
    hear(103, SIM_EVENT_HIT, 1, 3);
    hear(106, SIM_EVENT_EXPLODE, 1, 2);
    said_take(&said, 106, 90, false, &draw, &tell);
    CHECK(tell.count == 1 && tell.list[0].type == SIM_EVENT_HIT && tell.list[0].other == 3);
    // Twice in the truth, once so far: that is one more.
    said_rewind(&said, 95);
    hear(100, SIM_EVENT_EXPLODE, 1, 2);
    hear(106, SIM_EVENT_EXPLODE, 1, 2);
    said_take(&said, 106, 90, false, &draw, &tell);
    CHECK(tell.count == 1 && tell.list[0].type == SIM_EVENT_EXPLODE);

    // A wreck is drawn at once, but told when it is settled, with what is true then.
    said_begin(&said);
    hear(200, SIM_EVENT_WRECK, 2, 0);
    said_take(&said, 201, 180, false, &draw, &tell);
    CHECK(draw.count == 1 && tell.count == 0);
    said_rewind(&said, 190);
    hear(204, SIM_EVENT_WRECK, 2, 3); // another killer
    said_take(&said, 205, 203, false, &draw, &tell);
    CHECK(draw.count == 0 && tell.count == 0);
    said_take(&said, 206, 204, false, &draw, &tell);
    CHECK(tell.count == 1 && tell.list[0].other == 3);
    said_take(&said, 207, 205, false, &draw, &tell);
    CHECK(tell.count == 0);
    // One that never was isn't told.
    hear(230, SIM_EVENT_WRECK, 1, 0);
    said_rewind(&said, 229);
    said_take(&said, 240, 235, false, &draw, &tell);
    CHECK(tell.count == 0);

    // A repair goes back further than anything is remembered. What was told then
    // isn't told again...
    said_begin(&said);
    hear(100, SIM_EVENT_WRECK, 2, 0);
    int wrecks = 0;
    for (uint32_t t = 101; t <= 260; ++t) {
        said_take(&said, t, t - 36, false, &draw, &tell);
        wrecks += tell.count;
    }
    CHECK(wrecks == 1);
    said_rewind(&said, 60);
    hear(100, SIM_EVENT_WRECK, 2, 0);
    said_take(&said, 260, 224, false, &draw, &tell);
    CHECK(draw.count == 0 && tell.count == 0);
    // ...nor what is still remembered, however much else happens on the way there.
    said_begin(&said);
    hear(1000, SIM_EVENT_WRECK, 2, 0);
    said_take(&said, 1000, 1000, false, &draw, &tell);
    CHECK(tell.count == 1);
    said_rewind(&said, 0);
    for (uint32_t t = 1; t < 900; ++t) {
        hear(t, SIM_EVENT_PROP, 0, 1);
        hear(t, SIM_EVENT_SHOT, 1, -1);
    }
    hear(1000, SIM_EVENT_WRECK, 2, 0);
    said_take(&said, 1000, 1000, false, &draw, &tell);
    CHECK(draw.count == 0 && tell.count == 0);

    // After a long sleep nobody wants to hear all that was missed.
    said_begin(&said);
    for (uint32_t t = 0; t < 3000; ++t) {
        hear(t, SIM_EVENT_SHOT, 1, -1);
        hear(t, SIM_EVENT_WRECK, 1, -1);
    }
    said_take(&said, 3000, 2999, false, &draw, &tell);
    CHECK(draw.count == SIM_EVENTS && draw.list[0].tick >= 2900);
    CHECK(said.count <= SAID_MAX);
    // Also when it was a short one: only the last moment, but all that is settled.
    said_begin(&said);
    for (uint32_t t = 0; t < 60; ++t) {
        hear(t, SIM_EVENT_SHOT, 1, -1);
    }
    hear(20, SIM_EVENT_WRECK, 1, -1);
    said_take(&said, 60, 59, true, &draw, &tell);
    CHECK(draw.count == 6 && tell.count == 7);
    // More at once than a list holds comes with the next ones, not twice.
    said_begin(&said);
    for (int i = 0; i < 100; ++i) {
        hear(500, SIM_EVENT_PROP, 0, i);
    }
    said_take(&said, 500, 500, false, &draw, &tell);
    int told = tell.count;
    said_take(&said, 501, 501, false, &draw, &tell);
    CHECK(told == SIM_EVENTS && told + tell.count == 100);
}

// ── Gliding ────────────────────────────────────────────────────────────────

// As when a snapshot has gone out.
static void shown(fixture *f) {
    for (int i = 0; i < GAME_SLOT_COUNT; ++i) {
        f->runtime.slots[i].teleported = false;
    }
}

static float beside(const fixture *f, int car) {
    vec3 at = runtime_get_slot(&f->runtime, (uint32_t)(SLOT_CARS + car))->position;
    b3Vec3 is = sim_get()->cars[car].position;
    return b3Distance((b3Vec3){at.x, at.y, at.z}, is);
}

static sim_shot bomb_on(int car) {
    b3Vec3 place = {0.0f, 0.8f, 0.0f};
    return (sim_shot){.live = true,
                      .kind = SIM_WEAPON_REMOTE,
                      .owner = 3,
                      .target = -1,
                      .stuck = true,
                      .on = (int8_t)car,
                      .age = 30,
                      .normal = place,
                      .position = b3Add(sim_get()->cars[car].position, place)};
}

static void test_a_correction_glides(void) {
    fixture *f = fixture_new();
    sim_input guess[SIM_CARS] = {0}, right[SIM_CARS] = {0};
    guess[1].drive = 127;
    right[1].drive = 127;
    right[1].steer = 127;
    for (int t = 0; t < 40; ++t) {
        replay_step(&f->runtime, guess);
    }
    replay_save(3);
    for (int t = 0; t < 30; ++t) {
        replay_step(&f->runtime, guess);
        replay_show(&f->runtime, &f->runtime.game, 0);
    }
    shown(f);
    b3Vec3 guessed = sim_get()->cars[1].position;
    CHECK(beside(f, 1) == 0.0f && replay_moved() == 0.0f);
    replay_restore(3);
    for (int t = 0; t < 30; ++t) {
        replay_step(&f->runtime, right);
    }
    float wrong = b3Distance(guessed, sim_get()->cars[1].position);
    CHECK(wrong > 0.3f && wrong < 4.0f);
    CHECK_NEAR(replay_moved(), wrong, 0.01);
    CHECK(replay_moved() == 0.0f);
    // The picture didn't move backwards, and doesn't jump with the next tick...
    CHECK(replay_show(&f->runtime, &f->runtime.game, 0) == 0);
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    match->cars[1].gummed = 60;
    match->shots[0] = bomb_on(1);
    replay_step(&f->runtime, right);
    CHECK(replay_show(&f->runtime, &f->runtime.game, 0) == 1);
    CHECK(beside(f, 1) > 0.4f * wrong && beside(f, 1) < wrong);
    CHECK(!runtime_get_slot(&f->runtime, SLOT_CARS + 1)->teleported);
    // ...its wheels stay with it, and the camera sees the car where it is drawn...
    vec3 car = runtime_get_slot(&f->runtime, SLOT_CARS + 1)->position;
    vec3 wheel = runtime_get_slot(&f->runtime, SLOT_WHEELS + SIM_WHEELS)->position;
    CHECK(vec3_length(vec3_sub(car, wheel)) < 2.5f);
    CHECK_NEAR(replay_car(1).position.x, car.x, 1e-4);
    // ...and so does what sticks to it...
    vec3 gum = runtime_get_slot(&f->runtime, SLOT_GUMMED + 1)->position;
    CHECK(runtime_get_slot(&f->runtime, SLOT_GUMMED + 1)->active);
    CHECK(vec3_length(vec3_sub(car, gum)) < 0.01f);
    vec3 bomb = runtime_get_slot(&f->runtime, SLOT_SHOTS)->position;
    CHECK(match->shots[0].live && match->shots[0].on == 1);
    CHECK_NEAR(vec3_length(vec3_sub(bomb, car)),
               b3Distance(match->shots[0].position, sim_get()->cars[1].position), 0.01);
    // ...and the lid on a limousine's roof...
    match->cars[1].kind = CAR_STRETCH;
    for (int t = 0; t < 2; ++t) { // it appears, and moves along
        replay_step(&f->runtime, right);
        replay_show(&f->runtime, &f->runtime.game, 0);
    }
    vec3 lid = runtime_get_slot(&f->runtime, SLOT_LIDS + 1)->position;
    car = runtime_get_slot(&f->runtime, SLOT_CARS + 1)->position;
    vec3 on = {0.0f, car_get_spec(CAR_STRETCH)->roof + 0.022f, 0.55f};
    CHECK(runtime_get_slot(&f->runtime, SLOT_LIDS + 1)->active && beside(f, 1) > 0.03f);
    CHECK_NEAR(vec3_length(vec3_sub(lid, car)), vec3_length(on), 0.01);
    // ...and a tenth of a second later it is where it belongs.
    for (int t = 0; t < 6; ++t) {
        replay_step(&f->runtime, right);
        replay_show(&f->runtime, &f->runtime.game, 0);
    }
    CHECK(beside(f, 1) < 0.06f * wrong);
    fixture_free(f);
}

// Too far to glide: it is there at once. The same after a long sleep, for everyone.
static void test_a_leap_doesnt_glide(void) {
    fixture *f = fixture_new();
    sim_input none[SIM_CARS] = {0};
    replay_step(&f->runtime, none);
    replay_save(0);
    replay_step(&f->runtime, none);
    replay_show(&f->runtime, &f->runtime.game, 0);
    shown(f);
    replay_restore(0);
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    b3Vec3 there = b3Add(match->cars[2].position, (b3Vec3){0.0f, 9.0f, 0.0f});
    b3Body_SetTransform(match->cars[2].body, b3ToPos(there), match->cars[2].rotation);
    replay_step(&f->runtime, none);
    replay_step(&f->runtime, none);
    replay_show(&f->runtime, &f->runtime.game, 0);
    CHECK(beside(f, 2) == 0.0f);
    CHECK(runtime_get_slot(&f->runtime, SLOT_CARS + 2)->teleported);
    CHECK(!runtime_get_slot(&f->runtime, SLOT_CARS + 1)->teleported);
    for (int t = 0; t < 60; ++t) {
        replay_step(&f->runtime, none);
    }
    CHECK(replay_show(&f->runtime, &f->runtime.game, 0) == 60);
    CHECK(runtime_get_slot(&f->runtime, SLOT_CARS + 1)->teleported);
    fixture_free(f);
}

// Two rockets, one after the other, in the same place of the list, and no picture in
// between: the second one doesn't come gliding from where the first one was.
static void test_shots_dont_change_places(void) {
    fixture *f = fixture_new();
    const sim_input none[SIM_CARS] = {0};
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    sim_shot rocket = {.live = true, .target = -1, .age = 50, .position = {0.0f, 60.0f, 0.0f}};
    rocket.velocity = (b3Vec3){0.0f, 0.0f, 60.0f};
    match->shots[0] = rocket;
    for (int i = 0; i < 2; ++i) {
        shown(f);
        replay_step(&f->runtime, none);
        replay_show(&f->runtime, &f->runtime.game, 0);
    }
    CHECK(runtime_get_slot(&f->runtime, SLOT_SHOTS)->active);
    CHECK(!runtime_get_slot(&f->runtime, SLOT_SHOTS)->teleported); // this one flies
    rocket.age = 0;
    rocket.position.x = 1.0f;
    match->shots[0] = rocket;
    for (int i = 0; i < 3; ++i) {
        replay_step(&f->runtime, none);
    }
    replay_show(&f->runtime, &f->runtime.game, 0);
    CHECK(match->shots[0].live && match->shots[0].age > 1);
    CHECK(runtime_get_slot(&f->runtime, SLOT_SHOTS)->teleported);
    fixture_free(f);
}

// A bomb on a fast car goes along smoothly, also when there are fewer pictures than
// ticks.
static void test_a_bomb_rides_along(void) {
    fixture *f = fixture_new();
    sim_input drive[SIM_CARS] = {{.drive = 127}};
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    b3Body_SetLinearVelocity(match->cars[0].body,
                             b3RotateVector(match->cars[0].rotation, (b3Vec3){0.0f, 0.0f, 35.0f}));
    match->shots[0] = bomb_on(0);
    for (int i = 0; i < 8; ++i) {
        vec3 was = runtime_get_slot(&f->runtime, SLOT_SHOTS)->position;
        shown(f);
        replay_step(&f->runtime, drive);
        replay_step(&f->runtime, drive);
        replay_show(&f->runtime, &f->runtime.game, 0);
        const runtime_slot *bomb = runtime_get_slot(&f->runtime, SLOT_SHOTS);
        if (i > 0) { // the first time it is new
            CHECK(vec3_length(vec3_sub(bomb->position, was)) > 1.0f);
            CHECK(!bomb->teleported);
        }
    }
    fixture_free(f);
}

// A slow screen shows several ticks at once, and perhaps only the odd ones. What comes every
// few ticks is still there, and as much of it.
static void test_a_slow_screen_misses_nothing(int ticks, uint16_t first, int trail, int blinks) {
    fixture *f = fixture_new();
    game_state *game = &f->runtime.game;
    const sim_input none[SIM_CARS] = {0};
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    match->shots[0] = (sim_shot){.live = true,
                                 .kind = SIM_WEAPON_SKYROCKET,
                                 .target = -1,
                                 .age = first,
                                 .position = {0.0f, 60.0f, 0.0f},
                                 .velocity = {0.0f, 20.0f, 0.0f}};
    match->shots[1] = bomb_on(0);
    match->shots[1].age = (uint16_t)(REMOTE_LASTS - 120 + first);
    int puffs = 0, blinked = 0;
    for (int t = 0; t < 48; t += ticks) {
        for (int i = 0; i < ticks; ++i) {
            replay_step(&f->runtime, none);
        }
        int effect = game->next_effect;
        bool lit = game->shown_lit[1];
        replay_show(&f->runtime, game, 0);
        puffs += (game->next_effect - effect + GAME_EFFECTS) % GAME_EFFECTS;
        blinked += lit != game->shown_lit[1] ? 1 : 0;
    }
    CHECK(match->shots[0].live && match->shots[1].live);
    CHECK(puffs == trail);
    CHECK(abs(blinked - blinks) <= 1);
    printf("%d ticks a picture, from %u: %d puffs, %d blinks\n", ticks, first, puffs, blinked);
    fixture_free(f);
}

// A fire takes the place of one that burns down, between two pictures: it is a new one, not
// the small rest of the old one.
static void test_a_new_fire_is_a_new_one(int ticks, uint16_t left) {
    fixture *f = fixture_new();
    const sim_input none[SIM_CARS] = {0};
    sim_match *match = (sim_match *)(uintptr_t)sim_get();
    match->flames[0] = (sim_flame){.left = left, .position = {0.0f, 60.0f, 0.0f}};
    for (int pictures = 0; pictures < 12; ++pictures) {
        if (pictures == 8) {
            match->flames[0].left = FLAME_LASTS;
        }
        shown(f);
        for (int i = 0; i < ticks; ++i) {
            replay_step(&f->runtime, none);
        }
        replay_show(&f->runtime, &f->runtime.game, 0);
        const runtime_slot *fire = runtime_get_slot(&f->runtime, SLOT_FLAMES);
        CHECK(fire->active);
        CHECK(fire->teleported == (pictures == 0 || pictures == 8));
    }
    fixture_free(f);
}

// A whole match of four busy cars fits, with room to spare.
static void test_saves_fit(uint8_t arena) {
    size_t most = 0;
    sim_start(
        &(sim_setup){.arena = arena, .seed = 308, .bots = {3, 3, 3, 3}, .length = 5 * 60 * SIM_HZ});
    const sim_input none[SIM_CARS] = {0};
    for (int t = 0; t < 5 * 60 * SIM_HZ; ++t) {
        sim_step(none, nullptr);
        most = sim_save_size() > most ? sim_save_size() : most;
    }
    printf("the largest save: %zu bytes\n", most);
    CHECK(most < (size_t)REPLAY_SAVE_BYTES * 3 / 4);
}

// The lightning looks for whom to strike as often on a display that shows only every
// second tick, whichever of them that is, and no more often.
static void test_lightning_on_a_slow_display(void) {
    int bolts[3] = {0};
    for (int way = 0; way < 3; ++way) {
        fixture *f = fixture_new();
        sim_start(&(sim_setup){.arena = ARENA_GLADEPORT, .seed = 5});
        replay_begin();
        sim_match *match = (sim_match *)(uintptr_t)sim_get();
        uint32_t strikes = arena_get_spec(ARENA_GLADEPORT)->storm.every;
        match->tick = strikes - STORM_CRACKLES - 2 - (way == 2 ? 1 : 0);
        const game_state *game = &f->runtime.game;
        sim_input none[SIM_CARS] = {0};
        for (int left = (int)(strikes - match->tick) - 6; left > 0;) {
            for (int t = 0; t < (way == 0 ? 1 : 2); ++t, --left) {
                replay_step(&f->runtime, none);
            }
            int before = game->next_effect;
            replay_show(&f->runtime, &f->runtime.game, 0);
            // Each is two pieces and a spark.
            bolts[way] += (game->next_effect - before + GAME_EFFECTS) % GAME_EFFECTS / 3;
        }
        fixture_free(f);
    }
    printf("lightning looked around %d times, and %d and %d on a slow display\n", bolts[0],
           bolts[1], bolts[2]);
    CHECK(bolts[0] >= 15 && abs(bolts[1] - bolts[0]) <= 1 && abs(bolts[2] - bolts[0]) <= 1);
}

int main(void) {
    play_the_truth();
    printf("%d events, %d wrecks\n", event_count, count_events(SIM_EVENT_WRECK));
    test_events_one_by_one();
    test_nothing_is_said_twice();
    test_wrong_guesses((network){.delay = 4, .jitter = 4});
    test_wrong_guesses((network){.delay = 8, .jitter = 20});
    test_wrecks_wait_until_settled();
    test_a_correction_glides();
    test_a_leap_doesnt_glide();
    test_shots_dont_change_places();
    test_a_bomb_rides_along();
    for (uint16_t first = 0; first < 2; ++first) {
        for (int ticks = 1; ticks <= 4; ticks *= 2) {
            test_a_slow_screen_misses_nothing(ticks, first, 8, 48 / 5);
            test_a_new_fire_is_a_new_one(ticks, (uint16_t)(40 + first));
        }
    }
    test_lightning_on_a_slow_display();
    test_saves_fit(ARENA_BOARDWALK);
    test_saves_fit(ARENA_NEON_MILE);
    test_saves_fit(ARENA_DRYDOCK);
    test_saves_fit(ARENA_GLADEPORT);
    return check_report();
}
