// web_lobby.c — lobby.wasm's edge: what cloudflare/lobby/worker.js calls, and
// what it provides. One instance per lobby; it is single-threaded, and has
// none of the app's shared memory.

#include "lobby/lobby.h"

#include <emscripten.h>

__attribute__((import_module("host"), import_name("send"))) void
host_send(uint32_t socket, const uint8_t *bytes, uint32_t length);

// The Worker writes each message here before it calls lobby_web_hear.
static uint8_t inbox[LOBBY_MESSAGE_MAX];

EMSCRIPTEN_KEEPALIVE uint8_t *lobby_web_inbox(void);
EMSCRIPTEN_KEEPALIVE uint32_t lobby_web_inbox_size(void);
EMSCRIPTEN_KEEPALIVE bool lobby_web_hear(uint32_t socket, uint32_t length);

uint8_t *lobby_web_inbox(void) {
    return inbox;
}

uint32_t lobby_web_inbox_size(void) {
    return sizeof inbox;
}

bool lobby_web_hear(uint32_t socket, uint32_t length) {
    return length <= sizeof inbox && lobby_hear(socket, inbox, length);
}

void lobby_host_send(uint32_t socket, const uint8_t *bytes, uint32_t length) {
    host_send(socket, bytes, length);
}
