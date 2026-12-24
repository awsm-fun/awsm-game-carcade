// agree.h — one match, as one player's browser sees it: rollback, and the
// agreement on which moves count. docs/MULTIPLAYER.md explains the idea.
//
// It doesn't know which game it carries, how packets travel, who signs, or
// what time it is. It gets two tables of functions, and is then driven with
// four calls:
//
//   agree_step       every time the app wakes up: the time, and what is pressed now
//   agree_receive    for every packet from another player
//   agree_signed     for every signature that was asked for, once it is there
//   agree_connected  when a player's link is new, or new again
//
// Everything happens on the calling thread, inside agree_step (and
// agree_work): that is where the game is stepped and signatures are checked.
// agree_receive only stores. agree_signed may send. After agree_create nothing
// is allocated, and the same calls always do the same.
//
// What it promises: every honest player settles the same moves, block by
// block, or none (then the match is paused: `agree_status.held`). So the state
// at `settled_tick` is the same for everyone, for good. Later ticks are guesses.

#ifndef AGREE_AGREE_H
#define AGREE_AGREE_H

#include <stdint.h>

enum {
    AGREE_PLAYERS = 4,
    AGREE_TICKS_PER_SECOND = 60,
    AGREE_BLOCK_TICKS = 6, // moves are settled in blocks of 100 ms

    AGREE_INPUT_BYTES = 4,
    AGREE_KEY_BYTES = 32,       // an Ed25519 public key
    AGREE_SIGNATURE_BYTES = 64, // an Ed25519 signature
    AGREE_MATCH_BYTES = 16,     // the match's id: random, never used twice

    // No packet is larger: it has to fit through a data channel in one piece.
    AGREE_PACKET_BYTES = 1100,

    // How many saves of the game exist at a time. Each can be large (carcade's
    // is about 1 MB), so there isn't one for every tick: a rewind starts at the
    // nearest save before it and plays from there. Twelve is the least that
    // always works; the others make rewinds shorter.
    AGREE_SAVES = 16,

    // At most this much per call of agree_step, so that a long rewind or a
    // newcomer's whole match is spread over many calls. `agree_work` does more.
    AGREE_STEP_TICKS = 40,  // ticks of the game
    AGREE_STEP_CHECKS = 24, // signatures checked (and a few more, to finish a message)

    // Six minutes: the longest match there is memory for.
    AGREE_BLOCKS_MAX = 3600,
};

// What one player does in one tick. What the bytes mean is up to the game,
// except that all zero means: nothing pressed. That is also what a player does
// who isn't there.
typedef struct agree_input {
    uint8_t bytes[AGREE_INPUT_BYTES];
} agree_input;

// Everything the game may look at to play one tick, besides its own state.
typedef struct agree_tick {
    uint32_t tick;
    agree_input inputs[AGREE_PLAYERS];
    uint8_t newcomers; // a bit for each seat that somebody new takes over in this tick
} agree_tick;

// The game. All of it must be deterministic: the same state and the same
// agree_tick give the same next state in every browser.
typedef struct agree_game {
    void *context;
    // Plays one tick. It starts at tick 0, with the game as it is when
    // agree_create is called. The same tick can be played many times, with
    // other inputs: anything outside the state (a sound, a spark) has to cope.
    void (*step)(void *context, const agree_tick *tick);
    // Copies the state into, or back out of, save number `slot` (below
    // AGREE_SAVES). A slot is used again and again.
    void (*save)(void *context, uint32_t slot);
    void (*restore)(void *context, uint32_t slot);
    // A hash of the state as it is now: of what it means, not of its memory.
    uint64_t (*hash)(void *context);
    // Whether a move is possible at all; others are refused as they arrive. It
    // may look at nothing but these bytes. NULL if every four bytes are fine.
    bool (*legal)(const agree_input *input);
} agree_game;

// Everything outside: packets and signatures. None of these may call back into
// this library before they return.
typedef struct agree_host {
    void *context;
    // Sends a packet to the player in seat `to`. It may get lost, arrive
    // twice, or be overtaken: use the unordered channel, without resending.
    void (*send)(void *context, uint32_t to, const uint8_t *bytes, uint32_t length);
    // Asks for a signature with this player's own key. It can take a while:
    // hand the signature to agree_signed, with the same ticket, when it is
    // there. The order doesn't matter. After a quarter second without an answer
    // this asks once more, for the same bytes and with the same ticket.
    //
    // Before signing, whoever holds the key must have stored beside it that it
    // has signed for this match up to `block` or later (see `signed_before`).
    // Storing some blocks more than needed saves doing it every time: 10 more
    // is once a second.
    void (*sign)(void *context, uint32_t ticket, uint32_t block, const uint8_t *bytes,
                 uint32_t length);
    // Whether `signature` is that key's signature of these bytes.
    // agree_verify_ed25519 does exactly this.
    bool (*verify)(void *context, const uint8_t key[AGREE_KEY_BYTES],
                   const uint8_t signature[AGREE_SIGNATURE_BYTES], const uint8_t *bytes,
                   uint32_t length);
} agree_host;

typedef struct agree_setup {
    uint8_t match[AGREE_MATCH_BYTES];
    uint8_t keys[AGREE_PLAYERS][AGREE_KEY_BYTES]; // from the signed line-up, by seat
    uint32_t me;                                  // my seat
    // My own key. Not the one in `keys` for somebody new who asks for an open
    // seat: the others then vote on letting them in.
    uint8_t my_key[AGREE_KEY_BYTES];
    // Set it unless this browser is here from the very first tick, so also
    // after a reload. The match is then rebuilt from what the others settled.
    bool late;
    // 1 + the last block that was stored as signed with my key in this match
    // (see agree_host.sign), or 0. After a reload this browser doesn't know
    // what it said before, and saying something else would look like cheating.
    // So it says nothing about any block before this one.
    uint32_t signed_before;
    // The tick at which the match is over: a multiple of 30, at most
    // AGREE_BLOCKS_MAX * AGREE_BLOCK_TICKS.
    uint32_t last_tick;
    agree_game game;
    agree_host host;
} agree_setup;

typedef struct agree agree;

// About 4 MB. NULL if there is no memory for it, or `setup` makes no sense.
agree *agree_create(const agree_setup *setup);
void agree_destroy(agree *a);

// Moves on to `now_ms` (any clock that never goes back): works off what has
// arrived, votes, corrects the past, plays the ticks that are due with `input`
// for this player, and sends. Call it for every frame, and also when packets
// arrive while there are no frames (a hidden tab).
//
// The number of ticks it plays isn't always the time that passed: the clock
// runs up to a tenth faster or slower to stay with the others, and jumps ahead
// after a sleep.
void agree_step(agree *a, double now_ms, agree_input input);

// Does one more helping of what agree_step had to leave for later. Call it
// again while it returns true and there is time left in the frame.
bool agree_work(agree *a);

// A packet that came in on the link of the player in seat `from`.
void agree_receive(agree *a, uint32_t from, const uint8_t *bytes, uint32_t length);

// The signature that was asked for with `ticket`.
void agree_signed(agree *a, uint32_t ticket, const uint8_t signature[AGREE_SIGNATURE_BYTES]);

// The link to `player` is new: at the start, after a reload of theirs, or
// because somebody else now wants the seat. What it said before is forgotten,
// and nothing that was sent over the old link may be given to agree_receive.
void agree_connected(agree *a, uint32_t player);

// The lobby has picked `key` for `seat`, should it be empty. Without this, nobody
// new gets a seat from me: anyone can make a key and ask, so a cheat could take the
// empty seat with a second one. It can come before or after they ask.
// Only the last one for each seat counts, and only for a while: I propose them for
// AGREE_INVITE_TICKS, and vote for them a little longer, as we don't all hear of them at
// the same time. Both have to end before the lobby stops waiting for the vote
// (LOBBY_SEAT_TIME), or both give the seat away.
enum { AGREE_INVITE_TICKS = 480, AGREE_ACCEPT_TICKS = 600 };
void agree_invite(agree *a, uint32_t seat, const uint8_t key[AGREE_KEY_BYTES]);

typedef struct agree_status {
    uint32_t tick;         // the tick to be played next; it follows the shared clock
    uint32_t game_tick;    // where the game stands. Behind `tick` while catching up
    double fraction;       // how much of the next tick has passed already, 0 to 1
    uint32_t settled_tick; // everything before this is final
    // The match waits: too little is settled to go on. After 30 seconds of
    // this, end it without a result.
    bool held;
    bool joining; // `late`, and hasn't found the others yet
    bool seated;  // my key has my seat, now or from an agreed block on
    bool over;    // the game stands at last_tick, and it is final

    uint8_t voters;     // a bit for each player who takes part in the voting now
    uint8_t thrown_out; // a bit for each player who was proven to cheat
    uint8_t open_seats; // a bit for each seat somebody new could ask for now

    // The end: the hash of the final state, and a bit for each player whose
    // signature says the same (state checks are signed like everything else).
    uint64_t result;
    uint8_t result_signers;

    uint32_t repairs; // how often my game was wrong and was rebuilt
    bool broken;      // that didn't help: this browser computes something else

    // The last agree_step: how far it went back, and the ticks it played in all.
    uint32_t rewound;
    uint32_t played;

    // What was refused, since the start.
    uint32_t forged;   // a signature that isn't right, or a vote by someone who has none
    uint32_t illegal;  // moves the game says are impossible
    uint32_t nonsense; // packets that can't be read
    uint32_t dropped;  // packets there was no room for
    uint32_t unfair;   // proposals that left out a move that had arrived in time
} agree_status;

agree_status agree_get_status(const agree *a);

// Who has the seat at the settled tick.
const uint8_t *agree_seat_key(const agree *a, uint32_t seat);
// Who was voted in last. It is settled, but may only be so from a block further on.
const uint8_t *agree_newest_seat_key(const agree *a, uint32_t seat);

// For agree_host.verify, with Monocypher; it doesn't use the context.
bool agree_verify_ed25519(void *context, const uint8_t key[AGREE_KEY_BYTES],
                          const uint8_t signature[AGREE_SIGNATURE_BYTES], const uint8_t *bytes,
                          uint32_t length);

#endif // AGREE_AGREE_H
