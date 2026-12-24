// From looking for a match to being in one, and everything that can go wrong on
// the way there.

#include "net/town.h"
#include "runtime/check.h"

enum { ADA, BEN, CLEO, DAN, EVE, FINN };
enum { FOUR = 0b1111 };

static void arrive_all(uint32_t people) {
    for (int i = 0; i < PEOPLE; ++i)
        if ((people >> i & 1) != 0) {
            open_page(i);
            play(i, false);
        }
}

static bool all_match(uint32_t people) {
    const person *first = nullptr;
    for (int i = 0; i < PEOPLE; ++i) {
        const person *p = &town.people[i];
        if ((people >> i & 1) == 0)
            continue;
        if (first == nullptr)
            first = p;
        if (memcmp(p->match.match, first->match.match, sizeof p->match.match) != 0 ||
            memcmp(p->match.keys, first->match.keys, sizeof p->match.keys) != 0 ||
            memcmp(p->match.choices, first->match.choices, sizeof p->match.choices) != 0 ||
            memcmp(p->match.draw, first->match.draw, sizeof p->match.draw) != 0)
            return false;
    }
    return true;
}

// Four find each other, play, and all agree on how it ended.
static void test_a_match(void) {
    uint32_t orders = 0;
    for (uint32_t seed = 1; seed <= 6; ++seed) {
        town_begin();
        town.random = seed;
        town.last_tick = 600;
        arrive_all(FOUR);
        CHECK(until(FOUR, NET_PLAYING, 15000));
        CHECK(all_match(FOUR));
        uint32_t offers = 0;
        for (int i = 0; i < 4; ++i)
            offers += town.people[i].offers;
        CHECK(offers == 6); // of two, only one calls the other
        for (int i = 0; i < 4; ++i) {
            const person *p = &town.people[i];
            const net_match *m = &p->match;
            // Every number is about the player it says.
            CHECK(memcmp(m->keys[m->me], p->key, 32) == 0);
            CHECK(m->choices[m->me] == p->choice);
            CHECK(p->view.me == m->me && p->view.count == 4);
            for (int other = 0; other < 4; ++other) {
                const person *o = &town.people[other];
                const struct net_view_seat *seat = &p->view.seats[o->match.me];
                CHECK(seat->name_length == strlen(o->name) &&
                      memcmp(seat->name, o->name, seat->name_length) == 0);
                CHECK(seat->flags == (NET_SEAT_READY | NET_SEAT_HERE));
                CHECK(seat->quality == NET_GOOD || other == i);
                CHECK_NEAR(seat->delay, other == i ? 0 : 20, 11);
            }
            orders |= p->net.player_of[p->net.seat] != p->net.seat ? 1u : 0u;
            CHECK(p->record_length > 0);
        }
        CHECK(until(FOUR, NET_OVER, 20000));
        pass_time(1000);
        for (int i = 0; i < 4; ++i) {
            const agree_status is = agree_get_status(town.people[i].agree);
            CHECK(is.result == agree_get_status(town.people[0].agree).result);
            CHECK(is.result_signers == FOUR);
            for (uint32_t s = 0; s < 4; ++s)
                CHECK((town.people[i].view.seats[s].flags & NET_SEAT_SIGNED) != 0);
            CHECK(town.people[i].record_length == 0); // nothing to go back to
            CHECK(town.people[i].net.lobby == NET_LOBBY_AWAY);
        }
        // Once more, with whoever is there.
        for (int i = 0; i < 4; ++i)
            play(i, false);
        CHECK(until(FOUR, NET_PLAYING, 15000));
        CHECK(town.people[0].started == 2 && all_match(FOUR));
        town_end();
    }
    CHECK(orders == 1); // the draw mixes the seats
}

// Three wait, and are told so, until they leave.
static void test_waiting(void) {
    town_begin();
    arrive_all(0b0111);
    pass_time(5000);
    for (int i = 0; i < 3; ++i) {
        CHECK(town.people[i].view.stage == NET_WAITING);
        CHECK(town.people[i].view.waiting == 3);
    }
    hear(&town.people[BEN], NET_LEAVE, 0, 0, nullptr, 0);
    pass_time(3000);
    CHECK(town.people[BEN].view.stage == NET_OFFLINE && !net_awake(&town.people[BEN].net));
    CHECK(town.people[ADA].view.waiting == 2);
    town_end();
}

// Friends with an invite link play each other, and strangers don't get in.
static void test_friends(void) {
    town_begin();
    for (int i = ADA; i <= DAN; ++i)
        memset(town.people[i].room, 7, LOBBY_ROOM_SIZE);
    arrive_all(0b110111); // Dan isn't there yet
    pass_time(10000);
    for (int i = 0; i < PEOPLE; ++i)
        CHECK(i == DAN || town.people[i].view.stage == NET_WAITING);
    CHECK(town.people[ADA].view.waiting == 3 && town.people[EVE].view.waiting == 2);
    CHECK(town.people[ADA].view.room[0] == 7 && town.people[EVE].view.room[0] == 0);
    open_page(DAN);
    play(DAN, false);
    CHECK(until(FOUR, NET_PLAYING, 15000));
    CHECK(town.people[EVE].view.stage == NET_WAITING);
    town_end();
}

// Two who can't reach each other play all the same, through the others.
static void test_a_link_that_never_works(void) {
    town_begin();
    town.last_tick = 900;
    town.blocked[ADA][CLEO] = town.blocked[CLEO][ADA] = true;
    arrive_all(FOUR);
    CHECK(until(FOUR, NET_PLAYING, 25000));
    pass_time(3000);
    const person *ada = &town.people[ADA];
    const struct net_view_seat *cleo = &ada->view.seats[town.people[CLEO].match.me];
    CHECK(cleo->quality == NET_POOR && cleo->flags == NET_SEAT_HERE);
    CHECK(until(FOUR, NET_OVER, 25000));
    for (int i = 0; i < 4; ++i)
        CHECK(agree_get_status(town.people[i].agree).result ==
              agree_get_status(town.people[0].agree).result);
    town_end();
}

// Nobody has to play somebody whom they caught cheating before.
static void test_a_known_cheat(void) {
    town_begin();
    memcpy(town.people[ADA].cheats[0], town.people[DAN].key, 32);
    town.people[ADA].cheat_count = 1;
    arrive_all(FOUR);
    pass_time(20000);
    for (int i = 0; i < 4; ++i)
        CHECK(town.people[i].started == 0);
    open_page(EVE);
    play(EVE, false);
    CHECK(until(0b10111, NET_PLAYING, 30000));
    CHECK(town.people[DAN].view.stage == NET_WAITING);
    town_end();
}

// The lobby may be wrong, or lie. Nobody plays on its word alone.
static uint32_t lie;
static bool lies(int to, lobby_message *m) {
    if (to != ADA)
        return true;
    switch (lie) {
    case 0:
        if (m->kind == LOBBY_DRAW)
            m->draw.signatures[2][5] ^= 1;
        break;
    case 1:
        if (m->kind == LOBBY_DRAW) // it swaps Ada's own seal for another
            for (int seat = 0; seat < 4; ++seat)
                m->draw.seals[seat][0] ^= 1;
        break;
    case 2:
        if (m->kind == LOBBY_GO)
            m->go.lineup.numbers[3][9] ^= 1;
        break;
    case 3:
        if (m->kind == LOBBY_GO)
            m->go.lineup.keys[1][0] ^= 1;
        break;
    default:
        break;
    }
    return true;
}

static void test_a_lying_lobby(void) {
    for (lie = 0; lie < 4; ++lie) {
        town_begin();
        town.meddle = lies;
        arrive_all(FOUR);
        pass_time(8000);
        CHECK(town.people[ADA].started == 0);
        CHECK(town.people[ADA].view.stage == NET_OFFLINE);
        CHECK(town.people[ADA].view.error == NET_ERROR_LINEUP);
        town_end();
    }
}

static bool old_lobby(int to, lobby_message *m) {
    (void)to;
    (void)m;
    return true;
}

static void test_another_version(void) {
    town_begin();
    town.meddle = old_lobby;
    open_page(ADA);
    play(ADA, false);
    pass_time(20);
    uint8_t hi[LOBBY_MESSAGE_MAX] = {LOBBY_HI, LOBBY_PROTOCOL + 1, 1, 2, 3};
    hear(&town.people[ADA], NET_LOBBY_HEARD, 0, 0, hi, 40);
    pass_time(50);
    CHECK(town.people[ADA].view.stage == NET_OFFLINE);
    CHECK(town.people[ADA].view.error == NET_ERROR_OLD);
    town_end();
}

// The lobby can't be reached for a while: keep trying, and say so.
static void test_no_lobby(void) {
    town_begin();
    town.lobby_on = false;
    arrive_all(FOUR);
    pass_time(10000);
    CHECK(town.people[ADA].view.stage == NET_WAITING);
    CHECK(town.people[ADA].view.error == NET_ERROR_LOST);
    CHECK(town.sockets <= 4 * 6); // not all the time
    start_lobby();
    CHECK(until(FOUR, NET_PLAYING, 40000));
    CHECK(town.people[ADA].view.error == NET_FINE);
    town_end();
}

// It goes away just when the four are getting to know each other.
static void test_the_lobby_restarts_early(void) {
    town_begin();
    town.link_time = 2000;
    arrive_all(FOUR);
    CHECK(until(FOUR, NET_MEETING, 10000));
    stop_lobby();
    pass_time(500);
    CHECK(town.people[ADA].view.stage == NET_WAITING);
    start_lobby();
    CHECK(until(FOUR, NET_PLAYING, 40000));
    CHECK(all_match(FOUR));
    town_end();
}

// Nothing happens for minutes, and the lobby still knows that I am there.
static void test_a_long_wait(void) {
    town_begin();
    arrive_all(0b01);
    pass_time(1000);
    const uint32_t sockets = town.sockets;
    pass_time(200000);
    CHECK(town.sockets == sockets);
    CHECK(town.people[ADA].view.stage == NET_WAITING);
    arrive_all(0b1110);
    CHECK(until(FOUR, NET_PLAYING, 40000));
    town_end();
}

// The same player in a second browser: the first one stops, and doesn't fight back.
static void test_twice(void) {
    town_begin();
    memcpy(town.people[BEN].key, town.people[ADA].key, 32);
    memcpy(town.people[BEN].secret, town.people[ADA].secret, 64);
    arrive_all(0b01);
    pass_time(2000);
    arrive_all(0b10);
    pass_time(5000);
    CHECK(town.people[ADA].view.stage == NET_OFFLINE);
    CHECK(town.people[ADA].view.error == NET_ERROR_REPLACED);
    CHECK(town.people[BEN].view.stage == NET_WAITING);
    town_end();
}

static void test_a_browser_that_cannot_sign(void) {
    town_begin();
    open_page(ADA);
    play(ADA, false);
    for (int i = 0; i < 20 && town.people[ADA].net.hello_ticket == 0; ++i)
        pass_time(10);
    hear(&town.people[ADA], NET_SIGNED, town.people[ADA].net.hello_ticket, 0, nullptr, 0);
    pass_time(50);
    CHECK(town.people[ADA].view.stage == NET_OFFLINE);
    CHECK(town.people[ADA].view.error == NET_ERROR_SIGN);
    town_end();
}

// Whatever comes in, from the lobby or the page, nothing breaks.
static void test_nonsense(void) {
    town_begin();
    arrive_all(FOUR);
    for (int round = 0; round < 6000; ++round) {
        uint8_t bytes[600];
        randomly(nullptr, bytes, sizeof bytes);
        const uint32_t length = (uint32_t)(chance() * sizeof bytes);
        person *p = &town.people[round % 4];
        const uint32_t type = (uint32_t)(chance() * 14);
        const uint32_t seat = (uint32_t)(chance() * 6);
        if (type == NET_LEAVE || type == NET_CHEATER || type == NET_GO)
            continue;
        if (type == NET_LOBBY_HEARD)
            bytes[0] = (uint8_t)(32 + bytes[0] % 24);
        const bool fits = chance() < 0.5 && seat < 4;
        if (type == NET_LINK_CLOSED || type == NET_LOBBY_CLOSED ||
            (type == NET_SIGNED && length == 0))
            continue; // true whenever the page says it
        hear(p, type, seat, fits ? p->net.links[seat].attempt : 77, bytes, length);
        if (round % 20 == 0)
            pass_time(10);
    }
    CHECK(until(FOUR, NET_PLAYING, 40000));
    town_end();
}

int main(void) {
    test_a_match();
    test_waiting();
    test_friends();
    test_a_link_that_never_works();
    test_a_known_cheat();
    test_a_lying_lobby();
    test_another_version();
    test_no_lobby();
    test_the_lobby_restarts_early();
    test_a_long_wait();
    test_twice();
    test_a_browser_that_cannot_sign();
    test_nonsense();
    return check_report();
}
