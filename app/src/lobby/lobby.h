// lobby.h — the lobby's rules: who waits, who might play whom, whose
// connection details go to whom. No Cloudflare in here: the Worker
// (cloudflare/lobby/worker.js) runs this as lobby.wasm, the tests natively.
//
// So far it only answers pings.

#ifndef LOBBY_LOBBY_H
#define LOBBY_LOBBY_H

#include <stdint.h>

// The longest message a browser may send, in bytes. Connection details are the
// largest: a few KB.
#define LOBBY_MESSAGE_MAX 16384

// The first byte of a message says what it is.
enum {
    LOBBY_PING = 1, // browser → lobby
    LOBBY_PONG = 2, // lobby → browser
};

// A message from a browser. Returns false if it makes no sense: the caller
// then closes that socket.
bool lobby_hear(uint32_t socket, const uint8_t *bytes, uint32_t length);

// Provided by whoever runs the lobby (web_lobby.c in the Worker, or a test).
void lobby_host_send(uint32_t socket, const uint8_t *bytes, uint32_t length);

#endif
