// wire.h — what players say to each other, as bytes.
//
// A packet is a row of messages, each starting with its kind. Everything here
// works on bytes from strangers: a reader never goes past the end, and a
// message that makes no sense is refused as a whole.

#ifndef AGREE_WIRE_H
#define AGREE_WIRE_H

#include <stdint.h>

#include "agree/agree.h"

enum {
    PLAYERS = AGREE_PLAYERS,
    BLOCK_TICKS = AGREE_BLOCK_TICKS,
    BLOCK_FULL = (1 << BLOCK_TICKS) - 1, // the mask of a block with every move in it
    KEY_BYTES = AGREE_KEY_BYTES,
    SIGNATURE_BYTES = AGREE_SIGNATURE_BYTES,
    ID_BYTES = 32,
    BODY_BYTES = 32,
    ROUNDS_MAX = 16, // rounds of voting on one block; then it stays stuck, and the match paused
    REPORT_BLOCKS_MAX = 32, // blocks one report can cover
};

constexpr uint8_t NOBODY = 0xff;

// --- Bytes in and out --------------------------------------------------------

typedef struct reader {
    const uint8_t *at;
    const uint8_t *end;
    bool bad; // read past the end, or found nonsense: everything read since is zero
} reader;

typedef struct writer {
    uint8_t *start;
    uint8_t *at;
    uint8_t *end;
    bool full; // didn't fit: what is there is not to be used
} writer;

// --- What gets signed --------------------------------------------------------

typedef enum statement_kind {
    STATEMENT_MOVES = 1, // "these are my moves in this block so far"
    STATEMENT_PROPOSAL,  // "as timekeeper I propose this for the block"
    STATEMENT_VOTE,      // "this is my vote"
    STATEMENT_STATE,     // "this is the hash of my game at this checkpoint"
    STATEMENT_SEAT,      // "I would like this empty seat"
} statement_kind;

// Everything a player ever signs has this one shape, so there is one way to
// turn it into bytes, and one way to show that somebody signed two things that
// can't both be true. Fields a kind doesn't use are zero.
typedef struct statement {
    uint8_t kind;
    uint8_t who;              // the seat of whoever signs
    uint8_t phase;            // votes: 0 first, 1 second
    uint8_t round;            // proposals and votes; states: how often it was repaired
    uint8_t valid_round;      // proposals: 1 + the round that already voted for this; 0 if none did
    uint8_t mask;             // moves: which ticks of the block
    uint32_t block;           // (states: the checkpoint)
    uint8_t body[BODY_BYTES]; // moves, or an id (all zero: "no"), or a hash
} statement;

static_assert(BLOCK_TICKS * AGREE_INPUT_BYTES <= BODY_BYTES && ID_BYTES <= BODY_BYTES);

enum {
    STATEMENT_BYTES = 10 + BODY_BYTES,
    SIGNED_BYTES = 8 + AGREE_MATCH_BYTES + STATEMENT_BYTES,
};

// The bytes to sign: what they are for as text, the match, the statement. The
// text keeps them apart from anything else the same key signs, such as what the
// lobby asks for: a signature for one can't be used as the other.
void agree_statement_to_sign(const statement *s, const uint8_t match[AGREE_MATCH_BYTES],
                             uint8_t out[SIGNED_BYTES]);

// Whether one honest player can't have said both.
bool agree_statements_conflict(const statement *a, const statement *b);

// --- Messages ----------------------------------------------------------------

typedef enum message_kind {
    MESSAGE_REPORT = 1,
    MESSAGE_MOVES,
    MESSAGE_PROPOSAL,
    MESSAGE_VOTE,
    MESSAGE_SETTLED,
    MESSAGE_PROOF,
    MESSAGE_STATE,
    MESSAGE_SEAT,
} message_kind;

// One player's moves in one block, so far. Later ones contain the earlier ones.
typedef struct moves {
    uint8_t mask;                    // bit k: there is a move for tick k of the block
    agree_input inputs[BLOCK_TICKS]; // zero where there is none
} moves;

// Two statements that conflict, both signed by the same player.
typedef struct proof {
    statement said[2];
    uint8_t signatures[2][SIGNATURE_BYTES];
} proof;

// What a block settles.
typedef struct value {
    moves moves[PLAYERS];
    uint8_t out;            // who is thrown out for cheating, or NOBODY
    uint8_t seat;           // which seat gets a new player, or NOBODY
    uint8_t key[KEY_BYTES]; // and that player's key
} value;

typedef struct proposal {
    uint32_t block;
    uint8_t round;
    uint8_t valid_round; // as in the statement
    value value;
    uint8_t signature[SIGNATURE_BYTES];
    // What shows that the value is true.
    uint8_t move_signatures[PLAYERS][SIGNATURE_BYTES];
    proof proof;                             // if somebody is out
    uint8_t seat_signature[SIGNATURE_BYTES]; // if a seat changes hands
} proposal;

typedef struct vote {
    uint32_t block;
    uint8_t round;
    uint8_t phase;
    uint8_t who;
    uint8_t id[ID_BYTES]; // all zero: "no"
    uint8_t signature[SIGNATURE_BYTES];
} vote;

// A settled block with the second votes that settled it.
typedef struct settled {
    uint32_t block;
    uint8_t round;
    value value;
    uint8_t voters; // a bit for each signature
    uint8_t signatures[PLAYERS][SIGNATURE_BYTES];
} settled;

typedef struct signed_moves {
    uint32_t block;
    uint8_t who;
    moves moves;
    uint8_t signature[SIGNATURE_BYTES];
} signed_moves;

typedef struct signed_state {
    uint32_t checkpoint;
    uint8_t who;
    uint8_t attempt; // goes up when the game was repaired, so a new hash replaces an old one
    uint64_t hash;
    uint8_t signature[SIGNATURE_BYTES];
} signed_state;

typedef struct seat_request {
    uint8_t seat;
    uint8_t key[KEY_BYTES];
    uint8_t signature[SIGNATURE_BYTES];
} seat_request;

// How the voting on a block looks to whoever reports it.
typedef struct ballot_report {
    uint8_t round;
    uint32_t tag; // the start of the proposal's id; 0 for none
    // For the first and second vote, a bit for each player. A vote for
    // something other than that proposal has its bit in both.
    uint8_t yes[2];
    uint8_t no[2];
} ballot_report;

typedef struct block_report {
    bool settled;            // nothing needed any more
    bool voting;             // `ballot` is filled in
    uint8_t counts[PLAYERS]; // how many moves of each player are here
    ballot_report ballot;
} block_report;

// Where the sender stands. It starts every packet, isn't signed, and tells the
// others what to send: they send nothing that a report shows is there already.
typedef struct report {
    uint32_t count; // goes up with every report, so old packets show
    uint32_t tick;
    bool has_lead;
    int32_t lead;  // how far the sender sees itself ahead of you, in 1/16 tick
    uint32_t next; // the first block that isn't settled
    uint8_t deaf;  // a bit for each player the sender gets nothing from
    uint8_t block_count;
    block_report blocks[REPORT_BLOCKS_MAX]; // from `next` on
    // One block that was settled lately, to compare the votes everybody got.
    bool has_audit;
    uint32_t audit_block;
    ballot_report audit;
} report;

// Each `put` writes one whole message, its kind first. Each `get` reads what
// follows the kind, and returns false if it makes no sense.
void agree_put_report(writer *w, const report *m);
void agree_put_moves(writer *w, const signed_moves *m);
void agree_put_proposal(writer *w, const proposal *m);
void agree_put_vote(writer *w, const vote *m);
void agree_put_settled(writer *w, const settled *m);
void agree_put_proof(writer *w, const proof *m);
void agree_put_state(writer *w, const signed_state *m);
void agree_put_seat(writer *w, const seat_request *m);

uint8_t agree_get_kind(reader *r);
bool agree_get_report(reader *r, report *m);
bool agree_get_moves(reader *r, signed_moves *m);
bool agree_get_proposal(reader *r, proposal *m);
bool agree_get_vote(reader *r, vote *m);
bool agree_get_settled(reader *r, settled *m);
bool agree_get_proof(reader *r, proof *m);
bool agree_get_state(reader *r, signed_state *m);
bool agree_get_seat(reader *r, seat_request *m);

// The largest message, a proposal with everything in it, has to fit in a packet.
enum { MESSAGE_BYTES_MAX = 900 };
static_assert(MESSAGE_BYTES_MAX <= AGREE_PACKET_BYTES);

// --- Statements behind the messages ------------------------------------------

// A value's name: what the votes are about. Never all zero.
void agree_value_id(const value *v, const uint8_t match[AGREE_MATCH_BYTES], uint32_t block,
                    uint8_t id[ID_BYTES]);

statement agree_moves_statement(uint32_t block, uint8_t who, const moves *m);
statement agree_proposal_statement(uint32_t block, uint8_t round, uint8_t valid_round, uint8_t who,
                                   const uint8_t id[ID_BYTES]);
statement agree_vote_statement(const vote *v);
statement agree_state_statement(uint32_t checkpoint, uint8_t who, uint8_t attempt, uint64_t hash);
statement agree_seat_statement(uint8_t seat);

// Whether everything in `part` is also in `whole`.
bool agree_moves_contain(const moves *whole, const moves *part);
uint8_t agree_moves_count(const moves *m);
bool agree_id_is_no(const uint8_t id[ID_BYTES]);
bool agree_same_id(const uint8_t a[ID_BYTES], const uint8_t b[ID_BYTES]);
uint32_t agree_id_tag(const uint8_t id[ID_BYTES]);

#endif // AGREE_WIRE_H
