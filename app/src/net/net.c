// net.c — see net.h.

#include "net/net.h"

#include <math.h>
#include <string.h>

#include "monocypher.h"
#include "net/internal.h"

static constexpr double MEASURE_TIME = 6500;     // to connect to all three; the lobby waits 8 s
static constexpr double CALL_TIME = 10000;       // until the lobby has let us in
static constexpr double PING_PAUSE = 25000;      // the lobby forgets who is silent for 90 s
static constexpr double SILENT_TIME = 60000;     // and we give up a socket on which nothing comes
static constexpr double DOUBT_TIME = 4000;       // the same, right after a sleep
static constexpr double RETRY_FIRST = 1000;      // before the lobby is called again. Doubles,
static constexpr double RETRY_MOST = 15000;      // up to this
static constexpr double HELD_TIME = 30000;       // a match that stands still this long is over
static constexpr double RETURN_TIME = 45000;     // to be back in the match
static constexpr double NEWCOMER_TIME = 30000;   // until the lobby has to know a newcomer
static constexpr double OPEN_PAUSE = 1000;       // how often a free seat is announced
static constexpr double SEATED_PAUSE = 1000;     // and who was voted into it
static constexpr double SEATED_TIME = 12000;     // for so long
static constexpr double RECORD_TIME = 600000;    // older than this, there is no match to go back to
static constexpr double SLEPT = 2000;            // no step for this long: we were asleep
static constexpr uint32_t MY_TICKETS = 1u << 31; // agree's are below it

// What the page keeps for us, to come back with.
typedef struct record {
    uint8_t build[LOBBY_BUILD_SIZE];
    uint8_t room[LOBBY_ROOM_SIZE];
    lobby_lineup lineup;
    double started;
    lobby_pass pass;
    uint32_t has_pass;
} record;

// --- Talking -----------------------------------------------------------------

bool net_tell(net *n, uint32_t type, uint32_t a, uint32_t b, const void *bytes, uint32_t length) {
    return n->host.tell(n->host.context, type, a, b, bytes, length);
}

void net_say(net *n, const lobby_message *message) {
    const bool may =
        n->lobby == NET_LOBBY_IN || (n->lobby == NET_LOBBY_GREETED && message->kind == LOBBY_HELLO);
    const uint32_t length = may ? lobby_encode(message, n->out, sizeof n->out) : 0;
    if (length != 0)
        net_tell(n, NET_LOBBY_SAY, 0, 0, n->out, length);
}

static uint32_t ask_signature(net *n, const uint8_t *words, uint32_t length) {
    const uint32_t ticket = MY_TICKETS | ++n->ticket;
    net_tell(n, NET_SIGN, ticket, NET_NO_BLOCK, words, length);
    return ticket;
}

void net_sign(net *n, uint32_t ticket, uint32_t block, const uint8_t *bytes, uint32_t length) {
    // Agree counts from 0 in every match. A signature that was asked for in the last one and
    // comes late must not be taken for one of this match.
    const uint32_t mine = (n->first_ticket + ticket) % MY_TICKETS;
    if (ticket >= (n->next_ticket - n->first_ticket) % MY_TICKETS)
        n->next_ticket = (mine + 1) % MY_TICKETS;
    net_tell(n, NET_SIGN, mine, block, bytes, length);
}

static bool same(const void *a, const void *b, size_t size) {
    return memcmp(a, b, size) == 0;
}

static bool is_cheat(const net *n, const uint8_t key[LOBBY_KEY_SIZE]) {
    for (uint32_t i = 0; i < n->cheat_count && i < NET_CHEATS; ++i)
        if (same(n->cheats[i], key, LOBBY_KEY_SIZE))
            return true;
    return false;
}

static void remember_cheat(net *n, const uint8_t key[LOBBY_KEY_SIZE]) {
    if (!is_cheat(n, key))
        memcpy(n->cheats[n->cheat_count++ % NET_CHEATS], key, LOBBY_KEY_SIZE);
}

// --- The record --------------------------------------------------------------

static void keep(net *n, bool another) {
    record r = {0};
    memcpy(r.build, n->me.build, sizeof r.build);
    memcpy(r.room, n->me.room, sizeof r.room);
    r.lineup = n->lineup;
    r.started = n->started;
    r.has_pass = n->has_pass;
    if (n->has_pass) {
        r.pass.seat = n->pass.seat;
        r.pass.time = n->pass.time;
        memcpy(r.pass.tag, n->pass.tag, sizeof r.pass.tag);
    }
    net_tell(n, NET_KEEP, another, 0, &r, sizeof r);
}

// Also for a match that can't be gone back to yet: it begins with nothing signed.
static void forget_record(net *n) {
    net_tell(n, NET_KEEP, 1, 0, nullptr, 0);
}

// --- Leaving -----------------------------------------------------------------

static void end_match(net *n) {
    // With the lobby's pass I had the seat before I reloaded, and may have signed something.
    if (n->playing ? n->seated || n->has_pass : n->late)
        memcpy(n->left[n->left_count++ % NET_LEFT], n->lineup.match, LOBBY_MATCH_SIZE);
    if (n->playing)
        n->host.stop(n->host.context);
    n->playing = n->met = n->late = n->ended = false;
    n->first_ticket = n->next_ticket;
    n->thrown_out = 0;
    net_links_reset(n);
}

static void hang_up(net *n) {
    n->lobby_doubted = 0;
    if (n->lobby != NET_LOBBY_AWAY)
        net_tell(n, NET_LOBBY_SHUT, 0, 0, nullptr, 0);
    n->lobby = NET_LOBBY_AWAY;
    n->hello_ticket = n->link_ticket = 0;
}

void net_leave(net *n) {
    if (!n->on)
        return;
    if (n->playing && !n->ended) {
        lobby_message m = {.kind = LOBBY_END};
        memcpy(m.end.match, n->lineup.match, LOBBY_MATCH_SIZE);
        net_say(n, &m);
    }
    if (n->playing || n->late)
        forget_record(n);
    end_match(n);
    hang_up(n);
    n->on = false;
}

void net_give_up(net *n, net_error why) {
    net_leave(n);
    n->error = why;
}

// --- Starting a match --------------------------------------------------------

// What the four numbers decide together: who drives which car, and 32 random bytes
// for the game.
static void draw(net *n, uint8_t out[32]) {
    static const char purpose[] = "carcade start 1";
    crypto_blake2b_ctx hash;
    uint8_t all[64];
    crypto_blake2b_init(&hash, sizeof all);
    crypto_blake2b_update(&hash, (const uint8_t *)purpose, sizeof purpose);
    crypto_blake2b_update(&hash, n->lineup.match, LOBBY_MATCH_SIZE);
    crypto_blake2b_update(&hash, n->lineup.numbers[0], (size_t)LOBBY_SEATS * LOBBY_NUMBER_SIZE);
    crypto_blake2b_final(&hash, all);
    for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat)
        n->player_of[seat] = seat;
    for (uint32_t i = NET_PLAYERS - 1; i > 0; --i) {
        uint32_t luck;
        memcpy(&luck, all + 32 + (size_t)4 * i, sizeof luck);
        const uint32_t with = luck % (i + 1);
        const uint32_t player = n->player_of[i];
        n->player_of[i] = n->player_of[with];
        n->player_of[with] = player;
    }
    memcpy(out, all, 32);
}

static void start(net *n, uint32_t signed_before) {
    net_match m = {.late = n->late, .signed_before = signed_before};
    draw(n, m.draw);
    memcpy(m.match, n->lineup.match, sizeof m.match);
    memcpy(m.my_key, n->me.key, sizeof m.my_key);
    m.me = n->player_of[n->seat];
    n->original = false;
    for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat) {
        const uint32_t player = n->player_of[seat];
        memcpy(m.keys[player], n->lineup.keys[seat], LOBBY_KEY_SIZE);
        m.choices[player] = n->lineup.numbers[seat][0];
        n->original |= same(n->lineup.keys[seat], n->me.key, LOBBY_KEY_SIZE);
    }
    memcpy(n->keys, m.keys, sizeof n->keys);
    memcpy(n->newest, m.keys, sizeof n->newest);
    memset(n->newest_at, 0, sizeof n->newest_at);
    n->thrown_out = 0;
    n->ended = n->seated = n->given_away = false;
    n->held_since = -1;
    n->opened_at = n->settled_at = n->health_at = n->now;
    n->health = (net_health){0};
    n->ticks = n->went_back = 0;
    memset(n->rewinds, 0, sizeof n->rewinds);
    memset(n->jumps, 0, sizeof n->jumps);
    n->started = n->now;
    for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat)
        n->links[seat].met = n->links[seat].boot;
    n->playing = n->host.start(n->host.context, &m);
    if (!n->playing)
        net_give_up(n, NET_ERROR_BROKEN);
}

// --- What the lobby says -----------------------------------------------------

// A match that runs doesn't need it.
static void hear_another_version(net *n) {
    if (!n->playing) {
        net_give_up(n, NET_ERROR_OLD);
        return;
    }
    hang_up(n);
    n->alone = true;
}

static void hear_hi(net *n, const lobby_message *m) {
    if (m->hi.protocol != LOBBY_PROTOCOL) {
        hear_another_version(n);
        return;
    }
    n->lobby = NET_LOBBY_GREETED;
    uint8_t words[LOBBY_WORDS_MAX];
    const uint32_t length = lobby_words_hello(words, m->hi.nonce);
    n->hello_ticket = ask_signature(n, words, length);
}

static void say_hello(net *n, const uint8_t signature[LOBBY_SIGNATURE_SIZE]) {
    lobby_message m = {.kind = LOBBY_HELLO,
                       .hello = {.protocol = LOBBY_PROTOCOL,
                                 .boot = n->me.boot,
                                 .strict = n->me.strict != 0,
                                 .name.length = (uint8_t)n->me.name_length,
                                 // To a match we play in, or one we were in before.
                                 .back = n->met && (n->playing || n->late),
                                 .has_pass = n->has_pass,
                                 .pass = n->pass}};
    memcpy(m.hello.key, n->me.key, LOBBY_KEY_SIZE);
    memcpy(m.hello.signature, signature, LOBBY_SIGNATURE_SIZE);
    memcpy(m.hello.build, n->me.build, LOBBY_BUILD_SIZE);
    memcpy(m.hello.room, n->me.room, LOBBY_ROOM_SIZE);
    memcpy(m.hello.name.text, n->me.name, n->me.name_length);
    if (m.hello.back)
        m.hello.lineup = n->lineup;
    net_say(n, &m);
    if (n->error == NET_ERROR_LOST)
        n->error = NET_FINE;
    n->lobby = NET_LOBBY_IN;
    n->lobby_tries = 0;
    n->lobby_pinged = n->now;
}

static void hear_meet(net *n, const lobby_message *m) {
    if (n->playing || n->late || !same(m->meet.keys[m->meet.seat], n->me.key, LOBBY_KEY_SIZE))
        return;
    net_links_reset(n);
    n->lineup = (lobby_lineup){0};
    memcpy(n->lineup.match, m->meet.match, LOBBY_MATCH_SIZE);
    memcpy(n->lineup.keys, m->meet.keys, sizeof n->lineup.keys);
    n->seat = m->meet.seat;
    n->met = true;
    n->measured = n->shown = n->has_pass = false;
    n->link_ticket = 0;
    n->met_at = n->now;
    n->error = NET_FINE;

    lobby_message no = {.kind = LOBBY_NO};
    memcpy(no.no.match, m->meet.match, LOBBY_MATCH_SIZE);
    for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat) {
        n->links[seat].name = m->meet.names[seat];
        if (seat != n->seat && is_cheat(n, m->meet.keys[seat]))
            no.no.who |= (uint8_t)(1u << seat);
    }
    if (no.no.who != 0) {
        net_say(n, &no); // OFF follows
        return;
    }
    for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat)
        if (seat != n->seat)
            net_link_begin(n, seat, m->meet.peers[seat], 0);
}

// Everyone is connected, or there is no more time: say how far away they are, and
// sign the line-up.
static void measure(net *n) {
    bool all = true;
    for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat)
        all = all && (seat == n->seat || net_link_measured(&n->links[seat]));
    if (n->link_ticket != 0 || n->measured || (!all && n->now - n->met_at < MEASURE_TIME))
        return;
    uint8_t *number = n->lineup.numbers[n->seat];
    n->host.random(n->host.context, number, LOBBY_NUMBER_SIZE);
    number[0] = (uint8_t)n->me.choice;
    lobby_seal(n->lineup.seals[n->seat], number);
    uint8_t words[LOBBY_WORDS_MAX];
    const uint32_t length =
        lobby_words_lineup(words, n->lineup.match, n->lineup.keys, n->lineup.seals[n->seat]);
    n->link_ticket = ask_signature(n, words, length);
}

static void say_link(net *n, const uint8_t signature[LOBBY_SIGNATURE_SIZE]) {
    memcpy(n->lineup.signatures[n->seat], signature, LOBBY_SIGNATURE_SIZE);
    lobby_message m = {.kind = LOBBY_LINK};
    memcpy(m.link.match, n->lineup.match, LOBBY_MATCH_SIZE);
    memcpy(m.link.seal, n->lineup.seals[n->seat], LOBBY_SEAL_SIZE);
    memcpy(m.link.signature, signature, LOBBY_SIGNATURE_SIZE);
    static_assert((int)NET_NO_DELAY == (int)LOBBY_NO_LINK);
    for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat)
        m.link.ms[seat] = seat == n->seat ? 0 : (uint16_t)net_link_delay(&n->links[seat]);
    net_say(n, &m);
    n->measured = true;
}

static void hear_draw(net *n, const lobby_message *m) {
    if (!n->met || n->playing || n->late || !n->measured || n->shown ||
        !same(m->draw.match, n->lineup.match, LOBBY_MATCH_SIZE))
        return;
    bool real = same(m->draw.seals[n->seat], n->lineup.seals[n->seat], LOBBY_SEAL_SIZE);
    for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat)
        real = real && lobby_signed_lineup(n->lineup.match, n->lineup.keys, m->draw.seals[seat],
                                           seat, m->draw.signatures[seat]);
    if (!real) {
        net_give_up(n, NET_ERROR_LINEUP);
        return;
    }
    memcpy(n->lineup.seals, m->draw.seals, sizeof n->lineup.seals);
    memcpy(n->lineup.signatures, m->draw.signatures, sizeof n->lineup.signatures);
    lobby_message show = {.kind = LOBBY_SHOW};
    memcpy(show.show.match, n->lineup.match, LOBBY_MATCH_SIZE);
    memcpy(show.show.number, n->lineup.numbers[n->seat], LOBBY_NUMBER_SIZE);
    net_say(n, &show);
    n->shown = true;
}

static void hear_go(net *n, const lobby_message *m) {
    const lobby_lineup *l = &m->go.lineup;
    if (!n->met || n->playing || n->late || !n->shown ||
        !same(l->match, n->lineup.match, LOBBY_MATCH_SIZE))
        return;
    // The same four, the same seals, and my own number. Everything under them is
    // checked again.
    if (!same(l->keys, n->lineup.keys, sizeof l->keys) ||
        !same(l->seals, n->lineup.seals, sizeof l->seals) ||
        !same(l->numbers[n->seat], n->lineup.numbers[n->seat], LOBBY_NUMBER_SIZE) ||
        !lobby_lineup_is_real(l)) {
        net_give_up(n, NET_ERROR_LINEUP);
        return;
    }
    n->lineup = *l;
    start(n, 0);
    if (n->playing)
        keep(n, true);
}

// Whether I have had a seat in that match. After a reload I only know it from the line-up.
static bool has_played(const net *n, const lobby_lineup *l) {
    bool played = false;
    for (uint32_t i = 0; i < NET_LEFT && i < n->left_count; ++i)
        played = played || same(n->left[i], l->match, LOBBY_MATCH_SIZE);
    for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat)
        played = played || same(l->keys[seat], n->me.key, LOBBY_KEY_SIZE);
    return played;
}

static void hear_join(net *n, const lobby_message *m) {
    const lobby_lineup *l = &m->join.lineup;
    if (n->playing) {
        // Only the lobby was gone. Whoever came back to it has another number there now.
        if (!same(l->match, n->lineup.match, LOBBY_MATCH_SIZE) || m->join.seat != n->seat)
            return;
        for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat)
            if (seat != n->seat && m->join.peers[seat] != 0)
                n->links[seat].peer = m->join.peers[seat];
        return;
    }
    const bool back = n->late;
    if (back != m->join.back || !lobby_lineup_is_real(l) ||
        (back && !same(l, &n->lineup, sizeof *l))) {
        net_give_up(n, NET_ERROR_LINEUP);
        return;
    }
    // As a newcomer I would have forgotten what I signed there. The others wouldn't vote me in
    // anyway, so I keep waiting: the lobby takes the seat back after a while.
    if (!back && has_played(n, l))
        return;
    net_links_reset(n);
    n->lineup = *l;
    n->seat = m->join.seat;
    n->met = n->late = true;
    n->met_at = n->now;
    if (!back) {
        n->has_pass = false;
        forget_record(n);
    }
    n->error = NET_FINE;
    const double started = n->started;
    start(n, back ? n->me.signed_before : 0);
    if (!n->playing)
        return;
    if (back)
        n->started = started;
    for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat) {
        n->links[seat].name = m->join.names[seat];
        if (seat != n->seat && m->join.peers[seat] != 0)
            net_link_begin(n, seat, m->join.peers[seat], 0);
    }
}

// Whether the link is a newcomer's, who can still be voted in.
static bool is_on_trial(const net *n, uint32_t seat) {
    const net_link *link = &n->links[seat];
    return link->fresh && n->now - link->fresh_at < (double)LOBBY_SEAT_TIME;
}

// Whether to link to whom the lobby has announced for that seat, instead of whoever has the
// link now. My match says who belongs there, not the lobby.
static bool is_expected(net *n, uint32_t seat, const lobby_message *m) {
    if (!n->playing)
        return true;
    const agree_status is = n->host.status(n->host.context);
    if (!is.seated || is.joining)
        return true; // I don't know better yet
    const uint32_t player = n->player_of[seat];
    const bool holds =
        same(n->host.newest_key(n->host.context, player), m->came.key, LOBBY_KEY_SIZE);
    const bool open = (is.open_seats >> player & 1) != 0;
    if (m->came.fresh)
        return holds || open;
    // While we vote on somebody new, they keep the link, although the owner is back.
    return holds && !(open && is_on_trial(n, seat));
}

static void link_to_who_came(net *n, uint32_t seat, const lobby_message *m) {
    net_link *link = &n->links[seat];
    link->has_came = false;
    if (m->came.fresh) {
        link->fresh = true;
        link->fresh_at = n->now;
        link->next_name = m->came.name;
        memcpy(link->next_key, m->came.key, LOBBY_KEY_SIZE);
    } else {
        link->fresh = false;
        link->name = m->came.name;
    }
    // Only their talk with the lobby had stopped, not their page: the link is still good.
    if (!m->came.fresh && link->open && link->boot == m->came.boot)
        link->peer = m->came.peer;
    else
        net_link_begin(n, seat, m->came.peer, m->came.boot);
}

static void hear_came(net *n, const lobby_message *m) {
    const uint32_t seat = m->came.seat;
    if (!n->met || seat == n->seat || !same(m->came.match, n->lineup.match, LOBBY_MATCH_SIZE) ||
        (m->came.fresh && is_cheat(n, m->came.key))) // not with us
        return;
    if (m->came.fresh && n->playing)
        n->host.invite(n->host.context, n->player_of[seat], m->came.key);
    if (is_expected(n, seat, m)) {
        link_to_who_came(n, seat, m);
        return;
    }
    n->links[seat].has_came = true;
    n->links[seat].came = *m;
}

static bool is_seated(net *n) {
    return n->playing && n->host.status(n->host.context).seated;
}

// The lobby won't help with this match any more. The match itself may go on.
static void go_on_alone(net *n) {
    forget_record(n);
    hang_up(n);
    n->alone = true;
}

static void hear_off(net *n, const lobby_message *m) {
    if (!n->met || !same(m->off.match, n->lineup.match, LOBBY_MATCH_SIZE))
        return;
    if (is_seated(n)) {
        go_on_alone(n); // the others voted us in, and the lobby missed it
        return;
    }
    if (n->late)
        forget_record(n);
    end_match(n);
}

// The lobby can't end a match that runs, whatever it says. But when it gives my seat
// away, the others may have thought that I had left.
static void hear_out(net *n, uint32_t why) {
    const bool mine = is_seated(n) || (n->late && !n->playing);
    // Voted in, or about to be, and the lobby may just not have heard of it yet.
    const bool newcomer = n->playing && !n->original && !n->has_pass;
    const bool wait = why == LOBBY_OUT_OFFERED ||
                      (why == LOBBY_OUT_NO_MATCH && n->now - n->met_at < NEWCOMER_TIME);
    if ((newcomer && wait) || (mine && (why == LOBBY_OUT_REMOVED || why == LOBBY_OUT_OFFERED))) {
        // Until the vote, the seat is still mine: ask for it.
        hang_up(n);
        n->lobby_again = n->now + (why == LOBBY_OUT_REMOVED ? 0 : LOBBY_ASK_AGAIN);
    } else if (is_seated(n)) {
        n->given_away = why == LOBBY_OUT_NO_MATCH;
        go_on_alone(n);
    } else if (newcomer && (why == LOBBY_OUT_REMOVED || why == LOBBY_OUT_NO_MATCH)) {
        // The seat I came for wasn't free after all: look for another match.
        forget_record(n);
        end_match(n);
        hang_up(n);
        n->has_pass = false;
        n->lobby_again = n->now;
    } else {
        net_give_up(n, why == LOBBY_OUT_REPLACED ? NET_ERROR_REPLACED
                       : why == LOBBY_OUT_SLOW   ? NET_ERROR_SLOW
                                                 : NET_ERROR_GONE);
    }
}

static void hear_refused(net *n, uint32_t why) {
    if (n->playing) { // the match doesn't need the lobby
        hang_up(n);
        n->lobby_again = n->now + RETRY_MOST;
        n->alone = why == LOBBY_REFUSED_PROTOCOL;
        return;
    }
    switch (why) {
    case LOBBY_REFUSED_PROTOCOL:
        hear_another_version(n);
        break;
    case LOBBY_REFUSED_FULL:
        net_give_up(n, NET_ERROR_FULL);
        break;
    case LOBBY_REFUSED_BUSY:
    case LOBBY_REFUSED_SILENT:
        break; // it closes the socket, and then we call again
    default:
        net_give_up(n, NET_ERROR_REFUSED);
    }
}

static void hear_lobby(net *n, const uint8_t *bytes, uint32_t length) {
    lobby_message m;
    if (n->lobby == NET_LOBBY_AWAY)
        return;
    n->lobby_heard = n->now;
    n->lobby_doubted = 0;
    // Another version's HI is still read: that is how both can say no.
    if (n->lobby == NET_LOBBY_CALLING && length >= 2 && bytes[0] == LOBBY_HI &&
        bytes[1] != LOBBY_PROTOCOL) {
        hear_another_version(n);
        return;
    }
    if (!lobby_decode(bytes, length, &m))
        return;
    if (m.kind == LOBBY_HI) {
        if (n->lobby == NET_LOBBY_CALLING)
            hear_hi(n, &m);
        return;
    }
    if (m.kind == LOBBY_REFUSED) {
        hear_refused(n, m.refused.why);
        return;
    }
    if (n->lobby != NET_LOBBY_IN)
        return;
    switch (m.kind) {
    case LOBBY_WAIT:
        n->waiting = m.wait.waiting;
        break;
    case LOBBY_MEET:
        hear_meet(n, &m);
        break;
    case LOBBY_SIGNAL:
        if (n->met && same(m.signal.match, n->lineup.match, LOBBY_MATCH_SIZE))
            net_link_signal(n, &m);
        break;
    case LOBBY_DRAW:
        hear_draw(n, &m);
        break;
    case LOBBY_GO:
        hear_go(n, &m);
        break;
    case LOBBY_OFF:
        hear_off(n, &m);
        break;
    case LOBBY_OUT:
        hear_out(n, m.out.why);
        break;
    case LOBBY_JOIN:
        hear_join(n, &m);
        break;
    case LOBBY_CAME:
        hear_came(n, &m);
        break;
    case LOBBY_GONE:
        if (n->met && m.seat.seat != n->seat &&
            same(m.seat.match, n->lineup.match, LOBBY_MATCH_SIZE))
            n->links[m.seat.seat].peer = 0;
        break;
    case LOBBY_PASS:
        if (n->playing && same(m.pass.match, n->lineup.match, LOBBY_MATCH_SIZE)) {
            n->pass = m.pass.pass;
            n->has_pass = true;
            keep(n, false);
        }
        break;
    default:
        break;
    }
}

// --- What the page says ------------------------------------------------------

static void go(net *n, const uint8_t *bytes, uint32_t length) {
    net_go me;
    if (length < sizeof me)
        return;
    memcpy(&me, bytes, sizeof me);
    if (me.name_length > LOBBY_NAME_MAX)
        return;
    net_leave(n);
    n->me = me;
    n->error = NET_FINE;
    n->alone = n->late = n->met = n->has_pass = false;
    n->waiting = 0;
    n->lobby_again = 0;
    n->lobby_tries = 0;
    if (length > sizeof me) {
        record r;
        const bool fits = length == sizeof me + sizeof r;
        if (fits)
            memcpy(&r, bytes + sizeof me, sizeof r);
        if (!fits || !same(r.build, me.build, sizeof r.build) || !(r.started <= n->now) ||
            n->now - r.started > RECORD_TIME) {
            forget_record(n); // too old, or from another version
            return;
        }
        n->lineup = r.lineup;
        n->started = r.started;
        n->has_pass = r.has_pass != 0;
        n->pass = r.pass;
        memcpy(n->me.room, r.room, sizeof r.room);
        n->met = n->late = true;
        n->met_at = n->now;
    }
    n->on = true;
}

static void hear_signature(net *n, uint32_t ticket, const uint8_t *signature, uint32_t length) {
    if (length != LOBBY_SIGNATURE_SIZE) {
        // Agree asks again by itself. For the lobby, this browser is no use.
        if (ticket >= MY_TICKETS && (ticket == n->hello_ticket || ticket == n->link_ticket))
            net_give_up(n, NET_ERROR_SIGN);
        return;
    }
    if (ticket < MY_TICKETS) {
        if (n->playing)
            n->host.signature(n->host.context, (ticket - n->first_ticket) % MY_TICKETS, signature);
    } else if (ticket == n->hello_ticket && n->lobby == NET_LOBBY_GREETED) {
        n->hello_ticket = 0;
        say_hello(n, signature);
    } else if (ticket == n->link_ticket && n->met && !n->playing) {
        n->link_ticket = 0;
        say_link(n, signature);
    }
}

static void lobby_is_gone(net *n) {
    n->lobby = NET_LOBBY_AWAY;
    n->lobby_doubted = 0;
    n->hello_ticket = n->link_ticket = 0;
    double pause = RETRY_FIRST * (double)(1u << (n->lobby_tries < 4 ? n->lobby_tries : 4));
    pause = fmin(pause, RETRY_MOST);
    // Not everyone at once, when it was the lobby that restarted.
    uint8_t luck;
    n->host.random(n->host.context, &luck, 1);
    n->lobby_again = n->now + pause * (0.5 + luck / 255.0);
    n->lobby_tries++;
    n->waiting = 0;
    if (n->playing || n->late)
        return;
    end_match(n); // the group that was only suggested
    if (n->lobby_tries > 1)
        n->error = NET_ERROR_LOST;
}

static void advance(net *n, double now) {
    const double gap = now - n->now;
    n->now = fmax(n->now, now);
    if (!n->on || gap < SLEPT)
        return;
    net_links_forgive(n, gap);
    n->met_at += gap;
    // Its socket may have died meanwhile, without anyone telling us.
    if (n->lobby == NET_LOBBY_IN) {
        n->lobby_pinged = 0;
        n->lobby_doubted = n->now;
    }
    if (n->held_since >= 0)
        n->held_since += gap;
}

void net_hear(net *n, double now, uint32_t type, uint32_t a, uint32_t b, const uint8_t *bytes,
              uint32_t length) {
    advance(n, now);
    if (type == NET_GO) {
        go(n, bytes, length);
        return;
    }
    if (type == NET_CHEATER) {
        for (uint32_t at = 0; at + LOBBY_KEY_SIZE <= length; at += LOBBY_KEY_SIZE)
            remember_cheat(n, bytes + at);
        return;
    }
    if (!n->on)
        return;
    switch (type) {
    case NET_LEAVE:
        n->error = NET_FINE;
        net_leave(n);
        break;
    case NET_LOBBY_OPENED:
        n->lobby_heard = n->now; // HI comes next
        break;
    case NET_LOBBY_CLOSED:
        if (n->lobby != NET_LOBBY_AWAY)
            lobby_is_gone(n);
        break;
    case NET_LOBBY_HEARD:
        hear_lobby(n, bytes, length);
        break;
    case NET_SIGNED:
        hear_signature(n, a, bytes, length);
        break;
    default:
        net_link_hear(n, type, a, b, bytes, length);
    }
}

// --- Time --------------------------------------------------------------------

static void step_lobby(net *n) {
    const bool useful = !n->alone && !n->ended;
    if (n->lobby == NET_LOBBY_AWAY) {
        if (!useful || n->now < n->lobby_again)
            return;
        n->lobby = NET_LOBBY_CALLING;
        n->lobby_since = n->lobby_heard = n->now;
        net_tell(n, NET_LOBBY_OPEN, 0, 0, nullptr, 0);
        return;
    }
    const bool stuck = n->lobby != NET_LOBBY_IN && n->now - n->lobby_since > CALL_TIME;
    const bool dead = n->lobby_doubted > 0 && n->now - n->lobby_doubted > DOUBT_TIME;
    if (stuck || dead || n->now - n->lobby_heard > SILENT_TIME) {
        net_tell(n, NET_LOBBY_SHUT, 0, 0, nullptr, 0);
        lobby_is_gone(n);
        return;
    }
    if (n->lobby == NET_LOBBY_IN && n->now - n->lobby_pinged > PING_PAUSE) {
        n->lobby_pinged = n->now;
        net_say(n, &(lobby_message){.kind = LOBBY_PING});
    }
}

static uint32_t seat_of(const net *n, uint32_t player) {
    uint32_t seat = 0;
    while (seat < NET_PLAYERS - 1 && n->player_of[seat] != player)
        seat++;
    return seat;
}

static void say_open(net *n, uint32_t seat) {
    lobby_message m = {.kind = LOBBY_OPEN, .seat.seat = (uint8_t)seat};
    memcpy(m.seat.match, n->lineup.match, LOBBY_MATCH_SIZE);
    net_say(n, &m);
}

// Tells the lobby who was voted in, a few times: it needs to know, and may be away.
static void step_seated(net *n, uint32_t player) {
    const uint8_t *newest = n->host.newest_key(n->host.context, player);
    if (!same(n->newest[player], newest, LOBBY_KEY_SIZE)) {
        memcpy(n->newest[player], newest, LOBBY_KEY_SIZE);
        n->newest_at[player] = n->now;
        n->newest_told[player] = 0;
    }
    if (n->newest_at[player] == 0 || n->now - n->newest_at[player] > SEATED_TIME ||
        n->now - n->newest_told[player] < SEATED_PAUSE || n->lobby != NET_LOBBY_IN)
        return;
    n->newest_told[player] = n->now;
    lobby_message m = {.kind = LOBBY_SEATED, .seated.seat = (uint8_t)seat_of(n, player)};
    memcpy(m.seated.match, n->lineup.match, LOBBY_MATCH_SIZE);
    memcpy(m.seated.key, newest, LOBBY_KEY_SIZE);
    net_say(n, &m);
}

// `is`: what the last step of the match did.
// Which place in the list 95 of 100 of the match's ticks don't go past.
static uint32_t usual(const uint32_t *list, uint32_t ticks) {
    uint32_t at = 0;
    for (uint32_t counted = list[0]; counted * 100 < ticks * 95; counted += list[at])
        at++;
    return at;
}

static void step_health(net *n, const agree_status *is) {
    net_health *h = &n->health;
    h->repairs = is->repairs;
    h->rewound = is->rewound > h->rewound ? is->rewound : h->rewound;
    // Counted once a tick. Between two there may be many steps, for the packets.
    n->went_back = is->rewound > n->went_back ? is->rewound : n->went_back;
    if (is->tick != h->tick) {
        n->rewinds[n->went_back < NET_REWINDS ? n->went_back : NET_REWINDS - 1]++;
        const float jump = n->host.moved(n->host.context) * 100.0f / (float)NET_JUMP_STEP;
        n->jumps[jump < NET_JUMPS - 1 ? (uint32_t)ceilf(jump) : NET_JUMPS - 1]++;
        n->ticks++;
        n->went_back = 0;
    }
    h->tick = is->tick;
    // The end is final for good, and going back in isn't waiting.
    const double waited = is->over || is->joining ? 0 : n->now - n->settled_at;
    h->waited = waited > h->waited ? (uint32_t)waited : h->waited;
    if (is->settled_tick != h->settled || is->over || is->joining)
        n->settled_at = n->now;
    h->settled = is->settled_tick;
    if (n->now - n->health_at < 1000)
        return;
    n->health_at = n->now;
    h->usual = usual(n->rewinds, n->ticks);
    h->jump = usual(n->jumps, n->ticks) * NET_JUMP_STEP;
    net_tell(n, NET_HEALTH, 0, 0, h, sizeof *h);
    h->rewound = h->waited = 0;
}

// Who has gone, who has come, who was caught, and whether it is over.
static void step_match(net *n) {
    const agree_status is = n->host.status(n->host.context);
    const uint32_t me = n->player_of[n->seat];
    // Or it was whoever had the seat before me.
    const bool out = (is.thrown_out >> me & 1) != 0 &&
                     same(n->host.key(n->host.context, me), n->me.key, LOBBY_KEY_SIZE);
    if (out || is.broken) {
        net_give_up(n, is.broken ? NET_ERROR_BROKEN : NET_ERROR_OUT);
        return;
    }
    n->seated = n->seated || is.seated;
    if ((!is.seated && n->seated) ||
        ((!is.seated || is.joining) && n->now - n->met_at > RETURN_TIME)) {
        net_give_up(n, NET_ERROR_GONE); // somebody else has the seat, or nobody is there
        return;
    }
    // Somebody else has my seat, and the others don't talk to me any more.
    bool linked = false;
    for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat)
        linked = linked || n->links[seat].open;
    if (n->given_away && is.held && !linked) {
        net_give_up(n, NET_ERROR_GONE);
        return;
    }
    if (!is.held)
        n->held_since = -1;
    else if (n->held_since < 0)
        n->held_since = n->now;
    else if (n->now - n->held_since > HELD_TIME) {
        net_give_up(n, NET_ERROR_FEW);
        return;
    }

    for (uint32_t player = 0; player < NET_PLAYERS; ++player) {
        const uint8_t *key = n->host.key(n->host.context, player);
        const uint32_t seat = seat_of(n, player);
        net_link *link = &n->links[seat];
        if ((is.thrown_out & ~n->thrown_out) >> player & 1) {
            remember_cheat(n, key);
            net_tell(n, NET_CAUGHT, 0, 0, key, LOBBY_KEY_SIZE);
        }
        if (seat != n->seat && is.seated)
            step_seated(n, player);
        if (link->has_came && is_expected(n, seat, &link->came)) {
            const lobby_message came = link->came;
            link_to_who_came(n, seat, &came);
        }
        // The newcomer didn't get it. If the owner came back to the lobby before I did, all I
        // have heard of them is their number there.
        const bool open = (is.open_seats >> player & 1) != 0;
        if (is.seated && !is.joining && link->fresh && !(open && is_on_trial(n, seat)) &&
            !same(n->newest[player], link->next_key, LOBBY_KEY_SIZE)) {
            link->fresh = false;
            net_link_begin(n, seat, link->peer, 0);
        }
        if (same(n->keys[player], key, LOBBY_KEY_SIZE))
            continue;
        memcpy(n->keys[player], key, LOBBY_KEY_SIZE);
        if (seat == n->seat)
            continue;
        if (link->fresh && same(link->next_key, key, LOBBY_KEY_SIZE)) {
            link->name = link->next_name;
            link->fresh = false;
        }
    }
    n->thrown_out = is.thrown_out;
    step_health(n, &is);

    if (is.over && !n->ended) {
        n->ended = true;
        lobby_message end = {.kind = LOBBY_END};
        memcpy(end.end.match, n->lineup.match, LOBBY_MATCH_SIZE);
        net_say(n, &end);
        forget_record(n);
        hang_up(n);
    }
    if (is.seated && !is.joining && !n->ended && n->now - n->opened_at >= OPEN_PAUSE) {
        n->opened_at = n->now;
        for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat)
            if (seat != n->seat && (is.open_seats >> n->player_of[seat] & 1) != 0)
                say_open(n, seat);
    }
}

// --- How it stands -----------------------------------------------------------

static uint32_t quality_of(uint32_t delay) {
    return delay == NET_NO_DELAY ? NET_NO_LINK
           : delay <= 80         ? NET_GOOD
           : delay <= 150        ? NET_FAIR
                                 : NET_POOR;
}

static net_stage stage_of(const net *n, const agree_status *is) {
    if (!n->on)
        return NET_OFFLINE;
    if (!n->playing)
        return n->late ? NET_RETURNING : n->met ? NET_MEETING : NET_WAITING;
    if (is->over)
        return NET_OVER;
    if (is->joining || !is->seated)
        return NET_RETURNING;
    if (is->held)
        return NET_PAUSED;
    return is->voters == (1 << NET_PLAYERS) - 1 ? NET_PLAYING : NET_SHORT;
}

static void show(net *n) {
    const agree_status is =
        n->playing ? n->host.status(n->host.context) : (agree_status){.settled_tick = 0};
    net_view v = {
        .stage = stage_of(n, &is), .error = n->error, .waiting = n->waiting, .turn = n->me.turn};
    if (n->on)
        memcpy(v.room, n->me.room, sizeof v.room);
    if (v.stage == NET_PAUSED && n->held_since >= 0)
        v.seconds = (uint32_t)ceil(fmax(0, HELD_TIME - (n->now - n->held_since)) / 1000);
    if (n->on && n->met && (n->playing || !n->late)) {
        v.count = NET_PLAYERS;
        v.me = n->playing ? n->player_of[n->seat] : n->seat;
        for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat) {
            const net_link *link = &n->links[seat];
            const uint32_t player = n->playing ? n->player_of[seat] : seat;
            const bool mine = seat == n->seat;
            struct net_view_seat *s = &v.seats[player];
            const lobby_name *name = &link->name;
            s->name_length = mine ? n->me.name_length : name->length;
            memcpy(s->name, mine ? n->me.name : name->text, s->name_length);
            s->delay = mine ? 0 : net_link_delay(link);
            s->quality = quality_of(s->delay);
            const bool here = !n->playing || (is.voters >> player & 1) != 0;
            // Not linked, and still there: the others pass on what they say.
            if (s->quality == NET_NO_LINK && n->playing && here)
                s->quality = NET_POOR;
            const bool ready = mine || net_link_measured(link);
            s->flags = (ready ? NET_SEAT_READY : 0) | (here ? NET_SEAT_HERE : 0) |
                       ((is.thrown_out >> player & 1) != 0 ? NET_SEAT_CHEATED : 0) |
                       ((is.result_signers >> player & 1) != 0 ? NET_SEAT_SIGNED : 0);
        }
    }
    if (n->viewed && same(&v, &n->view, sizeof v))
        return;
    n->viewed = net_tell(n, NET_VIEW, 0, 0, &v, sizeof v);
    n->view = v;
}

void net_init(net *n, const net_host *host) {
    *n = (net){.host = *host};
}

bool net_awake(const net *n) {
    return n->on || !n->viewed || n->view.stage != NET_OFFLINE;
}

void net_step(net *n, double now) {
    advance(n, now);
    if (n->on && n->late && !n->playing && n->now - n->met_at > RETURN_TIME)
        net_give_up(n, NET_ERROR_GONE);
    if (n->on) {
        step_lobby(n);
        if (n->met)
            net_links_step(n);
        if (n->met && !n->playing && !n->late)
            measure(n);
        if (n->playing)
            step_match(n);
    }
    show(n);
}
