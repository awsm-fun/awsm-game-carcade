// online.h — a match with three other browsers: agree/ decides which moves count and
// what time it is, sim/ plays them, and the page carries packets and signs.
//
// The page starts one with ONLINE_START. From then on the match doesn't wait for
// the picture: it goes on while the page is hidden, and nothing pauses it.

#ifndef GAME_ONLINE_H
#define GAME_ONLINE_H

#include <stdint.h>

#include "agree/agree.h"
#include "runtime/runtime.h"

// The messages between the page and the game (bridge_message.type), and their two
// numbers. dom/layout.js has the same; `task test` compares them.
enum {
    // ── page → game ──
    // An online_setup. The page has checked the signed line-up before it says this
    // (docs/MULTIPLAYER.md, rule 5).
    ONLINE_START = 1,
    ONLINE_PACKET = 2,    // from the player in seat u[0]. May get lost
    ONLINE_SIGNED = 3,    // the signature asked for with ticket u[0]
    ONLINE_CONNECTED = 4, // the link to seat u[0] is new (agree_connected)

    // ── game → page ──
    ONLINE_SEND = 32, // a packet to the player in seat u[0]. May get lost
    // Sign these bytes; u[0] is the ticket. First store, beside the key, that it has
    // signed up to block u[1] of this match (agree_host.sign).
    ONLINE_SIGN = 33,
};

// What the page says at the start, in the order and size it is sent.
typedef struct online_setup {
    uint8_t match[AGREE_MATCH_BYTES];             //   0
    uint8_t keys[AGREE_PLAYERS][AGREE_KEY_BYTES]; //  16  by seat, from the signed line-up
    uint8_t my_key[AGREE_KEY_BYTES];              // 144
    uint32_t me;                                  // 176  my seat, and my car
    uint32_t late;                                // 180  1: not here from the first tick
    uint32_t signed_before;                       // 184  agree_setup.signed_before
    uint32_t seed;                                // 188  from the four sealed numbers
    uint32_t arena;                               // 192  ARENA_*
    uint8_t cars[SIM_CARS];                       // 196  CAR_*
} online_setup;                                   // 200

// Starts the match, in place of the one before, for sim_get() to look at. False if
// the setup makes no sense.
bool online_start(runtime_state *runtime, const online_setup *setup);
void online_stop(void);
bool online_running(void);

// Something from the page, other than ONLINE_START.
void online_message(const bridge_message *message, const uint8_t *bytes);

// Goes on to `now_ms` with what I press now. Returns the moment the newest tick
// stands for, if that isn't shown yet, or else a negative number.
double online_step(double now_ms, sim_input pressed);

// There is more to do right now: a long way to catch up.
bool online_busy(void);

// How it stands: for the picture (settled_tick), and later for the page.
agree_status online_status(void);

#endif // GAME_ONLINE_H
