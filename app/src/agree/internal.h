// internal.h — what the files of agree/ share. Nothing outside includes it
// (the tests do).
//
//   agree.c   the calls in agree.h: time, the inbox, who is who
//   vote.c    agreeing on a block
//   play.c    running the game: guesses, rewinds, saves, repairs
//   talk.c    what to send to whom
//   wire.c    all of it as bytes

#ifndef AGREE_INTERNAL_H
#define AGREE_INTERNAL_H

#include <stdint.h>

#include "agree/agree.h"
#include "agree/wire.h"

// The rules everyone has to share. Times in ticks, unless they say blocks.
enum {
    CUT = 18,              // moves count if they arrive this long after their block's end (300 ms)
    GRACE = 9,             // a move that was here this long before the cut has to be in the list
    TURN_BLOCKS = 10,      // how long one player is the timekeeper
    VOTERS_BLOCKS = 20,    // who votes on block h depends only on blocks up to h - this
    AWAY_BLOCKS = 30,      // without a move for this long, a player doesn't count any more
    MOST_PLAYERS = 3,      // ... counting only blocks in which so many have moved
    AHEAD_MAX = 180,       // the furthest the game runs ahead of what is settled
    CHECKPOINT_BLOCKS = 5, // how often everyone's state is compared
    CHECKPOINT_TICKS = CHECKPOINT_BLOCKS * BLOCK_TICKS,
};

// What only concerns this browser.
enum {
    GUESS_TICKS = 45,  // how long a silent player is taken to keep pressing the same
    SAVE_TICKS = 3,    // how often the game is saved while it runs on guesses
    TALK_TICKS = 2,    // how often moves are signed and sent
    LISTEN_TICKS = 30, // how long somebody late listens before joining in

    // Rings, by block number.
    MOVES_RING = 64, // moves: from one block before `next` on
    VOTES_RING = 32, // votes: VOTERS_BLOCKS from `next` on, and 12 before it
    USED_RING = 512, // which inputs the game was played with, by tick
    STATES_RING = 16,
    SEATINGS_MAX = AGREE_BLOCKS_MAX / (AWAY_BLOCKS + VOTERS_BLOCKS) + 2,
    INBOX_PACKETS = 128, // for each player; about 4 seconds of them
    REQUESTS_MAX = 1280, // signatures asked for and not there yet
    REFUSED_TICKS = 120, // how long I propose nobody new after somebody was refused
};
static_assert(VOTES_RING >= VOTERS_BLOCKS + 12);
// All that can ever wait at once: my moves as far as the game runs ahead, a list and two
// votes in every round of every block that is voted on, some states, and my request for a seat.
static_assert(REQUESTS_MAX > (AHEAD_MAX / BLOCK_TICKS + 3) * (BLOCK_TICKS / TALK_TICKS) +
                                 (VOTERS_BLOCKS + 1) * ROUNDS_MAX * 3 + STATES_RING + 1);
static_assert(USED_RING >= AHEAD_MAX + 2 * BLOCK_TICKS + 60);

constexpr uint32_t NEVER = UINT32_MAX;

// --- What is known -----------------------------------------------------------

// One player's moves in one block. My own can be ahead of my signature.
typedef struct known_moves {
    uint32_t block; // or NEVER
    moves moves;
    uint8_t signed_mask; // which of them the signature covers
    uint8_t asked_mask;  // which of mine a signature was asked for
    uint8_t signature[SIGNATURE_BYTES];
    uint32_t arrived[BLOCK_TICKS]; // my tick when each came in
    uint32_t clock;                // when the last one did
} known_moves;

// A vote, or a proposal, and when it was sent to whom (0: never), and to whom
// twice (a bit for each).
typedef struct known_vote {
    bool here;
    uint32_t clock; // when it came
    uint32_t sent[PLAYERS];
    uint8_t twice;
    uint8_t id[ID_BYTES];
    uint8_t signature[SIGNATURE_BYTES];
    // What a cheat said as well, if it is about a list I know. Others may have
    // locked on that list because of it, so it has to count here too: with only
    // the first vote kept, one liar could stop the match for good.
    bool lied;
    uint8_t other_id[ID_BYTES];
    uint8_t other_signature[SIGNATURE_BYTES];
} known_vote;

// Only kept if everything in it is right.
typedef struct known_proposal {
    bool here;
    uint32_t clock;
    uint32_t sent[PLAYERS];
    uint8_t twice;
    uint8_t id[ID_BYTES];
    proposal is;
} known_proposal;

typedef struct voting_round {
    known_proposal proposal;
    known_vote votes[2][PLAYERS];
} voting_round;

typedef enum voting_step { STEP_PROPOSE, STEP_VOTE, STEP_SECOND, STEP_WAIT } voting_step;

// The voting on one block: Tendermint's rules (arxiv.org/abs/1807.04938).
typedef struct voting {
    uint32_t block; // or NEVER
    bool on;        // my part in it has started
    bool settled;
    voting_step step;
    uint8_t round;
    uint8_t rounds;       // how many of `is` are in use
    uint8_t locked_round; // 1 + the round; 0 for none
    uint8_t valid_round;  // the same
    uint8_t locked_id[ID_BYTES];
    uint32_t clock;      // when the voting began, or the first message came
    uint32_t step_clock; // when this step began
    voting_round is[ROUNDS_MAX];
} voting;

typedef struct settled_block {
    bool here;
    uint32_t clock; // when it was settled here
    settled is;
} settled_block;

// Who sits where, from which block on.
typedef struct seating {
    uint32_t from;
    uint32_t out; // the block that threw them out, or NEVER. It stays, whoever sits there next
    uint8_t key[KEY_BYTES];
} seating;

typedef struct seat_history {
    uint32_t count;
    seating is[SEATINGS_MAX];
} seat_history;

// A copy of the game, in slot number (its place in the list).
typedef struct saved_game {
    bool here;
    bool waiting; // a checkpoint of which the others haven't said yet that it's right
    uint32_t tick;
    uint64_t hash; // checkpoints only
} saved_game;

// What everyone's game looks like at a checkpoint.
typedef struct known_states {
    uint32_t checkpoint; // or NEVER
    uint8_t here;        // a bit for each player
    uint8_t attempts[PLAYERS];
    uint64_t hashes[PLAYERS];
    uint8_t signatures[PLAYERS][SIGNATURE_BYTES];
    uint8_t signed_by; // my own hash is here before its signature
} known_states;

typedef struct inbox_packet {
    uint32_t tick;  // when it came in
    uint32_t clock; // the same, on the clock that never jumps
    uint32_t length;
    uint8_t bytes[AGREE_PACKET_BYTES];
} inbox_packet;

// What was sent to a player of somebody's moves in one block.
typedef struct told_moves {
    uint32_t block;
    uint32_t clock;
    uint8_t count;
    uint8_t times;
} told_moves;

// Another player's browser, seen from here.
typedef struct peer {
    // What came in and hasn't been read.
    inbox_packet inbox[INBOX_PACKETS];
    uint32_t inbox_first, inbox_count;
    uint32_t read;  // how much of the first one has been
    uint32_t shown; // 1 + the newest of their own moves in it

    bool heard;
    uint32_t heard_clock;
    report report; // their newest one
    bool fresh;    // the packet being read brought it

    // The clocks. A lead is how far I am ahead of what they show, so the time
    // a packet takes is in it, both ways the same.
    bool has_lead;
    double lead;
    bool has_offset;
    double offset; // how far my clock is really ahead of theirs

    told_moves told[PLAYERS][MOVES_RING];
    uint32_t settled_sent[AGREE_BLOCKS_MAX]; // when each settled block was sent, or 0
    uint32_t burst_clock;
    uint32_t state_clock;

    uint8_t packet[AGREE_PACKET_BYTES]; // being filled
    uint32_t packet_length;
} peer;

typedef struct request {
    bool here;
    uint32_t ticket;
    uint32_t clock; // when it was asked for the last time
    uint32_t wait;  // how long until it is asked for again
    statement is;
    proposal proposal; // for a proposal: all of it
} request;

struct agree {
    agree_setup setup;
    uint32_t me;
    uint32_t last_block; // how many blocks the match has

    // --- time
    bool started;
    double last_ms;
    double owed;    // ticks that have passed and weren't played
    double slew;    // how much faster the clock runs, to stay with the others
    uint32_t clock; // steps since the start; goes on while the match is held
    uint32_t slept; // ticks it didn't count, because I was asleep
    uint32_t tick;  // the next one to press something in
    bool leapt;
    uint32_t leap_clock;
    bool held;
    bool joining;
    uint32_t first_heard; // the clock when somebody late first heard anyone
    uint32_t vote_from;   // the first block I may vote on
    uint32_t press_from;  // the first block I may sign moves in

    // --- what is settled
    uint32_t next; // the first block that isn't
    settled_block log[AGREE_BLOCKS_MAX];
    seat_history seats[PLAYERS];
    uint32_t voters_of[VOTES_RING]; // who votes on a block, once worked out
    uint8_t voters_are[VOTES_RING];

    // --- what isn't yet
    known_moves moves[PLAYERS][MOVES_RING];
    uint32_t newest[PLAYERS]; // 1 + the newest tick with a move
    agree_input newest_input[PLAYERS];
    bool tardy[PLAYERS]; // their moves keep missing the cut
    voting votings[VOTES_RING];
    bool has_proof[PLAYERS];
    proof proofs[PLAYERS];
    uint32_t proof_clock[PLAYERS]; // when I last told everyone
    bool has_invited[PLAYERS];
    uint8_t invited[PLAYERS][KEY_BYTES]; // whom the lobby picked last, for each seat
    uint32_t invited_at[PLAYERS];        // when, by real_clock()
    uint32_t refused_clock;              // nobody new before this
    bool has_asked[PLAYERS];
    seat_request asked[PLAYERS];
    bool my_request_signed;
    seat_request my_request;
    uint32_t request_clock;

    // --- the game
    uint32_t game_tick;
    uint32_t dirty; // the first tick that was played with wrong inputs, or NEVER
    agree_input used[USED_RING][PLAYERS];
    saved_game saves[AGREE_SAVES];
    uint32_t agreed_slot; // the last checkpoint that everyone agreed on
    uint32_t agreed_checkpoint;
    uint32_t next_checkpoint; // the next one to compare
    known_states states[STATES_RING];
    uint32_t repairs_failed; // in a row

    // --- talking
    peer peers[PLAYERS];
    uint32_t report_count;
    uint32_t next_audit; // the next settled block to compare votes on
    uint32_t talk_clock;
    request requests[REQUESTS_MAX]; // by ticket
    uint32_t next_ticket;
    uint32_t first_ticket; // none before it is waiting
    int32_t checks_left;   // signatures that may still be checked in this step
    uint32_t ticks_left;   // ticks that may still be played in this step

    agree_status status; // the counters in it
#ifdef AGREE_SWITCHES
    uint32_t off; // protections switched off, to show that the tests notice
#endif
};

// Only a test build can switch a protection off.
enum {
    WITHOUT_SIGN = 1,      // checking signatures
    WITHOUT_FAIR = 2,      // refusing lists that leave out a move
    WITHOUT_VOTE = 4,      // voting: the timekeeper's word is enough
    WITHOUT_AGAIN = 8,     // sending again what got lost
    WITHOUT_REPAIR = 16,   // going back when my game is wrong
    WITHOUT_PATIENCE = 32, // not voting on a block before its time
    WITHOUT_BOTH = 64,     // counting a liar's second vote, too
    WITHOUT_STEADY = 128,  // judging a list only by what can't change during the vote
    WITHOUT_INVITE = 256,  // giving seats only to those the lobby picked
};
static inline bool agree_without([[maybe_unused]] const agree *a,
                                 [[maybe_unused]] uint32_t protection) {
#ifdef AGREE_SWITCHES
    return (a->off & protection) != 0;
#else
    return false;
#endif
}

// --- agree.c
bool agree_is_signed(agree *a, const uint8_t key[KEY_BYTES], const statement *s,
                     const uint8_t signature[SIGNATURE_BYTES]);
void agree_ask_signature(agree *a, const statement *s, const proposal *p);
const seating *agree_seat_at(const agree *a, uint32_t player, uint32_t block);
bool agree_my_seat_at(const agree *a, uint32_t block);
bool agree_seat_is_open(agree *a, uint32_t seat, uint32_t block);
bool agree_request_fits(agree *a, uint32_t seat, const uint8_t key[KEY_BYTES], uint32_t block);
// Whether the lobby picked `key` for the seat in the last `ticks`, as far as I know.
bool agree_is_invited(const agree *a, uint32_t seat, const uint8_t key[KEY_BYTES], uint32_t ticks);
// Whether whoever has the seat at `block` was thrown out, long enough before it
// that everyone who votes on that block knows.
bool agree_is_out(const agree *a, uint32_t player, uint32_t block);
// Whether I can prove that a player cheated who hasn't been thrown out yet.
bool agree_has_proof(const agree *a, uint32_t player);
// Puts who votes on `block` in `voters`. False if that isn't settled yet.
bool agree_voters_of(agree *a, uint32_t block, uint8_t *voters);
void agree_caught(agree *a, const statement *a_said, const uint8_t a_signature[SIGNATURE_BYTES],
                  const statement *b_said, const uint8_t b_signature[SIGNATURE_BYTES]);
bool agree_proof_holds(agree *a, const proof *p);
// Signed moves, from whoever: checks them, and keeps what is new. False if
// they aren't right.
bool agree_hear_moves(agree *a, const signed_moves *m, uint32_t arrived);
// The two halves of that. Whether moves are right is the same for everyone: it
// doesn't depend on what is here already.
bool agree_moves_are_right(agree *a, const signed_moves *m);
void agree_take_moves(agree *a, const signed_moves *m, uint32_t arrived);
// The seat has a new key from `block` on: moves by the old one don't count there.
void agree_forget_moves(agree *a, uint32_t player, uint32_t block);
known_moves *agree_moves_at(agree *a, uint32_t player, uint32_t block); // NULL if there are none
static inline uint32_t quorum(uint32_t voters) {
    return 2 * voters / 3 + 1;
}
static inline uint32_t bits_in(uint32_t mask) {
    return (uint32_t)__builtin_popcount(mask);
}

// --- vote.c
void agree_vote_begin_due(agree *a); // starts what is due, and minds the clocks
void agree_hear_proposal(agree *a, const proposal *p, uint32_t arrived);
void agree_hear_vote(agree *a, const vote *v);
void agree_hear_settled(agree *a, const settled *s);
// The signature with which `v` was given to `id`, or NULL if it wasn't.
const uint8_t *agree_vote_for(const known_vote *v, const uint8_t id[ID_BYTES]);
// Whether the votes that a proposal rests on are here, if it needs any.
bool agree_is_vouched(agree *a, const voting *v, const known_proposal *p);
void agree_vote_signed(agree *a, const request *r, const uint8_t signature[SIGNATURE_BYTES]);
voting *agree_voting_on(agree *a, uint32_t block); // NULL if there is none
uint32_t agree_timekeeper(agree *a, uint32_t block, uint32_t round);

// --- play.c
void agree_play_init(agree *a);
void agree_play_due(agree *a); // rewinds if needed, and runs the game towards `tick`
void agree_play_check(agree *a, uint32_t from, uint32_t to); // were these ticks played right?
void agree_play_dirty(agree *a, uint32_t tick);
void agree_compare_states(agree *a);
void agree_hear_state(agree *a, const signed_state *s);
void agree_state_signed(agree *a, const statement *s, const uint8_t signature[SIGNATURE_BYTES]);

// --- talk.c
void agree_talk(agree *a);
void agree_hear_report(agree *a, uint32_t from, const report *r);
void agree_show_moves(agree *a, uint32_t player, uint32_t block); // to everyone who lacks them, now

#endif // AGREE_INTERNAL_H
