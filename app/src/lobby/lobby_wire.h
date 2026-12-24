// lobby_wire.h — what a browser and the lobby say to each other, as bytes.
// Shared by both ends: the lobby (lobby.c, in the Worker) and the game.
//
// One WebSocket message holds one of these. The first byte is its kind, then
// come the fields in the order listed here, without padding. Numbers are little
// endian; a flag is one byte, 0 or 1; a name is its length in one byte, then
// its UTF-8. A message with bytes missing or left over is invalid.
//
// How a match comes about (players P, lobby L):
//
//   L → P  HI       here is a nonce
//   P → L  HELLO    my key, and the nonce signed with it
//   L → P  WAIT     you are in the queue, with this many others
//   L → P  MEET     you four might fit: connect to each other
//   P ↔ P  SIGNAL   connection details, passed on unread
//   P → L  LINK     the delay to each of them, and my signature on the line-up
//   L → P  DRAW     everyone fits; here are all signatures and seals
//   P → L  SHOW     the number that was under my seal
//   L → P  GO       the whole line-up: check it, then start
//
// Later: OPEN, JOIN, CAME, SEATED and PASS give a free seat to somebody who is
// waiting. A player who lost the lobby during a match connects again and sends
// the line-up along in HELLO. That also works when the lobby has forgotten
// everything, so the match never depends on it.

#ifndef LOBBY_LOBBY_WIRE_H
#define LOBBY_LOBBY_WIRE_H

#include <stdint.h>

enum {
    // Goes up when anything in this file changes. HI, REFUSED and the first two
    // bytes of HELLO never change, so that old and new can still say no.
    LOBBY_PROTOCOL = 2,

    LOBBY_ASK_AGAIN = 2000,  // ms, after OUT OFFERED
    LOBBY_SEAT_TIME = 12000, // ms, for a newcomer to be voted in

    LOBBY_SEATS = 4,
    LOBBY_KEY_SIZE = 32, // Ed25519
    LOBBY_SIGNATURE_SIZE = 64,
    LOBBY_NONCE_SIZE = 32,
    LOBBY_MATCH_SIZE = 16,  // a match's id
    LOBBY_NUMBER_SIZE = 16, // the random number each player adds to the draw
    LOBBY_SEAL_SIZE = 32,   // its hash, shown first
    LOBBY_PASS_SIZE = 16,
    LOBBY_BUILD_SIZE = 16, // which version of the game: any bytes, compared as they are
    LOBBY_ROOM_SIZE = 16,  // from the invite link, random. All zero: play with anyone
    LOBBY_NAME_MAX = 32,

    // WebRTC's own texts (SDP, ICE candidates) take a few hundred bytes to a few KB.
    LOBBY_SIGNAL_MAX = 8192,
    LOBBY_MESSAGE_MAX = LOBBY_SIGNAL_MAX + 32, // every other kind is far smaller
    LOBBY_WORDS_MAX = 256,                     // what gets signed (lobby_words_*)

    LOBBY_NO_LINK = 0xffff, // LINK: could not connect to that one
};

typedef enum lobby_kind {
    // Either way
    LOBBY_PING = 1, // browser → lobby, at least once a minute
    LOBBY_PONG = 2,
    LOBBY_SIGNAL = 3,

    // Browser → lobby
    LOBBY_HELLO = 16,
    LOBBY_LINK = 17,
    LOBBY_SHOW = 18,
    LOBBY_NO = 19,
    LOBBY_OPEN = 20,
    LOBBY_SEATED = 21,
    LOBBY_END = 22,

    // Lobby → browser
    LOBBY_HI = 32,
    LOBBY_REFUSED = 33,
    LOBBY_WAIT = 34,
    LOBBY_MEET = 35,
    LOBBY_DRAW = 36,
    LOBBY_GO = 37,
    LOBBY_OFF = 38,
    LOBBY_OUT = 39,
    LOBBY_JOIN = 40,
    LOBBY_CAME = 41,
    LOBBY_GONE = 42,
    LOBBY_PASS = 43,
} lobby_kind;

// REFUSED: the lobby closes the connection after this.
typedef enum lobby_refusal {
    LOBBY_REFUSED_PROTOCOL = 1, // the page is older or newer than the lobby: reload it
    LOBBY_REFUSED_FULL = 2,     // no room left, or too many from one address: try later
    LOBBY_REFUSED_PROOF = 3,    // the signature in HELLO is wrong
    LOBBY_REFUSED_NONSENSE = 4, // a message that makes no sense
    LOBBY_REFUSED_BUSY = 5,     // too many messages
    LOBBY_REFUSED_SILENT = 6,   // nothing heard for too long
} lobby_refusal;

// OFF: a suggested group fell through, and this player is waiting again.
typedef enum lobby_off_reason {
    LOBBY_OFF_LEFT = 1,       // someone left
    LOBBY_OFF_NO = 2,         // someone refused
    LOBBY_OFF_FAR = 3,        // too far apart
    LOBBY_OFF_SLOW = 4,       // someone didn't answer
    LOBBY_OFF_SEAT_TAKEN = 5, // the open seat wasn't free after all
} lobby_off_reason;

// OUT: this player is not in the queue or a match any more, as far as the lobby
// knows. To play again, connect again. It says nothing about the match itself: who is
// in there is up to the players. After REMOVED and OFFERED, ask for the seat again with
// HELLO and the line-up: if the newcomer isn't voted in, it is given back.
typedef enum lobby_out_reason {
    LOBBY_OUT_SLOW = 1,     // didn't answer in time, or said no without a reason
    LOBBY_OUT_REPLACED = 2, // the same key connected again, in another tab
    LOBBY_OUT_REMOVED = 3,  // away too long: someone else has the seat
    LOBBY_OUT_NO_MATCH = 4, // can't go back to that match, as far as the lobby knows
    LOBBY_OUT_OFFERED = 5,  // the others are deciding about somebody new: ask again soon
} lobby_out_reason;

typedef struct lobby_name {
    uint8_t length;
    uint8_t text[LOBBY_NAME_MAX]; // somebody else typed this: may be empty or odd, show it only as
                                  // plain text
} lobby_name;

// The signed line-up, which is all a browser needs to start the match, or to
// come back to it. Seat i has keys[i], and so on.
typedef struct lobby_lineup {
    uint8_t match[LOBBY_MATCH_SIZE];
    uint8_t keys[LOBBY_SEATS][LOBBY_KEY_SIZE];
    uint8_t seals[LOBBY_SEATS][LOBBY_SEAL_SIZE];
    uint8_t signatures[LOBBY_SEATS][LOBBY_SIGNATURE_SIZE]; // of lobby_words_lineup
    uint8_t numbers[LOBBY_SEATS][LOBBY_NUMBER_SIZE];
} lobby_lineup;

// Proof from the lobby that its owner took a free seat in a running match.
typedef struct lobby_pass {
    uint8_t seat;
    uint64_t time;
    uint8_t tag[LOBBY_PASS_SIZE];
} lobby_pass;

typedef struct lobby_message {
    lobby_kind kind;
    union {
        // SIGNAL. `peer` is whom it is for, or on arrival, whom it is from.
        // Decoded, `bytes` points into the message that came in.
        struct {
            uint8_t match[LOBBY_MATCH_SIZE];
            uint32_t peer;
            const uint8_t *bytes; // the rest of the message
            uint32_t length;      // 1 to LOBBY_SIGNAL_MAX
        } signal;

        // HELLO, the answer to HI.
        struct {
            uint8_t protocol; // LOBBY_PROTOCOL
            uint8_t key[LOBBY_KEY_SIZE];
            uint8_t signature[LOBBY_SIGNATURE_SIZE]; // of lobby_words_hello
            uint8_t build[LOBBY_BUILD_SIZE];
            uint8_t room[LOBBY_ROOM_SIZE];
            uint32_t boot; // random, new each time the page loads
            bool strict;   // behind a router that makes direct links hard
            lobby_name name;
            bool back;           // going back to a match. If so, also:
            lobby_lineup lineup; //   its line-up
            bool has_pass;       //   for somebody who took a free seat. If so:
            lobby_pass pass;
        } hello;

        // LINK: `ms` is the delay to each seat, one way (0 for one's own).
        struct {
            uint8_t match[LOBBY_MATCH_SIZE];
            uint16_t ms[LOBBY_SEATS];
            uint8_t seal[LOBBY_SEAL_SIZE];
            uint8_t signature[LOBBY_SIGNATURE_SIZE]; // of lobby_words_lineup
        } link;

        // SHOW
        struct {
            uint8_t match[LOBBY_MATCH_SIZE];
            uint8_t number[LOBBY_NUMBER_SIZE];
        } show;

        // NO: won't play in this group. Bit i of `who` is set if seat i is the
        // reason (a known cheat); they are kept apart from now on.
        struct {
            uint8_t match[LOBBY_MATCH_SIZE];
            uint8_t who;
        } no;

        // OPEN: that seat is free. Repeat it every second or so for as long as it
        // is true. GONE: whoever sits there has lost the lobby (but may well still be
        // playing).
        struct {
            uint8_t match[LOBBY_MATCH_SIZE];
            uint8_t seat;
        } seat; // OPEN, GONE

        // SEATED: the match has voted this key in. Say it as soon as that is settled,
        // and repeat it for a while: the lobby may just be away.
        struct {
            uint8_t match[LOBBY_MATCH_SIZE];
            uint8_t seat;
            uint8_t key[LOBBY_KEY_SIZE];
        } seated;

        // END: the match is over for this player.
        struct {
            uint8_t match[LOBBY_MATCH_SIZE];
        } end;

        // HI, the first message on every connection.
        struct {
            uint8_t protocol;
            uint8_t nonce[LOBBY_NONCE_SIZE];
        } hi;

        struct {
            uint8_t why;
        } refused; // lobby_refusal

        // WAIT: in the queue. `waiting` counts everyone this player could be
        // matched with, themselves included. Sent again when it changes.
        struct {
            uint16_t waiting;
        } wait;

        // MEET: a suggested group. The lower seat of each pair makes the offer.
        struct {
            uint8_t match[LOBBY_MATCH_SIZE];
            uint8_t seat;                // this player's
            bool friends;                // from an invite link: any distance will do
            uint32_t peers[LOBBY_SEATS]; // whom to address in SIGNAL
            uint8_t keys[LOBBY_SEATS][LOBBY_KEY_SIZE];
            lobby_name names[LOBBY_SEATS];
        } meet;

        // DRAW: check all four signatures before answering with SHOW.
        struct {
            uint8_t match[LOBBY_MATCH_SIZE];
            uint8_t seals[LOBBY_SEATS][LOBBY_SEAL_SIZE];
            uint8_t signatures[LOBBY_SEATS][LOBBY_SIGNATURE_SIZE];
        } draw;

        // GO: check it with lobby_lineup_is_real, and against MEET.
        struct {
            lobby_lineup lineup;
        } go;

        struct {
            uint8_t match[LOBBY_MATCH_SIZE];
            uint8_t why;
        } off; // lobby_off_reason

        struct {
            uint8_t why;
        } out; // lobby_out_reason

        // JOIN: a seat in a running match. Either back in one's own, or a free
        // one to be voted into.
        struct {
            uint8_t seat;
            bool back;
            uint32_t peers[LOBBY_SEATS]; // 0: not connected to the lobby
            lobby_name names[LOBBY_SEATS];
            lobby_lineup lineup; // the four who started. The match itself says who sits there now
        } join;

        // CAME: somebody else is (again) in that seat of this match.
        struct {
            uint8_t match[LOBBY_MATCH_SIZE];
            uint8_t seat;
            bool fresh; // a newcomer, not somebody coming back
            uint32_t peer;
            uint32_t boot; // a new one: the page was reloaded, so connect again
            uint8_t key[LOBBY_KEY_SIZE];
            lobby_name name;
        } came;

        // PASS: keep this with the line-up, to come back with.
        struct {
            uint8_t match[LOBBY_MATCH_SIZE];
            lobby_pass pass;
        } pass;
    };
} lobby_message;

// Writes `message` to `out`. Returns its length, or 0 if it isn't valid or
// doesn't fit.
uint32_t lobby_encode(const lobby_message *message, uint8_t *out, uint32_t room);

// Reads one message. Returns false, whatever the bytes, if it isn't valid.
bool lobby_decode(const uint8_t *bytes, uint32_t length, lobby_message *message);

// ── Signatures ─────────────────────────────────────────────────────────────

// The exact bytes a player signs, written to `out`; both return their length.
// They start with their purpose as text ("carcade lobby 1", "carcade line-up 1"),
// its closing zero included. Anything else that is ever signed with the same key
// must start with a purpose of its own.
uint32_t lobby_words_hello(uint8_t out[LOBBY_WORDS_MAX], const uint8_t nonce[LOBBY_NONCE_SIZE]);
uint32_t lobby_words_lineup(uint8_t out[LOBBY_WORDS_MAX], const uint8_t match[LOBBY_MATCH_SIZE],
                            const uint8_t keys[LOBBY_SEATS][LOBBY_KEY_SIZE],
                            const uint8_t seal[LOBBY_SEAL_SIZE]);

// The seal on a number: it gives nothing away, and fits no other number. (The
// first half of the SHA-512 of "carcade corner 1", a zero and the number.)
void lobby_seal(uint8_t seal[LOBBY_SEAL_SIZE], const uint8_t number[LOBBY_NUMBER_SIZE]);

// Did the owner of `key` sign `seal` for this match and these four?
bool lobby_signed_lineup(const uint8_t match[LOBBY_MATCH_SIZE],
                         const uint8_t keys[LOBBY_SEATS][LOBBY_KEY_SIZE],
                         const uint8_t seal[LOBBY_SEAL_SIZE], uint32_t seat,
                         const uint8_t signature[LOBBY_SIGNATURE_SIZE]);

// Four different players, all four signatures, and every number under its seal.
// No browser may start a match without this.
bool lobby_lineup_is_real(const lobby_lineup *lineup);

#endif
