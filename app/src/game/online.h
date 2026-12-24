// online.h — a match with three other browsers: agree/ decides which moves count and
// what time it is, and sim/ plays them. connect.c starts it, and brings the packets.
//
// The match doesn't wait for the picture: it goes on while the page is hidden, and
// nothing pauses it.

#ifndef GAME_ONLINE_H
#define GAME_ONLINE_H

#include <stdint.h>

#include "agree/agree.h"
#include "runtime/runtime.h"

typedef struct online_setup {
    uint8_t match[AGREE_MATCH_BYTES];
    uint8_t keys[AGREE_PLAYERS][AGREE_KEY_BYTES]; // by car, from the signed line-up
    uint8_t my_key[AGREE_KEY_BYTES];
    uint32_t me;            // my car
    bool late;              // not here from the first tick
    uint32_t signed_before; // agree_setup.signed_before
    uint32_t seed;
    uint32_t arena;         // ARENA_*
    uint8_t cars[SIM_CARS]; // CAR_*
} online_setup;

// The arena of a match, from the number the four have drawn.
uint32_t online_arena(uint32_t drawn);

// Starts the match, in place of the one before, for sim_get() to look at. False if
// the setup makes no sense.
bool online_start(runtime_state *runtime, const online_setup *setup, const agree_host *host);
void online_stop(void);
bool online_running(void);

// Passed on to agree/, and ignored when no match is running.
void online_receive(uint32_t from, const uint8_t *bytes, uint32_t length);
void online_signed(uint32_t ticket, const uint8_t signature[AGREE_SIGNATURE_BYTES]);
void online_connected(uint32_t player);
void online_invite(uint32_t player, const uint8_t key[AGREE_KEY_BYTES]);
// Whose seat it is now, while a match is running.
const uint8_t *online_key(uint32_t player);
const uint8_t *online_newest_key(uint32_t player);

// Goes on to `now_ms` with what I press now. Returns the moment the newest tick
// stands for, if that isn't shown yet, or else a negative number.
double online_step(double now_ms, sim_input pressed);

// There is more to do right now: a long way to catch up.
bool online_busy(void);

// How it stands: for the picture (settled_tick), and for net/.
agree_status online_status(void);

#endif // GAME_ONLINE_H
