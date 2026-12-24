// world.h — four players and everything between them: a network that delays,
// loses and repeats packets, clocks that differ, browsers that stop, and a
// judge who sees it all. Time passes in steps of one tick, and the same seed
// always gives the same match.

#ifndef TESTS_WORLD_H
#define TESTS_WORLD_H

#include <stdint.h>

#include "agree/agree.h"
#include "agree/arena.h"
#include "agree/internal.h"

enum {
    WORLD_TICKS_MAX = 20000,
    WORLD_TIMES = 256, // the longest a packet can travel, in ticks
    QUEUE_FULL = 4096, // more bytes than this waiting, and the page drops what comes (dom/links.js)
    TRAIL_TICKS = 1024,
    ANSWERS_MAX = 8192,
};

// What a player does wrong on purpose (mischief.c).
typedef struct mischief {
    bool speed;         // fast, and never damaged, on its own screen
    bool maths;         // rounds differently
    bool illegal;       // presses what doesn't exist
    bool forge;         // sends moves in the others' names
    bool replay;        // sends old packets again
    bool two_moves;     // tells players different moves
    bool two_blocks;    // proposes different lists to different players
    bool silent;        // neither proposes nor votes
    bool liar;          // votes yes to some and no to others
    bool false_state;   // says its game looks different
    bool false_history; // tells newcomers something else happened
    bool flood;         // junk, lots of it
    bool censor;        // leaves out the first player's moves as timekeeper
    bool gang;          // and votes against every list that has them
    bool garble;        // sends every packet again, damaged
    bool early;         // proposes its blocks before they are played
    bool crafted;       // one list, one time, made to divide the others (see mischief.c)
    bool two_proofs;    // another one, that comes with different proofs
    bool refuse_once;   // "no" in one second vote, on the second list that gives a seat away
    bool ahead;         // signs moves for blocks far ahead
    bool parting;       // plays nothing, and signs two stories far ahead once its seat is open
    bool friend;        // proposes a second key of its own for seat 1, which nobody invited
    bool far;           // claims to be at the end of time
    uint32_t wait;      // holds its moves back for this many ticks
    int32_t clock;      // claims to be this many ticks ahead
} mischief;

// A signature that was asked for.
typedef struct answer {
    uint32_t ticket;
    int64_t due;
    uint8_t signature[AGREE_SIGNATURE_BYTES];
} answer;

typedef struct key_pair {
    uint8_t open[AGREE_KEY_BYTES];
    uint8_t secret[64]; // only with real signatures
} key_pair;

typedef struct world world;

typedef struct player {
    world *w;
    uint32_t seat;
    agree *a;
    key_pair key;
    uint32_t signed_to; // what a page would have stored beside the key

    arena live;
    arena saves[AGREE_SAVES];
    arena_driver driver;
    // The state at the start of each tick, as it was last played.
    struct {
        uint32_t tick;
        uint64_t hash;
        arena_car cars[ARENA_CARS];
    } trail[TRAIL_TICKS];

    answer answers[ANSWERS_MAX];
    uint32_t answer_count;

    mischief evil;
    uint8_t (*tape)[AGREE_PACKET_BYTES]; // for `replay`
    uint32_t tape_lengths[200];
    uint32_t tape_count;
    uint32_t next_early; // for `early`
    struct {
        uint8_t id[ID_BYTES];
        uint8_t bytes[AGREE_PACKET_BYTES]; // the list, for the even seats
        uint32_t length, due;
        bool sent, voted, passed[ROUNDS_MAX];
    } crafted;
    uint32_t refused; // for `refuse_once`: that block, or 0
} player;

typedef struct packet {
    struct packet *next;
    uint32_t to, from;
    uint32_t connection; // the one it was sent over
    uint32_t length;
    uint8_t bytes[AGREE_PACKET_BYTES];
} packet;

// The connection from one player to another, at one moment.
typedef struct link {
    double delay_ms, jitter, loss, twice;
    bool cut;
    double rate; // how many bytes it carries in a tick; 0: as many as you like
} link;

// What waits for its turn on a line that is full.
typedef struct queue {
    packet *first, *last;
    uint32_t bytes;
    double credit; // bytes it could have carried and hasn't
} queue;

typedef struct match_test match_test;
struct match_test {
    const char *id;
    const char *name;
    uint32_t length;    // in ticks; 0 for the usual 15 seconds
    uint32_t skip[2];   // ticks that don't count against anyone
    uint32_t gap_ms;    // how much longer agreement may take
    uint8_t bad;        // a bit for each player who cheats
    uint8_t sick;       // and for each whose browser is broken
    uint8_t lost_lobby; // and for each who doesn't hear from the lobby
    bool stops;         // the match has to pause
    mischief evil;      // what the bad ones do
    double drift;       // how much faster the second player's clock runs
    void (*link)(const world *w, link *l, uint32_t from, uint32_t to);
    void (*each)(world *w);         // before every tick
    bool (*expect)(const world *w); // what else has to be true at the end
    const char *expectation;
};

typedef struct world_options {
    uint32_t seed;      // 0 for the usual one
    uint32_t off;       // WITHOUT_...: protections switched off
    uint32_t last_tick; // 0 for longer than the test
    int32_t sign_ticks; // how long a signature takes
    double sign_loss;   // how many never come
    bool sign_shuffled; // in any order
    bool real_signatures;
    bool sticks;            // analogue sticks: something changes in every tick
    const link *base;       // the usual connection, if not 60 ms
    void (*also)(world *w); // before every tick, too
} world_options;

struct world {
    const match_test *test;
    world_options options;
    uint32_t now;
    uint32_t random;
    link base;
    packet *arriving[WORLD_TIMES];
    packet **arriving_end[WORLD_TIMES];
    queue queues[PLAYERS][PLAYERS]; // from, to
    packet *box[PLAYERS];           // arrived while the browser was frozen
    packet **box_end[PLAYERS];
    player *players[PLAYERS];
    uint8_t line_up[PLAYERS][AGREE_KEY_BYTES];

    bool on[PLAYERS];
    uint32_t connection[PLAYERS]; // counts how often each had to connect
    double clock_ms[PLAYERS];
    double rate[PLAYERS];
    uint32_t frozen_until[PLAYERS];
    uint32_t bad_until[PLAYERS]; // when the seat went to somebody honest
    uint8_t bad, sick;
    uint32_t mark; // for the test to remember something

    // What the judge knows.
    struct {
        bool here;
        agree_input input;
    } truth[PLAYERS][WORLD_TICKS_MAX];
    struct {
        bool here;
        uint8_t id[ID_BYTES];
    } agreed[AGREE_BLOCKS_MAX];
    uint8_t voters[AGREE_BLOCKS_MAX]; // and 1 << 7, once somebody has worked them out
    uint32_t other_voters;            // how often somebody got to a different list
    uint32_t fewest_voters;
    uint32_t compared[PLAYERS]; // settled blocks of each that were compared
    uint32_t splits;
    uint32_t framed; // honest players that others threw out
    uint32_t extra_rounds;
    uint32_t last_next, last_moved; // when the match last got further
    uint32_t longest_wait;
    uint64_t sent[PLAYERS];
    uint32_t packets[PLAYERS];
    uint16_t *rewinds[PLAYERS];
    double *jumps[PLAYERS];
    uint32_t watched[PLAYERS];
    uint64_t played; // ticks of the game, replayed ones included
};

typedef struct verdicts {
    bool ok;
    bool safe;       // one history, the right state, nobody framed, and it goes on
    uint32_t failed; // how many checks
    // What was measured.
    double apart_ms, moves, rewind_ms, jump, worst_jump, wait_ms, upload_kbit, packets;
    double worst_rewind_ms, played_per_tick;
    char text[600];
} verdicts;

world *world_create(const match_test *test, const world_options *options);
void world_destroy(world *w);
void world_tick(world *w);
verdicts world_judge(world *w);
// All of it. Prints what went wrong, if `loud`.
verdicts world_run(const match_test *test, const world_options *options, bool loud);

double world_random(world *w); // 0 to 1
void world_leave(world *w, uint32_t seat);
void world_join(world *w, uint32_t seat, bool somebody_new);
// Somebody new asks for a seat, through whoever is there.
void world_ask(world *w, uint32_t seat, const key_pair *key);
// The lobby picks somebody for a seat, and tells everyone in the match.
void world_invite(world *w, uint32_t seat, const key_pair *key);
void world_join_as(world *w, uint32_t seat, const key_pair *key, uint32_t signed_to);
uint8_t world_honest(const world *w); // a bit for each who is there, fair and sound
void world_send(world *w, uint32_t from, uint32_t to, const uint8_t *bytes, uint32_t length);
void world_sign(const world *w, const key_pair *key, const statement *s,
                uint8_t signature[AGREE_SIGNATURE_BYTES]);
key_pair world_key(const world *w, uint32_t number);

// mischief.c: changes what is about to be signed, and what is about to be sent.
void mischief_before_signing(player *p, request *r);
void mischief_send(player *p, uint32_t to, const uint8_t *bytes, uint32_t length);
void mischief_every_tick(player *p);
bool mischief_changes_packets(const mischief *m);

#endif
