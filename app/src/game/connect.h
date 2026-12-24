// connect.h — how the game gets into a match with others: net/ meets them, online.h
// plays with them, and the page holds the wires. This joins the three.

#ifndef GAME_CONNECT_H
#define GAME_CONNECT_H

#include <stdint.h>

#include "game/online.h"
#include "net/net.h"
#include "runtime/runtime.h"

// Forgets everything. The page has to say NET_GO again.
void connect_init(runtime_state *runtime);

// A message from the page (NET_* in net/net.h).
void connect_message(const bridge_message *message, const uint8_t *bytes, double now_ms);

// Whether there is something to do without a message or a frame: then call
// connect_step() at least ten times a second.
bool connect_awake(void);
void connect_step(double now_ms);

// The match with others is left. NET_FINE: because the player wants to.
void connect_leave(net_error why);

// ── Provided by game.c ─────────────────────────────────────────────────────

// Starts the match and shows it, in place of whatever is being played.
bool game_join(runtime_state *runtime, const online_setup *setup, const agree_host *host);
// It is gone: back to the title.
void game_unjoin(runtime_state *runtime);

#endif // GAME_CONNECT_H
