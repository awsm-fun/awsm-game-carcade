// web_lobby.c — lobby.wasm's edge: what cloudflare/lobby/worker.js calls, and
// what it provides. One instance per lobby; it is single-threaded, and has
// none of the app's shared memory. Times are doubles, because that is what
// JavaScript has.

#include "lobby/lobby.h"

#include <emscripten.h>
#include <math.h>
#include <string.h>

#define HOST(name) __attribute__((import_module("host"), import_name(name)))

HOST("send") void host_send(uint32_t socket, const uint8_t *bytes, uint32_t length);
HOST("close") void host_close(uint32_t socket);
HOST("store") void host_store(const uint8_t *key, double value);
HOST("recall") double host_recall(const uint8_t *key);

static lobby_state lobby;

// The Worker writes here before each call that takes bytes. (One more than the
// longest message, so that an address always ends.)
static uint8_t inbox[LOBBY_MESSAGE_MAX + 1];

EMSCRIPTEN_KEEPALIVE uint8_t *lobby_web_inbox(void);
EMSCRIPTEN_KEEPALIVE uint32_t lobby_web_inbox_size(void);
EMSCRIPTEN_KEEPALIVE void lobby_web_init(void);
EMSCRIPTEN_KEEPALIVE void lobby_web_connect(uint32_t socket, uint32_t address_length,
                                            double latitude, double longitude, double now);
EMSCRIPTEN_KEEPALIVE void lobby_web_hear(uint32_t socket, uint32_t length, double now);
EMSCRIPTEN_KEEPALIVE void lobby_web_leave(uint32_t socket, double now);
EMSCRIPTEN_KEEPALIVE void lobby_web_tick(double now);

uint8_t *lobby_web_inbox(void) {
    return inbox;
}

uint32_t lobby_web_inbox_size(void) {
    return LOBBY_MESSAGE_MAX;
}

// In the inbox: the 32 secret bytes.
void lobby_web_init(void) {
    lobby_init(&lobby, inbox);
}

// In the inbox: 32 random bytes, then the address as text. The location is NaN
// if it isn't known.
void lobby_web_connect(uint32_t socket, uint32_t address_length, double latitude, double longitude,
                       double now) {
    if (address_length > LOBBY_MESSAGE_MAX - LOBBY_NONCE_SIZE)
        address_length = 0;
    inbox[LOBBY_NONCE_SIZE + address_length] = '\0';
    lobby_visitor visitor = {.address = (const char *)inbox + LOBBY_NONCE_SIZE,
                             .has_place = isfinite(latitude) && isfinite(longitude),
                             .latitude = latitude,
                             .longitude = longitude};
    memcpy(visitor.nonce, inbox, LOBBY_NONCE_SIZE);
    lobby_connect(&lobby, socket, &visitor, (int64_t)now);
}

// In the inbox: the message, unless it is too long to fit.
void lobby_web_hear(uint32_t socket, uint32_t length, double now) {
    lobby_hear(&lobby, socket, inbox, length, (int64_t)now);
}

void lobby_web_leave(uint32_t socket, double now) {
    lobby_leave(&lobby, socket, (int64_t)now);
}

void lobby_web_tick(double now) {
    lobby_tick(&lobby, (int64_t)now);
}

void lobby_host_send(uint32_t socket, const uint8_t *bytes, uint32_t length) {
    host_send(socket, bytes, length);
}

void lobby_host_close(uint32_t socket) {
    host_close(socket);
}

void lobby_host_store(const uint8_t key[LOBBY_KEY_SIZE], int64_t value) {
    host_store(key, (double)value);
}

int64_t lobby_host_recall(const uint8_t key[LOBBY_KEY_SIZE]) {
    return (int64_t)host_recall(key);
}
