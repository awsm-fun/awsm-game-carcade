// vote.c — agreeing on a block: propose, vote, vote again, done.
//
// These are Tendermint's rules (arxiv.org/abs/1807.04938, algorithm 1), with
// one instance per block and many in flight at once. The lock is what makes it
// safe: whoever voted a second time for a value only votes for that one from
// then on, unless a quorum has moved on. Asking for a signature counts as
// having voted, so while it is on its way nothing else can be signed for the
// same place.

#include <stdint.h>
#include <string.h>

#include "agree/internal.h"
#include "agree/wire.h"

enum {
    // How long each step waits, in ticks, and how much longer in each round.
    WAIT_VOTES = 20,
    WAIT_ROUND = 8,
    WAIT_LONGER = 8,

    TARDY_BLOCKS = 8, // judged by this many settled blocks
    TARDY_ABOVE = 24, // of their 48 moves, how many may miss before I stop guessing
    TARDY_BELOW = 6,  // and how few before I trust them again
};

voting *agree_voting_on(agree *a, uint32_t block) {
    voting *v = &a->votings[block % VOTES_RING];
    return v->block == block ? v : nullptr;
}

// The same, started if it can be: not for a block whose voters aren't known
// yet. Its messages are dropped, and sent again when the others see I lack them.
static voting *voting_for(agree *a, uint32_t block) {
    if (block < a->next || block >= a->next + VOTERS_BLOCKS || block >= a->last_block ||
        a->log[block].here)
        return nullptr;
    uint8_t voters;
    if (!agree_voters_of(a, block, &voters) || voters == 0)
        return nullptr; // nobody is left who could settle it
    voting *v = &a->votings[block % VOTES_RING];
    if (v->block != block)
        *v = (voting){.block = block, .clock = a->clock};
    return v;
}

uint32_t agree_timekeeper(agree *a, uint32_t block, uint32_t round) {
    uint8_t voters;
    if (!agree_voters_of(a, block, &voters) || voters == 0)
        return NEVER;
    uint32_t turn = (block / TURN_BLOCKS + round) % bits_in(voters);
    for (uint32_t p = 0; p < PLAYERS; ++p)
        if ((voters >> p & 1) != 0 && turn-- == 0)
            return p;
    return NEVER;
}

static void use_round(voting *v, uint32_t round) {
    if (v->rounds <= round)
        v->rounds = (uint8_t)(round + 1);
}

const uint8_t *agree_vote_for(const known_vote *v, const uint8_t id[ID_BYTES]) {
    if (v->here && agree_same_id(v->id, id))
        return v->signature;
    return v->lied && agree_same_id(v->other_id, id) ? v->other_signature : nullptr;
}

// How many votes there are for `id`; for any at all if it is NULL.
static uint32_t count(const voting *v, uint32_t phase, uint32_t round, const uint8_t *id) {
    uint32_t n = 0;
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        const known_vote *vote = &v->is[round].votes[phase][p];
        n += id == nullptr ? vote->here : agree_vote_for(vote, id) != nullptr;
    }
    return n;
}

static const uint8_t NO[ID_BYTES] = {0};

bool agree_is_vouched(agree *a, const voting *v, const known_proposal *p) {
    uint8_t voters = 0;
    agree_voters_of(a, v->block, &voters);
    return p->is.valid_round == 0 ||
           count(v, 0, p->is.valid_round - 1u, p->id) >= quorum(bits_in(voters));
}

// --- Settling ----------------------------------------------------------------

// Everything before `next` is settled: what does the newest block change?
static void apply(agree *a, uint32_t block) {
    const value *v = &a->log[block].is.value;
    // Blocks are voted on side by side, so two can throw out the same player, or
    // give away the same seat. The first one counts.
    if (v->out != NOBODY) {
        seat_history *seats = &a->seats[v->out];
        seating *s = &seats->is[agree_seat_at(a, v->out, block) - seats->is];
        if (s->out == NEVER)
            s->out = block;
    }
    if (v->seat != NOBODY && agree_request_fits(a, v->seat, v->key, block)) {
        seat_history *seats = &a->seats[v->seat];
        seating *s = &seats->is[seats->count++];
        *s = (seating){.from = block + VOTERS_BLOCKS, .out = NEVER};
        memcpy(s->key, v->key, KEY_BYTES);
        agree_forget_moves(a, v->seat, s->from);
        a->has_asked[v->seat] = false;
        agree_play_dirty(a, s->from * BLOCK_TICKS);
    }
}

// Whose moves keep missing the cut? Guessing for them only makes everyone
// rewind further.
static void watch(agree *a) {
    if (a->next < 12)
        return;
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        if (p == a->me)
            continue;
        uint32_t missing = 0;
        for (uint32_t block = a->next - TARDY_BLOCKS; block < a->next; ++block)
            missing += BLOCK_TICKS - agree_moves_count(&a->log[block].is.value.moves[p]);
        a->tardy[p] = missing > (a->tardy[p] ? TARDY_BELOW : TARDY_ABOVE);
    }
}

static void settle(agree *a, const settled *s) {
    settled_block *entry = &a->log[s->block];
    if (entry->here)
        return;
    entry->here = true;
    entry->clock = a->clock;
    entry->is = *s;
    voting *v = agree_voting_on(a, s->block);
    if (v != nullptr)
        v->settled = true;
    agree_play_check(a, s->block * BLOCK_TICKS, (s->block + 1) * BLOCK_TICKS);
    while (a->next < a->last_block && a->log[a->next].here) {
        apply(a, a->next);
        a->next++;
        watch(a);
    }
}

// A block that others settled, with the votes that prove it.
void agree_hear_settled(agree *a, const settled *s) {
    uint8_t voters;
    if (s->block < a->next || s->block >= a->last_block || a->log[s->block].here ||
        !agree_voters_of(a, s->block, &voters))
        return;
    settled kept = *s;
    kept.voters = 0;
    vote second = {.block = s->block, .round = s->round, .phase = 1};
    agree_value_id(&s->value, a->setup.match, s->block, second.id);
    if (!agree_without(a, WITHOUT_VOTE)) {
        for (uint8_t p = 0; p < PLAYERS && bits_in(kept.voters) < quorum(bits_in(voters)); ++p) {
            if ((s->voters & voters & 1u << p) == 0)
                continue;
            second.who = p;
            const statement said = agree_vote_statement(&second);
            if (!agree_is_signed(a, agree_seat_at(a, p, s->block)->key, &said, s->signatures[p]))
                return;
            kept.voters |= (uint8_t)(1u << p);
        }
        if (bits_in(kept.voters) < quorum(bits_in(voters)))
            return;
    }
    settle(a, &kept);
}

// --- Proposing ---------------------------------------------------------------

// Whether a proof is about whoever has the seat at `block`. Who that is, is
// settled for this block and those before it, but maybe not for later ones.
static bool is_about_seat(const agree *a, const proof *p, uint32_t block) {
    const statement *said = &p->said[0];
    return said->block <= block &&
           agree_seat_at(a, said->who, said->block) == agree_seat_at(a, said->who, block);
}

// What I saw arrive in time.
static void build(agree *a, uint32_t block, proposal *p) {
    p->value = (value){.out = NOBODY, .seat = NOBODY};
    for (uint32_t who = 0; who < PLAYERS; ++who) {
        const known_moves *k = agree_moves_at(a, who, block);
        if (k == nullptr || k->signed_mask == 0 || agree_is_out(a, who, block))
            continue;
        moves *m = &p->value.moves[who];
        m->mask = k->signed_mask;
        for (int i = 0; i < BLOCK_TICKS; ++i)
            if ((m->mask >> i & 1) != 0)
                m->inputs[i] = k->moves.inputs[i];
        memcpy(p->move_signatures[who], k->signature, SIGNATURE_BYTES);
    }
    for (uint8_t who = 0; who < PLAYERS && p->value.out == NOBODY; ++who) {
        if (!agree_has_proof(a, who) || !is_about_seat(a, &a->proofs[who], block))
            continue;
        p->value.out = who;
        p->proof = a->proofs[who];
    }
    if (a->clock < a->refused_clock)
        return;
    for (uint8_t seat = 0; seat < PLAYERS && p->value.seat == NOBODY; ++seat) {
        if (!a->has_asked[seat] || !agree_request_fits(a, seat, a->asked[seat].key, block) ||
            !agree_is_invited(a, seat, a->asked[seat].key, AGREE_INVITE_TICKS))
            continue;
        p->value.seat = seat;
        memcpy(p->value.key, a->asked[seat].key, KEY_BYTES);
        memcpy(p->seat_signature, a->asked[seat].signature, SIGNATURE_BYTES);
    }
}

// Would I sign this list? `vouched`: a quorum already has. This only gets to see
// what the list's id covers. Players can have copies with different signatures
// and proofs, so those were checked, all of them, before a copy was kept.
static bool is_fair(agree *a, const voting *v, const value *is, bool vouched) {
    bool missing = false;
    for (uint32_t who = 0; who < PLAYERS; ++who) {
        const uint8_t mask = is->moves[who].mask;
        if (agree_is_out(a, who, v->block)) {
            if (mask != 0)
                return false;
            continue;
        }
        const known_moves *mine = agree_moves_at(a, who, v->block);
        if (vouched || mine == nullptr || agree_without(a, WITHOUT_FAIR))
            continue;
        const uint32_t in_time = (v->block + 1) * BLOCK_TICKS + CUT - GRACE;
        bool lacks = false;
        for (int i = 0; i < BLOCK_TICKS; ++i)
            lacks |= (mine->signed_mask >> i & 1) != 0 && (mask >> i & 1) == 0 &&
                     mine->arrived[i] <= in_time;
        if (lacks) {
            missing = true;
            agree_show_moves(a, who, v->block);
        }
    }
    if (missing) {
        a->status.unfair++;
        return false;
    }
    // Somebody new whom the lobby didn't pick, as far as I know, or too long ago. This can
    // change while the vote goes on. That is no trap for whoever has locked on this list:
    // it takes the votes of all others to fill a seat, so mine was among them, and with
    // these votes to show for it the list doesn't get here again.
    if (!vouched && is->seat != NOBODY &&
        !agree_is_invited(a, is->seat, is->key, AGREE_ACCEPT_TICKS))
        return false;
    // Only what can't change any more while the vote goes on. Others may have
    // locked on this list, and if it were right at first and wrong later, they
    // could neither get it nor let it go. Blocks beside this one may throw
    // out the same player or fill the same seat: `apply` takes the first.
    if (is->out != NOBODY && agree_is_out(a, is->out, v->block))
        return false;
    if (agree_without(a, WITHOUT_STEADY) &&
        ((is->out != NOBODY && agree_seat_at(a, is->out, v->block)->out != NEVER) ||
         (is->seat != NOBODY && !agree_request_fits(a, is->seat, is->key, v->block))))
        return false;
    uint8_t voters;
    return is->seat == NOBODY ||
           (agree_voters_of(a, v->block, &voters) && (voters >> is->seat & 1) == 0);
}

// --- Voting ------------------------------------------------------------------

static void begin(agree *a, voting *v, uint32_t round) {
    // Somebody who has lost the lobby doesn't know whom it picked, and refuses them.
    // Go on without somebody new for a while, so that this can't hold up every block.
    if (round > 0 && v->on && v->is[v->round].proposal.here &&
        v->is[v->round].proposal.is.value.seat != NOBODY)
        a->refused_clock = a->clock + REFUSED_TICKS;
    v->on = true;
    v->round = (uint8_t)round;
    v->step = STEP_PROPOSE;
    v->step_clock = a->clock;
    use_round(v, round);
    if (agree_timekeeper(a, v->block, round) != a->me || v->block < a->vote_from ||
        !agree_my_seat_at(a, v->block))
        return;
    proposal p = {0};
    if (v->valid_round != 0)
        p = v->is[v->valid_round - 1].proposal.is;
    else
        build(a, v->block, &p);
    p.block = v->block;
    p.round = v->round;
    p.valid_round = v->valid_round;
    uint8_t id[ID_BYTES];
    agree_value_id(&p.value, a->setup.match, v->block, id);
    const statement s =
        agree_proposal_statement(v->block, v->round, v->valid_round, (uint8_t)a->me, id);
    agree_ask_signature(a, &s, &p);
}

static void cast(agree *a, voting *v, uint8_t phase, const uint8_t id[ID_BYTES]) {
    v->step = phase == 0 ? STEP_VOTE : STEP_SECOND;
    v->step_clock = a->clock;
    uint8_t voters = 0;
    agree_voters_of(a, v->block, &voters);
    if (v->block < a->vote_from || !agree_my_seat_at(a, v->block) || (voters >> a->me & 1) == 0)
        return;
    vote mine = {.block = v->block, .round = v->round, .phase = phase, .who = (uint8_t)a->me};
    memcpy(mine.id, id, ID_BYTES);
    const statement s = agree_vote_statement(&mine);
    agree_ask_signature(a, &s, nullptr);
}

// Whether a round's second votes settle the block. If so, it is.
static bool try_settle(agree *a, voting *v, uint32_t needed) {
    for (uint32_t round = 0; round < v->rounds; ++round) {
        for (uint32_t p = 0; p < v->rounds; ++p) {
            const known_proposal *proposal = &v->is[p].proposal;
            if (!proposal->here || count(v, 1, round, proposal->id) < needed)
                continue;
            settled s = {.block = v->block, .round = (uint8_t)round, .value = proposal->is.value};
            for (uint32_t who = 0; who < PLAYERS; ++who) {
                const uint8_t *signature =
                    agree_vote_for(&v->is[round].votes[1][who], proposal->id);
                if (signature == nullptr)
                    continue;
                s.voters |= (uint8_t)(1u << who);
                memcpy(s.signatures[who], signature, SIGNATURE_BYTES);
            }
            settle(a, &s);
            return true;
        }
    }
    return false;
}

// The latest round that somebody honest must have reached, seen from the votes.
static uint32_t others_round(const voting *v, uint32_t may_lie) {
    uint32_t rounds[PLAYERS] = {0};
    for (uint32_t round = v->round + 1u; round < v->rounds; ++round)
        for (uint32_t p = 0; p < PLAYERS; ++p)
            if (v->is[round].votes[0][p].here || v->is[round].votes[1][p].here)
                rounds[p] = round;
    // Leave out as many of the furthest as there may be liars.
    for (uint32_t skip = 0;; ++skip) {
        uint32_t far = 0;
        for (uint32_t p = 1; p < PLAYERS; ++p)
            if (rounds[p] > rounds[far])
                far = p;
        if (skip == may_lie)
            return rounds[far];
        rounds[far] = 0;
    }
}

// Takes one step if the votes allow one.
static bool advance(agree *a, voting *v) {
    if (v->settled || !v->on)
        return false;
    uint8_t voters = 0;
    agree_voters_of(a, v->block, &voters);
    const uint32_t needed = quorum(bits_in(voters));
    if (try_settle(a, v, needed))
        return false;
    const uint32_t further = others_round(v, bits_in(voters) - needed);
    if (further > v->round) {
        begin(a, v, further);
        return true;
    }

    const known_proposal *p = &v->is[v->round].proposal;
    if (v->step == STEP_PROPOSE && p->here) {
        const uint32_t valid = p->is.valid_round;
        if (agree_is_vouched(a, v, p)) {
            const bool free = v->locked_round <= valid || agree_same_id(v->locked_id, p->id);
            cast(a, v, 0, free && is_fair(a, v, &p->is.value, valid != 0) ? p->id : NO);
            return true;
        }
    }
    if (v->step == STEP_PROPOSE)
        return false;
    if (p->here && v->valid_round <= v->round && count(v, 0, v->round, p->id) >= needed) {
        v->valid_round = (uint8_t)(v->round + 1);
        if (v->step == STEP_VOTE) {
            v->locked_round = (uint8_t)(v->round + 1);
            memcpy(v->locked_id, p->id, ID_BYTES);
            cast(a, v, 1, p->id);
            return true;
        }
    }
    if (v->step == STEP_VOTE && count(v, 0, v->round, NO) >= needed) {
        cast(a, v, 1, NO);
        return true;
    }
    return false;
}

static void turn(agree *a, voting *v) {
    while (advance(a, v)) {
    }
}

static void mind_clock(agree *a, voting *v) {
    uint8_t voters = 0;
    agree_voters_of(a, v->block, &voters);
    const uint32_t needed = quorum(bits_in(voters));
    const uint32_t waited = a->clock - v->step_clock;
    const uint32_t longer = (uint32_t)WAIT_LONGER * v->round;
    if (v->step == STEP_PROPOSE && waited > WAIT_VOTES + longer)
        cast(a, v, 0, NO);
    else if (v->step == STEP_VOTE && waited > WAIT_VOTES + longer &&
             count(v, 0, v->round, nullptr) >= needed)
        cast(a, v, 1, NO);
    else if (v->step == STEP_SECOND && waited > WAIT_ROUND + longer &&
             count(v, 1, v->round, nullptr) >= needed && v->round + 1 < ROUNDS_MAX)
        begin(a, v, v->round + 1u);
    else
        return;
    turn(a, v);
}

// Whether my clock says that a block is over, and `wait` ticks more. I don't
// vote on it any earlier, whoever proposes what: otherwise a timekeeper could
// have it settled, empty, before anyone has played it.
static bool is_over(const agree *a, uint32_t block, uint32_t wait) {
    return a->tick >= (block + 1) * BLOCK_TICKS + wait;
}

static bool may_vote(const agree *a, uint32_t block) {
    return is_over(a, block, CUT - GRACE) || agree_without(a, WITHOUT_PATIENCE);
}

void agree_vote_begin_due(agree *a) {
    for (uint32_t block = a->next; block < a->last_block && may_vote(a, block); ++block) {
        if (a->log[block].here)
            continue;
        voting *v = is_over(a, block, CUT) ? voting_for(a, block) : agree_voting_on(a, block);
        if (v == nullptr)
            break; // nothing to do yet, or who votes on it isn't settled
        if (!v->on && (is_over(a, block, CUT) || v->is[0].proposal.here)) {
            begin(a, v, 0);
            turn(a, v);
        }
        if (v->on && !v->settled)
            mind_clock(a, v);
    }
}

// --- What arrives ------------------------------------------------------------

static void take_proposal(agree *a, voting *v, const proposal *p, const uint8_t id[ID_BYTES]) {
    use_round(v, p->round);
    known_proposal *place = &v->is[p->round].proposal;
    place->here = true;
    place->clock = a->clock;
    memset(place->sent, 0, sizeof place->sent);
    place->twice = 0;
    place->is = *p;
    memcpy(place->id, id, ID_BYTES);
    if (agree_without(a, WITHOUT_VOTE)) {
        const settled s = {.block = p->block, .round = p->round, .value = p->value};
        settle(a, &s);
        return;
    }
    if (!v->on && may_vote(a, p->block))
        begin(a, v, 0);
    turn(a, v);
}

void agree_hear_proposal(agree *a, const proposal *p, uint32_t arrived) {
    voting *v = agree_voting_on(a, p->block);
    if (v == nullptr || !v->settled)
        v = voting_for(a, p->block);
    if (v == nullptr)
        return;
    const known_proposal *known = &v->is[p->round].proposal;
    if (v->settled && !known->here)
        return;
    const uint32_t keeper = agree_timekeeper(a, p->block, p->round);
    if (keeper >= PLAYERS)
        return;
    uint8_t id[ID_BYTES];
    agree_value_id(&p->value, a->setup.match, p->block, id);
    if (known->here && agree_same_id(known->id, id) && known->is.valid_round == p->valid_round)
        return;
    const uint8_t *key = agree_seat_at(a, keeper, p->block)->key;
    const statement s =
        agree_proposal_statement(p->block, p->round, p->valid_round, (uint8_t)keeper, id);
    if (!agree_is_signed(a, key, &s, p->signature))
        return;
    if (known->here) {
        const statement before = agree_proposal_statement(p->block, p->round, known->is.valid_round,
                                                          (uint8_t)keeper, known->id);
        agree_caught(a, &before, known->is.signature, &s, p->signature);
    }

    // If anything in it isn't right, it isn't a proposal. That has to come out
    // the same for everyone, whatever they know already: else some could settle
    // on a list that others refuse for ever. It may not be the timekeeper's
    // fault: its signature covers the moves, but not the signatures under them,
    // nor the proof, so whoever passed the list on can have changed those. By
    // dropping it I still lack it, and get another copy.
    //
    // The moves may be news to me, or differ from what I was told.
    for (uint8_t who = 0; who < PLAYERS; ++who) {
        if (p->value.moves[who].mask == 0)
            continue;
        signed_moves m = {.block = p->block, .who = who, .moves = p->value.moves[who]};
        memcpy(m.signature, p->move_signatures[who], SIGNATURE_BYTES);
        if (!agree_moves_are_right(a, &m))
            return;
        agree_take_moves(a, &m, arrived);
    }
    if (known->here)
        return;
    if (p->value.out != NOBODY &&
        (p->proof.said[0].who != p->value.out || !is_about_seat(a, &p->proof, p->block) ||
         !agree_proof_holds(a, &p->proof)))
        return;
    if (p->value.seat != NOBODY) {
        const statement wish = agree_seat_statement(p->value.seat);
        if (!agree_is_signed(a, p->value.key, &wish, p->seat_signature))
            return;
    }
    take_proposal(a, v, p, id);
}

static void take_vote(agree *a, voting *v, const vote *m) {
    use_round(v, m->round);
    known_vote *place = &v->is[m->round].votes[m->phase][m->who];
    place->here = true;
    place->clock = a->clock;
    place->lied = false;
    memset(place->sent, 0, sizeof place->sent);
    place->twice = 0;
    memcpy(place->id, m->id, ID_BYTES);
    memcpy(place->signature, m->signature, SIGNATURE_BYTES);
    turn(a, v);
}

static bool is_known_list(const voting *v, const uint8_t id[ID_BYTES]) {
    for (uint32_t round = 0; round < v->rounds; ++round)
        if (v->is[round].proposal.here && agree_same_id(v->is[round].proposal.id, id))
            return true;
    return false;
}

void agree_hear_vote(agree *a, const vote *m) {
    uint8_t voters;
    voting *v = agree_voting_on(a, m->block);
    // On a settled block, it can still show that somebody voted twice.
    if (v == nullptr || !v->settled)
        v = voting_for(a, m->block);
    if (v == nullptr || !agree_voters_of(a, m->block, &voters))
        return;
    known_vote *known = &v->is[m->round].votes[m->phase][m->who];
    if (agree_vote_for(known, m->id) != nullptr || (v->settled && !known->here))
        return;
    if ((voters >> m->who & 1) == 0) {
        a->status.forged++;
        return;
    }
    const statement s = agree_vote_statement(m);
    if (!agree_is_signed(a, agree_seat_at(a, m->who, m->block)->key, &s, m->signature))
        return;
    if (known->here) {
        vote before = *m;
        memcpy(before.id, known->id, ID_BYTES);
        const statement said = agree_vote_statement(&before);
        agree_caught(a, &said, known->signature, &s, m->signature);
        if (v->settled || !is_known_list(v, m->id) || agree_without(a, WITHOUT_BOTH))
            return;
        known->lied = true;
        memcpy(known->other_id, m->id, ID_BYTES);
        memcpy(known->other_signature, m->signature, SIGNATURE_BYTES);
        turn(a, v);
        return;
    }
    // From before I reloaded. `signed_before` should have covered it.
    if (m->who == a->me && a->vote_from <= m->block)
        a->vote_from = m->block + 1;
    take_vote(a, v, m);
}

void agree_vote_signed(agree *a, const request *r, const uint8_t signature[SIGNATURE_BYTES]) {
    const statement *s = &r->is;
    voting *v = agree_voting_on(a, s->block);
    if (v == nullptr || v->settled)
        return;
    if (s->kind == STATEMENT_PROPOSAL) {
        proposal p = r->proposal;
        memcpy(p.signature, signature, SIGNATURE_BYTES);
        take_proposal(a, v, &p, s->body);
        return;
    }
    vote mine = {.block = s->block, .round = s->round, .phase = s->phase, .who = s->who};
    memcpy(mine.id, s->body, ID_BYTES);
    memcpy(mine.signature, signature, SIGNATURE_BYTES);
    take_vote(a, v, &mine);
}
