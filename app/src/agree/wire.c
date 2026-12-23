// wire.c — see wire.h.

#include "agree/wire.h"

#include <stdint.h>
#include <string.h>

#include "monocypher.h"

// --- Bytes -------------------------------------------------------------------

static void put_bytes(writer *w, const void *bytes, uint32_t length) {
    if (w->full || (size_t)(w->end - w->at) < length) {
        w->full = true;
        return;
    }
    memcpy(w->at, bytes, length);
    w->at += length;
}

static void put_u8(writer *w, uint8_t x) {
    put_bytes(w, &x, 1);
}

static void put_u16(writer *w, uint16_t x) {
    const uint8_t bytes[2] = {(uint8_t)x, (uint8_t)(x >> 8)};
    put_bytes(w, bytes, 2);
}

static void put_u32(writer *w, uint32_t x) {
    put_u16(w, (uint16_t)x);
    put_u16(w, (uint16_t)(x >> 16));
}

static void put_u64(writer *w, uint64_t x) {
    uint8_t bytes[8];
    for (int i = 0; i < 8; ++i)
        bytes[i] = (uint8_t)(x >> (8 * i));
    put_bytes(w, bytes, 8);
}

// Seven bits a byte, the lowest first: small numbers are short.
static void put_number(writer *w, uint32_t x) {
    while (x > 127) {
        put_u8(w, (uint8_t)(x | 128));
        x >>= 7;
    }
    put_u8(w, (uint8_t)x);
}

static void get_bytes(reader *r, void *bytes, uint32_t length) {
    if (r->bad || (size_t)(r->end - r->at) < length) {
        r->bad = true;
        memset(bytes, 0, length);
        return;
    }
    memcpy(bytes, r->at, length);
    r->at += length;
}

static uint8_t get_u8(reader *r) {
    uint8_t x;
    get_bytes(r, &x, 1);
    return x;
}

static uint16_t get_u16(reader *r) {
    uint8_t bytes[2];
    get_bytes(r, bytes, 2);
    return (uint16_t)(bytes[0] | bytes[1] << 8);
}

static uint32_t get_u32(reader *r) {
    const uint32_t low = get_u16(r);
    return low | (uint32_t)get_u16(r) << 16;
}

static uint64_t get_u64(reader *r) {
    uint8_t bytes[8];
    get_bytes(r, bytes, 8);
    uint64_t x = 0;
    for (int i = 0; i < 8; ++i)
        x |= (uint64_t)bytes[i] << (8 * i);
    return x;
}

static uint32_t get_number(reader *r) {
    uint32_t x = 0;
    for (int shift = 0; shift < 35; shift += 7) {
        const uint8_t byte = get_u8(r);
        if (shift == 28 && byte > 15)
            break; // more than 32 bits
        x |= (uint32_t)(byte & 127) << shift;
        if (byte < 128)
            return x;
    }
    r->bad = true;
    return 0;
}

// A number that has to be below `limit`.
static uint8_t get_below(reader *r, uint8_t limit) {
    const uint8_t x = get_u8(r);
    if (x < limit)
        return x;
    r->bad = true;
    return 0;
}

// --- Statements --------------------------------------------------------------

static void put_statement(writer *w, const statement *s) {
    const uint8_t head[10] = {
        s->kind,
        s->who,
        s->phase,
        s->round,
        s->valid_round,
        s->mask,
        (uint8_t)s->block,
        (uint8_t)(s->block >> 8),
        (uint8_t)(s->block >> 16),
        (uint8_t)(s->block >> 24),
    };
    put_bytes(w, head, sizeof head);
    put_bytes(w, s->body, sizeof s->body);
}

static void get_statement(reader *r, statement *s) {
    uint8_t head[10];
    get_bytes(r, head, sizeof head);
    *s = (statement){
        .kind = head[0],
        .who = head[1],
        .phase = head[2],
        .round = head[3],
        .valid_round = head[4],
        .mask = head[5],
        .block = (uint32_t)head[6] | (uint32_t)head[7] << 8 | (uint32_t)head[8] << 16 |
                 (uint32_t)head[9] << 24,
    };
    get_bytes(r, s->body, sizeof s->body);
}

void agree_statement_to_sign(const statement *s, const uint8_t match[AGREE_MATCH_BYTES],
                             uint8_t out[SIGNED_BYTES]) {
    writer w = {.start = out, .at = out, .end = out + SIGNED_BYTES};
    put_bytes(&w, "agree/1", 8);
    put_bytes(&w, match, AGREE_MATCH_BYTES);
    put_statement(&w, s);
}

static moves statement_moves(const statement *s) {
    moves m = {.mask = s->mask};
    memcpy(m.inputs, s->body, sizeof m.inputs);
    return m;
}

bool agree_statements_conflict(const statement *a, const statement *b) {
    if (a->kind != b->kind || a->who != b->who || a->block != b->block || a->phase != b->phase ||
        a->round != b->round)
        return false;
    if (a->kind == STATEMENT_MOVES) {
        const moves x = statement_moves(a);
        const moves y = statement_moves(b);
        return !agree_moves_contain(&x, &y) && !agree_moves_contain(&y, &x);
    }
    if (a->kind != STATEMENT_PROPOSAL && a->kind != STATEMENT_VOTE)
        return false;
    return a->valid_round != b->valid_round || memcmp(a->body, b->body, sizeof a->body) != 0;
}

statement agree_moves_statement(uint32_t block, uint8_t who, const moves *m) {
    statement s = {.kind = STATEMENT_MOVES, .who = who, .mask = m->mask, .block = block};
    memcpy(s.body, m->inputs, sizeof m->inputs);
    return s;
}

statement agree_proposal_statement(uint32_t block, uint8_t round, uint8_t valid_round, uint8_t who,
                                   const uint8_t id[ID_BYTES]) {
    statement s = {.kind = STATEMENT_PROPOSAL,
                   .who = who,
                   .round = round,
                   .valid_round = valid_round,
                   .block = block};
    memcpy(s.body, id, ID_BYTES);
    return s;
}

statement agree_vote_statement(const vote *v) {
    statement s = {.kind = STATEMENT_VOTE,
                   .who = v->who,
                   .phase = v->phase,
                   .round = v->round,
                   .block = v->block};
    memcpy(s.body, v->id, ID_BYTES);
    return s;
}

statement agree_state_statement(uint32_t checkpoint, uint8_t who, uint8_t attempt, uint64_t hash) {
    statement s = {.kind = STATEMENT_STATE, .who = who, .round = attempt, .block = checkpoint};
    for (int i = 0; i < 8; ++i)
        s.body[i] = (uint8_t)(hash >> (8 * i));
    return s;
}

statement agree_seat_statement(uint8_t seat) {
    return (statement){.kind = STATEMENT_SEAT, .who = seat};
}

// --- Moves and values --------------------------------------------------------

bool agree_moves_contain(const moves *whole, const moves *part) {
    if ((part->mask & ~whole->mask) != 0)
        return false;
    for (int k = 0; k < BLOCK_TICKS; ++k)
        if ((part->mask >> k & 1) != 0 &&
            memcmp(&whole->inputs[k], &part->inputs[k], sizeof(agree_input)) != 0)
            return false;
    return true;
}

uint8_t agree_moves_count(const moves *m) {
    return (uint8_t)__builtin_popcount(m->mask);
}

bool agree_id_is_no(const uint8_t id[ID_BYTES]) {
    static const uint8_t no[ID_BYTES] = {0};
    return memcmp(id, no, ID_BYTES) == 0;
}

bool agree_same_id(const uint8_t a[ID_BYTES], const uint8_t b[ID_BYTES]) {
    return memcmp(a, b, ID_BYTES) == 0;
}

uint32_t agree_id_tag(const uint8_t id[ID_BYTES]) {
    const uint32_t tag =
        (uint32_t)id[0] | (uint32_t)id[1] << 8 | (uint32_t)id[2] << 16 | (uint32_t)id[3] << 24;
    return tag != 0 ? tag : 1;
}

void agree_value_id(const value *v, const uint8_t match[AGREE_MATCH_BYTES], uint32_t block,
                    uint8_t id[ID_BYTES]) {
    crypto_blake2b_ctx hash;
    crypto_blake2b_init(&hash, ID_BYTES);
    crypto_blake2b_update(&hash, match, AGREE_MATCH_BYTES);
    const uint8_t number[4] = {(uint8_t)block, (uint8_t)(block >> 8), (uint8_t)(block >> 16),
                               (uint8_t)(block >> 24)};
    crypto_blake2b_update(&hash, number, sizeof number);
    for (int p = 0; p < PLAYERS; ++p) {
        crypto_blake2b_update(&hash, &v->moves[p].mask, 1);
        crypto_blake2b_update(&hash, v->moves[p].inputs[0].bytes, sizeof v->moves[p].inputs);
    }
    crypto_blake2b_update(&hash, &v->out, 1);
    crypto_blake2b_update(&hash, &v->seat, 1);
    crypto_blake2b_update(&hash, v->key, KEY_BYTES);
    crypto_blake2b_final(&hash, id);
    if (agree_id_is_no(id))
        id[0] = 1; // all zero means "no"
}

// The moves of one block hardly differ from tick to tick. So: the mask, then
// for each move four bits that say which of its bytes changed since the one
// before (the first compares with zero), then the changed bytes.
static void put_move_list(writer *w, const moves *m) {
    put_u8(w, m->mask);
    uint8_t changed[BLOCK_TICKS * AGREE_INPUT_BYTES];
    uint8_t flags[(BLOCK_TICKS + 1) / 2] = {0};
    uint32_t count = 0;
    uint32_t bytes = 0;
    agree_input last = {0};
    for (int k = 0; k < BLOCK_TICKS; ++k) {
        if ((m->mask >> k & 1) == 0)
            continue;
        for (uint32_t i = 0; i < AGREE_INPUT_BYTES; ++i) {
            if (m->inputs[k].bytes[i] == last.bytes[i])
                continue;
            flags[count / 2] |= (uint8_t)(1u << (i + 4 * (count % 2)));
            changed[bytes++] = m->inputs[k].bytes[i];
        }
        last = m->inputs[k];
        count++;
    }
    put_bytes(w, flags, (count + 1) / 2);
    put_bytes(w, changed, bytes);
}

static void get_move_list(reader *r, moves *m) {
    *m = (moves){.mask = get_below(r, BLOCK_FULL + 1)};
    uint8_t flags[(BLOCK_TICKS + 1) / 2] = {0};
    get_bytes(r, flags, (uint32_t)(agree_moves_count(m) + 1) / 2);
    uint32_t count = 0;
    agree_input last = {0};
    for (int k = 0; k < BLOCK_TICKS; ++k) {
        if ((m->mask >> k & 1) == 0)
            continue;
        for (uint32_t i = 0; i < AGREE_INPUT_BYTES; ++i)
            if ((flags[count / 2] >> (i + 4 * (count % 2)) & 1) != 0)
                last.bytes[i] = get_u8(r);
        m->inputs[k] = last;
        count++;
    }
}

static void put_value(writer *w, const value *v) {
    for (int p = 0; p < PLAYERS; ++p)
        put_move_list(w, &v->moves[p]);
    // Who is out in the low half, whose seat changes in the high one; 15 is nobody.
    put_u8(w, (uint8_t)((v->out & 15) | (v->seat & 15) << 4));
    if (v->seat != NOBODY)
        put_bytes(w, v->key, KEY_BYTES);
}

static void get_value(reader *r, value *v) {
    *v = (value){.out = NOBODY, .seat = NOBODY};
    for (int p = 0; p < PLAYERS; ++p)
        get_move_list(r, &v->moves[p]);
    const uint8_t changes = get_u8(r);
    if ((changes & 15) != 15)
        v->out = changes & 15;
    if (changes >> 4 != 15)
        v->seat = changes >> 4;
    if ((v->out != NOBODY && v->out >= PLAYERS) || (v->seat != NOBODY && v->seat >= PLAYERS)) {
        r->bad = true;
        return;
    }
    if (v->seat != NOBODY)
        get_bytes(r, v->key, KEY_BYTES);
}

// --- Messages ----------------------------------------------------------------

uint8_t agree_get_kind(reader *r) {
    return get_u8(r);
}

static void put_ballot(writer *w, const ballot_report *b) {
    put_u8(w, b->round);
    put_u32(w, b->tag);
    for (int phase = 0; phase < 2; ++phase)
        put_u8(w, (uint8_t)((b->yes[phase] & 15) | (b->no[phase] & 15) << 4));
}

static void get_ballot(reader *r, ballot_report *b) {
    *b = (ballot_report){.round = get_below(r, ROUNDS_MAX)};
    b->tag = get_u32(r);
    for (int phase = 0; phase < 2; ++phase) {
        const uint8_t both = get_u8(r);
        b->yes[phase] = both & 15;
        b->no[phase] = both >> 4;
    }
}

enum { REPORT_HAS_LEAD = 1, REPORT_HAS_AUDIT = 2 };
enum { BLOCK_VOTING = 1 << 12, BLOCK_SETTLED = 1 << 13 };

void agree_put_report(writer *w, const report *m) {
    put_u8(w, MESSAGE_REPORT);
    put_u8(w, (uint8_t)((m->has_lead ? REPORT_HAS_LEAD : 0) |
                        (m->has_audit ? REPORT_HAS_AUDIT : 0) | (m->deaf & 15) << 4));
    put_number(w, m->count);
    put_number(w, m->tick);
    if (m->has_lead) // the sign goes into the lowest bit
        put_number(w, (uint32_t)m->lead << 1 ^ (m->lead < 0 ? UINT32_MAX : 0));
    put_number(w, m->next);
    put_u8(w, m->block_count);
    for (int i = 0; i < m->block_count; ++i) {
        const block_report *b = &m->blocks[i];
        uint32_t bits = b->settled ? BLOCK_SETTLED : b->voting ? BLOCK_VOTING : 0;
        for (int p = 0; p < PLAYERS; ++p)
            bits |= (uint32_t)(b->counts[p] & 7) << (3 * p);
        put_u16(w, (uint16_t)bits);
        if (b->voting && !b->settled)
            put_ballot(w, &b->ballot);
    }
    if (m->has_audit) {
        put_number(w, m->audit_block);
        put_ballot(w, &m->audit);
    }
}

bool agree_get_report(reader *r, report *m) {
    *m = (report){0};
    const uint8_t flags = get_u8(r);
    m->has_lead = (flags & REPORT_HAS_LEAD) != 0;
    m->has_audit = (flags & REPORT_HAS_AUDIT) != 0;
    m->deaf = flags >> 4;
    m->count = get_number(r);
    m->tick = get_number(r);
    if (m->has_lead) {
        const uint32_t zigzag = get_number(r);
        m->lead = (int32_t)(zigzag >> 1 ^ ((zigzag & 1) != 0 ? UINT32_MAX : 0));
    }
    m->next = get_number(r);
    m->block_count = get_below(r, REPORT_BLOCKS_MAX + 1);
    for (int i = 0; i < m->block_count; ++i) {
        block_report *b = &m->blocks[i];
        const uint16_t bits = get_u16(r);
        b->settled = (bits & BLOCK_SETTLED) != 0;
        b->voting = (bits & BLOCK_VOTING) != 0;
        for (int p = 0; p < PLAYERS; ++p)
            b->counts[p] = (uint8_t)(bits >> (3 * p) & 7);
        if (b->voting && !b->settled)
            get_ballot(r, &b->ballot);
    }
    if (m->has_audit) {
        m->audit_block = get_number(r);
        get_ballot(r, &m->audit);
    }
    return !r->bad;
}

void agree_put_moves(writer *w, const signed_moves *m) {
    put_u8(w, MESSAGE_MOVES);
    put_u8(w, m->who);
    put_number(w, m->block);
    put_move_list(w, &m->moves);
    put_bytes(w, m->signature, SIGNATURE_BYTES);
}

bool agree_get_moves(reader *r, signed_moves *m) {
    m->who = get_below(r, PLAYERS);
    m->block = get_number(r);
    get_move_list(r, &m->moves);
    get_bytes(r, m->signature, SIGNATURE_BYTES);
    return !r->bad && m->moves.mask != 0;
}

void agree_put_proposal(writer *w, const proposal *m) {
    put_u8(w, MESSAGE_PROPOSAL);
    put_number(w, m->block);
    put_u8(w, m->round);
    put_u8(w, m->valid_round);
    put_value(w, &m->value);
    put_bytes(w, m->signature, SIGNATURE_BYTES);
    for (int p = 0; p < PLAYERS; ++p)
        if (m->value.moves[p].mask != 0)
            put_bytes(w, m->move_signatures[p], SIGNATURE_BYTES);
    if (m->value.out != NOBODY) {
        for (int i = 0; i < 2; ++i) {
            put_statement(w, &m->proof.said[i]);
            put_bytes(w, m->proof.signatures[i], SIGNATURE_BYTES);
        }
    }
    if (m->value.seat != NOBODY)
        put_bytes(w, m->seat_signature, SIGNATURE_BYTES);
}

bool agree_get_proposal(reader *r, proposal *m) {
    *m = (proposal){0};
    m->block = get_number(r);
    m->round = get_below(r, ROUNDS_MAX);
    m->valid_round = get_below(r, ROUNDS_MAX + 1);
    get_value(r, &m->value);
    get_bytes(r, m->signature, SIGNATURE_BYTES);
    for (int p = 0; p < PLAYERS; ++p)
        if (m->value.moves[p].mask != 0)
            get_bytes(r, m->move_signatures[p], SIGNATURE_BYTES);
    if (m->value.out != NOBODY) {
        for (int i = 0; i < 2; ++i) {
            get_statement(r, &m->proof.said[i]);
            get_bytes(r, m->proof.signatures[i], SIGNATURE_BYTES);
        }
    }
    if (m->value.seat != NOBODY)
        get_bytes(r, m->seat_signature, SIGNATURE_BYTES);
    // Only an earlier round can have voted for it already.
    return !r->bad && m->valid_round <= m->round;
}

void agree_put_vote(writer *w, const vote *m) {
    const bool no = agree_id_is_no(m->id);
    put_u8(w, MESSAGE_VOTE);
    put_u8(w, (uint8_t)(m->who | m->phase << 2 | (no ? 0 : 8) | m->round << 4));
    put_number(w, m->block);
    if (!no)
        put_bytes(w, m->id, ID_BYTES);
    put_bytes(w, m->signature, SIGNATURE_BYTES);
}

bool agree_get_vote(reader *r, vote *m) {
    const uint8_t bits = get_u8(r);
    *m = (vote){.who = bits & 3, .phase = bits >> 2 & 1, .round = bits >> 4};
    m->block = get_number(r);
    if ((bits & 8) != 0) {
        get_bytes(r, m->id, ID_BYTES);
        if (agree_id_is_no(m->id))
            return false;
    }
    get_bytes(r, m->signature, SIGNATURE_BYTES);
    return !r->bad;
}
static_assert(PLAYERS <= 4 && ROUNDS_MAX <= 16); // the bits above

void agree_put_settled(writer *w, const settled *m) {
    put_u8(w, MESSAGE_SETTLED);
    put_number(w, m->block);
    put_u8(w, m->round);
    put_value(w, &m->value);
    put_u8(w, m->voters);
    for (int p = 0; p < PLAYERS; ++p)
        if ((m->voters >> p & 1) != 0)
            put_bytes(w, m->signatures[p], SIGNATURE_BYTES);
}

bool agree_get_settled(reader *r, settled *m) {
    *m = (settled){0};
    m->block = get_number(r);
    m->round = get_below(r, ROUNDS_MAX);
    get_value(r, &m->value);
    m->voters = get_below(r, 1 << PLAYERS);
    for (int p = 0; p < PLAYERS; ++p)
        if ((m->voters >> p & 1) != 0)
            get_bytes(r, m->signatures[p], SIGNATURE_BYTES);
    return !r->bad;
}

void agree_put_proof(writer *w, const proof *m) {
    put_u8(w, MESSAGE_PROOF);
    for (int i = 0; i < 2; ++i) {
        put_statement(w, &m->said[i]);
        put_bytes(w, m->signatures[i], SIGNATURE_BYTES);
    }
}

bool agree_get_proof(reader *r, proof *m) {
    for (int i = 0; i < 2; ++i) {
        get_statement(r, &m->said[i]);
        get_bytes(r, m->signatures[i], SIGNATURE_BYTES);
    }
    return !r->bad;
}

void agree_put_state(writer *w, const signed_state *m) {
    put_u8(w, MESSAGE_STATE);
    put_u8(w, m->who);
    put_u8(w, m->attempt);
    put_number(w, m->checkpoint);
    put_u64(w, m->hash);
    put_bytes(w, m->signature, SIGNATURE_BYTES);
}

bool agree_get_state(reader *r, signed_state *m) {
    m->who = get_below(r, PLAYERS);
    m->attempt = get_u8(r);
    m->checkpoint = get_number(r);
    m->hash = get_u64(r);
    get_bytes(r, m->signature, SIGNATURE_BYTES);
    return !r->bad;
}

void agree_put_seat(writer *w, const seat_request *m) {
    put_u8(w, MESSAGE_SEAT);
    put_u8(w, m->seat);
    put_bytes(w, m->key, KEY_BYTES);
    put_bytes(w, m->signature, SIGNATURE_BYTES);
}

bool agree_get_seat(reader *r, seat_request *m) {
    m->seat = get_below(r, PLAYERS);
    get_bytes(r, m->key, KEY_BYTES);
    get_bytes(r, m->signature, SIGNATURE_BYTES);
    return !r->bad;
}
