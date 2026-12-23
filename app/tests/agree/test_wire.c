// The messages as bytes (src/agree/wire.h): what is written can be read, and
// nothing a stranger sends does any harm.

#include "agree/wire.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "runtime/check.h"

static uint32_t luck = 1;

static uint32_t any(uint32_t below) {
    luck = luck * 1664525u + 1013904223u;
    return (luck >> 8) % below;
}

static void any_bytes(uint8_t *out, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i)
        out[i] = (uint8_t)any(256);
}

static moves any_moves(void) {
    moves m = {.mask = (uint8_t)any(BLOCK_FULL + 1)};
    for (int i = 0; i < BLOCK_TICKS; ++i)
        if ((m.mask >> i & 1) != 0)
            m.inputs[i] = (agree_input){.bytes = {(uint8_t)any(3), 0, (uint8_t)any(256), 7}};
    return m;
}

static value any_value(void) {
    value v = {.out = NOBODY, .seat = NOBODY};
    for (int p = 0; p < PLAYERS; ++p)
        v.moves[p] = any_moves();
    if (any(2) != 0)
        v.out = (uint8_t)any(PLAYERS);
    if (any(2) != 0) {
        v.seat = (uint8_t)any(PLAYERS);
        any_bytes(v.key, KEY_BYTES);
    }
    return v;
}

static proof any_proof(void) {
    proof p = {0};
    for (int i = 0; i < 2; ++i) {
        p.said[i] = (statement){.kind = STATEMENT_VOTE,
                                .who = (uint8_t)any(PLAYERS),
                                .phase = (uint8_t)any(2),
                                .round = (uint8_t)any(ROUNDS_MAX),
                                .block = any(1u << 23)};
        any_bytes(p.said[i].body, BODY_BYTES);
        any_bytes(p.signatures[i], SIGNATURE_BYTES);
    }
    return p;
}

static ballot_report any_ballot(void) {
    return (ballot_report){.round = (uint8_t)any(ROUNDS_MAX),
                           .tag = any(1u << 23),
                           .yes = {(uint8_t)any(16), (uint8_t)any(16)},
                           .no = {(uint8_t)any(16), (uint8_t)any(16)}};
}

static uint8_t buffer[MESSAGE_BYTES_MAX];

// Writes `m` with `put` and reads it with `get`: the same has to come out, and
// nothing may be left over. Cut short anywhere, it has to be refused.
#define ROUND_TRIP(type, put, get, kind_, m)                                                       \
    do {                                                                                           \
        writer w_ = {.start = buffer, .at = buffer, .end = buffer + sizeof buffer};                \
        put(&w_, &(m));                                                                            \
        CHECK(!w_.full);                                                                           \
        reader r_ = {.at = buffer, .end = w_.at};                                                  \
        CHECK(agree_get_kind(&r_) == (kind_));                                                     \
        static type out_;                                                                          \
        memset(&out_, 0, sizeof out_);                                                             \
        CHECK(get(&r_, &out_));                                                                    \
        CHECK(r_.at == w_.at);                                                                     \
        writer again_ = {.start = second, .at = second, .end = second + sizeof second};            \
        put(&again_, &out_);                                                                       \
        CHECK(again_.at - second == w_.at - buffer &&                                              \
              memcmp(second, buffer, (size_t)(w_.at - buffer)) == 0);                              \
        for (const uint8_t *end_ = buffer + 1; end_ < w_.at; ++end_) {                             \
            reader cut_ = {.at = buffer + 1, .end = end_};                                         \
            CHECK(!get(&cut_, &out_));                                                             \
        }                                                                                          \
    } while (0)

static void test_round_trips(void) {
    static uint8_t second[MESSAGE_BYTES_MAX];
    for (int i = 0; i < 300; ++i) {
        static report r;
        r = (report){.count = any(1u << 20),
                     .tick = any(1u << 20),
                     .has_lead = any(2) != 0,
                     .next = any(3600),
                     .deaf = (uint8_t)any(16),
                     .block_count = (uint8_t)any(REPORT_BLOCKS_MAX + 1),
                     .has_audit = any(2) != 0};
        if (r.has_lead)
            r.lead = (int32_t)any(5000) - 2500;
        for (int k = 0; k < r.block_count; ++k) {
            block_report *b = &r.blocks[k];
            b->settled = any(3) == 0;
            b->voting = any(2) != 0;
            for (int p = 0; p < PLAYERS; ++p)
                b->counts[p] = (uint8_t)any(BLOCK_TICKS + 1);
            b->ballot = any_ballot();
        }
        r.audit_block = any(3600);
        r.audit = any_ballot();
        ROUND_TRIP(report, agree_put_report, agree_get_report, MESSAGE_REPORT, r);

        signed_moves m = {.block = any(3600), .who = (uint8_t)any(PLAYERS), .moves = any_moves()};
        if (m.moves.mask == 0)
            m.moves.mask = 1;
        any_bytes(m.signature, SIGNATURE_BYTES);
        ROUND_TRIP(signed_moves, agree_put_moves, agree_get_moves, MESSAGE_MOVES, m);

        proposal p = {.block = any(3600), .round = (uint8_t)any(ROUNDS_MAX), .value = any_value()};
        p.valid_round = (uint8_t)any(p.round + 1u);
        p.proof = any_proof();
        any_bytes(p.signature, SIGNATURE_BYTES);
        any_bytes(p.move_signatures[0], sizeof p.move_signatures);
        any_bytes(p.seat_signature, SIGNATURE_BYTES);
        ROUND_TRIP(proposal, agree_put_proposal, agree_get_proposal, MESSAGE_PROPOSAL, p);

        vote v = {.block = any(3600),
                  .round = (uint8_t)any(ROUNDS_MAX),
                  .phase = (uint8_t)any(2),
                  .who = (uint8_t)any(PLAYERS)};
        if (any(3) != 0)
            any_bytes(v.id, ID_BYTES);
        any_bytes(v.signature, SIGNATURE_BYTES);
        ROUND_TRIP(vote, agree_put_vote, agree_get_vote, MESSAGE_VOTE, v);

        settled s = {.block = any(3600),
                     .round = (uint8_t)any(ROUNDS_MAX),
                     .value = any_value(),
                     .voters = (uint8_t)any(16)};
        any_bytes(s.signatures[0], sizeof s.signatures);
        ROUND_TRIP(settled, agree_put_settled, agree_get_settled, MESSAGE_SETTLED, s);

        proof q = any_proof();
        ROUND_TRIP(proof, agree_put_proof, agree_get_proof, MESSAGE_PROOF, q);

        signed_state state = {.checkpoint = any(700),
                              .who = (uint8_t)any(PLAYERS),
                              .attempt = (uint8_t)any(256),
                              .hash = (uint64_t)any(1u << 23) << 40 | any(1u << 23)};
        any_bytes(state.signature, SIGNATURE_BYTES);
        ROUND_TRIP(signed_state, agree_put_state, agree_get_state, MESSAGE_STATE, state);

        seat_request seat = {.seat = (uint8_t)any(PLAYERS)};
        any_bytes(seat.key, KEY_BYTES);
        any_bytes(seat.signature, SIGNATURE_BYTES);
        ROUND_TRIP(seat_request, agree_put_seat, agree_get_seat, MESSAGE_SEAT, seat);
    }
}

// The largest proposal there can be fits in one packet.
static void test_largest(void) {
    proposal p = {.block = UINT32_MAX, .round = ROUNDS_MAX - 1};
    p.value = (value){.out = 3, .seat = 2};
    for (int who = 0; who < PLAYERS; ++who) {
        p.value.moves[who].mask = BLOCK_FULL;
        any_bytes(p.value.moves[who].inputs[0].bytes, sizeof p.value.moves[who].inputs);
        for (int k = 0; k < BLOCK_TICKS; ++k)
            for (int i = 0; i < AGREE_INPUT_BYTES; ++i)
                p.value.moves[who].inputs[k].bytes[i] = (uint8_t)(k * 40 + i + 1);
    }
    writer w = {.start = buffer, .at = buffer, .end = buffer + sizeof buffer};
    agree_put_proposal(&w, &p);
    CHECK(!w.full);
}

// Pure noise. The sanitizers watch for reads past the end.
static void test_noise(void) {
    static union {
        report report;
        signed_moves moves;
        proposal proposal;
        vote vote;
        settled settled;
        proof proof;
        signed_state state;
        seat_request seat;
    } m;
    for (int i = 0; i < 200000; ++i) {
        const uint32_t length = 1 + any(i % 4 == 0 ? 900 : 60);
        uint8_t *bytes = malloc(length); // so that one byte too far is noticed
        if (bytes == nullptr)
            abort();
        any_bytes(bytes, length);
        reader r = {.at = bytes, .end = bytes + length};
        switch (i % 8) {
        case 0:
            agree_get_report(&r, &m.report);
            break;
        case 1:
            agree_get_moves(&r, &m.moves);
            break;
        case 2:
            agree_get_proposal(&r, &m.proposal);
            break;
        case 3:
            agree_get_vote(&r, &m.vote);
            break;
        case 4:
            agree_get_settled(&r, &m.settled);
            break;
        case 5:
            agree_get_proof(&r, &m.proof);
            break;
        case 6:
            agree_get_state(&r, &m.state);
            break;
        default:
            agree_get_seat(&r, &m.seat);
            break;
        }
        CHECK(r.at <= r.end);
        free(bytes);
    }
}

// A signature for one thing is never good for another.
static void test_statements(void) {
    static const uint8_t one[AGREE_MATCH_BYTES] = {1};
    static const uint8_t two[AGREE_MATCH_BYTES] = {2};
    uint8_t x[SIGNED_BYTES];
    uint8_t y[SIGNED_BYTES];
    vote v = {.block = 5, .round = 1, .phase = 0, .who = 2, .id = {9}};
    const statement s = agree_vote_statement(&v);
    agree_statement_to_sign(&s, one, x);
    CHECK(memcmp(x, "agree/1", 8) == 0);
    agree_statement_to_sign(&s, two, y);
    CHECK(memcmp(x, y, sizeof x) != 0);
    v.phase = 1;
    const statement second = agree_vote_statement(&v);
    agree_statement_to_sign(&second, one, y);
    CHECK(memcmp(x, y, sizeof x) != 0);

    CHECK(!agree_statements_conflict(&s, &second)); // two different votes
    v.id[0] = 8;
    const statement other = agree_vote_statement(&v);
    CHECK(agree_statements_conflict(&second, &other));
    CHECK(!agree_statements_conflict(&other, &other));

    // More moves in the same block add to the earlier ones. Other moves don't.
    moves few = {.mask = 3, .inputs = {{{1}}, {{2}}}};
    moves more = {.mask = 7, .inputs = {{{1}}, {{2}}, {{3}}}};
    const statement a = agree_moves_statement(4, 1, &few);
    const statement b = agree_moves_statement(4, 1, &more);
    CHECK(!agree_statements_conflict(&a, &b) && !agree_statements_conflict(&b, &a));
    more.inputs[1].bytes[0] = 5;
    const statement c = agree_moves_statement(4, 1, &more);
    CHECK(agree_statements_conflict(&a, &c) && agree_statements_conflict(&c, &a));
}

int main(void) {
    test_round_trips();
    test_largest();
    test_noise();
    test_statements();
    return check_report();
}
