// talk.c — what to send to whom.
//
// Every packet starts with a report of what is here and what is missing, and
// carries what the last report from that player shows they lack. My own moves
// and votes go out at once, and once more right after: a single one that gets
// lost can hold everyone up. Anything else is first given the time to arrive on
// its own, about a round trip, unless the vote that everyone waits for is stuck.

#include <stdint.h>
#include <string.h>

#include "agree/internal.h"
#include "agree/wire.h"

enum {
    DEAF_TICKS = 30,    // without a packet for this long, I say I can't hear somebody
    SLACK_TICKS = 3,    // on top of a round trip, before I take something for lost
    QUIET_TICKS = 4,    // without a move for this long, somebody may have left
    MOVES_AT_ONCE = 14, // blocks of moves in one go: about a packet
    STUCK_TICKS = 12,   // a vote that takes a round trip and this is stuck: everyone waits for it
    HURRY_TICKS = 5,    // and what it lacks is sent this often, if it is the first open one
    SETTLED_OLD = 12,   // a block settled this long ago should be there by now
    BURST_BLOCKS = 40,  // settled blocks in one go
    BURST_TICKS = 6,    // and how often
    FAR_BEHIND = 40,    // blocks. They need settled ones, not the latest moves
    STATE_TICKS = 15,   // how often the newest state hash is sent again
    REQUEST_TICKS = 20, // how often I ask for a seat
    PROOF_TICKS = 30,   // how often a proof is shown until it is settled
    // Votes on a settled block are compared once the last ones are in, and
    // while everyone still has them.
    AUDIT_AFTER = 2,
    AUDIT_LATEST = 8,
};

// Round trips are kept between these: half of it is only a claim.
constexpr double ROUND_TRIP_MIN = 6.0;
constexpr double ROUND_TRIP_MAX = 60.0;
constexpr double ROUND_TRIP_GUESS = 20.0; // until it is measured

// --- Reports -----------------------------------------------------------------

// How the votes of a round look from here.
static ballot_report ballot_of(agree *a, const voting *v, uint32_t number) {
    const voting_round *round = &v->is[number];
    ballot_report b = {.round = (uint8_t)number};
    // Without the votes it rests on, a proposal is no use to me.
    if (round->proposal.here && agree_is_vouched(a, v, &round->proposal))
        b.tag = agree_id_tag(round->proposal.id);
    for (uint32_t phase = 0; phase < 2; ++phase)
        for (uint32_t p = 0; p < PLAYERS; ++p) {
            const known_vote *vote = &round->votes[phase][p];
            if (!vote->here)
                continue;
            const bool no = agree_id_is_no(vote->id);
            const bool yes = round->proposal.here && agree_same_id(vote->id, round->proposal.id);
            if (!yes)
                b.no[phase] |= (uint8_t)(1u << p);
            if (!no)
                b.yes[phase] |= (uint8_t)(1u << p);
        }
    return b;
}

// Whether two players must have got different votes from the same one.
static bool votes_clash(const ballot_report *x, const ballot_report *y, uint32_t phase,
                        uint32_t by) {
    const uint32_t mine = (x->yes[phase] >> by & 1u) | (x->no[phase] >> by & 1u) << 1;
    const uint32_t theirs = (y->yes[phase] >> by & 1u) | (y->no[phase] >> by & 1u) << 1;
    if (mine == 0 || theirs == 0)
        return false;
    // "Yes" means the same to both only if they have the same proposal.
    if (x->tag == y->tag)
        return mine != theirs;
    return (mine == 2) != (theirs == 2);
}

static uint8_t signed_count(agree *a, uint32_t player, uint32_t block) {
    const known_moves *k = agree_moves_at(a, player, block);
    return k == nullptr ? 0 : (uint8_t)bits_in(k->signed_mask);
}

static bool can_hear(const agree *a, uint32_t player) {
    const peer *p = &a->peers[player];
    return p->heard && a->clock - p->heard_clock <= DEAF_TICKS;
}

static void make_report(agree *a, report *r) {
    *r = (report){.count = ++a->report_count, .tick = a->tick, .next = a->next};
    uint32_t end = a->next;
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        if (p != a->me && !can_hear(a, p))
            r->deaf |= (uint8_t)(1u << p);
        const uint32_t last = (a->newest[p] + BLOCK_TICKS - 1) / BLOCK_TICKS;
        if (last > end)
            end = last;
    }
    for (uint32_t block = end; block < a->next + VOTERS_BLOCKS; ++block)
        if (agree_voting_on(a, block) != nullptr)
            end = block + 1;
    if (end > a->next + REPORT_BLOCKS_MAX)
        end = a->next + REPORT_BLOCKS_MAX;
    r->block_count = (uint8_t)(end - a->next);
    for (uint32_t i = 0; i < r->block_count; ++i) {
        const uint32_t block = a->next + i;
        block_report *b = &r->blocks[i];
        b->settled = block < a->last_block && a->log[block].here;
        for (uint32_t p = 0; p < PLAYERS; ++p)
            b->counts[p] = signed_count(a, p, block);
        const voting *v = agree_voting_on(a, block);
        b->voting = v != nullptr;
        if (v != nullptr)
            b->ballot = ballot_of(a, v, v->round);
    }
    // One after the other, the votes on every block that is done. If somebody
    // told us different things, this is where it shows.
    if (a->next_audit + AUDIT_LATEST < a->next)
        a->next_audit = a->next - AUDIT_LATEST;
    if (a->next_audit + AUDIT_AFTER < a->next) {
        const uint32_t block = a->next_audit++;
        const voting *v = agree_voting_on(a, block);
        if (v != nullptr) {
            r->has_audit = true;
            r->audit_block = block;
            r->audit = ballot_of(a, v, v->round);
        }
    }
}

void agree_hear_report(agree *a, uint32_t from, const report *r) {
    peer *p = &a->peers[from];
    if (p->heard && r->count <= p->report.count)
        return; // an old one, late or sent again
    p->report = *r;
    p->heard = true;
    p->fresh = true;
    p->heard_clock = a->clock;
}

// --- Packets -----------------------------------------------------------------

static void flush(agree *a, uint32_t to) {
    peer *p = &a->peers[to];
    if (p->packet_length != 0)
        a->setup.host.send(a->setup.host.context, to, p->packet, p->packet_length);
    p->packet_length = 0;
}

static void add(agree *a, uint32_t to, const writer *w) {
    const uint32_t length = (uint32_t)(w->at - w->start);
    if (w->full)
        return;
    peer *p = &a->peers[to];
    if (p->packet_length + length > AGREE_PACKET_BYTES)
        flush(a, to);
    memcpy(p->packet + p->packet_length, w->start, length);
    p->packet_length += length;
}

#define ADD(a, to, put, message)                                                                   \
    do {                                                                                           \
        uint8_t add_bytes_[MESSAGE_BYTES_MAX];                                                     \
        writer add_writer_ = {                                                                     \
            .start = add_bytes_, .at = add_bytes_, .end = add_bytes_ + sizeof add_bytes_};         \
        put(&add_writer_, message);                                                                \
        add(a, to, &add_writer_);                                                                  \
    } while (0)

// How long until an answer to something sent now can be here.
static uint32_t round_trip(const peer *p) {
    double ticks = ROUND_TRIP_GUESS;
    if (p->has_lead && p->report.has_lead)
        ticks = p->lead + p->report.lead / 16.0;
    if (ticks < ROUND_TRIP_MIN)
        ticks = ROUND_TRIP_MIN;
    if (ticks > ROUND_TRIP_MAX)
        ticks = ROUND_TRIP_MAX;
    return (uint32_t)ticks + SLACK_TICKS;
}

// Whether that player gets packets from `other`, as far as they said.
static bool hears(const peer *p, uint32_t other) {
    return (p->report.deaf >> other & 1) == 0;
}

static const block_report *report_on(const peer *p, uint32_t block) {
    static const block_report nothing = {0};
    static const block_report done = {.settled = true};
    if (block < p->report.next)
        return &done;
    if (block - p->report.next >= p->report.block_count)
        return &nothing;
    return &p->report.blocks[block - p->report.next];
}

// --- Moves -------------------------------------------------------------------

static void send_moves(agree *a, uint32_t to, uint32_t player, uint32_t block) {
    const known_moves *k = agree_moves_at(a, player, block);
    signed_moves m = {.block = block, .who = (uint8_t)player, .moves = {.mask = k->signed_mask}};
    for (uint32_t i = 0; i < BLOCK_TICKS; ++i)
        if ((k->signed_mask >> i & 1) != 0)
            m.moves.inputs[i] = k->moves.inputs[i];
    memcpy(m.signature, k->signature, SIGNATURE_BYTES);
    ADD(a, to, agree_put_moves, &m);
    told_moves *told = &a->peers[to].told[player][block % MOVES_RING];
    const uint8_t here = (uint8_t)bits_in(k->signed_mask);
    if (told->block != block || told->count != here)
        *told = (told_moves){.block = block, .count = here};
    told->times++;
    told->clock = a->clock;
}

// Whether nothing newer has come from a player for a moment. Then these may
// have been their last moves. Not everyone has them, and nobody will get them
// from that player any more, but a list without them would be refused.
static bool went_quiet(agree *a, uint32_t player) {
    if (player == a->me || a->newest[player] == 0)
        return false;
    const known_moves *last = agree_moves_at(a, player, (a->newest[player] - 1) / BLOCK_TICKS);
    return last != nullptr && a->clock - last->clock > QUIET_TICKS;
}

static bool moves_are_due(agree *a, uint32_t to, uint32_t player, uint32_t block) {
    const uint8_t here = signed_count(a, player, block);
    const peer *p = &a->peers[to];
    const block_report *theirs = report_on(p, block);
    if (here == 0 || theirs->settled || theirs->counts[player] >= here)
        return false;
    const told_moves *told = &p->told[player][block % MOVES_RING];
    const bool told_this = told->block == block && told->count == here;
    const bool direct = player == a->me || !hears(p, player);
    const uint32_t patience = round_trip(p);
    if (!told_this)
        return direct || went_quiet(a, player) ||
               a->clock - agree_moves_at(a, player, block)->clock > patience;
    // The moves of a finished block go out twice in a row: there is no later
    // packet that would have them too, if this one got lost.
    if (player == a->me && told->times < 2 && (block + 1) * BLOCK_TICKS < a->newest[player])
        return true;
    return a->clock - told->clock > patience;
}

static void talk_moves(agree *a, uint32_t to) {
    const peer *p = &a->peers[to];
    if (p->report.next + FAR_BEHIND < a->next) {
        // Just enough to set their clock by.
        if (a->newest[a->me] != 0) {
            const uint32_t block = (a->newest[a->me] - 1) / BLOCK_TICKS;
            if (signed_count(a, a->me, block) != 0)
                send_moves(a, to, a->me, block);
        }
        return;
    }
    uint32_t left = MOVES_AT_ONCE;
    for (uint32_t i = 0; i < PLAYERS; ++i) {
        const uint32_t player = (a->me + i) % PLAYERS; // my own first
        const uint32_t end = (a->newest[player] + BLOCK_TICKS - 1) / BLOCK_TICKS;
        uint32_t block = p->report.next > a->next ? p->report.next : a->next;
        for (; block < end && left > 0; ++block)
            if (moves_are_due(a, to, player, block)) {
                send_moves(a, to, player, block);
                left--;
            }
    }
}

void agree_show_moves(agree *a, uint32_t player, uint32_t block) {
    const uint8_t here = signed_count(a, player, block);
    for (uint32_t to = 0; to < PLAYERS; ++to) {
        const told_moves *told = &a->peers[to].told[player][block % MOVES_RING];
        const block_report *theirs = report_on(&a->peers[to], block);
        if (to == a->me || to == player || theirs->settled || theirs->counts[player] >= here ||
            (told->block == block && told->count == here))
            continue;
        send_moves(a, to, player, block);
    }
}

// --- Votes -------------------------------------------------------------------

// Whether a vote or proposal should go to a player whose report shows that they
// lack it. My own go out twice in a row: often every single one is needed, and
// a round trip is a long time to wait for one that got lost.
static bool is_due(const agree *a, const voting *v, const peer *p, uint32_t to, uint32_t by,
                   uint32_t clock, const uint32_t sent[PLAYERS], uint8_t *twice) {
    const bool mine = by == a->me;
    if (agree_without(a, WITHOUT_AGAIN))
        return mine && sent[to] == 0;
    if (sent[to] == 0 && (mine || !hears(p, by)))
        return true;
    if (mine && (*twice >> to & 1) == 0) {
        *twice |= (uint8_t)(1u << to);
        return true;
    }
    // Only the first open block holds up the match. Hurrying with all of them sends the more
    // the fuller a line is, and then nothing gets through in time any more, for good.
    uint32_t patience = round_trip(p);
    if (v->block == a->next && a->clock - v->clock > patience + STUCK_TICKS &&
        patience > HURRY_TICKS)
        patience = HURRY_TICKS;
    const uint32_t last = sent[to] > clock ? sent[to] : clock;
    return a->clock - last > patience;
}

static void send_vote(agree *a, voting *v, uint32_t round, uint32_t phase, uint32_t by, uint32_t to,
                      const uint8_t id[ID_BYTES]) {
    known_vote *known = &v->is[round].votes[phase][by];
    vote m = {
        .block = v->block, .round = (uint8_t)round, .phase = (uint8_t)phase, .who = (uint8_t)by};
    memcpy(m.id, id, ID_BYTES);
    memcpy(m.signature, agree_vote_for(known, id), SIGNATURE_BYTES);
    ADD(a, to, agree_put_vote, &m);
    known->sent[to] = a->clock;
}

static void send_proposal(agree *a, voting *v, uint32_t round, uint32_t to) {
    known_proposal *p = &v->is[round].proposal;
    ADD(a, to, agree_put_proposal, &p->is);
    p->sent[to] = a->clock;
    // It may rest on the first votes of an earlier round.
    for (uint32_t by = 0; p->is.valid_round != 0 && by < PLAYERS; ++by)
        if (by != to &&
            agree_vote_for(&v->is[p->is.valid_round - 1].votes[0][by], p->id) != nullptr)
            send_vote(a, v, p->is.valid_round - 1u, 0, by, to, p->id);
}

static void talk_round(agree *a, voting *v, uint32_t round, uint32_t to,
                       const ballot_report *theirs) {
    const peer *peer = &a->peers[to];
    voting_round *r = &v->is[round];
    const uint32_t keeper = agree_timekeeper(a, v->block, round);
    if (r->proposal.here && theirs->tag == 0 && keeper != to &&
        is_due(a, v, peer, to, keeper, r->proposal.clock, r->proposal.sent, &r->proposal.twice))
        send_proposal(a, v, round, to);
    for (uint32_t phase = 0; phase < 2; ++phase)
        for (uint32_t by = 0; by < PLAYERS; ++by) {
            known_vote *vote = &r->votes[phase][by];
            const bool lacks = ((theirs->yes[phase] | theirs->no[phase]) >> by & 1) == 0;
            if (vote->here && lacks && by != to &&
                is_due(a, v, peer, to, by, vote->clock, vote->sent, &vote->twice))
                send_vote(a, v, round, phase, by, to, vote->id);
        }
}

// If they were told something else than I was, they should see it: two
// signatures that clash are the proof that somebody cheats. Once is enough.
static void show_clashes(agree *a, voting *v, uint32_t to, const ballot_report *theirs) {
    if (theirs->round >= v->rounds || agree_without(a, WITHOUT_AGAIN))
        return;
    voting_round *r = &v->is[theirs->round];
    const ballot_report mine = ballot_of(a, v, theirs->round);
    if (r->proposal.here && theirs->tag != 0 && theirs->tag != mine.tag &&
        r->proposal.sent[to] == 0)
        send_proposal(a, v, theirs->round, to);
    for (uint32_t phase = 0; phase < 2; ++phase)
        for (uint32_t by = 0; by < PLAYERS; ++by)
            if (by != to && r->votes[phase][by].sent[to] == 0 &&
                votes_clash(&mine, theirs, phase, by))
                send_vote(a, v, theirs->round, phase, by, to, r->votes[phase][by].id);
}

static void talk_votes(agree *a, uint32_t to) {
    const peer *p = &a->peers[to];
    for (uint32_t block = a->next; block < a->next + VOTERS_BLOCKS; ++block) {
        voting *v = agree_voting_on(a, block);
        const block_report *report = report_on(p, block);
        if (v == nullptr || v->settled || report->settled)
            continue;
        const ballot_report nothing = {.round = v->round};
        const ballot_report *theirs = report->voting ? &report->ballot : &nothing;
        // The round they are in, and mine if they are behind. Older ones
        // can't help them any more.
        if (theirs->round < v->rounds)
            talk_round(a, v, theirs->round, to, theirs);
        if (theirs->round < v->round)
            talk_round(a, v, v->round, to, &nothing);
        show_clashes(a, v, to, theirs);
    }
    if (!p->report.has_audit)
        return;
    voting *v = agree_voting_on(a, p->report.audit_block);
    if (v != nullptr && v->settled)
        show_clashes(a, v, to, &p->report.audit);
}

// --- The rest ----------------------------------------------------------------

// Settled blocks, with their votes, for somebody who has fallen behind. Only a
// new report can start this, and not too often: otherwise a few old packets,
// sent again and again, would make everyone flood that player.
static void talk_settled(agree *a, uint32_t to) {
    peer *p = &a->peers[to];
    if (!p->heard || !can_hear(a, to) ||
        (p->burst_clock != NEVER && a->clock - p->burst_clock < BURST_TICKS))
        return;
    // Not only up to my own first open block: a later one may be settled here
    // and still be stuck there.
    uint32_t end = a->next + VOTERS_BLOCKS;
    if (end > a->last_block)
        end = a->last_block;
    uint32_t left = BURST_BLOCKS;
    for (uint32_t block = p->report.next; block < end && left > 0; ++block) {
        const settled_block *s = &a->log[block];
        if (!s->here || a->clock - s->clock <= SETTLED_OLD || report_on(p, block)->settled)
            continue;
        // It may still be on its way.
        if (p->settled_sent[block] != 0 && a->clock - p->settled_sent[block] <= round_trip(p))
            continue;
        ADD(a, to, agree_put_settled, &s->is);
        p->settled_sent[block] = p->burst_clock = a->clock;
        left--;
    }
}

static void talk_state(agree *a, uint32_t to) {
    peer *p = &a->peers[to];
    if (p->state_clock != NEVER && a->clock - p->state_clock < STATE_TICKS)
        return;
    const known_states *newest = nullptr;
    for (uint32_t i = 0; i < STATES_RING; ++i) {
        const known_states *s = &a->states[i];
        if (s->checkpoint != NEVER && (s->signed_by >> a->me & 1) != 0 &&
            (newest == nullptr || s->checkpoint > newest->checkpoint))
            newest = s;
    }
    if (newest == nullptr)
        return;
    signed_state m = {.checkpoint = newest->checkpoint,
                      .who = (uint8_t)a->me,
                      .attempt = newest->attempts[a->me],
                      .hash = newest->hashes[a->me]};
    memcpy(m.signature, newest->signatures[a->me], SIGNATURE_BYTES);
    ADD(a, to, agree_put_state, &m);
    p->state_clock = a->clock;
}

static bool have_seat(const agree *a) {
    const seat_history *seats = &a->seats[a->me];
    for (uint32_t i = 0; i < seats->count; ++i)
        if (memcmp(seats->is[i].key, a->setup.my_key, KEY_BYTES) == 0)
            return true;
    return false;
}

void agree_talk(agree *a) {
    a->talk_clock = a->clock;
    report r;
    make_report(a, &r);

    bool ask = false;
    if (!have_seat(a)) {
        if (!a->my_request_signed && a->my_request.seat == NOBODY) {
            a->my_request.seat = (uint8_t)a->me;
            memcpy(a->my_request.key, a->setup.my_key, KEY_BYTES);
            const statement s = agree_seat_statement((uint8_t)a->me);
            agree_ask_signature(a, &s, nullptr);
        }
        ask = a->my_request_signed && a->clock - a->request_clock >= REQUEST_TICKS;
        if (ask)
            a->request_clock = a->clock;
    }
    uint8_t show = 0; // proofs
    for (uint32_t p = 0; p < PLAYERS; ++p)
        if (agree_has_proof(a, p) &&
            (a->proof_clock[p] == NEVER || a->clock - a->proof_clock[p] >= PROOF_TICKS)) {
            show |= (uint8_t)(1u << p);
            a->proof_clock[p] = a->clock;
        }

    for (uint32_t to = 0; to < PLAYERS; ++to) {
        if (to == a->me)
            continue;
        const peer *p = &a->peers[to];
        r.has_lead = p->has_lead;
        r.lead = (int32_t)(p->lead * 16.0);
        // The report comes first, before anything that is waiting already.
        uint8_t waiting[AGREE_PACKET_BYTES];
        const uint32_t length = p->packet_length;
        memcpy(waiting, p->packet, length);
        a->peers[to].packet_length = 0;
        ADD(a, to, agree_put_report, &r);
        if (length != 0) {
            const writer w = {.start = waiting, .at = waiting + length, .end = waiting + length};
            add(a, to, &w);
        }
        talk_moves(a, to);
        talk_votes(a, to);
        talk_settled(a, to);
        talk_state(a, to);
        for (uint32_t who = 0; who < PLAYERS; ++who)
            if ((show >> who & 1) != 0)
                ADD(a, to, agree_put_proof, &a->proofs[who]);
        if (ask)
            ADD(a, to, agree_put_seat, &a->my_request);
        flush(a, to);
    }
}
