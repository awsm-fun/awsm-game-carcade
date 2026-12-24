// mischief.c — what cheats do. The library itself is honest; this changes what
// it is about to sign, or what it is about to send. A cheat holds its own key,
// so whatever it says in its own name carries a good signature.

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "agree/wire.h"
#include "agree/world.h"

enum { TAPE = 200, CRAFTED_BLOCK = 52, CRAFTED_LATER = 8, CRAFTED_WAIT = 13 };

static bool has_moves_of_first(const player *p, uint32_t block, const uint8_t id[ID_BYTES]) {
    const voting *v = agree_voting_on(p->a, block);
    for (uint32_t r = 0; v != nullptr && r < v->rounds; ++r)
        if (v->is[r].proposal.here && agree_same_id(v->is[r].proposal.id, id))
            return v->is[r].proposal.is.value.moves[0].mask != 0;
    return false;
}

static bool gives_seat(const player *p, uint32_t block) {
    const voting *v = agree_voting_on(p->a, block);
    return v != nullptr && v->rounds > 0 && v->is[0].proposal.here &&
           v->is[0].proposal.is.value.seat != NOBODY;
}

// Two blocks beside each other give the same seat away. The first vote on the
// second one goes well, so everyone is bound to its list, but this player spoils
// the second vote. When the list comes up again, the first block is settled and
// the seat is taken.
static void refuse_once(player *p, statement *s) {
    if (s->kind != STATEMENT_VOTE || s->phase != 1 || s->round != 0 || s->block == 0)
        return;
    if (p->refused == 0 && gives_seat(p, s->block - 1) && gives_seat(p, s->block))
        p->refused = s->block;
    if (p->refused == s->block)
        memset(s->body, 0, ID_BYTES);
}

void mischief_before_signing(player *p, request *r) {
    statement *s = &r->is;
    if (p->evil.censor && s->kind == STATEMENT_PROPOSAL && s->valid_round == 0) {
        r->proposal.value.moves[0] = (moves){0};
        agree_value_id(&r->proposal.value, p->a->setup.match, s->block, s->body);
    }
    if (p->evil.gang && s->kind == STATEMENT_VOTE && has_moves_of_first(p, s->block, s->body))
        memset(s->body, 0, sizeof s->body);
    if (p->evil.refuse_once)
        refuse_once(p, s);
}

static bool is_crafting(const mischief *m) {
    return m->crafted || m->two_proofs;
}

bool mischief_changes_packets(const mischief *m) {
    return is_crafting(m) || m->far || m->two_moves || m->two_blocks || m->silent || m->liar ||
           m->false_state || m->false_history || m->replay || m->garble || m->clock != 0;
}

static void change_moves(player *p, signed_moves *m) {
    if (m->who != p->seat)
        return;
    for (int i = 0; i < BLOCK_TICKS; ++i)
        if ((m->moves.mask >> i & 1) != 0)
            m->moves.inputs[i].bytes[0] ^= PRESS_LEFT | PRESS_RIGHT;
    const statement s = agree_moves_statement(m->block, m->who, &m->moves);
    world_sign(p->w, &p->key, &s, m->signature);
}

static void change_proposal(player *p, proposal *m) {
    if (agree_timekeeper(p->a, m->block, m->round) != p->seat || m->valid_round != 0)
        return;
    m->value.moves[0] = (moves){0};
    uint8_t id[ID_BYTES];
    agree_value_id(&m->value, p->a->setup.match, m->block, id);
    const statement s =
        agree_proposal_statement(m->block, m->round, m->valid_round, (uint8_t)p->seat, id);
    world_sign(p->w, &p->key, &s, m->signature);
}

static void change_vote(player *p, vote *m) {
    if (m->who != p->seat)
        return;
    memset(m->id, 0, sizeof m->id);
    const statement s = agree_vote_statement(m);
    world_sign(p->w, &p->key, &s, m->signature);
}

static void change_state(player *p, signed_state *m) {
    m->hash ^= 0xbad;
    const statement s = agree_state_statement(m->checkpoint, m->who, m->attempt, m->hash);
    world_sign(p->w, &p->key, &s, m->signature);
}

static void change_history(settled *m) {
    for (int p = 0; p < PLAYERS; ++p) {
        m->value.moves[p].mask = BLOCK_FULL;
        for (int i = 0; i < BLOCK_TICKS; ++i)
            m->value.moves[p].inputs[i] = (agree_input){.bytes = {PRESS_FORWARD}};
    }
}

// The list of one block, made so that the others judge it differently if they
// look at what they have instead of what is in it. `crafted`:
//   1. The even seats are told other moves than the odd ones.
//   2. The list has the ones the even seats know, with a wrong signature. They
//      get it a little later, when the odd ones have refused it.
//   3. Its first vote for it goes to the even seats only, just before they stop
//      waiting. They have a quorum then, and are bound to the list.
//   4. After that, not another word about this block.
// `two_proofs`, when seats 0 and 2 can't connect directly:
//   1. The list throws the cheat itself out. The proof is right, except in seat
//      2's copy: that one is about a later block. It is still the same list.
//   2. Seat 0 gets it later than the others, and the vote for it as above.
//   3. When seat 0 proposes it again, the cheat passes it on to seat 2 before
//      anyone else can, with the other proof.
static bool is_bound(const player *p, uint32_t seat) {
    return seat == 0 || (seat == 2 && p->evil.crafted);
}

// Two different votes, in a round that nobody gets to.
static proof prove_myself(player *p, uint32_t block) {
    proof made = {0};
    for (uint8_t i = 0; i < 2; ++i) {
        vote v = {.block = block, .round = ROUNDS_MAX - 1, .who = (uint8_t)p->seat};
        v.id[0] = i + 1;
        made.said[i] = agree_vote_statement(&v);
        world_sign(p->w, &p->key, &made.said[i], made.signatures[i]);
    }
    return made;
}

static uint32_t write_proposal(const proposal *m, uint8_t bytes[AGREE_PACKET_BYTES]) {
    writer w = {.start = bytes, .at = bytes, .end = bytes + AGREE_PACKET_BYTES};
    agree_put_proposal(&w, m);
    return (uint32_t)(w.at - w.start);
}

static void send_other_proof(player *p, proposal m) {
    m.proof = prove_myself(p, CRAFTED_BLOCK + 5);
    uint8_t bytes[AGREE_PACKET_BYTES];
    const uint32_t length = write_proposal(&m, bytes);
    world_send(p->w, p->seat, 2, bytes, length);
}

static void craft_proposal(player *p, proposal *m) {
    if (p->crafted.length != 0 || m->round != 0 ||
        agree_timekeeper(p->a, CRAFTED_BLOCK, 0) != p->seat)
        return;
    if (p->evil.crafted) {
        moves *mine = &m->value.moves[p->seat];
        for (int i = 0; i < BLOCK_TICKS; ++i)
            if ((mine->mask >> i & 1) != 0)
                mine->inputs[i].bytes[0] ^= PRESS_LEFT | PRESS_RIGHT;
        memset(m->move_signatures[p->seat], 0x5a, SIGNATURE_BYTES);
    } else {
        m->value.out = (uint8_t)p->seat;
        m->proof = prove_myself(p, CRAFTED_BLOCK - 2);
    }
    agree_value_id(&m->value, p->a->setup.match, m->block, p->crafted.id);
    const statement s = agree_proposal_statement(m->block, 0, 0, (uint8_t)p->seat, p->crafted.id);
    world_sign(p->w, &p->key, &s, m->signature);
    p->crafted.length = write_proposal(m, p->crafted.bytes);
    p->crafted.due = p->w->now + CRAFTED_LATER;
    for (uint32_t to = 0; to < PLAYERS; ++to) {
        if (to == p->seat || is_bound(p, to))
            continue;
        if (p->evil.two_proofs && to == 2)
            send_other_proof(p, *m);
        else
            world_send(p->w, p->seat, to, p->crafted.bytes, p->crafted.length);
    }
}

static void craft_votes(player *p) {
    world *w = p->w;
    if (p->crafted.length == 0 || p->crafted.voted || w->now < p->crafted.due)
        return;
    for (uint32_t to = 0; to < PLAYERS && !p->crafted.sent; ++to)
        if (is_bound(p, to))
            world_send(w, p->seat, to, p->crafted.bytes, p->crafted.length);
    p->crafted.sent = true;
    // They have voted for it a while ago. A real cheat sees their votes, and
    // knows how long its packets take.
    for (uint32_t seat = 0; seat < PLAYERS; ++seat) {
        const agree *a = w->players[seat]->a;
        const voting *v = agree_voting_on(w->players[seat]->a, CRAFTED_BLOCK);
        if (is_bound(p, seat) && (v == nullptr || !v->on || v->round != 0 || v->step != STEP_VOTE ||
                                  a->clock - v->step_clock < CRAFTED_WAIT))
            return;
    }
    p->crafted.voted = true;
    for (uint32_t to = 0; to < PLAYERS; ++to) {
        if (to == p->seat)
            continue;
        // To the rest a second vote, "no", so that they don't wait for it.
        const bool yes = is_bound(p, to);
        vote m = {.block = CRAFTED_BLOCK, .phase = yes ? 0 : 1, .who = (uint8_t)p->seat};
        if (yes)
            memcpy(m.id, p->crafted.id, ID_BYTES);
        const statement s = agree_vote_statement(&m);
        world_sign(w, &p->key, &s, m.signature);
        uint8_t bytes[200];
        writer out = {.start = bytes, .at = bytes, .end = bytes + sizeof bytes};
        agree_put_vote(&out, &m);
        world_send(w, p->seat, to, bytes, (uint32_t)(out.at - bytes));
    }
}

static void pass_on_other_proof(player *p) {
    const voting *v = agree_voting_on(p->a, CRAFTED_BLOCK);
    for (uint32_t round = 1; v != nullptr && round < v->rounds; ++round) {
        const known_proposal *known = &v->is[round].proposal;
        if (!known->here || p->crafted.passed[round] || !agree_same_id(known->id, p->crafted.id))
            continue;
        p->crafted.passed[round] = true;
        send_other_proof(p, known->is);
    }
}

// Reads a packet message by message, and writes it again with changes.
static uint32_t rewrite(player *p, uint32_t to, const uint8_t *bytes, uint32_t length,
                        uint8_t out[AGREE_PACKET_BYTES]) {
    const mischief *evil = &p->evil;
    const bool other_story = to % 2 == 0;
    reader r = {.at = bytes, .end = bytes + length};
    writer w = {.start = out, .at = out, .end = out + AGREE_PACKET_BYTES};
    while (r.at < r.end) {
        union {
            report report;
            signed_moves moves;
            proposal proposal;
            vote vote;
            settled settled;
            proof proof;
            signed_state state;
            seat_request seat;
        } m;
        const uint8_t kind = agree_get_kind(&r);
        bool fine = false;
        switch (kind) {
        case MESSAGE_REPORT:
            fine = agree_get_report(&r, &m.report);
            m.report.tick += (uint32_t)evil->clock;
            m.report.lead += evil->clock * 16;
            if (evil->far) {
                m.report.tick = UINT32_MAX;
                m.report.has_lead = true;
                m.report.lead = to % 2 == 0 ? INT32_MIN : INT32_MAX;
            }
            agree_put_report(&w, &m.report);
            if (evil->far) {
                // In a packet of its own: signed moves beside it would give the
                // real time away.
                world_send(p->w, p->seat, to, w.start, (uint32_t)(w.at - w.start));
                w.at = w.start;
            }
            break;
        case MESSAGE_MOVES:
            fine = agree_get_moves(&r, &m.moves);
            if ((evil->two_moves || (evil->crafted && m.moves.block == CRAFTED_BLOCK)) &&
                other_story)
                change_moves(p, &m.moves);
            agree_put_moves(&w, &m.moves);
            break;
        case MESSAGE_PROPOSAL:
            fine = agree_get_proposal(&r, &m.proposal);
            if (is_crafting(evil) && fine && m.proposal.block == CRAFTED_BLOCK) {
                craft_proposal(p, &m.proposal);
                break;
            }
            if (evil->two_blocks && other_story)
                change_proposal(p, &m.proposal);
            if (!evil->silent)
                agree_put_proposal(&w, &m.proposal);
            break;
        case MESSAGE_VOTE:
            fine = agree_get_vote(&r, &m.vote);
            if (is_crafting(evil) && m.vote.block == CRAFTED_BLOCK)
                break;
            if (evil->liar && other_story)
                change_vote(p, &m.vote);
            if (!evil->silent)
                agree_put_vote(&w, &m.vote);
            break;
        case MESSAGE_SETTLED:
            fine = agree_get_settled(&r, &m.settled);
            if (evil->false_history && p->w->connection[to] != 0) // to newcomers
                change_history(&m.settled);
            agree_put_settled(&w, &m.settled);
            break;
        case MESSAGE_PROOF:
            fine = agree_get_proof(&r, &m.proof);
            agree_put_proof(&w, &m.proof);
            break;
        case MESSAGE_STATE:
            fine = agree_get_state(&r, &m.state);
            if (evil->false_state)
                change_state(p, &m.state);
            agree_put_state(&w, &m.state);
            break;
        case MESSAGE_SEAT:
            fine = agree_get_seat(&r, &m.seat);
            agree_put_seat(&w, &m.seat);
            break;
        default:
            break;
        }
        if (!fine)
            abort(); // the library wrote something it can't read itself
    }
    return (uint32_t)(w.at - w.start);
}

void mischief_send(player *p, uint32_t to, const uint8_t *bytes, uint32_t length) {
    uint8_t out[AGREE_PACKET_BYTES];
    const uint32_t changed = rewrite(p, to, bytes, length, out);
    world_send(p->w, p->seat, to, out, changed);
    if (p->evil.garble) {
        // A few wrong bytes, and sometimes the end is missing.
        uint8_t bad[AGREE_PACKET_BYTES];
        memcpy(bad, out, changed);
        for (int i = 0; i < 3; ++i)
            bad[(uint32_t)(world_random(p->w) * changed)] = (uint8_t)(world_random(p->w) * 256.0);
        const bool cut = world_random(p->w) < 0.3;
        world_send(p->w, p->seat, to, bad,
                   cut ? 1 + (uint32_t)(world_random(p->w) * (changed - 1)) : changed);
    }
    if (!p->evil.replay)
        return;
    if (p->tape == nullptr)
        p->tape = calloc(TAPE, sizeof *p->tape);
    if (p->tape == nullptr)
        abort();
    memcpy(p->tape[p->tape_count % TAPE], out, changed);
    p->tape_lengths[p->tape_count % TAPE] = changed;
    p->tape_count++;
}

static void send_to_all(player *p, const uint8_t *bytes, uint32_t length) {
    for (uint32_t to = 0; to < PLAYERS; ++to)
        if (to != p->seat)
            world_send(p->w, p->seat, to, bytes, length);
}

static void forge(player *p) {
    uint8_t bytes[AGREE_PACKET_BYTES];
    writer w = {.start = bytes, .at = bytes, .end = bytes + sizeof bytes};
    for (uint8_t who = 0; who < PLAYERS; ++who) {
        if (who == p->seat)
            continue;
        const uint32_t tick = p->a->tick;
        signed_moves m = {.block = tick / BLOCK_TICKS, .who = who};
        m.moves.mask = (uint8_t)(1u << tick % BLOCK_TICKS);
        m.moves.inputs[tick % BLOCK_TICKS].bytes[0] = PRESS_BACK;
        const statement s = agree_moves_statement(m.block, who, &m.moves);
        world_sign(p->w, &p->key, &s, m.signature);
        agree_put_moves(&w, &m);
    }
    send_to_all(p, bytes, (uint32_t)(w.at - w.start));
}

// Proposes empty lists for blocks that nobody has played yet, and votes for them.
static void propose_early(player *p) {
    const agree *a = p->a;
    if (p->next_early <= a->next)
        p->next_early = a->next + 1;
    const uint32_t block = p->next_early;
    if (block >= a->next + VOTERS_BLOCKS || block * BLOCK_TICKS < a->tick)
        return;
    p->next_early++;
    if (agree_timekeeper(p->a, block, 0) != p->seat)
        return;
    uint8_t bytes[AGREE_PACKET_BYTES];
    writer w = {.start = bytes, .at = bytes, .end = bytes + sizeof bytes};
    proposal m = {.block = block, .value = {.out = NOBODY, .seat = NOBODY}};
    uint8_t id[ID_BYTES];
    agree_value_id(&m.value, a->setup.match, block, id);
    const statement s = agree_proposal_statement(block, 0, 0, (uint8_t)p->seat, id);
    world_sign(p->w, &p->key, &s, m.signature);
    agree_put_proposal(&w, &m);
    for (uint8_t phase = 0; phase < 2; ++phase) {
        vote v = {.block = block, .phase = phase, .who = (uint8_t)p->seat};
        memcpy(v.id, id, ID_BYTES);
        const statement said = agree_vote_statement(&v);
        world_sign(p->w, &p->key, &said, v.signature);
        agree_put_vote(&w, &v);
    }
    send_to_all(p, bytes, (uint32_t)(w.at - w.start));
}

// Moves for blocks so far ahead that who has the seat then isn't settled yet.
// `parting` signs each one twice, differently.
static void sign_ahead(player *p) {
    uint8_t bytes[AGREE_PACKET_BYTES];
    writer w = {.start = bytes, .at = bytes, .end = bytes + sizeof bytes};
    for (uint32_t i = 0; i < 4; ++i) {
        signed_moves m = {.who = (uint8_t)p->seat, .moves = {.mask = BLOCK_FULL}};
        m.block = p->a->next + VOTERS_BLOCKS + (p->w->now * 2 + i / 2) % 40;
        if (p->evil.parting && i % 2 != 0)
            m.moves.inputs[0].bytes[0] = PRESS_BACK;
        const statement s = agree_moves_statement(m.block, m.who, &m.moves);
        world_sign(p->w, &p->key, &s, m.signature);
        agree_put_moves(&w, &m);
    }
    send_to_all(p, bytes, (uint32_t)(w.at - w.start));
}

// Whether the others are about to give the seat away.
static bool is_leaving(const player *p) {
    return p->a->seats[p->seat].count == 1 &&
           agree_seat_is_open(p->a, p->seat, p->a->tick / BLOCK_TICKS);
}

void mischief_every_tick(player *p) {
    if (p->evil.friend) {
        const key_pair second = world_key(p->w, 98);
        p->a->has_asked[1] = true;
        p->a->asked[1].seat = 1;
        memcpy(p->a->asked[1].key, second.open, KEY_BYTES);
        const statement s = agree_seat_statement(1);
        world_sign(p->w, &second, &s, p->a->asked[1].signature);
    }
    if (p->evil.far) {
        // It doesn't believe what the others now say about its clock.
        p->a->leapt = true;
        p->a->leap_clock = p->a->clock;
    }
    if (is_crafting(&p->evil))
        craft_votes(p);
    if (p->evil.two_proofs)
        pass_on_other_proof(p);
    if (p->evil.ahead || (p->evil.parting && is_leaving(p)))
        sign_ahead(p);
    if (p->evil.forge)
        forge(p);
    if (p->evil.early)
        propose_early(p);
    if (p->evil.flood) {
        static const uint8_t junk[] = {0xee, 1, 2, 3, 4, 5, 6, 7};
        for (int i = 0; i < 300; ++i)
            send_to_all(p, junk, sizeof junk);
    }
    if (p->evil.replay && p->tape_count >= TAPE)
        for (uint32_t k = 0; k < 3; ++k) {
            const uint32_t old = (p->w->now * 7 + k * 31) % TAPE;
            send_to_all(p, p->tape[old], p->tape_lengths[old]);
        }
}
