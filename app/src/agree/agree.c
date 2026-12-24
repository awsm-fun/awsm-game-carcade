// agree.c — see agree.h. Here: the calls, time, the inbox, and who is who.

#include "agree/agree.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "agree/internal.h"
#include "agree/wire.h"
#include "monocypher-ed25519.h"

constexpr double TICK_MS = 1000.0 / (double)AGREE_TICKS_PER_SECOND;
constexpr double SLEPT_TICKS = 30.0; // after a longer gap, skip ahead instead of playing it all
constexpr double LEAD_JUMP = 12.0;   // a lead that is this far off isn't noise: take it as it is

enum {
    STEP_TICKS_MAX = 8,     // ticks of the clock in one call; what is left waits for the next
    SIGN_TICKS = 15,        // no answer for this long: ask again
    SIGN_TICKS_MAX = 60,    // and then twice as long each time, up to this
    LEAP_BEHIND = 9,        // this far behind the others, too
    LEAP_PAUSE = 90,        // but not again before the new clock has settled in
    READ_MAX = 256,         // messages read from one player in one step
    ALONE_TICKS = 120,      // somebody late who hears only one player joins in after this
    ANSWER_TICKS = 30,      // after a leap, others need this long to answer the new clock
    CATCHING_UP_TICKS = 12, // this far behind, nobody can drive: press nothing
};

// --- Who is who --------------------------------------------------------------

bool agree_is_signed(agree *a, const uint8_t key[KEY_BYTES], const statement *s,
                     const uint8_t signature[SIGNATURE_BYTES]) {
    if (agree_without(a, WITHOUT_SIGN))
        return true;
    uint8_t bytes[SIGNED_BYTES];
    agree_statement_to_sign(s, a->setup.match, bytes);
    a->checks_left--;
    if (a->setup.host.verify(a->setup.host.context, key, signature, bytes, sizeof bytes))
        return true;
    a->status.forged++;
    return false;
}

static void ask_for(agree *a, request *r);

// Whether nobody needs it any more.
static bool is_too_late(const agree *a, const request *r) {
    switch (r->is.kind) {
    case STATEMENT_MOVES:
    case STATEMENT_PROPOSAL:
    case STATEMENT_VOTE:
        return r->is.block < a->next;
    case STATEMENT_STATE:
        return (r->is.block + STATES_RING / 2) * CHECKPOINT_BLOCKS < a->next;
    default:
        return false;
    }
}

void agree_ask_signature(agree *a, const statement *s, const proposal *p) {
    // Never in the place of one that is still needed: nobody would ask for that again, and
    // without a vote the match can stand still for good. There is room for all of them.
    for (uint32_t i = 0; i < REQUESTS_MAX; ++i) {
        const request *old = &a->requests[a->next_ticket % REQUESTS_MAX];
        if (!old->here || is_too_late(a, old))
            break;
        a->next_ticket++;
    }
    const uint32_t ticket = a->next_ticket++;
    request *r = &a->requests[ticket % REQUESTS_MAX];
    r->here = true;
    r->ticket = ticket;
    r->wait = SIGN_TICKS;
    r->is = *s;
    if (p != nullptr)
        r->proposal = *p;
    ask_for(a, r);
}

static void ask_for(agree *a, request *r) {
    r->clock = a->clock;
    const statement *s = &r->is;
    uint8_t bytes[SIGNED_BYTES];
    agree_statement_to_sign(s, a->setup.match, bytes);
    // Only these can clash with something said before.
    const bool can_clash =
        s->kind == STATEMENT_MOVES || s->kind == STATEMENT_PROPOSAL || s->kind == STATEMENT_VOTE;
    a->setup.host.sign(a->setup.host.context, r->ticket, can_clash ? s->block : 0, bytes,
                       sizeof bytes);
}

const seating *agree_seat_at(const agree *a, uint32_t player, uint32_t block) {
    const seat_history *seats = &a->seats[player];
    for (uint32_t i = seats->count - 1; i > 0; --i)
        if (seats->is[i].from <= block)
            return &seats->is[i];
    return &seats->is[0];
}

bool agree_my_seat_at(const agree *a, uint32_t block) {
    return memcmp(agree_seat_at(a, a->me, block)->key, a->setup.my_key, KEY_BYTES) == 0;
}

bool agree_is_out(const agree *a, uint32_t player, uint32_t block) {
    const seating *s = agree_seat_at(a, player, block);
    return s->out != NEVER && s->out + VOTERS_BLOCKS <= block;
}

bool agree_voters_of(agree *a, uint32_t block, uint8_t *voters) {
    const uint32_t entry = block % VOTES_RING;
    if (a->voters_of[entry] == block) {
        *voters = a->voters_are[entry];
        return true;
    }
    if (block >= a->next + VOTERS_BLOCKS)
        return false;
    // Whoever has moved in the last blocks that count, or everyone while there
    // are too few to go by. A block counts if most players were there: when all
    // of them sleep, the list has to stay as it is. It would run empty, or get
    // down to one player, who could then settle whatever they like.
    uint8_t moved = 0;
    uint32_t seen = 0;
    for (uint32_t b = block < VOTERS_BLOCKS ? 0 : block - VOTERS_BLOCKS + 1;
         b > 0 && seen < AWAY_BLOCKS; --b) {
        uint8_t here = 0;
        for (uint32_t p = 0; p < PLAYERS; ++p)
            if (a->log[b - 1].is.value.moves[p].mask != 0)
                here |= (uint8_t)(1u << p);
        if (bits_in(here) < MOST_PLAYERS)
            continue;
        seen++;
        // What the seat's last owner did doesn't make somebody new a voter: they
        // may never show up, and then nobody could do without them.
        for (uint32_t p = 0; p < PLAYERS; ++p)
            if (b - 1 >= agree_seat_at(a, p, block)->from)
                moved |= here & (uint8_t)(1u << p);
    }
    if (seen < AWAY_BLOCKS)
        moved = (1 << PLAYERS) - 1;
    uint8_t list = 0;
    for (uint32_t p = 0; p < PLAYERS; ++p)
        if ((moved >> p & 1) != 0 && !agree_is_out(a, p, block))
            list |= (uint8_t)(1u << p);
    a->voters_of[entry] = block;
    a->voters_are[entry] = list;
    *voters = list;
    return true;
}

bool agree_seat_is_open(agree *a, uint32_t seat, uint32_t block) {
    uint8_t voters;
    if (!agree_voters_of(a, block, &voters) || (voters >> seat & 1) != 0)
        return false;
    // Whoever got it last has some time to show up.
    const seat_history *seats = &a->seats[seat];
    return seats->count < 2 ||
           (seats->count < SEATINGS_MAX &&
            seats->is[seats->count - 1].from + AWAY_BLOCKS + VOTERS_BLOCKS < block);
}

static bool key_is_known(const agree *a, const uint8_t key[KEY_BYTES]) {
    for (uint32_t p = 0; p < PLAYERS; ++p)
        for (uint32_t i = 0; i < a->seats[p].count; ++i)
            if (memcmp(a->seats[p].is[i].key, key, KEY_BYTES) == 0)
                return true;
    return false;
}

bool agree_request_fits(agree *a, uint32_t seat, const uint8_t key[KEY_BYTES], uint32_t block) {
    // No key sits twice: not back in after being thrown out, not in two seats.
    return agree_seat_is_open(a, seat, block) && !key_is_known(a, key);
}

// My clock, with the time I was asleep.
static uint32_t real_clock(const agree *a) {
    return a->clock + a->slept;
}

static bool is_newest(const agree *a, uint32_t seat, const uint8_t key[KEY_BYTES]) {
    return agree_without(a, WITHOUT_INVITE) ||
           (a->has_invited[seat] && memcmp(a->invited[seat], key, KEY_BYTES) == 0);
}

// An invitation doesn't count for ever: whose seat it was may be back, and the next time they are
// away, a cheat could propose the newcomer of long ago.
bool agree_is_invited(const agree *a, uint32_t seat, const uint8_t key[KEY_BYTES], uint32_t ticks) {
    return is_newest(a, seat, key) &&
           (real_clock(a) - a->invited_at[seat] <= ticks || agree_without(a, WITHOUT_INVITE));
}

void agree_invite(agree *a, uint32_t seat, const uint8_t key[AGREE_KEY_BYTES]) {
    if (seat >= PLAYERS)
        return;
    a->has_invited[seat] = true;
    memcpy(a->invited[seat], key, KEY_BYTES);
    a->invited_at[seat] = real_clock(a);
    // Whoever came before them didn't get the seat in time.
    if (a->has_asked[seat] && memcmp(a->asked[seat].key, key, KEY_BYTES) != 0)
        a->has_asked[seat] = false;
}

// --- Cheats ------------------------------------------------------------------

// A proof against somebody who is out already, or whose seat has gone to
// somebody else, is of no more use, and makes room for the next one.
bool agree_has_proof(const agree *a, uint32_t player) {
    if (!a->has_proof[player])
        return false;
    const seating *about = agree_seat_at(a, player, a->proofs[player].said[0].block);
    return about->out == NEVER && about >= agree_seat_at(a, player, a->next);
}

void agree_caught(agree *a, const statement *a_said, const uint8_t a_signature[SIGNATURE_BYTES],
                  const statement *b_said, const uint8_t b_signature[SIGNATURE_BYTES]) {
    const uint32_t who = a_said->who;
    // Who has the seat further on isn't settled yet, so it may turn out to be a
    // proof against somebody else.
    if (who == a->me || a_said->block >= a->next + VOTERS_BLOCKS || agree_has_proof(a, who) ||
        agree_seat_at(a, who, a_said->block)->out != NEVER)
        return;
    proof *p = &a->proofs[who];
    p->said[0] = *a_said;
    p->said[1] = *b_said;
    memcpy(p->signatures[0], a_signature, SIGNATURE_BYTES);
    memcpy(p->signatures[1], b_signature, SIGNATURE_BYTES);
    a->has_proof[who] = true;
    a->proof_clock[who] = NEVER;
}

bool agree_proof_holds(agree *a, const proof *p) {
    if (p->said[0].who >= PLAYERS || !agree_statements_conflict(&p->said[0], &p->said[1]))
        return false;
    const uint8_t *key = agree_seat_at(a, p->said[0].who, p->said[0].block)->key;
    return agree_is_signed(a, key, &p->said[0], p->signatures[0]) &&
           agree_is_signed(a, key, &p->said[1], p->signatures[1]);
}

static void hear_proof(agree *a, const proof *p) {
    const uint32_t who = p->said[0].who;
    // Who has the seat further on isn't settled yet.
    if (who >= PLAYERS || who == a->me || p->said[0].block >= a->next + VOTERS_BLOCKS ||
        agree_has_proof(a, who) || agree_seat_at(a, who, p->said[0].block)->out != NEVER ||
        !agree_proof_holds(a, p))
        return;
    a->proofs[who] = *p;
    a->has_proof[who] = true;
    a->proof_clock[who] = a->clock;
}

static void hear_seat(agree *a, const seat_request *m) {
    // A request whose key has got a seat by now is done with.
    if ((a->has_asked[m->seat] && !key_is_known(a, a->asked[m->seat].key)) ||
        key_is_known(a, m->key) || !is_newest(a, m->seat, m->key))
        return;
    const statement s = agree_seat_statement(m->seat);
    if (!agree_is_signed(a, m->key, &s, m->signature))
        return;
    a->asked[m->seat] = *m;
    a->has_asked[m->seat] = true;
}

// --- Moves -------------------------------------------------------------------

known_moves *agree_moves_at(agree *a, uint32_t player, uint32_t block) {
    known_moves *k = &a->moves[player][block % MOVES_RING];
    return k->block == block ? k : nullptr;
}

// The place for a block's moves, emptied if another block was there.
static known_moves *moves_for(agree *a, uint32_t player, uint32_t block) {
    known_moves *k = &a->moves[player][block % MOVES_RING];
    if (k->block != block)
        *k = (known_moves){.block = block};
    return k;
}

void agree_forget_moves(agree *a, uint32_t player, uint32_t block) {
    for (uint32_t i = 0; i < MOVES_RING; ++i)
        if (a->moves[player][i].block != NEVER && a->moves[player][i].block >= block)
            a->moves[player][i].block = NEVER;
    if (a->newest[player] > block * BLOCK_TICKS)
        a->newest[player] = block * BLOCK_TICKS;
    a->newest_input[player] = (agree_input){0};
}

static bool in_reach(const agree *a, uint32_t block) {
    return block + 1 >= a->next && block < a->next + MOVES_RING - 1 && block < a->last_block;
}

// Whether everything in `m` is here already, signed.
static bool have_moves(agree *a, const signed_moves *m) {
    const known_moves *k = agree_moves_at(a, m->who, m->block);
    if (k == nullptr)
        return false;
    moves known = k->moves;
    known.mask = k->signed_mask;
    return agree_moves_contain(&known, &m->moves);
}

bool agree_moves_are_right(agree *a, const signed_moves *m) {
    // Only the very same moves with the very same signature need no second look.
    const known_moves *k = agree_moves_at(a, m->who, m->block);
    if (have_moves(a, m) && k->signed_mask == m->moves.mask &&
        memcmp(k->signature, m->signature, SIGNATURE_BYTES) == 0)
        return true;
    if (a->setup.game.legal != nullptr)
        for (int i = 0; i < BLOCK_TICKS; ++i)
            if ((m->moves.mask >> i & 1) != 0 && !a->setup.game.legal(&m->moves.inputs[i])) {
                a->status.illegal++;
                return false;
            }
    const statement s = agree_moves_statement(m->block, m->who, &m->moves);
    return agree_is_signed(a, agree_seat_at(a, m->who, m->block)->key, &s, m->signature);
}

bool agree_hear_moves(agree *a, const signed_moves *m, uint32_t arrived) {
    if (!in_reach(a, m->block))
        return false;
    // Most of what arrives is here already. No need to check it twice.
    if (have_moves(a, m))
        return true;
    if (!agree_moves_are_right(a, m))
        return false;
    agree_take_moves(a, m, arrived);
    return true;
}

void agree_take_moves(agree *a, const signed_moves *m, uint32_t arrived) {
    if (!in_reach(a, m->block) || have_moves(a, m))
        return;
    known_moves *k = agree_moves_at(a, m->who, m->block);
    if (m->who == a->me && agree_my_seat_at(a, m->block)) {
        // From before I reloaded. `signed_before` should have covered it.
        if (m->block >= a->press_from)
            a->press_from = m->block + 1;
        if (k != nullptr && k->moves.mask != 0)
            return;
    }
    if (k != nullptr && !agree_moves_contain(&m->moves, &k->moves)) {
        const statement before = agree_moves_statement(m->block, m->who, &k->moves);
        const statement now = agree_moves_statement(m->block, m->who, &m->moves);
        agree_caught(a, &before, k->signature, &now, m->signature);
        return;
    }

    k = moves_for(a, m->who, m->block);
    const uint8_t added = m->moves.mask & (uint8_t)~k->moves.mask;
    k->moves = m->moves;
    k->signed_mask = m->moves.mask;
    memcpy(k->signature, m->signature, SIGNATURE_BYTES);
    k->clock = a->clock;
    uint32_t check_from = m->block * BLOCK_TICKS;
    for (uint32_t i = 0; i < BLOCK_TICKS; ++i) {
        if ((added >> i & 1) == 0)
            continue;
        k->arrived[i] = arrived;
        const uint32_t tick = m->block * BLOCK_TICKS + i;
        if (tick >= a->newest[m->who]) {
            // Ticks skipped in between were guessed, and now turn out empty.
            if (a->newest[m->who] < check_from)
                check_from = a->newest[m->who];
            a->newest[m->who] = tick + 1;
            a->newest_input[m->who] = m->moves.inputs[i];
        }
    }
    agree_play_check(a, check_from, (m->block + 1) * BLOCK_TICKS);
}

// Asks for a signature under my moves in a block, if there are new ones.
static void sign_moves(agree *a, uint32_t block) {
    known_moves *mine = agree_moves_at(a, a->me, block);
    if (mine == nullptr || block < a->press_from || mine->asked_mask == mine->moves.mask)
        return;
    mine->asked_mask = mine->moves.mask;
    const statement s = agree_moves_statement(block, (uint8_t)a->me, &mine->moves);
    agree_ask_signature(a, &s, nullptr);
}

// What this player does in the tick that is due.
static void press(agree *a, agree_input input) {
    const uint32_t block = a->tick / BLOCK_TICKS;
    const uint32_t place = a->tick % BLOCK_TICKS;
    if (a->tick >= a->setup.last_tick || block < a->press_from || !agree_my_seat_at(a, block))
        return;
    if (a->tick > a->game_tick + CATCHING_UP_TICKS ||
        (a->setup.game.legal != nullptr && !a->setup.game.legal(&input)))
        input = (agree_input){0};
    known_moves *k = moves_for(a, a->me, block);
    k->moves.mask |= (uint8_t)(1u << place);
    k->moves.inputs[place] = input;
    k->arrived[place] = a->tick;
    k->clock = a->clock;
    a->newest[a->me] = a->tick + 1;
    a->newest_input[a->me] = input;
    if ((a->tick + 1) % TALK_TICKS == 0)
        sign_moves(a, block);
}

static void moves_signed(agree *a, const statement *s, const uint8_t signature[SIGNATURE_BYTES]) {
    known_moves *k = agree_moves_at(a, a->me, s->block);
    if (k == nullptr || (s->mask & ~k->moves.mask) != 0 ||
        bits_in(s->mask) <= bits_in(k->signed_mask))
        return;
    k->signed_mask = s->mask;
    memcpy(k->signature, signature, SIGNATURE_BYTES);
    agree_talk(a); // this is what the others are waiting for
}

// Where every vote is needed, one signature that never comes would stop the
// match. Asking again is safe: it is for exactly the same bytes. A page that is busy
// for longer isn't flooded with it.
static void ask_again(agree *a) {
    while (a->first_ticket != a->next_ticket && !a->requests[a->first_ticket % REQUESTS_MAX].here)
        a->first_ticket++;
    for (uint32_t ticket = a->first_ticket; ticket != a->next_ticket; ++ticket) {
        request *r = &a->requests[ticket % REQUESTS_MAX];
        if (!r->here || r->ticket != ticket || a->clock - r->clock <= r->wait)
            continue;
        if (is_too_late(a, r)) {
            r->here = false;
            continue;
        }
        r->wait = r->wait * 2 < SIGN_TICKS_MAX ? r->wait * 2 : SIGN_TICKS_MAX;
        ask_for(a, r);
    }
}

// --- Time --------------------------------------------------------------------

static void set_tick(agree *a, uint32_t to) {
    for (uint32_t p = 0; p < PLAYERS; ++p)
        a->peers[p].lead += (double)to - (double)a->tick;
    a->tick = to;
}

static void leap(agree *a, uint32_t to) {
    if (a->tick > 0)
        sign_moves(a, (a->tick - 1) / BLOCK_TICKS); // the last ones before the gap
    set_tick(a, to);
    a->leapt = true;
    a->leap_clock = a->clock;
    // What the others say about my clock is about the old one.
    for (uint32_t p = 0; p < PLAYERS; ++p)
        a->peers[p].has_offset = false;
}

// Puts `values` in order. There are never more than four.
static void sort(double *values, uint32_t count) {
    for (uint32_t i = 1; i < count; ++i)
        for (uint32_t j = i; j > 0 && values[j] < values[j - 1]; --j) {
            const double x = values[j];
            values[j] = values[j - 1];
            values[j - 1] = x;
        }
}

// Leans towards the middle of what everyone's clock says.
static void follow_others(agree *a) {
    uint8_t voters = (1 << PLAYERS) - 1;
    agree_voters_of(a, a->next, &voters);
    double offsets[PLAYERS];
    uint32_t count = 0;
    for (uint32_t p = 0; p < PLAYERS; ++p)
        if (p != a->me && a->peers[p].has_offset && (voters >> p & 1) != 0)
            offsets[count++] = a->peers[p].offset;
    if (count == 0)
        return;
    // One player alone may be lying, and a clock can't leap back. If there are
    // more, wait until a second one has been heard.
    const uint32_t others = bits_in(voters & ~(1u << a->me));
    const bool enough = count > 1 || others < 2;
    offsets[count++] = 0.0;
    sort(offsets, count);
    const double middle = (offsets[(count - 1) / 2] + offsets[count / 2]) / 2.0;
    a->slew = middle * -0.03;
    if (a->slew > 0.1)
        a->slew = 0.1;
    if (a->slew < -0.1)
        a->slew = -0.1;
    if (enough && middle < -LEAP_BEHIND && (!a->leapt || a->clock - a->leap_clock > LEAP_PAUSE))
        leap(a, a->tick + (uint32_t)(-middle + 0.5));
}

// Somebody late: listens for a while, then takes the others' time as it is.
static void try_to_join(agree *a) {
    double leads[PLAYERS];
    uint32_t count = 0;
    for (uint32_t p = 0; p < PLAYERS; ++p)
        if (p != a->me && a->peers[p].has_lead)
            leads[count++] = a->peers[p].lead;
    if (count == 0)
        return;
    if (a->first_heard == NEVER)
        a->first_heard = a->clock;
    const uint32_t listened = a->clock - a->first_heard;
    if (listened < (count > 1 ? LISTEN_TICKS : ALONE_TICKS))
        return;
    sort(leads, count);
    // The middle one, so that a single liar can't decide it. Of two, the one
    // that is less far ahead: a clock can leap forward later, but not back.
    const double lead = leads[count / 2];
    a->joining = false;
    leap(a, lead < 0.0 ? a->tick + (uint32_t)-lead : a->tick);
}

static void one_tick(agree *a, agree_input input) {
    a->clock++;
    if (a->joining)
        try_to_join(a);
    else
        follow_others(a);
    if (a->tick < a->next * BLOCK_TICKS && a->joining)
        set_tick(a, a->next * BLOCK_TICKS);
    else if (a->tick < a->next * BLOCK_TICKS)
        leap(a, a->next * BLOCK_TICKS);
    a->held = a->joining || a->tick > a->next * BLOCK_TICKS + AHEAD_MAX;
    if (!a->held) {
        press(a, input);
        a->tick++;
    } else {
        for (uint32_t p = 0; p < PLAYERS; ++p)
            a->peers[p].lead -= 1.0; // they go on without me
    }
    agree_vote_begin_due(a);
    ask_again(a);
}

// --- The inbox ---------------------------------------------------------------

void agree_receive(agree *a, uint32_t from, const uint8_t *bytes, uint32_t length) {
    if (from >= PLAYERS || from == a->me)
        return;
    if (length == 0 || length > AGREE_PACKET_BYTES) {
        a->status.nonsense++;
        return;
    }
    peer *p = &a->peers[from];
    if (p->inbox_count == INBOX_PACKETS) {
        // Whoever floods me loses their own oldest packets, nobody else's.
        p->inbox_first = (p->inbox_first + 1) % INBOX_PACKETS;
        p->inbox_count--;
        p->read = 0;
        p->shown = 0;
        p->fresh = false;
        a->status.dropped++;
    }
    inbox_packet *packet = &p->inbox[(p->inbox_first + p->inbox_count) % INBOX_PACKETS];
    p->inbox_count++;
    packet->tick = a->tick;
    packet->clock = a->clock;
    packet->length = length;
    memcpy(packet->bytes, bytes, length);
}

static double within(double value, double most) {
    return value > most ? most : value < -most ? -most : value;
}

// Everything in a packet has been read: what does it say about their clock?
static void packet_read(agree *a, peer *p) {
    const inbox_packet *packet = &p->inbox[p->inbox_first];
    if (p->fresh) {
        // The time on signed moves can't be made up as easily as a claim.
        // And nobody can be far past the end, whatever they claim.
        const uint32_t end = a->setup.last_tick + AHEAD_MAX;
        uint32_t theirs = p->shown != 0 ? p->shown : p->report.tick;
        if (theirs > end)
            theirs = end;
        const double says = within(p->report.lead / 16.0, (double)end);
        // My clock may have jumped since the packet came in.
        const double mine = (double)a->tick - (double)(a->clock - packet->clock);
        const double lead = mine - (double)theirs;
        const double change = lead - p->lead;
        if (!p->has_lead || change > LEAD_JUMP || change < -LEAD_JUMP)
            p->lead = lead;
        else
            p->lead += change * 0.1;
        p->has_lead = true;
        if (p->report.has_lead && (!a->leapt || a->clock - a->leap_clock > ANSWER_TICKS)) {
            // Both leads have the travel time in them, so it cancels out.
            p->offset = (p->lead - says) / 2.0;
            p->has_offset = true;
        }
    }
    p->inbox_first = (p->inbox_first + 1) % INBOX_PACKETS;
    p->inbox_count--;
    p->read = 0;
    p->shown = 0;
    p->fresh = false;
}

static bool read_message(agree *a, uint32_t from, reader *r, uint32_t arrived) {
    peer *p = &a->peers[from];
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
    switch (agree_get_kind(r)) {
    case MESSAGE_REPORT:
        if (!agree_get_report(r, &m.report))
            return false;
        agree_hear_report(a, from, &m.report);
        return true;
    case MESSAGE_MOVES:
        if (!agree_get_moves(r, &m.moves))
            return false;
        if (agree_hear_moves(a, &m.moves, arrived) && m.moves.who == from) {
            const uint32_t end =
                m.moves.block * BLOCK_TICKS + 32u - (uint32_t)__builtin_clz(m.moves.moves.mask);
            if (end > p->shown)
                p->shown = end;
        }
        return true;
    case MESSAGE_PROPOSAL:
        if (!agree_get_proposal(r, &m.proposal))
            return false;
        agree_hear_proposal(a, &m.proposal, arrived);
        return true;
    case MESSAGE_VOTE:
        if (!agree_get_vote(r, &m.vote))
            return false;
        agree_hear_vote(a, &m.vote);
        return true;
    case MESSAGE_SETTLED:
        if (!agree_get_settled(r, &m.settled))
            return false;
        agree_hear_settled(a, &m.settled);
        return true;
    case MESSAGE_PROOF:
        if (!agree_get_proof(r, &m.proof))
            return false;
        hear_proof(a, &m.proof);
        return true;
    case MESSAGE_STATE:
        if (!agree_get_state(r, &m.state))
            return false;
        agree_hear_state(a, &m.state);
        return true;
    case MESSAGE_SEAT:
        if (!agree_get_seat(r, &m.seat))
            return false;
        hear_seat(a, &m.seat);
        return true;
    default:
        return false;
    }
}

// One message from each player in turn, so that nobody can crowd out the rest.
static void read_inboxes(agree *a) {
    bool more = true;
    for (uint32_t turn = 0; more && turn < READ_MAX; ++turn) {
        more = false;
        for (uint32_t from = 0; from < PLAYERS && a->checks_left > 0; ++from) {
            peer *p = &a->peers[from];
            if (p->inbox_count == 0)
                continue;
            more = true;
            const inbox_packet *packet = &p->inbox[p->inbox_first];
            reader r = {.at = packet->bytes + p->read, .end = packet->bytes + packet->length};
            if (!read_message(a, from, &r, packet->tick)) {
                a->status.nonsense++;
                r.at = r.end; // no telling where the next message starts
            }
            p->read = (uint32_t)(r.at - packet->bytes);
            if (r.at == r.end)
                packet_read(a, p);
        }
    }
}

// --- The calls ---------------------------------------------------------------

agree *agree_create(const agree_setup *setup) {
    if (setup->me >= PLAYERS || setup->last_tick == 0 || setup->last_tick % CHECKPOINT_TICKS != 0 ||
        setup->last_tick > AGREE_BLOCKS_MAX * BLOCK_TICKS)
        return nullptr;
    agree *a = calloc(1, sizeof *a);
    if (a == nullptr)
        return nullptr;
    a->setup = *setup;
    a->me = setup->me;
    a->last_block = setup->last_tick / BLOCK_TICKS;
    a->joining = setup->late;
    a->vote_from = a->press_from = setup->signed_before;
    a->my_request.seat = NOBODY;
    a->first_heard = NEVER;
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        a->seats[p].count = 1;
        memcpy(a->seats[p].is[0].key, setup->keys[p], KEY_BYTES);
        a->seats[p].is[0].out = NEVER;
        for (uint32_t i = 0; i < MOVES_RING; ++i)
            a->moves[p][i].block = NEVER;
        agree_connected(a, p);
    }
    for (uint32_t i = 0; i < VOTES_RING; ++i)
        a->voters_of[i] = a->votings[i].block = NEVER;
    agree_play_init(a);
    return a;
}

void agree_destroy(agree *a) {
    free(a);
}

void agree_connected(agree *a, uint32_t player) {
    if (player >= PLAYERS)
        return;
    peer *p = &a->peers[player];
    p->inbox_first = p->inbox_count = 0;
    p->read = p->shown = 0;
    p->fresh = p->heard = false;
    p->has_lead = p->has_offset = false;
    p->report = (report){0};
    memset(p->settled_sent, 0, sizeof p->settled_sent);
    p->burst_clock = p->state_clock = NEVER;
    for (uint32_t of = 0; of < PLAYERS; ++of)
        for (uint32_t i = 0; i < MOVES_RING; ++i)
            p->told[of][i] = (told_moves){.block = NEVER};
    for (uint32_t i = 0; i < VOTES_RING; ++i) {
        voting *v = &a->votings[i];
        for (uint32_t round = 0; round < v->rounds; ++round) {
            v->is[round].proposal.sent[player] = 0;
            for (uint32_t phase = 0; phase < 2; ++phase)
                for (uint32_t by = 0; by < PLAYERS; ++by)
                    v->is[round].votes[phase][by].sent[player] = 0;
        }
    }
}

void agree_step(agree *a, double now_ms, agree_input input) {
    a->checks_left = AGREE_STEP_CHECKS;
    a->ticks_left = AGREE_STEP_TICKS;
    a->status.rewound = 0;
    a->status.played = 0;
    if (!a->started) {
        a->started = true;
        a->last_ms = now_ms;
    }
    const double passed = now_ms - a->last_ms;
    a->last_ms = now_ms;
    if (passed > 0.0)
        a->owed += passed / TICK_MS * (1.0 + a->slew);
    if (a->owed > SLEPT_TICKS) {
        // Asleep, or hidden. My own clock says for how long.
        if (!a->held && !a->joining)
            leap(a, a->tick + (uint32_t)(a->owed < 1e6 ? a->owed : 1e6) - 1);
        a->slept += (uint32_t)(a->owed < 1e6 ? a->owed : 1e6) - 1;
        a->owed = 1.0;
        // What came in since then came in at some time during the gap: at the
        // latest now, so it isn't taken for having been in time.
        for (uint32_t p = 0; p < PLAYERS; ++p)
            for (uint32_t i = 0; i < INBOX_PACKETS; ++i)
                a->peers[p].inbox[i].tick = a->tick;
    }

    read_inboxes(a);
    // A hair less than a tick is a tick: 60 times 16.67 ms isn't quite a second.
    for (int i = 0; i < STEP_TICKS_MAX && a->owed > 0.999; ++i) {
        a->owed -= 1.0;
        one_tick(a, input);
    }
    agree_play_due(a);
    agree_compare_states(a);
    // Signed moves set the pace. This is for when there are none.
    if (a->clock - a->talk_clock > TALK_TICKS)
        agree_talk(a);
}

bool agree_work(agree *a) {
    a->checks_left = AGREE_STEP_CHECKS;
    a->ticks_left = AGREE_STEP_TICKS;
    read_inboxes(a);
    agree_play_due(a);
    agree_compare_states(a);
    return a->checks_left <= 0 || a->ticks_left == 0;
}

void agree_signed(agree *a, uint32_t ticket, const uint8_t signature[AGREE_SIGNATURE_BYTES]) {
    request *r = &a->requests[ticket % REQUESTS_MAX];
    if (!r->here || r->ticket != ticket)
        return;
    r->here = false;
    switch (r->is.kind) {
    case STATEMENT_MOVES:
        moves_signed(a, &r->is, signature);
        break;
    case STATEMENT_PROPOSAL:
    case STATEMENT_VOTE:
        agree_vote_signed(a, r, signature);
        break;
    case STATEMENT_STATE:
        agree_state_signed(a, &r->is, signature);
        break;
    case STATEMENT_SEAT:
        memcpy(a->my_request.signature, signature, SIGNATURE_BYTES);
        a->my_request_signed = true;
        break;
    default:
        break;
    }
}

agree_status agree_get_status(const agree *a) {
    agree_status s = a->status;
    s.tick = a->tick;
    s.game_tick = a->game_tick;
    s.fraction = a->owed < 0.0 ? 0.0 : a->owed > 1.0 ? 1.0 : a->owed;
    s.settled_tick = a->next * BLOCK_TICKS;
    s.held = a->held && !a->joining && a->next < a->last_block;
    s.joining = a->joining;
    s.seated = memcmp(agree_newest_seat_key(a, a->me), a->setup.my_key, KEY_BYTES) == 0;
    // Working out who votes is remembered, but changes nothing.
    agree *b = (agree *)a;
    agree_voters_of(b, a->next, &s.voters);
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        if (agree_seat_at(a, p, a->next)->out != NEVER)
            s.thrown_out |= (uint8_t)(1u << p);
        if (a->next < a->last_block && agree_seat_is_open(b, p, a->next))
            s.open_seats |= (uint8_t)(1u << p);
    }
    const known_states *end = &a->states[a->last_block / CHECKPOINT_BLOCKS % STATES_RING];
    s.over = a->next == a->last_block && a->game_tick == a->setup.last_tick && a->dirty == NEVER &&
             end->checkpoint == a->last_block / CHECKPOINT_BLOCKS && (end->here >> a->me & 1) != 0;
    if (s.over) {
        s.result = end->hashes[a->me];
        for (uint32_t p = 0; p < PLAYERS; ++p)
            if ((end->signed_by >> p & 1) != 0 && end->hashes[p] == s.result)
                s.result_signers |= (uint8_t)(1u << p);
    }
    return s;
}

const uint8_t *agree_seat_key(const agree *a, uint32_t seat) {
    return agree_seat_at(a, seat < PLAYERS ? seat : 0, a->next)->key;
}

const uint8_t *agree_newest_seat_key(const agree *a, uint32_t seat) {
    const seat_history *seats = &a->seats[seat < PLAYERS ? seat : 0];
    return seats->is[seats->count - 1].key;
}

bool agree_verify_ed25519([[maybe_unused]] void *context, const uint8_t key[AGREE_KEY_BYTES],
                          const uint8_t signature[AGREE_SIGNATURE_BYTES], const uint8_t *bytes,
                          uint32_t length) {
    return crypto_ed25519_check(signature, key, bytes, length) == 0;
}
