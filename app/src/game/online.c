// online.c — see online.h.

#include "game/online.h"

#include <stdio.h>
#include <string.h>

#include "game/replay.h"
#include "sim/tuning.h"

static_assert(sizeof(online_setup) == 200 && offsetof(online_setup, me) == 176,
              "sent as it is by the page");
static_assert(sizeof(sim_input) == AGREE_INPUT_BYTES && SIM_CARS == AGREE_PLAYERS);
static_assert((int)REPLAY_SAVES == AGREE_SAVES && (int)SIM_HZ == AGREE_TICKS_PER_SECOND);
static_assert(AGREE_PACKET_BYTES <= BRIDGE_MESSAGE_MAX);

static constexpr uint32_t MATCH_TICKS = 5 * 60 * SIM_HZ;
// The match goes on for three seconds after its end, to see how it ended.
static constexpr uint32_t LAST_TICK = COUNTDOWN + MATCH_TICKS + 3 * SIM_HZ;
static_assert(LAST_TICK % 30 == 0 && LAST_TICK <= AGREE_BLOCKS_MAX * AGREE_BLOCK_TICKS);
static constexpr double TICK_MS = 1000.0 / (double)SIM_HZ;

static struct {
    agree *agree;
    runtime_state *runtime;
    uint16_t pressed; // buttons no tick has had yet
    bool busy;
} online;

// ── What agree asks of the match ───────────────────────────────────────────

static void step(void *context, const agree_tick *tick) {
    (void)context;
    // Somebody new in a seat takes over the car as it is, so `newcomers` changes
    // nothing.
    sim_input inputs[SIM_CARS];
    memcpy(inputs, tick->inputs, sizeof inputs);
    replay_step(online.runtime, inputs);
}

static void save(void *context, uint32_t slot) {
    (void)context;
    replay_save(slot);
}

static void restore(void *context, uint32_t slot) {
    (void)context;
    replay_restore(slot);
}

static uint64_t hash(void *context) {
    (void)context;
    return sim_hash();
}

static bool legal(const agree_input *input) {
    sim_input is;
    memcpy(&is, input, sizeof is);
    return is.steer >= -127 && is.drive >= -127 && is.buttons < SIM_BUTTON_HORN << 1;
}

// ── And of the page ────────────────────────────────────────────────────────

static void send(void *context, uint32_t to, const uint8_t *bytes, uint32_t length) {
    (void)context;
    runtime_send_message(online.runtime,
                         &(bridge_message){.length = length, .type = ONLINE_SEND, .u = {to}}, bytes,
                         true);
}

static void sign(void *context, uint32_t ticket, uint32_t block, const uint8_t *bytes,
                 uint32_t length) {
    (void)context;
    runtime_send_message(
        online.runtime,
        &(bridge_message){.length = length, .type = ONLINE_SIGN, .u = {ticket, block}}, bytes,
        false);
}

// ── The match ──────────────────────────────────────────────────────────────

bool online_start(runtime_state *runtime, const online_setup *setup) {
    bool sound = setup->me < SIM_CARS && setup->arena < ARENA_COUNT;
    for (int c = 0; c < SIM_CARS; ++c) {
        sound = sound && setup->cars[c] < CAR_KINDS;
    }
    if (!sound || !replay_prepare()) {
        return false;
    }
    online_stop();
    sim_setup match = {.arena = (uint8_t)setup->arena, .seed = setup->seed, .length = MATCH_TICKS};
    memcpy(match.cars, setup->cars, sizeof match.cars);
    sim_start(&match);
    replay_begin();
    online.runtime = runtime;
    online.pressed = 0;
    online.busy = false;

    agree_setup is = {
        .me = setup->me,
        .late = setup->late != 0,
        .signed_before = setup->signed_before,
        .last_tick = LAST_TICK,
        .game = {.step = step, .save = save, .restore = restore, .hash = hash, .legal = legal},
        .host = {.send = send, .sign = sign, .verify = agree_verify_ed25519},
    };
    memcpy(is.match, setup->match, sizeof is.match);
    memcpy(is.keys, setup->keys, sizeof is.keys);
    memcpy(is.my_key, setup->my_key, sizeof is.my_key);
    online.agree = agree_create(&is);
    return online.agree != nullptr;
}

void online_stop(void) {
    agree_destroy(online.agree);
    online.agree = nullptr;
}

bool online_running(void) {
    return online.agree != nullptr;
}

void online_message(const bridge_message *message, const uint8_t *bytes) {
    if (online.agree == nullptr) {
        return; // for a match that is over
    }
    switch (message->type) {
    case ONLINE_PACKET:
        agree_receive(online.agree, message->u[0], bytes, message->length);
        break;
    case ONLINE_SIGNED:
        if (message->length == AGREE_SIGNATURE_BYTES) {
            agree_signed(online.agree, message->u[0], bytes);
        }
        break;
    case ONLINE_CONNECTED:
        if (message->u[0] < AGREE_PLAYERS) {
            agree_connected(online.agree, message->u[0]);
        }
        break;
    default:
        break;
    }
}

double online_step(double now_ms, sim_input pressed) {
    uint32_t before = agree_get_status(online.agree).tick;
    // A tap between two ticks counts for the next one.
    pressed.buttons |= online.pressed;
    online.pressed = pressed.buttons;
    agree_input input;
    memcpy(&input, &pressed, sizeof input);
    agree_step(online.agree, now_ms, input);
    // A long rewind may not fit into one helping, and half of one shows nothing.
    online.busy = agree_work(online.agree);
    agree_status status = agree_get_status(online.agree);
    if (status.tick != before) {
        online.pressed = 0;
    }
    return replay_waiting() > 0 ? now_ms - status.fraction * TICK_MS : -1.0;
}

bool online_busy(void) {
    return online.busy;
}

agree_status online_status(void) {
    return online.agree != nullptr ? agree_get_status(online.agree) : (agree_status){0};
}
