// test_online.c — a match with others in the running game, with everything but the
// browser: this test is the page (it carries packets and signs), and three rivals,
// each with an agree of their own, are at the other end of a slow network.

#include <math.h>
#include <monocypher-ed25519.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "agree/wire.h"
#include "game/game.h"
#include "game/hud.h"
#include "game/online.h"
#include "game/rivals.h"
#include "runtime/bridge.h"
#include "runtime/check.h"
#include "runtime/headless.h"
#include "runtime/runtime.h"

enum { ME = 1, TICKS_MAX = 4000, WAY_MAX = 512 };
static constexpr double TICK_MS = 1000.0 / 60.0;

// Something on its way: a packet, or a signature for the game under test.
typedef struct parcel {
    uint32_t due, to, from, type, length;
    uint8_t bytes[AGREE_PACKET_BYTES];
} parcel;

typedef struct rival {
    agree *agree;
    uint32_t seat;
    uint8_t secret[64];
    agree_input played[TICKS_MAX][AGREE_PLAYERS];
    uint32_t tick;
} rival;

static struct {
    bridge_header *bridge;
    runtime_state runtime;
    uint8_t secrets[AGREE_PLAYERS][64], keys[AGREE_PLAYERS][32];
    rival rivals[AGREE_PLAYERS];
    parcel way[WAY_MAX];
    uint32_t now; // in ticks
    uint32_t sends, signs;
    uint32_t cues[HEADLESS_CUE_KINDS];
    uint32_t commands;
    uint32_t rewinds, lost;
    bool cheats; // rival 2 presses what no player can
    uint32_t delay;
} t;

// ── The network and the rivals ─────────────────────────────────────────────

static void post(uint32_t to, uint32_t from, uint32_t type, const uint8_t *bytes, uint32_t length) {
    for (int i = 0; i < WAY_MAX; ++i) {
        parcel *p = &t.way[i];
        if (p->length == 0) {
            *p = (parcel){
                t.now + (type == ONLINE_PACKET ? t.delay : 1), to, from, type, length, {0}};
            memcpy(p->bytes, bytes, length);
            return;
        }
    }
    t.lost += 1;
}

static void rival_send(void *context, uint32_t to, const uint8_t *bytes, uint32_t length) {
    post(to, ((rival *)context)->seat, ONLINE_PACKET, bytes, length);
}

// The rivals' games are only a list of moves, so they say nothing about states.
static bool about_a_state(const uint8_t *bytes) {
    return bytes[8 + AGREE_MATCH_BYTES] == STATEMENT_STATE;
}

typedef struct asked {
    uint32_t ticket;
    uint8_t signature[AGREE_SIGNATURE_BYTES];
} asked;
static asked waiting[AGREE_PLAYERS][256];
static uint32_t waiting_count[AGREE_PLAYERS];

static void rival_sign(void *context, uint32_t ticket, uint32_t block, const uint8_t *bytes,
                       uint32_t length) {
    (void)block;
    rival *r = context;
    if (!about_a_state(bytes) && waiting_count[r->seat] < 256) {
        asked *a = &waiting[r->seat][waiting_count[r->seat]++];
        a->ticket = ticket;
        crypto_ed25519_sign(a->signature, r->secret, bytes, length);
    }
}

static void rival_step(void *context, const agree_tick *tick) {
    rival *r = context;
    if (tick->tick < TICKS_MAX) {
        memcpy(r->played[tick->tick], tick->inputs, sizeof tick->inputs);
    }
    r->tick = tick->tick + 1;
}
static void rival_keep(void *context, uint32_t slot) {
    (void)context;
    (void)slot;
}
static uint64_t rival_hash(void *context) {
    (void)context;
    return 0;
}

static void rival_goes_on(rival *r, bool quiet) {
    sim_input input = quiet ? (sim_input){0} : rival_plays((int)r->seat, t.now);
    if (t.cheats && r->seat == 2) {
        input.steer = -128;
    }
    agree_input bytes;
    memcpy(&bytes, &input, sizeof bytes);
    agree_step(r->agree, t.now * TICK_MS, bytes);
    while (waiting_count[r->seat] > 0) {
        asked a = waiting[r->seat][--waiting_count[r->seat]];
        agree_signed(r->agree, a.ticket, a.signature);
    }
}

// ── The page ───────────────────────────────────────────────────────────────

static void to_game(uint32_t type, uint32_t number, const void *bytes, uint32_t length) {
    bridge_message message = {.length = length, .type = type, .u = {number}};
    bridge_bytes_push(bridge_get_bytes(t.bridge, BRIDGE_BYTES_DOM_TO_APP), &message, bytes,
                      type == ONLINE_PACKET);
}

static void page(void) {
    static uint8_t bytes[BRIDGE_MESSAGE_MAX];
    bridge_message message;
    while (bridge_bytes_pop(bridge_get_bytes(t.bridge, BRIDGE_BYTES_APP_TO_DOM), &message, bytes)) {
        if (message.type == ONLINE_SEND) {
            t.sends += 1;
            post(message.u[0], ME, ONLINE_PACKET, bytes, message.length);
        } else if (message.type == ONLINE_SIGN && !about_a_state(bytes)) {
            t.signs += 1;
            uint8_t answer[4 + AGREE_SIGNATURE_BYTES];
            memcpy(answer, &message.u[0], 4);
            crypto_ed25519_sign(answer + 4, t.secrets[ME], bytes, message.length);
            post(ME, ME, ONLINE_SIGNED, answer, sizeof answer);
        }
    }
}

static void deliver(void) {
    for (int i = 0; i < WAY_MAX; ++i) {
        parcel *p = &t.way[i];
        if (p->length == 0 || p->due > t.now) {
            continue;
        }
        if (p->to != ME) {
            agree_receive(t.rivals[p->to].agree, p->from, p->bytes, p->length);
        } else if (p->type == ONLINE_PACKET) {
            to_game(ONLINE_PACKET, p->from, p->bytes, p->length);
        } else {
            uint32_t ticket;
            memcpy(&ticket, p->bytes, 4);
            to_game(ONLINE_SIGNED, ticket, p->bytes + 4, AGREE_SIGNATURE_BYTES);
        }
        p->length = 0;
    }
}

static void empty_rings(void) {
    bridge_record rec;
    while (bridge_ring_pop(bridge_get_ring(t.bridge, BRIDGE_RING_APP_TO_DOM), &rec)) {
        if (rec.type == BRIDGE_CUE && rec.u[0] < HEADLESS_CUE_KINDS) {
            t.cues[rec.u[0]] += 1;
        }
    }
    while (bridge_ring_pop(bridge_get_ring(t.bridge, BRIDGE_RING_APP_TO_RENDERER), &rec)) {
        t.commands += 1;
    }
}

typedef enum how { SEEN, HIDDEN, ASLEEP } how;

static bridge_snapshot_header *newest(void) {
    uint32_t step = atomic_load(&t.bridge->latest_step);
    return (bridge_snapshot_header *)(void *)((unsigned char *)t.bridge +
                                              t.bridge->snapshot_offset +
                                              (step & (t.bridge->snapshot_count - 1u)) *
                                                  t.bridge->snapshot_stride);
}

// Time passes for everyone. `quiet`: the rivals let go of everything.
static void run(uint32_t ticks, how is, bool quiet) {
    for (uint32_t i = 0; i < ticks; ++i) {
        t.now += 1;
        deliver();
        for (uint32_t p = 0; p < AGREE_PLAYERS; ++p) {
            if (p != ME) {
                rival_goes_on(&t.rivals[p], quiet);
            }
        }
        if (is == ASLEEP) {
            continue;
        }
        // As web_main.c does: once when something came in, once with the frame.
        double now_ms = t.now * TICK_MS;
        runtime_read_messages(&t.runtime);
        runtime_follow(&t.runtime, now_ms - 5.0, -1.0);
        t.rewinds += online_status().rewound > 0 ? 1 : 0;
        if (is == SEEN) {
            runtime_follow(&t.runtime, now_ms, now_ms - 0.3);
            empty_rings();
            // What the renderer waits for is there: the moment one step ago.
            uint32_t needed = (uint32_t)llround((now_ms - 0.3 - TICK_MS) * 1000.0);
            CHECK((int32_t)(newest()->time_us - needed) >= 0);
        }
        page();
    }
}

static online_setup setup_of_the_match(void) {
    online_setup setup = {.me = ME, .seed = 4, .arena = ARENA_BOARDWALK};
    memset(setup.match, 7, sizeof setup.match);
    memcpy(setup.keys, t.keys, sizeof setup.keys);
    memcpy(setup.my_key, t.keys[ME], sizeof setup.my_key);
    return setup;
}

static void begin(uint32_t delay) {
    memset(&t, 0, sizeof t);
    t.delay = delay;
    t.bridge = bridge_create((float)APP_STEP_HZ);
    runtime_init(&t.runtime, t.bridge);
    game_headless_scene(t.bridge, false);
    runtime_step(&t.runtime, (float)(TICK_MS / 1000.0));
    empty_rings();
    memset(t.cues, 0, sizeof t.cues);
    for (uint32_t p = 0; p < AGREE_PLAYERS; ++p) {
        uint8_t seed[32] = {(uint8_t)(p + 1)};
        crypto_ed25519_key_pair(t.secrets[p], t.keys[p], seed);
        waiting_count[p] = 0;
    }
    online_setup setup = setup_of_the_match();
    to_game(ONLINE_START, 0, &setup, sizeof setup);
    CHECK(!game_online());
    runtime_read_messages(&t.runtime);
    CHECK(game_online());
    for (uint32_t p = 0; p < AGREE_PLAYERS; ++p) {
        rival *r = &t.rivals[p];
        r->seat = p;
        memcpy(r->secret, t.secrets[p], sizeof r->secret);
        agree_setup is = {
            .me = p,
            .last_tick = 18360,
            .game = {r, rival_step, rival_keep, rival_keep, rival_hash, nullptr},
            .host = {r, rival_send, rival_sign, agree_verify_ed25519},
        };
        memcpy(is.match, setup.match, sizeof is.match);
        memcpy(is.keys, t.keys, sizeof is.keys);
        memcpy(is.my_key, t.keys[p], sizeof is.my_key);
        // The rivals' games only write moves down, so going back needs no saves: a
        // tick that is played again is written again.
        r->agree = p == ME ? nullptr : agree_create(&is);
    }
}

static void end(void) {
    online_stop();
    for (uint32_t p = 0; p < AGREE_PLAYERS; ++p) {
        agree_destroy(t.rivals[p].agree);
    }
    bridge_destroy(t.bridge);
}

static bool bytes_lost(void) {
    bool lost = false;
    for (int i = 0; i < BRIDGE_BYTES_COUNT; ++i) {
        bridge_bytes *ring = bridge_get_bytes(t.bridge, i);
        lost = lost || atomic_load(&ring->dropped) > 0 || atomic_load(&ring->broken) > 0;
    }
    return lost;
}

// ── The tests ──────────────────────────────────────────────────────────────

// The moves everyone settled, played once and straight: the same match, and the same
// wrecks and points told to the page.
static void compare_with_a_straight_run(void) {
    const uint32_t ticks = sim_get()->tick;
    const uint64_t mine = sim_hash();
    const rival *r = &t.rivals[0];
    CHECK(r->tick + 2 >= ticks && ticks < TICKS_MAX);
    online_stop();
    sim_start(&(sim_setup){.arena = ARENA_BOARDWALK, .seed = 4, .length = 5 * 60 * SIM_HZ});
    uint32_t counts[HEADLESS_CUE_KINDS] = {0};
    int moved = 0;
    for (uint32_t i = 0; i < ticks; ++i) {
        sim_input inputs[SIM_CARS] = {0};
        if (i < r->tick) {
            memcpy(inputs, r->played[i], sizeof inputs);
        }
        moved += inputs[ME].drive != 0 ? 1 : 0;
        sim_events events;
        sim_step(inputs, &events);
        for (int e = 0; e < events.count; ++e) {
            counts[events.list[e].type] += 1;
        }
    }
    CHECK(moved > 200); // what I pressed got to the others
    CHECK(sim_hash() == mine);
    CHECK(t.cues[SIM_EVENT_WRECK] == counts[SIM_EVENT_WRECK]);
    CHECK(t.cues[SIM_EVENT_POINTS] == counts[SIM_EVENT_POINTS]);
    CHECK(t.cues[SIM_EVENT_PHASE] == counts[SIM_EVENT_PHASE]);
    CHECK(counts[SIM_EVENT_SHOT] > 20 && t.cues[SIM_EVENT_SHOT] >= counts[SIM_EVENT_SHOT]);
}

static void test_a_match_with_others(void) {
    begin(5);
    run(150, SEEN, false);
    headless_key(t.bridge, BRIDGE_KEY_FORWARD, true);
    headless_key(t.bridge, BRIDGE_KEY_FIRE, true);
    run(900, SEEN, false);
    CHECK(t.rewinds > 100); // there was something to put right
    CHECK(t.runtime.game.me == ME && t.runtime.game.watched >= 0);
    CHECK(online_status().settled_tick + 60 > sim_get()->tick);
    // It can't be paused.
    headless_menu(t.bridge, GAME_MENU_PAUSE, 0);
    uint32_t tick = sim_get()->tick;
    run(60, SEEN, false);
    CHECK(sim_get()->tick >= tick + 55 && t.runtime.game.screen == GAME_SCREEN_PLAY);
    headless_key(t.bridge, BRIDGE_KEY_FORWARD, false);
    headless_key(t.bridge, BRIDGE_KEY_FIRE, false);
    run(180, SEEN, true);
    agree_status status = online_status();
    CHECK(status.forged == 0 && status.illegal == 0 && status.nonsense == 0 && !status.held);
    CHECK(!bytes_lost() && t.lost == 0);
    compare_with_a_straight_run();
    end();
}

// A hidden page draws nothing and empties no ring of records. The match goes on, and
// what this player does counts.
static void test_hidden(void) {
    begin(5);
    run(300, SEEN, false);
    headless_key(t.bridge, BRIDGE_KEY_FORWARD, true);
    run(60, SEEN, false);
    // As the page does when it is hidden.
    headless_key(t.bridge, BRIDGE_KEY_FORWARD, false);
    headless_menu(t.bridge, GAME_MENU_PAUSE, 0);
    uint32_t tick = sim_get()->tick, step = t.runtime.step, sends = t.sends, signs = t.signs;
    run(600, HIDDEN, false);
    CHECK(sim_get()->tick >= tick + 590);
    CHECK(online_status().settled_tick > tick + 500);
    CHECK(t.sends > sends + 600 && t.signs > signs + 100);
    // The key that was let go is let go for everyone.
    sim_input mine;
    memcpy(&mine, &t.rivals[0].played[tick + 300][ME], sizeof mine);
    CHECK(mine.drive == 0);
    CHECK(t.runtime.step == step);
    bridge_record rec;
    CHECK(!bridge_ring_pop(bridge_get_ring(t.bridge, BRIDGE_RING_APP_TO_RENDERER), &rec));
    CHECK(!bridge_ring_pop(bridge_get_ring(t.bridge, BRIDGE_RING_APP_TO_DOM), &rec));
    // Back: everything is where it is now, and only what just happened makes a noise.
    memset(t.cues, 0, sizeof t.cues);
    t.commands = 0;
    run(1, SEEN, false);
    uint32_t cues = 0;
    for (int i = 0; i < HEADLESS_CUE_KINDS; ++i) {
        cues += t.cues[i];
    }
    printf("back after ten seconds: %u cues, %u commands\n", cues, t.commands);
    CHECK(cues <= 20 && t.commands < BRIDGE_RING_CAPACITY / 2);
    const bridge_pose *poses = bridge_snapshot_poses(newest());
    for (int c = 0; c < SIM_CARS; ++c) {
        CHECK((poses[SLOT_CARS + c].flags & BRIDGE_POSE_TELEPORT) != 0);
        CHECK_NEAR(poses[SLOT_CARS + c].position[0], sim_get()->cars[c].position.x, 0.01);
    }
    CHECK(!bytes_lost());
    end();
}

// The computer slept: the match didn't wait, so it leaps to where the others are.
static void test_after_a_sleep(void) {
    begin(5);
    run(300, SEEN, false);
    uint32_t tick = online_status().tick;
    run(300, ASLEEP, false);
    memset(t.way, 0, sizeof t.way);
    run(120, SEEN, false);
    agree_status status = online_status(), others = agree_get_status(t.rivals[0].agree);
    CHECK(status.tick > tick + 400);
    CHECK_NEAR(status.tick, others.tick, 6.0);
    CHECK(status.game_tick == status.tick);
    end();
}

// Nobody answers: the match waits, and the picture stands still without the renderer
// having to wait for it (run() checks that).
static void test_nobody_there(void) {
    begin(1000);
    run(260, SEEN, false);
    CHECK(online_status().held);
    uint32_t tick = sim_get()->tick;
    run(60, SEEN, false);
    CHECK(sim_get()->tick == tick);
    CHECK(t.sends > 0);
    // Leaving it leads to the title, where the frames set the pace again.
    headless_menu(t.bridge, GAME_MENU_TITLE, 0);
    runtime_follow(&t.runtime, t.now * TICK_MS, -1.0);
    CHECK(!game_online() && t.runtime.game.screen == GAME_SCREEN_TITLE);
    CHECK(t.runtime.game.me == 0);
    end();
}

// A tap that is over before the next tick still counts, for exactly one.
static void test_a_short_tap(void) {
    begin(5);
    run(60, SEEN, false);
    // Until a tick has just begun: the next one is far enough away.
    double now_ms = t.now * TICK_MS;
    uint32_t tick = online_status().tick;
    for (int i = 0; i < 20 && online_status().tick == tick; ++i) {
        runtime_follow(&t.runtime, now_ms += 1.0, -1.0);
    }
    CHECK(online_status().tick == tick + 1);
    headless_key(t.bridge, BRIDGE_KEY_HORN, true);
    headless_key(t.bridge, BRIDGE_KEY_HORN, false);
    runtime_follow(&t.runtime, now_ms + 1.0, -1.0); // a packet wakes it
    CHECK(online_status().tick == tick + 1);
    t.now += 1; // so that only one tick is due next
    run(60, SEEN, false);
    int ticks = 0;
    for (uint32_t i = 0; i < 100; ++i) {
        sim_input input;
        memcpy(&input, &t.rivals[0].played[i][ME], sizeof input);
        ticks += (input.buttons & SIM_BUTTON_HORN) != 0 ? 1 : 0;
    }
    CHECK(ticks == 1);
    end();
}

static void test_impossible_moves_are_refused(void) {
    begin(5);
    run(30, SEEN, false);
    CHECK(online_status().illegal == 0);
    t.cheats = true;
    run(30, SEEN, false);
    CHECK(online_status().illegal > 0);
    end();
}

// A setup that makes no sense doesn't start anything.
static void test_bad_setups(void) {
    begin(5);
    online_stop();
    online_setup setup = setup_of_the_match();
    to_game(ONLINE_START, 0, &setup, sizeof setup - 1);
    setup.me = AGREE_PLAYERS;
    to_game(ONLINE_START, 0, &setup, sizeof setup);
    setup = setup_of_the_match();
    setup.arena = ARENA_COUNT;
    to_game(ONLINE_START, 0, &setup, sizeof setup);
    setup = setup_of_the_match();
    setup.cars[3] = CAR_KINDS;
    to_game(ONLINE_START, 0, &setup, sizeof setup);
    to_game(ONLINE_PACKET, 9, &setup, 10);
    to_game(ONLINE_SIGNED, 0, &setup, 3);
    to_game(ONLINE_CONNECTED, 400, nullptr, 0);
    runtime_read_messages(&t.runtime);
    CHECK(!game_online());
    empty_rings();
    // And in a match, odd messages do no harm.
    setup = setup_of_the_match();
    to_game(ONLINE_START, 0, &setup, sizeof setup);
    to_game(ONLINE_PACKET, 9, &setup, 10);
    to_game(ONLINE_PACKET, 0, &setup, sizeof setup);
    to_game(ONLINE_SIGNED, 0, &setup, 3);
    to_game(ONLINE_CONNECTED, 400, nullptr, 0);
    to_game(77, 0, nullptr, 0);
    runtime_read_messages(&t.runtime);
    CHECK(game_online());
    end();
}

int main(void) {
    test_bad_setups();
    test_nobody_there();
    test_a_short_tap();
    test_impossible_moves_are_refused();
    test_after_a_sleep();
    test_hidden();
    test_a_match_with_others();
    return check_report();
}
