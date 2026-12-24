// The lobby's rules one by one, without a Worker or a socket. How they work out
// for a whole crowd is in test_lobby_crowd.c.

#include "lobby/lobby.h"

#include "player.h"
#include "runtime/check.h"

static lobby_state lobby;
static int64_t now = 1700000000000;
static const uint8_t SECRET[32] = "only this lobby knows it";

// ── Browsers ───────────────────────────────────────────────────────────────

enum { SOCKETS = LOBBY_PLAYERS + 512, HEARD = 64 };

typedef struct browser {
    test_key key;
    uint32_t number, socket;
    uint8_t room, build; // build 0: the usual one
    double east;         // where on the equator, in degrees
    bool strict;
} browser;

// The last message of each kind that was sent to each socket
static lobby_message *heard[SOCKETS][HEARD];
static uint8_t heard_details[4];
static bool closed[SOCKETS];
static uint32_t last_socket;

static uint8_t stored_key[64][LOBBY_KEY_SIZE];
static int64_t stored_value[64];
static uint32_t stored;

void lobby_host_send(uint32_t socket, const uint8_t *bytes, uint32_t length) {
    CHECK(socket != 0 && socket <= last_socket && !closed[socket]);
    lobby_message message;
    CHECK(lobby_decode(bytes, length, &message));
    if (message.kind == LOBBY_SIGNAL)
        memcpy(heard_details, message.signal.bytes, sizeof heard_details);
    lobby_message **slot = &heard[socket][message.kind];
    if (!*slot)
        *slot = malloc(sizeof **slot);
    **slot = message;
}

void lobby_host_close(uint32_t socket) {
    CHECK(!closed[socket]);
    closed[socket] = true;
}

void lobby_host_store(const uint8_t key[LOBBY_KEY_SIZE], int64_t value) {
    memcpy(stored_key[stored], key, LOBBY_KEY_SIZE);
    stored_value[stored++] = value;
}

int64_t lobby_host_recall(const uint8_t key[LOBBY_KEY_SIZE]) {
    for (uint32_t i = 0; i < stored; i++)
        if (memcmp(stored_key[i], key, LOBBY_KEY_SIZE) == 0)
            return stored_value[i];
    return 0;
}

static void forget_heard(void) {
    for (uint32_t i = 0; i < SOCKETS; i++)
        for (uint32_t j = 0; j < HEARD; j++) {
            free(heard[i][j]);
            heard[i][j] = nullptr;
        }
}

static void fresh_lobby(void) {
    forget_heard();
    memset(closed, 0, sizeof closed);
    last_socket = 0;
    stored = 0;
    lobby_init(&lobby, SECRET);
}

// Forgets everything but its secret, and loses every socket.
static void restart(void) {
    memset(closed, 1, last_socket + 1);
    lobby_init(&lobby, SECRET);
}

static uint32_t connect_at(const char *address, double east) {
    lobby_visitor visitor = {.address = address, .has_place = true, .longitude = east};
    const uint32_t socket = ++last_socket;
    memcpy(visitor.nonce, &socket, sizeof socket);
    lobby_connect(&lobby, socket, &visitor, now);
    return socket;
}

static uint32_t connect_from(const char *address) {
    return connect_at(address, 0);
}

static void send(uint32_t socket, const lobby_message *message) {
    uint8_t bytes[LOBBY_MESSAGE_MAX];
    const uint32_t length = lobby_encode(message, bytes, sizeof bytes);
    CHECK(length > 0);
    lobby_hear(&lobby, socket, bytes, length, now);
}

static lobby_message *last(const browser *b, lobby_kind kind) {
    return heard[b->socket][kind];
}

static uint8_t refusal(uint32_t socket) {
    return closed[socket] && heard[socket][LOBBY_REFUSED]
               ? heard[socket][LOBBY_REFUSED]->refused.why
               : 0;
}

static void say_hello(browser *b, const lobby_lineup *lineup, const lobby_pass *pass) {
    b->socket = connect_at("", b->east);
    lobby_message hello = test_hello(&b->key, heard[b->socket][LOBBY_HI]->hi.nonce);
    hello.hello.room[0] = b->room;
    if (b->build)
        hello.hello.build[0] = b->build;
    hello.hello.strict = b->strict;
    hello.hello.back = lineup != nullptr;
    if (lineup)
        hello.hello.lineup = *lineup;
    hello.hello.has_pass = pass != nullptr;
    if (pass)
        hello.hello.pass = *pass;
    send(b->socket, &hello);
}

static browser arrive_as(browser b) {
    b.key = test_key_make(b.number);
    say_hello(&b, nullptr, nullptr);
    CHECK(last(&b, LOBBY_WAIT) != nullptr);
    return b;
}

static browser arrive(uint32_t number, uint8_t room) {
    return arrive_as((browser){.number = number, .room = room});
}

static void number_of(const browser *b, uint8_t number[LOBBY_NUMBER_SIZE]) {
    memset(number, (int)b->number + 1, LOBBY_NUMBER_SIZE);
}

static lobby_message link_of(const browser *b, uint16_t ms) {
    const lobby_message *meet = last(b, LOBBY_MEET);
    uint8_t number[LOBBY_NUMBER_SIZE];
    number_of(b, number);
    return test_link(&b->key, meet->meet.match, meet->meet.keys,
                     (uint16_t[LOBBY_SEATS]){ms, ms, ms, ms}, number);
}

static void show(const browser *b) {
    lobby_message message = {.kind = LOBBY_SHOW};
    memcpy(message.show.match, last(b, LOBBY_MEET)->meet.match, LOBBY_MATCH_SIZE);
    number_of(b, message.show.number);
    send(b->socket, &message);
}

static void meet(browser four[4], uint32_t first, uint8_t room) {
    for (uint32_t i = 0; i < 4; i++)
        four[i] = arrive(first + i, room);
    now += room ? 500 : LOBBY_NEW_WAIT; // they are all new
    lobby_tick(&lobby, now);
    for (uint32_t i = 0; i < 4; i++)
        CHECK(last(&four[i], LOBBY_MEET) != nullptr);
}

// From MEET to GO
static lobby_lineup agree(const browser four[4]) {
    for (uint32_t i = 0; i < 4; i++) {
        const lobby_message link = link_of(&four[i], 20);
        send(four[i].socket, &link);
    }
    for (uint32_t i = 0; i < 4; i++)
        show(&four[i]);
    for (uint32_t i = 0; i < 4; i++) {
        CHECK(last(&four[i], LOBBY_GO) != nullptr);
        CHECK(lobby_lineup_is_real(&last(&four[i], LOBBY_GO)->go.lineup));
    }
    return last(&four[0], LOBBY_GO)->go.lineup;
}

static lobby_lineup start_match(browser four[4], uint32_t first, uint8_t room) {
    meet(four, first, room);
    return agree(four);
}

static uint32_t seat_of(const browser *b) {
    return last(b, LOBBY_MEET)->meet.seat;
}

static void about_seat(const browser *b, lobby_kind kind, const lobby_lineup *lineup,
                       uint32_t seat) {
    lobby_message message = {.kind = kind, .seat.seat = (uint8_t)seat};
    memcpy(message.seat.match, lineup->match, LOBBY_MATCH_SIZE);
    send(b->socket, &message);
}

static void say_seated(const browser *b, const lobby_lineup *lineup, uint32_t seat,
                       const browser *newcomer) {
    lobby_message message = {.kind = LOBBY_SEATED, .seated.seat = (uint8_t)seat};
    memcpy(message.seated.match, lineup->match, LOBBY_MATCH_SIZE);
    memcpy(message.seated.key, newcomer->key.open, LOBBY_KEY_SIZE);
    send(b->socket, &message);
}

// The first two say that this seat is open, and the lobby looks for somebody.
static void call_open(const browser four[4], const lobby_lineup *lineup, uint32_t seat) {
    about_seat(&four[0], LOBBY_OPEN, lineup, seat);
    about_seat(&four[1], LOBBY_OPEN, lineup, seat);
    lobby_tick(&lobby, now);
}

static bool offered(const browser *b) {
    return last(b, LOBBY_JOIN) && !last(b, LOBBY_JOIN)->join.back;
}

static void say_no(const browser *b, uint8_t who) {
    lobby_message no = {.kind = LOBBY_NO, .no.who = who};
    memcpy(no.no.match, last(b, LOBBY_MEET)->meet.match, LOBBY_MATCH_SIZE);
    send(b->socket, &no);
}

// Time goes by for these players, who do nothing but ping.
static void idle(const browser *players, uint32_t count, int64_t ms) {
    for (const int64_t end = now + ms; now < end;) {
        now += end - now < 25000 ? end - now : 25000;
        for (uint32_t i = 0; i < count; i++)
            send(players[i].socket, &(lobby_message){.kind = LOBBY_PING});
        lobby_tick(&lobby, now);
    }
}

// ── The tests ──────────────────────────────────────────────────────────────

static void hello_needs_proof(void) {
    fresh_lobby();
    const test_key me = test_key_make(1), other = test_key_make(2);

    const uint32_t socket = connect_from("");
    CHECK(heard[socket][LOBBY_HI]->hi.protocol == LOBBY_PROTOCOL);
    lobby_message hello = test_hello(&me, heard[socket][LOBBY_HI]->hi.nonce);
    memcpy(hello.hello.key, other.open, LOBBY_KEY_SIZE); // somebody else's key
    send(socket, &hello);
    CHECK(refusal(socket) == LOBBY_REFUSED_PROOF);

    // A signature from another connection
    const uint32_t first = connect_from(""), second = connect_from("");
    hello = test_hello(&me, heard[first][LOBBY_HI]->hi.nonce);
    send(second, &hello);
    CHECK(refusal(second) == LOBBY_REFUSED_PROOF);
    send(first, &hello);
    CHECK(!closed[first] && heard[first][LOBBY_WAIT]->wait.waiting == 1);
    send(first, &hello); // once is enough
    CHECK(refusal(first) == LOBBY_REFUSED_NONSENSE);

    // Another version, whatever comes after its number
    const uint32_t old = connect_from("");
    lobby_hear(&lobby, old, (const uint8_t[]){LOBBY_HELLO, LOBBY_PROTOCOL + 1, 9}, 3, now);
    CHECK(refusal(old) == LOBBY_REFUSED_PROTOCOL);

    // Nothing else before hello, except a ping
    const uint32_t early = connect_from("");
    send(early, &(lobby_message){.kind = LOBBY_PING});
    CHECK(heard[early][LOBBY_PONG] != nullptr);
    send(early, &(lobby_message){.kind = LOBBY_END});
    CHECK(refusal(early) == LOBBY_REFUSED_NONSENSE);
}

static void full(void) {
    fresh_lobby();
    char address[32];
    for (uint32_t i = 0; i < LOBBY_PLAYERS; i++) {
        snprintf(address, sizeof address, "10.0.0.%u", i / LOBBY_PER_ADDRESS);
        CHECK(!closed[connect_from(address)]);
    }
    const uint32_t late = connect_from("10.9.9.9");
    CHECK(refusal(late) == LOBBY_REFUSED_FULL);
    lobby_tick(&lobby, now);
    lobby_leave(&lobby, 1, now);
    CHECK(!closed[connect_from("10.9.9.9")]); // room again

    fresh_lobby();
    for (uint32_t i = 0; i < LOBBY_PER_ADDRESS; i++) {
        snprintf(address, sizeof address, "2001:db8:0:7:%x::1", i + 1);
        CHECK(!closed[connect_from(address)]);
    }
    CHECK(refusal(connect_from("2001:db8:0:7::5")) == LOBBY_REFUSED_FULL); // the same home
    CHECK(!closed[connect_from("2001:db8:0:8::5")]);
    CHECK(!closed[connect_from("2001:db8::5")]);
}

static void too_much_and_too_little(void) {
    fresh_lobby();
    const browser noisy = arrive(1, 0), quiet = arrive(2, 0);
    for (int i = 0; i < LOBBY_BURST + 1 && !closed[noisy.socket]; i++)
        send(noisy.socket, &(lobby_message){.kind = LOBBY_PING});
    CHECK(refusal(noisy.socket) == LOBBY_REFUSED_BUSY);

    // Long messages count for more, and a clock that is set back for nothing.
    const browser wordy = arrive(3, 0);
    static const uint8_t details[LOBBY_SIGNAL_MAX] = {};
    const lobby_message longest = {.kind = LOBBY_SIGNAL,
                                   .signal = {.bytes = details, .length = LOBBY_SIGNAL_MAX}};
    for (int i = 0; i < LOBBY_BURST / 5 && !closed[wordy.socket]; i++)
        send(wordy.socket, &longest);
    CHECK(refusal(wordy.socket) == LOBBY_REFUSED_BUSY);
    now -= 3600000;
    send(quiet.socket, &(lobby_message){.kind = LOBBY_PING});
    CHECK(!closed[quiet.socket]);
    now += 3600000;
    send(quiet.socket, &(lobby_message){.kind = LOBBY_PING});

    // Once every 25 seconds is fine, for hours.
    for (int i = 0; i < 1000; i++) {
        now += 25000;
        send(quiet.socket, &(lobby_message){.kind = LOBBY_PING});
        lobby_tick(&lobby, now);
    }
    CHECK(!closed[quiet.socket]);
    now += LOBBY_SILENT_TIME + 1;
    lobby_tick(&lobby, now);
    CHECK(refusal(quiet.socket) == LOBBY_REFUSED_SILENT);

    const uint32_t mute = connect_from("");
    now += LOBBY_HELLO_TIME + 1;
    lobby_tick(&lobby, now);
    CHECK(refusal(mute) == LOBBY_REFUSED_SILENT);

    const uint32_t big = connect_from("");
    lobby_hear(&lobby, big, nullptr, LOBBY_MESSAGE_MAX + 1, now);
    CHECK(refusal(big) == LOBBY_REFUSED_NONSENSE);
}

static void details_stay_in_the_group(void) {
    fresh_lobby();
    browser four[4];
    meet(four, 1, 0);
    const browser other = arrive(9, 0);
    static const uint8_t details[] = {1, 2, 3, 4};
    lobby_message signal = {.kind = LOBBY_SIGNAL,
                            .signal = {.peer = four[1].socket, .bytes = details, .length = 4}};
    memcpy(signal.signal.match, last(&four[0], LOBBY_MEET)->meet.match, LOBBY_MATCH_SIZE);

    send(other.socket, &signal);
    CHECK(last(&four[1], LOBBY_SIGNAL) == nullptr);
    send(four[0].socket, &signal);
    CHECK(last(&four[1], LOBBY_SIGNAL)->signal.peer == four[0].socket);
    CHECK(memcmp(heard_details, details, sizeof details) == 0);
    CHECK(last(&four[2], LOBBY_SIGNAL) == nullptr);
    signal.signal.peer = other.socket;
    send(four[0].socket, &signal);
    CHECK(last(&other, LOBBY_SIGNAL) == nullptr);
}

static void only_the_faulty_one_goes(void) {
    fresh_lobby();
    browser four[4];
    meet(four, 1, 0);
    lobby_message link = link_of(&four[2], 20);
    link.link.signature[5] ^= 1;
    send(four[2].socket, &link);
    CHECK(last(&four[2], LOBBY_OUT)->out.why == LOBBY_OUT_SLOW);
    CHECK(last(&four[0], LOBBY_OFF)->off.why == LOBBY_OFF_NO);
    CHECK(last(&four[0], LOBBY_WAIT)->wait.waiting >= 1 && last(&four[0], LOBBY_OUT) == nullptr);

    fresh_lobby();
    meet(four, 1, 0);
    for (uint32_t i = 0; i < 4; i++) {
        link = link_of(&four[i], 20);
        send(four[i].socket, &link);
    }
    CHECK(last(&four[3], LOBBY_DRAW) != nullptr);
    four[3].number = 77; // another number than the one under the seal
    show(&four[3]);
    CHECK(last(&four[3], LOBBY_OUT) != nullptr && last(&four[0], LOBBY_OFF) != nullptr);
}

static void too_far_is_called_off(void) {
    fresh_lobby();
    browser four[4];
    meet(four, 1, 0);
    for (uint32_t i = 0; i < 4; i++) {
        const lobby_message link = link_of(&four[i], i == 1 ? 151 : 20); // the worse one counts
        send(four[i].socket, &link);
    }
    for (uint32_t i = 0; i < 4; i++)
        CHECK(last(&four[i], LOBBY_OFF)->off.why == LOBBY_OFF_FAR);
    // It is remembered: these four aren't tried again.
    forget_heard();
    now += 20000;
    lobby_tick(&lobby, now);
    CHECK(last(&four[0], LOBBY_MEET) == nullptr);

    // Friends may be as far apart as they like.
    fresh_lobby();
    meet(four, 1, 5);
    CHECK(last(&four[0], LOBBY_MEET)->meet.friends);
    for (uint32_t i = 0; i < 4; i++) {
        const lobby_message link = link_of(&four[i], 400);
        send(four[i].socket, &link);
    }
    CHECK(last(&four[0], LOBBY_DRAW) != nullptr);
}

// Four who all measure `ms` to each other, except the first two (by seat): one
// of those says they have no link at all.
static void link_all_but_one(const browser four[4], uint16_t ms) {
    for (uint32_t i = 0; i < 4; i++) {
        lobby_message link = link_of(&four[i], ms);
        if (seat_of(&four[i]) == 0)
            link.link.ms[1] = LOBBY_NO_LINK;
        send(four[i].socket, &link);
    }
}

static void packets_may_be_passed_on(void) {
    browser four[4];
    for (int far = 0; far < 2; far++) {
        fresh_lobby();
        meet(four, 1, 0);
        link_all_but_one(four, far ? 81 : 80); // twice that, by way of a third
        CHECK((last(&four[0], LOBBY_DRAW) != nullptr) == !far);
        CHECK((last(&four[0], LOBBY_OFF) != nullptr) == far);
    }
    // Among friends it may take long, but there has to be a way.
    fresh_lobby();
    meet(four, 1, 5);
    link_all_but_one(four, 400);
    CHECK(last(&four[0], LOBBY_DRAW) != nullptr);
    fresh_lobby();
    meet(four, 1, 5);
    for (uint32_t i = 0; i < 4; i++) {
        const lobby_message link = link_of(&four[i], i == 0 ? LOBBY_NO_LINK : 20);
        send(four[i].socket, &link);
    }
    CHECK(last(&four[1], LOBBY_OFF) && last(&four[1], LOBBY_OFF)->off.why == LOBBY_OFF_FAR);
}

// One of four lives this far east. Are they put together right after `waited` ms?
static bool meets_after(double east, uint8_t room, int64_t waited) {
    fresh_lobby();
    browser four[4];
    for (uint32_t i = 0; i < 4; i++) {
        lobby_host_store(test_key_make(i + 1).open, now - LOBBY_NEW_TIME); // nobody is new
        four[i] = arrive_as((browser){.number = i + 1, .room = room, .east = i == 3 ? east : 0});
    }
    now += waited;
    lobby_tick(&lobby, now);
    return last(&four[0], LOBBY_MEET) != nullptr;
}

static void the_nearest_come_first(void) {
    CHECK(meets_after(0, 0, 0));
    CHECK(!meets_after(45, 0, 2999)); // about 60 ms
    CHECK(meets_after(45, 0, 3000));
    CHECK(!meets_after(90, 0, 6999)); // about 110 ms
    CHECK(meets_after(90, 0, 7000));
    CHECK(!meets_after(180, 0, 60000)); // about 210 ms
    CHECK(meets_after(180, 5, 0));      // but friends are friends
}

static void friends_need_four(void) {
    fresh_lobby();
    const browser one = arrive(1, 5), two = arrive(2, 5), three = arrive(3, 5);
    for (uint32_t i = 10; i < 13; i++)
        arrive(i, 0);
    now += 20000;
    lobby_tick(&lobby, now);
    CHECK(last(&one, LOBBY_MEET) == nullptr);
    CHECK(last(&one, LOBBY_WAIT)->wait.waiting == 3); // told as they arrive
    arrive(4, 5);
    lobby_tick(&lobby, now);
    CHECK(last(&one, LOBBY_MEET) && last(&two, LOBBY_MEET) && last(&three, LOBBY_MEET));
}

static void accounts_age_from_their_first_match(void) {
    fresh_lobby();
    browser four[4];
    start_match(four, 1, 5);
    CHECK(stored == 0); // among friends doesn't count
    fresh_lobby();
    start_match(four, 1, 0);
    CHECK(stored == 4 && stored_value[0] == now);
}

static void known_keys_go_back_after_a_restart(void) {
    fresh_lobby();
    browser four[4];
    const lobby_lineup lineup = start_match(four, 1, 0);
    restart();

    for (uint32_t i = 0; i < 4; i++) {
        const uint32_t seat = seat_of(&four[i]);
        say_hello(&four[i], &lineup, nullptr);
        CHECK(last(&four[i], LOBBY_JOIN)->join.back &&
              last(&four[i], LOBBY_JOIN)->join.seat == seat);
        CHECK(last(&four[i], LOBBY_WAIT) == nullptr);
    }
    CHECK(last(&four[0], LOBBY_CAME)->came.peer == four[3].socket);
    CHECK(!last(&four[0], LOBBY_CAME)->came.fresh);

    // Somebody who wasn't in it
    browser stranger = {.key = test_key_make(50)};
    say_hello(&stranger, &lineup, nullptr);
    CHECK(last(&stranger, LOBBY_OUT)->out.why == LOBBY_OUT_NO_MATCH);
    CHECK(last(&stranger, LOBBY_WAIT) == nullptr);
}

static void invented_matches_are_refused(void) {
    fresh_lobby();
    browser four[4];
    const lobby_lineup lineup = start_match(four, 1, 0);

    // Any changed byte
    for (size_t i = 0; i < sizeof lineup; i += 7) {
        restart();
        lobby_lineup changed = lineup;
        ((uint8_t *)&changed)[i] ^= 1;
        say_hello(&four[0], &changed, nullptr);
        CHECK(last(&four[0], LOBBY_JOIN) == nullptr);
    }
    // Four signatures aren't enough: the lobby must have suggested it.
    lobby_init(&lobby, (const uint8_t[32]){1});
    say_hello(&four[0], &lineup, nullptr);
    CHECK(last(&four[0], LOBBY_JOIN) == nullptr);
    // Or in another room
    restart();
    four[0].room = 3;
    say_hello(&four[0], &lineup, nullptr);
    CHECK(last(&four[0], LOBBY_JOIN) == nullptr);
    four[0].room = 0;
    // Or long ago
    restart();
    now += LOBBY_MATCH_TIME + 60000;
    say_hello(&four[0], &lineup, nullptr);
    CHECK(last(&four[0], LOBBY_JOIN) == nullptr);
}

static void open_seats(void) {
    fresh_lobby();
    browser four[4];
    const lobby_lineup lineup = start_match(four, 1, 0);
    const uint32_t gone = seat_of(&four[3]);
    lobby_leave(&lobby, four[3].socket, now);
    CHECK(last(&four[0], LOBBY_GONE)->seat.seat == gone);
    browser five = arrive(5, 0);
    now += LOBBY_NEW_WAIT; // new, and so are the others

    // It takes two.
    about_seat(&four[0], LOBBY_OPEN, &lineup, gone);
    about_seat(&four[0], LOBBY_OPEN, &lineup, gone);
    lobby_tick(&lobby, now);
    CHECK(last(&five, LOBBY_JOIN) == nullptr);
    about_seat(&four[1], LOBBY_OPEN, &lineup, gone);
    lobby_tick(&lobby, now);
    CHECK(last(&five, LOBBY_JOIN) != nullptr);
    CHECK(!last(&five, LOBBY_JOIN)->join.back && last(&five, LOBBY_JOIN)->join.seat == gone);
    CHECK(last(&four[2], LOBBY_CAME)->came.fresh);

    // Until voted in, the newcomer has no say: not about their own seat, nor
    // about anyone else's.
    say_seated(&five, &lineup, gone, &five);
    CHECK(last(&five, LOBBY_PASS) == nullptr);
    browser six = arrive(6, 0);
    now += LOBBY_NEW_WAIT; // so that six would fit any free seat
    about_seat(&five, LOBBY_OPEN, &lineup, seat_of(&four[2]));
    about_seat(&four[0], LOBBY_OPEN, &lineup, seat_of(&four[2]));
    lobby_tick(&lobby, now);
    CHECK(last(&four[2], LOBBY_OUT) == nullptr && last(&six, LOBBY_JOIN) == nullptr);

    // And it takes two again to say that somebody was voted in.
    say_seated(&four[1], &lineup, gone, &five);
    say_seated(&four[1], &lineup, gone, &five);
    CHECK(last(&five, LOBBY_PASS) == nullptr);
    say_seated(&four[2], &lineup, gone, &six); // that isn't who was asked
    CHECK(last(&five, LOBBY_PASS) == nullptr && last(&six, LOBBY_PASS) == nullptr);
    say_seated(&four[2], &lineup, gone, &five);
    CHECK(last(&five, LOBBY_PASS) != nullptr);
    CHECK(memcmp(stored_key[4], five.key.open, LOBBY_KEY_SIZE) == 0);
    const lobby_pass pass = last(&five, LOBBY_PASS)->pass.pass;

    // Late voices don't open it again.
    about_seat(&four[0], LOBBY_OPEN, &lineup, gone);
    about_seat(&four[2], LOBBY_OPEN, &lineup, gone);
    lobby_tick(&lobby, now);
    CHECK(last(&five, LOBBY_OUT) == nullptr);

    // After a restart the pass counts for more than the line-up, whoever is first.
    restart();
    say_hello(&four[3], &lineup, nullptr);
    CHECK(last(&four[3], LOBBY_JOIN) != nullptr);
    say_hello(&five, &lineup, &pass);
    CHECK(last(&five, LOBBY_JOIN)->join.back && last(&five, LOBBY_JOIN)->join.seat == gone);
    CHECK(last(&four[3], LOBBY_OUT)->out.why == LOBBY_OUT_REMOVED);
    say_hello(&four[3], &lineup, nullptr);
    CHECK(last(&four[3], LOBBY_JOIN) == nullptr);

    // And only for its owner
    say_hello(&six, &lineup, &pass);
    CHECK(last(&six, LOBBY_JOIN) == nullptr);
}

static void seats_that_were_not_free(void) {
    fresh_lobby();
    browser four[4];
    const lobby_lineup lineup = start_match(four, 1, 0);
    const uint32_t gone = seat_of(&four[3]);
    lobby_leave(&lobby, four[3].socket, now);
    const browser five = arrive(5, 0);
    now += LOBBY_NEW_WAIT;
    about_seat(&four[0], LOBBY_OPEN, &lineup, gone);
    about_seat(&four[1], LOBBY_OPEN, &lineup, gone);
    lobby_tick(&lobby, now);
    CHECK(last(&five, LOBBY_JOIN) != nullptr);
    now += LOBBY_SEAT_TIME;
    lobby_tick(&lobby, now);
    CHECK(last(&five, LOBBY_OFF)->off.why == LOBBY_OFF_SEAT_TAKEN);

    // Not offered again right away, and never in a match that is nearly over
    forget_heard();
    about_seat(&four[0], LOBBY_OPEN, &lineup, gone);
    about_seat(&four[1], LOBBY_OPEN, &lineup, gone);
    lobby_tick(&lobby, now);
    CHECK(last(&five, LOBBY_JOIN) == nullptr);
    now += LOBBY_JOIN_TIME;
    for (uint32_t i = 0; i < 3; i++)
        send(four[i].socket, &(lobby_message){.kind = LOBBY_PING});
    const browser six = arrive(6, 0);
    now += LOBBY_NEW_WAIT;
    about_seat(&four[0], LOBBY_OPEN, &lineup, gone);
    about_seat(&four[1], LOBBY_OPEN, &lineup, gone);
    lobby_tick(&lobby, now);
    CHECK(last(&six, LOBBY_JOIN) == nullptr);
}

static void no_calls_the_match_off(void) {
    fresh_lobby();
    browser four[4];
    meet(four, 1, 0);
    say_no(&four[1], (uint8_t)(1 << seat_of(&four[2])));
    for (uint32_t i = 0; i < 4; i++) {
        CHECK(last(&four[i], LOBBY_OFF) && last(&four[i], LOBBY_OFF)->off.why == LOBBY_OFF_NO);
        CHECK(last(&four[i], LOBBY_OUT) == nullptr); // everyone may go on waiting
    }

    // Once the match runs, it is too late for that.
    fresh_lobby();
    start_match(four, 1, 0);
    say_no(&four[1], (uint8_t)(1 << seat_of(&four[2])));
    for (uint32_t i = 0; i < 4; i++)
        CHECK(last(&four[i], LOBBY_OFF) == nullptr && last(&four[i], LOBBY_OUT) == nullptr);
}

static void no_keeps_two_apart_for_an_hour(void) {
    // The first in line picks a group, so it matters who refuses whom.
    for (uint32_t who = 0; who < 2; who++) {
        fresh_lobby();
        browser four[4];
        meet(four, 1, 0);
        say_no(&four[who], (uint8_t)(1 << seat_of(&four[2])));
        forget_heard();
        idle(four, 4, LOBBY_REFUSED_TIME - 1);
        CHECK(last(&four[0], LOBBY_MEET) == nullptr);
        idle(four, 4, 1);
        CHECK(last(&four[0], LOBBY_MEET) != nullptr);

        // With a fifth there is a match, but without one of the two.
        fresh_lobby();
        meet(four, 1, 0);
        say_no(&four[who], (uint8_t)(1 << seat_of(&four[2])));
        forget_heard();
        const browser five = arrive(5, 0);
        lobby_tick(&lobby, now);
        CHECK(last(&five, LOBBY_MEET) != nullptr);
        CHECK(!last(&four[who], LOBBY_MEET) || !last(&four[2], LOBBY_MEET));
    }

    // Nor does an open seat bring them together.
    fresh_lobby();
    browser four[4];
    meet(four, 1, 0);
    say_no(&four[0], (uint8_t)(1 << seat_of(&four[3])));
    const browser refused = four[3];
    forget_heard();
    four[3] = arrive(5, 0);
    lobby_tick(&lobby, now);
    const lobby_lineup lineup = agree(four);
    lobby_leave(&lobby, four[3].socket, now);
    call_open(four, &lineup, seat_of(&four[3]));
    CHECK(!offered(&refused));
    const browser six = arrive(6, 0);
    now += LOBBY_NEW_WAIT;
    call_open(four, &lineup, seat_of(&four[3]));
    CHECK(offered(&six));
}

static void no_needs_a_reason(void) {
    // None at all, or only themselves
    for (int themselves = 0; themselves < 2; themselves++) {
        fresh_lobby();
        browser four[4];
        meet(four, 1, 0);
        say_no(&four[1], themselves ? (uint8_t)(1 << seat_of(&four[1])) : 0);
        for (uint32_t i = 0; i < 4; i++) {
            CHECK((last(&four[i], LOBBY_OUT) != nullptr) == (i == 1));
            CHECK((last(&four[i], LOBBY_OFF) != nullptr) == (i != 1));
        }
    }

    // Five times with a reason is fine. The sixth time they have to go.
    fresh_lobby();
    browser four[4];
    meet(four, 1, 0);
    const browser picky = four[0]; // the first in line from here on
    for (uint32_t times = 1; times <= 6; times++) {
        CHECK(last(&picky, LOBBY_MEET) != nullptr);
        if (!last(&picky, LOBBY_MEET))
            return;
        say_no(&picky, (uint8_t)(1 << (seat_of(&picky) + 1) % LOBBY_SEATS));
        CHECK((last(&picky, LOBBY_OUT) != nullptr) == (times == 6));
        CHECK((last(&picky, LOBBY_OFF) != nullptr) == (times < 6));
        forget_heard();
        arrive(10 + times, 0); // instead of the one just refused
        lobby_tick(&lobby, now);
    }
    CHECK(last(&picky, LOBBY_MEET) == nullptr);
}

// A running match that four[3] has just left
static lobby_lineup one_seat_open(browser four[4], uint8_t room) {
    fresh_lobby();
    const lobby_lineup lineup = start_match(four, 1, room);
    lobby_leave(&lobby, four[3].socket, now);
    return lineup;
}

static void open_seats_stay_in_version_and_room(void) {
    browser four[4];
    lobby_lineup lineup = one_seat_open(four, 0);
    const browser other_build = arrive_as((browser){.number = 5, .build = 'x'});
    now += LOBBY_NEW_WAIT;
    call_open(four, &lineup, seat_of(&four[3]));
    CHECK(!offered(&other_build));

    // Friends don't end up among strangers,
    const browser friend = arrive(6, 5);
    now += LOBBY_NEW_WAIT;
    call_open(four, &lineup, seat_of(&four[3]));
    CHECK(!offered(&friend));
    const browser fits = arrive(7, 0);
    now += LOBBY_NEW_WAIT;
    call_open(four, &lineup, seat_of(&four[3]));
    CHECK(offered(&fits));

    // nor strangers among friends.
    lineup = one_seat_open(four, 5);
    const browser stranger = arrive(5, 0);
    now += LOBBY_NEW_WAIT;
    call_open(four, &lineup, seat_of(&four[3]));
    CHECK(!offered(&stranger));
    const browser fourth = arrive(6, 5);
    call_open(four, &lineup, seat_of(&four[3]));
    CHECK(offered(&fourth));
}

static void open_seats_need_a_good_connection(void) {
    // A quarter of the globe apart is just near enough, half of it isn't.
    fresh_lobby();
    browser four[4];
    for (uint32_t i = 0; i < 4; i++)
        four[i] = arrive_as((browser){.number = i + 1, .east = i == 1 ? 90 : 0});
    now += LOBBY_NEW_WAIT;
    lobby_tick(&lobby, now);
    lobby_lineup lineup = agree(four);
    lobby_leave(&lobby, four[3].socket, now);
    const browser far = arrive_as((browser){.number = 5, .east = 180}); // but near to one of them
    now += LOBBY_NEW_WAIT;
    call_open(four, &lineup, seat_of(&four[3]));
    CHECK(!offered(&far));
    const browser near = arrive_as((browser){.number = 6, .east = 45});
    now += LOBBY_NEW_WAIT;
    call_open(four, &lineup, seat_of(&four[3]));
    CHECK(offered(&near));

    // Three behind strict routers, and the one who linked them is gone: a fourth
    // like them could reach nobody.
    fresh_lobby();
    for (uint32_t i = 0; i < 4; i++)
        four[i] = arrive_as((browser){.number = i + 1, .strict = i < 3});
    now += LOBBY_NEW_WAIT;
    lobby_tick(&lobby, now);
    lineup = agree(four);
    lobby_leave(&lobby, four[3].socket, now);
    const browser strict = arrive_as((browser){.number = 5, .strict = true});
    now += LOBBY_NEW_WAIT;
    call_open(four, &lineup, seat_of(&four[3]));
    CHECK(!offered(&strict));
    const browser open = arrive(6, 0);
    now += LOBBY_NEW_WAIT;
    call_open(four, &lineup, seat_of(&four[3]));
    CHECK(offered(&open));
}

static void open_seats_go_to_somebody_else(void) {
    // Two of them pressed Play again: the one whose seat it was, and one whose
    // seat isn't even open.
    browser four[4];
    const lobby_lineup lineup = one_seat_open(four, 0);
    const uint32_t seat = seat_of(&four[3]);
    const browser owner = arrive(four[3].number, 0), other = arrive(four[2].number, 0);
    now += LOBBY_NEW_WAIT;
    call_open(four, &lineup, seat);
    CHECK(!offered(&owner));
    CHECK(!offered(&other));
    const browser five = arrive(5, 0);
    now += LOBBY_NEW_WAIT;
    call_open(four, &lineup, seat);
    CHECK(offered(&five));
}

static void open_seats_and_new_accounts(void) {
    browser four[4]; // all new
    const lobby_lineup lineup = one_seat_open(four, 0);
    const browser fresh = arrive(5, 0);
    now += LOBBY_NEW_WAIT - 1;
    call_open(four, &lineup, seat_of(&four[3]));
    CHECK(!offered(&fresh));
    now += 1;
    lobby_tick(&lobby, now);
    CHECK(offered(&fresh));

    // Somebody known doesn't have to wait.
    one_seat_open(four, 0);
    const test_key known = test_key_make(6);
    lobby_host_store(known.open, now - LOBBY_NEW_TIME);
    const browser regular = arrive(6, 0);
    call_open(four, &last(&four[0], LOBBY_GO)->go.lineup, seat_of(&four[3]));
    CHECK(offered(&regular));
}

static uint32_t count_matches(void) {
    uint32_t count = 0;
    for (uint32_t i = 0; i < LOBBY_PLAYERS; i++)
        count += lobby.matches[i].state != LOBBY_NO_MATCH;
    return count;
}

static void say_end(const browser *b) {
    lobby_message end = {.kind = LOBBY_END};
    memcpy(end.end.match, last(b, LOBBY_MEET)->meet.match, LOBBY_MATCH_SIZE);
    send(b->socket, &end);
}

static void end_frees_the_match(void) {
    fresh_lobby();
    browser four[4];
    meet(four, 1, 0);
    say_end(&four[0]); // it hasn't even begun
    const lobby_lineup lineup = agree(four);
    CHECK(count_matches() == 1);

    // Whoever is done has left their seat, so nobody can be sent out of it.
    say_end(&four[3]);
    const browser five = arrive(5, 0);
    now += LOBBY_NEW_WAIT;
    call_open(four, &lineup, seat_of(&four[3]));
    CHECK(offered(&five));
    CHECK(last(&four[3], LOBBY_OUT) == nullptr && last(&four[3], LOBBY_CAME) == nullptr);

    // The last one out frees it. They aren't waiting again until they say so.
    lobby_leave(&lobby, five.socket, now);
    for (uint32_t i = 0; i < 3; i++) {
        CHECK(count_matches() == 1);
        say_end(&four[i]);
    }
    CHECK(count_matches() == 0);
    forget_heard();
    lobby_tick(&lobby, now);
    CHECK(last(&four[0], LOBBY_WAIT) == nullptr && last(&four[0], LOBBY_MEET) == nullptr);
    meet(four, 1, 0);
}

static void nobody_opens_their_own_seat(void) {
    fresh_lobby();
    browser four[4];
    const lobby_lineup lineup = start_match(four, 1, 0);
    const uint32_t seat = seat_of(&four[3]);
    const browser five = arrive(5, 0);
    now += LOBBY_NEW_WAIT;
    about_seat(&four[3], LOBBY_OPEN, &lineup, seat);
    about_seat(&four[0], LOBBY_OPEN, &lineup, seat);
    lobby_tick(&lobby, now);
    CHECK(!offered(&five) && last(&four[3], LOBBY_OUT) == nullptr);
    about_seat(&four[1], LOBBY_OPEN, &lineup, seat); // two others can
    lobby_tick(&lobby, now);
    CHECK(offered(&five));
    CHECK(last(&four[3], LOBBY_OUT) && last(&four[3], LOBBY_OUT)->out.why == LOBBY_OUT_REMOVED);
}

// Whose seat it was is back while the others decide about somebody new. The vote may be
// over already, so only its result, or the time, says who gets the seat.
static void owners_wait_for_the_vote(void) {
    for (int voted = 0; voted < 2; voted++) {
        browser four[4];
        const lobby_lineup lineup = one_seat_open(four, 0);
        const uint32_t seat = seat_of(&four[3]);
        browser five = arrive(5, 0);
        now += LOBBY_NEW_WAIT;
        const browser six = arrive(6, 0);
        call_open(four, &lineup, seat);
        CHECK(offered(&five));

        say_hello(&four[3], &lineup, nullptr);
        CHECK(last(&four[3], LOBBY_JOIN) == nullptr);
        CHECK(last(&four[3], LOBBY_OUT) && last(&four[3], LOBBY_OUT)->out.why == LOBBY_OUT_OFFERED);
        CHECK(last(&five, LOBBY_OFF) == nullptr);
        lobby_leave(&lobby, five.socket, now); // that doesn't change it: they may be voted in
        say_hello(&four[3], &lineup, nullptr);
        CHECK(last(&four[3], LOBBY_JOIN) == nullptr);

        if (voted == 1) {
            say_seated(&four[0], &lineup, seat, &five);
            say_seated(&four[1], &lineup, seat, &five);
            say_hello(&four[3], &lineup, nullptr);
            CHECK(last(&four[3], LOBBY_JOIN) == nullptr);
            CHECK(last(&four[3], LOBBY_OUT)->out.why == LOBBY_OUT_NO_MATCH);
            continue;
        }
        // Nobody was voted in. The owner comes before the next in the queue.
        now += LOBBY_SEAT_TIME - LOBBY_ASK_AGAIN;
        say_hello(&four[3], &lineup, nullptr);
        CHECK(last(&four[3], LOBBY_JOIN) == nullptr);
        now += LOBBY_ASK_AGAIN;
        lobby_tick(&lobby, now);
        call_open(four, &lineup, seat);
        CHECK(!offered(&six));
        say_hello(&four[3], &lineup, nullptr);
        CHECK(last(&four[3], LOBBY_JOIN) && last(&four[3], LOBBY_JOIN)->join.seat == seat);
    }
}

// A newcomer loses the lobby during the vote and calls again. Nothing is decided yet, and
// when they aren't voted in, the next one gets the seat at once.
static void newcomers_wait_for_the_vote(void) {
    browser four[4];
    const lobby_lineup lineup = one_seat_open(four, 0);
    const uint32_t seat = seat_of(&four[3]);
    browser five = arrive(5, 0);
    now += LOBBY_NEW_WAIT;
    call_open(four, &lineup, seat);
    CHECK(offered(&five));
    const browser six = arrive(6, 0);
    lobby_leave(&lobby, five.socket, now);
    now += LOBBY_SEAT_TIME - 1000;
    say_hello(&five, &lineup, nullptr);
    CHECK(last(&five, LOBBY_OUT) && last(&five, LOBBY_OUT)->out.why == LOBBY_OUT_OFFERED);
    now += 1000;
    lobby_tick(&lobby, now);
    call_open(four, &lineup, seat);
    lobby_tick(&lobby, now);
    CHECK(offered(&six));
}

// The lobby restarts while a seat is on offer, and forgets the offer. Whom two of the
// others name has the seat all the same.
static void the_vote_counts_without_an_offer(void) {
    browser four[4];
    const lobby_lineup lineup = one_seat_open(four, 0);
    const uint32_t seat = seat_of(&four[3]);
    browser five = arrive(5, 0), six = arrive(6, 0);
    now += LOBBY_NEW_WAIT;
    call_open(four, &lineup, seat);
    CHECK(offered(&five) != offered(&six));
    browser *in = offered(&five) ? &five : &six, *other = offered(&five) ? &six : &five;
    say_seated(&four[0], &lineup, seat, other); // somebody else isn't being voted on
    say_seated(&four[1], &lineup, seat, other);
    CHECK(last(in, LOBBY_OUT) == nullptr);

    restart();
    for (int i = 0; i < 4; i++)
        say_hello(&four[i], &lineup, nullptr);
    CHECK(last(&four[3], LOBBY_JOIN) != nullptr); // it is still theirs, as far as we know
    say_hello(in, &lineup, nullptr);
    CHECK(last(in, LOBBY_OUT) && last(in, LOBBY_OUT)->out.why == LOBBY_OUT_NO_MATCH);

    say_seated(&four[0], &lineup, seat, in);
    say_seated(&four[0], &lineup, seat, in);
    say_seated(&four[3], &lineup, seat, in); // nobody has a say about their own seat
    CHECK(last(&four[3], LOBBY_OUT) == nullptr);
    // A cheat who says something else each time can't take back what others said.
    say_seated(&four[1], &lineup, seat, other);
    say_seated(&four[1], &lineup, seat, &four[2]);
    CHECK(last(&four[3], LOBBY_OUT) == nullptr);
    say_seated(&four[2], &lineup, seat, in);
    CHECK(last(&four[3], LOBBY_OUT) && last(&four[3], LOBBY_OUT)->out.why == LOBBY_OUT_REMOVED);
    say_hello(&four[3], &lineup, nullptr);
    CHECK(last(&four[3], LOBBY_JOIN) == nullptr);
    CHECK(last(&four[3], LOBBY_OUT)->out.why == LOBBY_OUT_NO_MATCH);

    // They have no pass, but the seat is theirs. Now they get one, also for next time.
    say_hello(in, &lineup, nullptr);
    CHECK(last(in, LOBBY_JOIN) && last(in, LOBBY_JOIN)->join.seat == seat);
    CHECK(last(in, LOBBY_PASS) != nullptr);
    const lobby_pass pass = last(in, LOBBY_PASS)->pass.pass;
    restart();
    say_hello(&four[0], &lineup, nullptr);
    say_hello(in, &lineup, &pass);
    CHECK(last(in, LOBBY_JOIN) && last(in, LOBBY_JOIN)->join.seat == seat);
}

// Whatever comes in, in whatever state: no crash (the debug build watches the
// memory), and the lobby still works.
static void noise(void) {
    fresh_lobby();
    browser four[4];
    const lobby_lineup lineup = start_match(four, 1, 0);
    uint32_t seed = 1;
    for (int round = 0; round < 20000; round++) {
        uint8_t bytes[64];
        for (size_t i = 0; i < sizeof bytes; i++) {
            seed = seed * 1664525 + 1013904223;
            bytes[i] = (uint8_t)(seed >> 24);
        }
        bytes[0] %= 48;
        if (round % 2)
            memcpy(bytes + 1, lineup.match, LOBBY_MATCH_SIZE);
        browser *b = &four[round % 4];
        lobby_hear(&lobby, b->socket, bytes, round % 3 ? 18 : seed >> 26, now);
        now += 100;
        if (round % 5 == 0)
            lobby_tick(&lobby, now);
        if (closed[b->socket]) {
            if (last_socket + 16 >= SOCKETS)
                break;
            say_hello(b, round % 7 ? &lineup : nullptr, nullptr);
        }
    }
    fresh_lobby();
    start_match(four, 1, 0);
}

int main(void) {
    hello_needs_proof();
    full();
    too_much_and_too_little();
    details_stay_in_the_group();
    only_the_faulty_one_goes();
    too_far_is_called_off();
    packets_may_be_passed_on();
    the_nearest_come_first();
    friends_need_four();
    accounts_age_from_their_first_match();
    known_keys_go_back_after_a_restart();
    invented_matches_are_refused();
    open_seats();
    seats_that_were_not_free();
    no_calls_the_match_off();
    no_keeps_two_apart_for_an_hour();
    no_needs_a_reason();
    open_seats_stay_in_version_and_room();
    open_seats_need_a_good_connection();
    open_seats_go_to_somebody_else();
    open_seats_and_new_accounts();
    end_frees_the_match();
    nobody_opens_their_own_seat();
    owners_wait_for_the_vote();
    newcomers_wait_for_the_vote();
    the_vote_counts_without_an_offer();
    noise();
    forget_heard();
    return check_report();
}
