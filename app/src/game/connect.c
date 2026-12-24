// connect.c — see connect.h.

#include "game/connect.h"

#include <stdlib.h>
#include <string.h>
#include <sys/random.h> // getentropy, on macOS
#include <unistd.h>

#include "game/replay.h"
#include "sim/sim.h"

static_assert((int)NET_PLAYERS == (int)SIM_CARS);
static_assert(NET_PACKET_MAX <= BRIDGE_MESSAGE_MAX && LOBBY_MESSAGE_MAX <= BRIDGE_MESSAGE_MAX);

static struct {
    runtime_state *runtime;
    net net;
} connect;

// ── What the match asks of the net ─────────────────────────────────────────

static void send_packet(void *context, uint32_t to, const uint8_t *bytes, uint32_t length) {
    net_send(context, to, bytes, length);
}

static void ask_signature(void *context, uint32_t ticket, uint32_t block, const uint8_t *bytes,
                          uint32_t length) {
    net_sign(context, ticket, block, bytes, length);
}

// ── What the net asks of the page and the match ────────────────────────────

static bool tell(void *context, uint32_t type, uint32_t a, uint32_t b, const void *bytes,
                 uint32_t length) {
    (void)context;
    // What agree wants sent or signed, it asks for again.
    bool may_be_lost = type == NET_LINK_SEND || (type == NET_SIGN && b != NET_NO_BLOCK);
    return runtime_send_message(connect.runtime,
                                &(bridge_message){.length = length, .type = type, .u = {a, b}},
                                bytes, may_be_lost);
}

static void random_bytes(void *context, uint8_t *out, uint32_t length) {
    (void)context;
    if (getentropy(out, length) != 0) {
        abort(); // every seal and every draw would be a lie
    }
}

static bool start(void *context, const net_match *match) {
    (void)context;
    online_setup setup = {
        .me = match->me, .late = match->late, .signed_before = match->signed_before};
    memcpy(setup.match, match->match, sizeof setup.match);
    memcpy(setup.keys, match->keys, sizeof setup.keys);
    memcpy(setup.my_key, match->my_key, sizeof setup.my_key);
    uint32_t arena;
    memcpy(&setup.seed, match->draw, sizeof setup.seed);
    memcpy(&arena, match->draw + 4, sizeof arena);
    setup.arena = online_arena(arena);
    // Anybody can send any number, and all four have to make the same of it.
    for (int c = 0; c < SIM_CARS; ++c) {
        setup.cars[c] = match->choices[c] < CAR_KINDS ? match->choices[c] : CAR_MARLIN;
    }
    const agree_host host = {.context = &connect.net,
                             .send = send_packet,
                             .sign = ask_signature,
                             .verify = agree_verify_ed25519};
    return game_join(connect.runtime, &setup, &host);
}

static void stop(void *context) {
    (void)context;
    game_unjoin(connect.runtime);
}

static void packet(void *context, uint32_t player, const uint8_t *bytes, uint32_t length) {
    (void)context;
    online_receive(player, bytes, length);
}

static void signature(void *context, uint32_t ticket, const uint8_t bytes[64]) {
    (void)context;
    online_signed(ticket, bytes);
}

static void connected(void *context, uint32_t player) {
    (void)context;
    online_connected(player);
}

static void invite(void *context, uint32_t player, const uint8_t key[AGREE_KEY_BYTES]) {
    (void)context;
    online_invite(player, key);
}

static agree_status status(void *context) {
    (void)context;
    return online_status();
}

static const uint8_t *key_of(void *context, uint32_t player) {
    (void)context;
    return online_key(player);
}

static const uint8_t *newest_key_of(void *context, uint32_t player) {
    (void)context;
    return online_newest_key(player);
}

static float moved(void *context) {
    (void)context;
    return replay_moved();
}

// ── From the page and the run loop ─────────────────────────────────────────

void connect_init(runtime_state *runtime) {
    connect.runtime = runtime;
    net_init(&connect.net, &(net_host){.tell = tell,
                                       .random = random_bytes,
                                       .start = start,
                                       .stop = stop,
                                       .packet = packet,
                                       .signature = signature,
                                       .connected = connected,
                                       .invite = invite,
                                       .status = status,
                                       .key = key_of,
                                       .newest_key = newest_key_of,
                                       .moved = moved});
}

void connect_message(const bridge_message *message, const uint8_t *bytes, double now_ms) {
    net_hear(&connect.net, now_ms, message->type, message->u[0], message->u[1], bytes,
             message->length);
}

bool connect_awake(void) {
    return net_awake(&connect.net);
}

void connect_step(double now_ms) {
    net_step(&connect.net, now_ms);
}

void connect_leave(net_error why) {
    net_give_up(&connect.net, why);
}
