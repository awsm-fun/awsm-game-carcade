// lobby.h — the lobby's rules: who waits, who might play whom, and whose
// connection details go to whom. What is said is in lobby_wire.h.
//
// It can only suggest a match: the four browsers measure each other, agree and
// sign, and each checks everything itself. It never sees a move or a score.
//
// No Cloudflare in here: the Worker (cloudflare/lobby/worker.js) runs this as
// lobby.wasm, the tests natively too. Time, random bytes and what is stored come
// from the caller, and nothing is allocated. Times are milliseconds since 1970.

#ifndef LOBBY_LOBBY_H
#define LOBBY_LOBBY_H

#include <stdint.h>

#include "lobby/lobby_wire.h"

// The most between two players, one way, in ms; and the same when another player
// has to pass their packets on.
static constexpr double LOBBY_FAR = 150;
static constexpr double LOBBY_VIA_FAR = 160;

enum {
    LOBBY_PLAYERS = 1024,   // connected at once, playing or waiting
    LOBBY_PER_ADDRESS = 32, // of those, from one internet address
    LOBBY_MEMORY = 24,      // others a player's delay or refusal is remembered for
    LOBBY_LEFT = 16,        // players a match remembers after their seat went to somebody else

    // Time limits, in ms
    LOBBY_LINK_TIME = 8000,       // to connect to each other and sign
    LOBBY_DRAW_TIME = 5000,       // to show the numbers under the seals
    LOBBY_OPEN_TIME = 4000,       // a seat is open for this long after someone said so
    LOBBY_SETTLE_TIME = 10000,    // for whoever got a seat, to connect and be counted by the others
    LOBBY_HELLO_TIME = 10000,     // to say hello after connecting
    LOBBY_SILENT_TIME = 90000,    // without a word, not even a ping
    LOBBY_NEW_WAIT = 10000,       // after this wait, a match may have several new accounts
    LOBBY_REFUSED_TIME = 3600000, // two players are kept apart after one refused the other
    LOBBY_NO_SEAT_TIME = 60000,   // before the same open seat is offered again
    LOBBY_NEW_TIME = 86400000,    // an account is new for a day after its first public match
    LOBBY_JOIN_TIME = 300000,     // open seats are filled in a match's first five minutes
    LOBBY_MATCH_TIME = 900000,    // no match lasts longer than this, pauses included

    // Messages from one connection
    LOBBY_BURST = 300, // at once; long ones count for more
    LOBBY_PER_SECOND = 20,
};

typedef struct lobby_match lobby_match;

// What is remembered about another player, by the first 8 bytes of their key.
typedef struct lobby_memory {
    uint64_t key;
    double ms; // measured delay, INFINITY if they can't connect, negative if unknown
    int64_t refused_until;
} lobby_memory;

typedef enum lobby_player_state {
    LOBBY_NOBODY,   // a free place
    LOBBY_ARRIVING, // connected, key not proven yet
    LOBBY_IDLE,     // neither waiting nor in a match
    LOBBY_WAITING,
    LOBBY_IN_MATCH, // suggested or running
} lobby_player_state;

typedef struct lobby_player {
    lobby_player_state state;
    uint32_t socket;
    uint64_t address; // a hash; 0 if unknown
    uint8_t nonce[LOBBY_NONCE_SIZE];
    bool has_place;
    double place[3]; // rough location, as a point on a globe of radius 1
    int64_t heard;
    double budget; // messages it may still send right now

    uint8_t key[LOBBY_KEY_SIZE];
    uint8_t build[LOBBY_BUILD_SIZE];
    uint8_t room[LOBBY_ROOM_SIZE];
    lobby_name name;
    uint32_t boot;
    bool strict;
    int64_t first_seen; // 0: never played a public match

    int64_t since;   // waiting since. Kept when a suggested match falls through
    uint16_t told;   // how many are waiting, as last told
    uint8_t refused; // how often this player said no
    lobby_memory memory[LOBBY_MEMORY];
    uint32_t memory_next;
    uint8_t no_seat[LOBBY_MATCH_SIZE]; // a match that had no free seat after all
    int64_t no_seat_until;

    lobby_match *match;
    uint32_t seat;
} lobby_player;

typedef enum lobby_match_state {
    LOBBY_NO_MATCH, // a free place
    LOBBY_LINKING,  // connecting to each other
    LOBBY_DRAWING,  // everyone fits and has signed
    LOBBY_RUNNING,
} lobby_match_state;

typedef struct lobby_seat {
    lobby_player *player;        // nullptr while they aren't connected to the lobby
    uint8_t key[LOBBY_KEY_SIZE]; // whose seat it is now
    int64_t taken;               // when they took it; 0 for the four who started
    lobby_name name;

    bool linked, shown;
    uint16_t ms[LOBBY_SEATS];

    // Finding somebody new for it
    uint8_t open_says; // bit i: seat i says it is open
    int64_t open_at;   // when somebody last said so
    // Once it is offered to a newcomer, only the match decides: two say that they were
    // voted in, or the time runs out. Until then nobody else gets it, also if the
    // newcomer has gone or the owner is back. The vote may be over already, and we would
    // give away what the match has given to somebody else.
    bool offered;
    int64_t offered_at;
    uint8_t offered_key[LOBBY_KEY_SIZE];
    lobby_name offered_name;
    // Whom seat i says the match has voted in, if bit i is set. Each voice for itself, so
    // that a cheat can't take back what the others said.
    uint8_t seated_says;
    uint8_t seated_keys[LOBBY_SEATS][LOBBY_KEY_SIZE];
    int64_t wanted_at;  // when the owner last asked for it meanwhile
    int64_t settled_at; // when somebody came to stay. The others may not know yet
} lobby_seat;

struct lobby_match {
    lobby_match_state state;
    int64_t since; // when it got to this state
    int64_t made;  // when it was suggested
    uint8_t build[LOBBY_BUILD_SIZE];
    uint8_t room[LOBBY_ROOM_SIZE];
    lobby_seat seats[LOBBY_SEATS];
    lobby_lineup lineup;
    // Whose seat went to somebody else, by the first 8 bytes of their key.
    uint64_t left[LOBBY_LEFT];
    uint32_t left_next;
};

typedef struct lobby_state {
    uint8_t secret[32];
    int64_t now;
    lobby_player players[LOBBY_PLAYERS];
    // Never too few: every match has at least one connected player.
    lobby_match matches[LOBBY_PLAYERS];

    // Only used within one call
    lobby_player *line[LOBBY_PLAYERS];
    uint32_t line_length;
    uint8_t out[LOBBY_MESSAGE_MAX];
} lobby_state;

// What the caller knows about somebody who just connected.
typedef struct lobby_visitor {
    uint8_t nonce[LOBBY_NONCE_SIZE]; // random
    const char *address;             // IPv4 or IPv6, as text; "" if unknown
    bool has_place;
    double latitude, longitude;
} lobby_visitor;

// `secret` is random and stays the same when the lobby restarts: it is how the
// lobby recognizes the matches it suggested before.
void lobby_init(lobby_state *lobby, const uint8_t secret[32]);

// `socket` is the caller's own number for a connection: not 0, not used before.
void lobby_connect(lobby_state *lobby, uint32_t socket, const lobby_visitor *visitor, int64_t now);

// A message from a browser: any bytes at all. With a length over
// LOBBY_MESSAGE_MAX the bytes aren't looked at.
void lobby_hear(lobby_state *lobby, uint32_t socket, const uint8_t *bytes, uint32_t length,
                int64_t now);

// The connection is gone.
void lobby_leave(lobby_state *lobby, uint32_t socket, int64_t now);

// Call this about twice a second while anyone is connected.
void lobby_tick(lobby_state *lobby, int64_t now);

// ── Provided by whoever runs the lobby ─────────────────────────────────────
// (web_lobby.c in the Worker, or a test.) None may call back into the lobby.

void lobby_host_send(uint32_t socket, const uint8_t *bytes, uint32_t length);

// Close it, after what was already sent. The lobby has forgotten it.
void lobby_host_close(uint32_t socket);

// Keep a number for this key, for good; and get it back, or 0.
void lobby_host_store(const uint8_t key[LOBBY_KEY_SIZE], int64_t value);
int64_t lobby_host_recall(const uint8_t key[LOBBY_KEY_SIZE]);

#endif
