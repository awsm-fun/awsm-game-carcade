// town.h — for the tests of net/: several browsers, each with the real net and the
// real agree, the real lobby between them, and pages that do what a page does. Only
// the wires are made up, and they can be cut. Time passes in steps of 10 ms.

#ifndef TESTS_TOWN_H
#define TESTS_TOWN_H

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "agree/wire.h"
#include "lobby/lobby.h"
#include "monocypher-ed25519.h"
#include "monocypher.h"
#include "net/net.h"

enum { PEOPLE = 6, MAIL_MAX = 4096, STEP_MS = 10, RECORD_MAX = 2048 };

typedef enum mail_kind {
    TO_LOBBY,
    SOCKET_CLOSES,
    TO_PERSON,
    PACKET,
    SOCKET_OPENS,
    LINK_OPENS,
    SIGNATURE
} mail_kind;

typedef struct mail {
    bool here;
    double due;
    uint64_t order;
    mail_kind kind;
    int to, from;
    uint32_t socket, attempt, page; // it is lost if one of these has changed
    uint32_t length;
    uint8_t *bytes;
} mail;

typedef struct person {
    bool on; // the tab is open
    net net;
    agree *agree;
    uint8_t secret[64], key[32];
    uint32_t page; // counts the reloads
    uint32_t socket;
    uint32_t attempts[NET_PLAYERS]; // the page's links, by seat
    bool open[NET_PLAYERS];
    uint8_t choice;
    const char *name;
    uint8_t room[LOBBY_ROOM_SIZE];

    // What the page has stored.
    uint8_t record[RECORD_MAX];
    uint32_t record_length;
    uint32_t signed_to; // 1 + the last block, some ahead
    uint8_t cheats[8][32];
    uint32_t cheat_count;

    // What was seen.
    net_view view;
    net_health health;
    uint32_t healths, moves;
    uint32_t views;
    net_match match;
    uint32_t started, connected, invited, dials, offers;
    uint64_t history; // of all the moves that were played
    uint64_t saves[AGREE_SAVES];
    bool stalled;         // the page doesn't get to anything
    bool asleep;          // nothing runs at all. Packets are lost, the rest arrives later
    uint32_t dead_socket; // nothing gets through it any more, and nobody was told
    uint8_t build;
    bool two_faced; // signs other moves for seat 0 than for the rest
} person;

static struct {
    double now;
    uint64_t order;
    uint32_t random;
    lobby_state *lobby;
    bool lobby_on;
    double lobby_ticked;
    uint32_t sockets;
    uint8_t secret[32];
    person people[PEOPLE];
    mail mail[MAIL_MAX];
    int mail_end; // nothing was ever put further back
    bool blocked[PEOPLE][PEOPLE];
    double delay[PEOPLE][PEOPLE];
    double link_time; // until a link is open
    double loss;
    uint32_t last_tick;
    // Changes what the lobby says to somebody; false: it doesn't arrive.
    bool (*meddle)(int to, lobby_message *message);
} town;

static double chance(void) {
    town.random = town.random * 1664525u + 1013904223u;
    return (town.random >> 8) / 16777216.0;
}

static void post(mail m, double delay, const void *bytes, uint32_t length) {
    for (int i = 0; i < MAIL_MAX; ++i) {
        if (town.mail[i].here)
            continue;
        m.here = true;
        m.due = town.now + delay;
        m.order = town.order++;
        m.length = length;
        m.bytes = nullptr;
        if (length > 0) {
            m.bytes = malloc(length);
            if (m.bytes == nullptr)
                abort();
            memcpy(m.bytes, bytes, length);
        }
        town.mail[i] = m;
        town.mail_end = i >= town.mail_end ? i + 1 : town.mail_end;
        return;
    }
    abort();
}

// --- The lobby's host --------------------------------------------------------

static int owner_of(uint32_t socket) {
    for (int i = 0; i < PEOPLE; ++i)
        if (town.people[i].socket == socket)
            return i;
    return -1;
}

void lobby_host_send(uint32_t socket, const uint8_t *bytes, uint32_t length) {
    const int to = owner_of(socket);
    if (to < 0)
        return;
    uint8_t out[LOBBY_MESSAGE_MAX];
    if (town.meddle != nullptr) {
        lobby_message m;
        if (!lobby_decode(bytes, length, &m) || !town.meddle(to, &m))
            return;
        length = lobby_encode(&m, out, sizeof out);
        bytes = out;
    }
    post((mail){.kind = TO_PERSON, .to = to, .socket = socket}, 20, bytes, length);
}

void lobby_host_close(uint32_t socket) {
    const int to = owner_of(socket);
    if (to >= 0)
        post((mail){.kind = TO_PERSON, .to = to, .socket = socket}, 20, nullptr, 0);
}

static struct {
    uint8_t key[32];
    int64_t value;
} stored[PEOPLE * 2];

void lobby_host_store(const uint8_t key[LOBBY_KEY_SIZE], int64_t value) {
    for (int i = 0; i < PEOPLE * 2; ++i)
        if (stored[i].value == 0 || memcmp(stored[i].key, key, 32) == 0) {
            memcpy(stored[i].key, key, 32);
            stored[i].value = value;
            return;
        }
}

int64_t lobby_host_recall(const uint8_t key[LOBBY_KEY_SIZE]) {
    for (int i = 0; i < PEOPLE * 2; ++i)
        if (memcmp(stored[i].key, key, 32) == 0)
            return stored[i].value;
    return 0;
}

// --- The page ----------------------------------------------------------------

static void hear(person *p, uint32_t type, uint32_t a, uint32_t b, const void *bytes,
                 uint32_t length) {
    net_hear(&p->net, town.now, type, a, b, bytes, length);
}

// Who is at that seat of p's group, or -1.
static int whom(const person *p, uint32_t seat) {
    const net_link *link = &p->net.links[seat];
    return link->peer == 0 ? -1 : owner_of(link->peer);
}

// The end of `p`'s link at the other person: their number for p's seat.
static int other_end(int me, uint32_t attempt, uint32_t *seat) {
    for (int i = 0; i < PEOPLE; ++i)
        for (uint32_t s = 0; s < NET_PLAYERS; ++s)
            if (i != me && town.people[i].on && town.people[i].attempts[s] == attempt) {
                *seat = s;
                return i;
            }
    return -1;
}

static double way(int a, int b) {
    return town.delay[a][b] > 0 ? town.delay[a][b] : 20;
}

// What stands for a signature within a match. Real ones take nearly all of the time, and
// have tests of their own. The lobby and the line-up have real ones here too.
static void stamp(uint8_t out[64], const uint8_t key[32], const uint8_t *bytes, uint32_t length) {
    crypto_blake2b_keyed(out, 64, key, 32, bytes, length);
}
static bool is_stamped([[maybe_unused]] void *context, const uint8_t key[32],
                       const uint8_t signature[64], const uint8_t *bytes, uint32_t length) {
    uint8_t right[64];
    stamp(right, key, bytes, length);
    return memcmp(signature, right, 64) == 0;
}

static void sign(person *p, uint32_t ticket, uint32_t block, const uint8_t *bytes,
                 uint32_t length) {
    if (block != NET_NO_BLOCK && block + 1 > p->signed_to)
        p->signed_to = block + 10;
    uint8_t signature[64];
    if (ticket < 1u << 31)
        stamp(signature, p->key, bytes, length); // agree's
    else
        crypto_ed25519_sign(signature, p->secret, bytes, length);
    post(
        (mail){.kind = SIGNATURE, .to = (int)(p - town.people), .attempt = ticket, .page = p->page},
        3, signature, sizeof signature);
}

static bool tell(void *context, uint32_t type, uint32_t a, uint32_t b, const void *bytes,
                 uint32_t length) {
    person *p = context;
    const int me = (int)(p - town.people);
    if (p->stalled)
        return false;
    switch (type) {
    case NET_LOBBY_OPEN:
        p->socket = ++town.sockets;
        post((mail){.kind = SOCKET_OPENS, .to = me, .socket = p->socket}, 30, nullptr, 0);
        break;
    case NET_LOBBY_SHUT:
        // After what was said before.
        post((mail){.kind = SOCKET_CLOSES, .from = me, .socket = p->socket}, 20, nullptr, 0);
        p->socket = ++town.sockets; // nothing more from the old one
        break;
    case NET_LOBBY_SAY:
        post((mail){.kind = TO_LOBBY, .from = me, .socket = p->socket}, 20, bytes, length);
        break;
    case NET_LINK_DIAL:
        p->attempts[a] = b & 0x7fffffff;
        p->open[a] = false;
        p->dials++;
        if (b >> 31 != 0) {
            p->offers++;
            hear(p, NET_LINK_SIGNAL, a, p->attempts[a], "offer", 5);
        }
        break;
    case NET_LINK_SHUT:
        p->attempts[a] = 0;
        p->open[a] = false;
        break;
    case NET_LINK_TOLD: {
        const bool offer = length == 5;
        if (offer)
            hear(p, NET_LINK_SIGNAL, a, b, "answer", 6);
        const int other = whom(p, a);
        if (other >= 0 && !town.blocked[me][other])
            post((mail){.kind = LINK_OPENS, .to = me, .attempt = b, .page = p->page},
                 town.link_time + (offer ? 40 : 0), nullptr, 0);
        break;
    }
    case NET_LINK_SEND: {
        uint32_t seat;
        const int other = other_end(me, b, &seat);
        if (other < 0 || p->attempts[a] != b || town.blocked[me][other] || chance() < town.loss)
            break;
        post((mail){.kind = PACKET, .to = other, .from = me, .attempt = b}, way(me, other), bytes,
             length);
        break;
    }
    case NET_SIGN:
        sign(p, a, b, bytes, length);
        break;
    case NET_KEEP:
        if (length > sizeof p->record)
            abort();
        if (length > 0)
            memcpy(p->record, bytes, length);
        p->record_length = length;
        if (a == 1)
            p->signed_to = 0;
        break;
    case NET_CAUGHT:
        memcpy(p->cheats[p->cheat_count++ % 8], bytes, 32);
        break;
    case NET_HEALTH:
        memcpy(&p->health, bytes, sizeof p->health);
        p->healths++;
        break;
    case NET_VIEW:
        memcpy(&p->view, bytes, sizeof p->view);
        p->views++;
        break;
    default:
        abort();
    }
    return true;
}

static void randomly(void *context, uint8_t *out, uint32_t length) {
    (void)context;
    for (uint32_t i = 0; i < length; ++i)
        out[i] = (uint8_t)(chance() * 256);
}

// --- The match: all it does is remember what was pressed ----------------------

static void game_step(void *context, const agree_tick *tick) {
    person *p = context;
    crypto_blake2b_ctx hash;
    crypto_blake2b_init(&hash, 8);
    crypto_blake2b_update(&hash, (const uint8_t *)&p->history, 8);
    crypto_blake2b_update(&hash, tick->inputs[0].bytes, sizeof tick->inputs);
    crypto_blake2b_final(&hash, (uint8_t *)&p->history);
}
static void game_save(void *context, uint32_t slot) {
    ((person *)context)->saves[slot] = ((person *)context)->history;
}
static void game_restore(void *context, uint32_t slot) {
    ((person *)context)->history = ((person *)context)->saves[slot];
}
static uint64_t game_hash(void *context) {
    return ((person *)context)->history;
}

// Tells everyone about one move, signed, that isn't the one it plays.
static void contradict(person *p) {
    const uint32_t me = p->match.me;
    signed_moves m = {.block = agree_get_status(p->agree).tick / AGREE_BLOCK_TICKS,
                      .who = (uint8_t)me,
                      .moves = {.mask = 1, .inputs = {{{99}}}}};
    const statement s = agree_moves_statement(m.block, m.who, &m.moves);
    uint8_t words[SIGNED_BYTES], packet[AGREE_PACKET_BYTES];
    agree_statement_to_sign(&s, p->match.match, words);
    stamp(m.signature, p->key, words, sizeof words);
    writer w = {.start = packet, .at = packet, .end = packet + sizeof packet};
    agree_put_moves(&w, &m);
    for (uint32_t player = 0; player < AGREE_PLAYERS; ++player)
        if (player != me)
            net_send(&p->net, player, packet, (uint32_t)(w.at - w.start));
}

static void agree_sends(void *context, uint32_t to, const uint8_t *bytes, uint32_t length) {
    net_send(&((person *)context)->net, to, bytes, length);
}
static void agree_asks(void *context, uint32_t ticket, uint32_t block, const uint8_t *bytes,
                       uint32_t length) {
    net_sign(&((person *)context)->net, ticket, block, bytes, length);
}

static bool match_start(void *context, const net_match *match) {
    person *p = context;
    p->match = *match;
    p->history = 1;
    p->started++;
    agree_setup is = {
        .me = match->me,
        .late = match->late,
        .signed_before = match->signed_before,
        .last_tick = town.last_tick,
        .game = {p, game_step, game_save, game_restore, game_hash, nullptr},
        .host = {p, agree_sends, agree_asks, is_stamped},
    };
    memcpy(is.match, match->match, sizeof is.match);
    memcpy(is.keys, match->keys, sizeof is.keys);
    memcpy(is.my_key, match->my_key, sizeof is.my_key);
    p->agree = agree_create(&is);
    return p->agree != nullptr;
}
static void match_stop(void *context) {
    person *p = context;
    agree_destroy(p->agree);
    p->agree = nullptr;
}
static void match_packet(void *context, uint32_t player, const uint8_t *bytes, uint32_t length) {
    agree_receive(((person *)context)->agree, player, bytes, length);
}
static void match_signature(void *context, uint32_t ticket, const uint8_t signature[64]) {
    agree_signed(((person *)context)->agree, ticket, signature);
}
static void match_connected(void *context, uint32_t player) {
    ((person *)context)->connected++;
    agree_connected(((person *)context)->agree, player);
}
static void match_invite(void *context, uint32_t player, const uint8_t key[32]) {
    ((person *)context)->invited++;
    agree_invite(((person *)context)->agree, player, key);
}
static agree_status match_status(void *context) {
    return agree_get_status(((person *)context)->agree);
}
static const uint8_t *match_key(void *context, uint32_t player) {
    return agree_seat_key(((person *)context)->agree, player);
}
static const uint8_t *match_newest_key(void *context, uint32_t player) {
    return agree_newest_seat_key(((person *)context)->agree, player);
}

// 0.33 m, and every thirtieth time much more.
static float match_moved(void *context) {
    person *p = context;
    return ++p->moves % 30 == 0 ? 8.0f : 0.33f;
}

// --- People ------------------------------------------------------------------

static void open_page(int who) {
    person *p = &town.people[who];
    const net_host host = {.context = p,
                           .tell = tell,
                           .random = randomly,
                           .start = match_start,
                           .stop = match_stop,
                           .packet = match_packet,
                           .signature = match_signature,
                           .connected = match_connected,
                           .invite = match_invite,
                           .status = match_status,
                           .key = match_key,
                           .newest_key = match_newest_key,
                           .moved = match_moved};
    net_init(&p->net, &host);
    p->on = true;
    p->page++;
    memset(p->attempts, 0, sizeof p->attempts);
    memset(p->open, 0, sizeof p->open);
    if (p->cheat_count > 0)
        hear(p, NET_CHEATER, 0, 0, p->cheats, 32 * p->cheat_count);
}

// The tab is gone, without a word.
[[maybe_unused]] static void close_page(int who) {
    person *p = &town.people[who];
    if (p->agree != nullptr)
        match_stop(p);
    if (town.lobby_on && p->socket != 0)
        lobby_leave(town.lobby, p->socket, (int64_t)town.now);
    p->socket = 0;
    p->on = false;
}

static void play(int who, bool back) {
    person *p = &town.people[who];
    static uint8_t bytes[sizeof(net_go) + RECORD_MAX];
    net_go go = {.boot = p->page * 100 + (uint32_t)who + 1,
                 .choice = p->choice,
                 .signed_before = back ? p->signed_to : 0,
                 .name_length = (uint32_t)strlen(p->name)};
    memcpy(go.key, p->key, sizeof go.key);
    memcpy(go.room, p->room, sizeof go.room);
    go.build[0] = p->build;
    memcpy(go.name, p->name, go.name_length);
    memcpy(bytes, &go, sizeof go);
    const uint32_t more = back ? p->record_length : 0;
    memcpy(bytes + sizeof go, p->record, more);
    hear(p, NET_GO, 0, 0, bytes, (uint32_t)sizeof go + more);
}

[[maybe_unused]] static void start_lobby(void) {
    lobby_init(town.lobby, town.secret);
    town.lobby_on = true;
}

static void lobby_connects(person *p) {
    lobby_visitor visitor = {.address = ""};
    randomly(nullptr, visitor.nonce, sizeof visitor.nonce);
    lobby_connect(town.lobby, p->socket, &visitor, (int64_t)town.now);
}

[[maybe_unused]] static void stop_lobby(void) {
    town.lobby_on = false;
    for (int i = 0; i < PEOPLE; ++i)
        if (town.people[i].on && town.people[i].socket != 0) {
            town.people[i].socket = 0;
            hear(&town.people[i], NET_LOBBY_CLOSED, 0, 0, nullptr, 0);
        }
}

static void town_begin(void) {
    lobby_state *lobby = malloc(sizeof *lobby);
    if (lobby == nullptr)
        abort();
    memset(&town, 0, sizeof town);
    memset(stored, 0, sizeof stored);
    town.lobby = lobby;
    town.now = 1.8e12;
    town.random = 5;
    town.link_time = 100;
    town.last_tick = 3600;
    memset(town.secret, 9, sizeof town.secret);
    start_lobby();
    static const char *const NAMES[PEOPLE] = {"Ada", "Ben", "Cleo", "Dan", "Eve", "Finn"};
    for (int i = 0; i < PEOPLE; ++i) {
        person *p = &town.people[i];
        uint8_t seed[32] = {(uint8_t)(i + 1), 3};
        crypto_ed25519_key_pair(p->secret, p->key, seed);
        p->name = NAMES[i];
        p->choice = (uint8_t)(10 + i);
        // Not new here, or no two of them could play each other for a while.
        lobby_host_store(p->key, 1);
    }
}

static void town_end(void) {
    for (int i = 0; i < PEOPLE; ++i)
        if (town.people[i].agree != nullptr)
            match_stop(&town.people[i]);
    for (int i = 0; i < MAIL_MAX; ++i)
        if (town.mail[i].here)
            free(town.mail[i].bytes);
    free(town.lobby);
}

// --- Time --------------------------------------------------------------------

// Until they wake up.
static bool waits(const mail *m) {
    return town.people[m->to].asleep && (m->kind == TO_PERSON || m->kind == SOCKET_OPENS ||
                                         m->kind == LINK_OPENS || m->kind == SIGNATURE);
}

static void arrive(const mail *m) {
    person *to = &town.people[m->to];
    if (to->asleep && m->kind == PACKET)
        return;
    switch (m->kind) {
    case TO_LOBBY:
        if (town.lobby_on && town.people[m->from].dead_socket != m->socket)
            lobby_hear(town.lobby, m->socket, m->bytes, m->length, (int64_t)town.now);
        break;
    case SOCKET_CLOSES:
        if (town.lobby_on)
            lobby_leave(town.lobby, m->socket, (int64_t)town.now);
        break;
    case TO_PERSON:
        if (!to->on || to->socket != m->socket || to->dead_socket == m->socket)
            break;
        if (m->length == 0)
            hear(to, NET_LOBBY_CLOSED, 0, 0, nullptr, 0);
        else
            hear(to, NET_LOBBY_HEARD, 0, 0, m->bytes, m->length);
        break;
    case SOCKET_OPENS:
        if (!to->on || to->socket != m->socket)
            break;
        if (!town.lobby_on) {
            to->socket = 0;
            hear(to, NET_LOBBY_CLOSED, 0, 0, nullptr, 0);
            break;
        }
        hear(to, NET_LOBBY_OPENED, 0, 0, nullptr, 0);
        lobby_connects(to);
        break;
    case LINK_OPENS:
        for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat)
            if (to->on && to->page == m->page && to->attempts[seat] == m->attempt &&
                !to->open[seat]) {
                to->open[seat] = true;
                hear(to, NET_LINK_OPENED, seat, m->attempt, nullptr, 0);
            }
        break;
    case PACKET:
        for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat)
            if (to->on && to->attempts[seat] == m->attempt && to->open[seat])
                hear(to, NET_LINK_HEARD, seat, m->attempt, m->bytes, m->length);
        break;
    case SIGNATURE:
        if (to->on && to->page == m->page)
            hear(to, NET_SIGNED, m->attempt, 0, m->bytes, m->length);
        break;
    }
}

static void deliver(void) {
    // In the order they are due.
    for (;;) {
        int next = -1;
        for (int i = 0; i < town.mail_end; ++i) {
            const mail *m = &town.mail[i];
            if (m->here && m->due <= town.now && !waits(m) &&
                (next < 0 || m->due < town.mail[next].due ||
                 (m->due == town.mail[next].due && m->order < town.mail[next].order)))
                next = i;
        }
        if (next < 0)
            return;
        const mail m = town.mail[next];
        town.mail[next].here = false;
        arrive(&m);
        free(m.bytes);
    }
}

// The match has stopped proposing a newcomer, and voted, before the lobby gives up.
static_assert(AGREE_ACCEPT_TICKS * 1000 / 60 + 1000 < LOBBY_SEAT_TIME);

static void pass_time(double ms) {
    for (double end = town.now + ms; town.now < end;) {
        town.now += (double)STEP_MS;
        deliver();
        if (town.lobby_on && town.now - town.lobby_ticked >= 500) {
            town.lobby_ticked = town.now;
            lobby_tick(town.lobby, (int64_t)town.now);
        }
        for (int i = 0; i < PEOPLE; ++i) {
            person *p = &town.people[i];
            if (!p->on || p->asleep)
                continue;
            if (p->agree != nullptr) {
                const agree_input input = {
                    .bytes = {(uint8_t)((uint64_t)town.now / 200 + (uint64_t)i), (uint8_t)i}};
                if (p->two_faced)
                    contradict(p);
                agree_step(p->agree, town.now, input);
                agree_work(p->agree);
            }
            net_step(&p->net, town.now);
        }
    }
}

// Until all of these (a bit for each) are at that stage; false if it takes too long.
static bool until(uint32_t people, net_stage stage, double patience) {
    for (double end = town.now + patience; town.now < end; pass_time(50)) {
        bool all = true;
        for (int i = 0; i < PEOPLE; ++i)
            all = all && ((people >> i & 1) == 0 || town.people[i].view.stage == stage);
        if (all)
            return true;
    }
    for (int i = 0; i < PEOPLE; ++i)
        if ((people >> i & 1) != 0)
            printf("  %s is at stage %u, error %u\n", town.people[i].name,
                   town.people[i].view.stage, town.people[i].view.error);
    return false;
}

// The lobby and the match have the same people in the same seats, and whoever sits there
// is linked to the others and can come back. Asked about the match that `who` is in.
[[maybe_unused]] static bool lobby_and_match_agree(int who) {
    const person *p = &town.people[who];
    if (p->agree == nullptr)
        return false;
    const lobby_match *match = nullptr;
    for (uint32_t i = 0; i < LOBBY_PLAYERS && match == nullptr; ++i)
        if (town.lobby->matches[i].state == LOBBY_RUNNING &&
            memcmp(town.lobby->matches[i].lineup.match, p->match.match, LOBBY_MATCH_SIZE) == 0)
            match = &town.lobby->matches[i];
    bool all = match != nullptr;
    for (uint32_t seat = 0; seat < NET_PLAYERS && all; ++seat) {
        const uint8_t *key = agree_seat_key(p->agree, p->net.player_of[seat]);
        const person *sits = nullptr;
        for (int i = 0; i < PEOPLE; ++i)
            if (memcmp(town.people[i].key, key, 32) == 0)
                sits = &town.people[i];
        bool fine = sits != nullptr && sits->agree != nullptr &&
                    memcmp(match->seats[seat].key, key, 32) == 0 && !match->seats[seat].offered &&
                    (sits->net.original || sits->net.has_pass) && sits->record_length > 0;
        for (uint32_t other = 0; other < NET_PLAYERS && fine; ++other)
            fine = other == seat || sits->net.links[other].open;
        if (!fine)
            printf("  seat %u of %s's match: %s\n", seat, p->name, sits ? sits->name : "nobody");
        all = fine;
    }
    return all;
}

#endif // TESTS_TOWN_H
