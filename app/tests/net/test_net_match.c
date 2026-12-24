// What happens to a match while it runs: people leave, reload, lose the lobby or
// the others, cheat, and take each other's seats.

#include "agree/internal.h"
#include "net/town.h"
#include "runtime/check.h"

enum { ADA, BEN, CLEO, DAN, EVE, FINN };
enum { FOUR = 0b1111 };

static const struct net_view_seat *seen_by(int who, int whom) {
    const uint8_t *key = town.people[whom].key;
    for (uint32_t i = 0; i < 4; ++i)
        if (memcmp(agree_seat_key(town.people[who].agree, i), key, 32) == 0)
            return &town.people[who].view.seats[i];
    return nullptr;
}

static void begin_match_of(uint32_t minutes, uint32_t seed) {
    town_begin();
    town.random = seed;
    town.last_tick = 3600 * minutes;
    for (int i = 0; i < 4; ++i) {
        open_page(i);
        play(i, false);
    }
    CHECK(until(FOUR, NET_PLAYING, 15000));
}

static void begin_match(uint32_t seed) {
    begin_match_of(1, seed);
}

// Whoever has the lobby and a seat has settled the same moves.
static void end_match(uint32_t people) {
    CHECK(until(people, NET_OVER, 200000));
    pass_time(1500);
    const person *first = nullptr;
    for (int i = 0; i < PEOPLE; ++i) {
        if ((people >> i & 1) == 0)
            continue;
        const person *p = &town.people[i];
        first = first == nullptr ? p : first;
        if (p->agree == nullptr || first->agree == nullptr) {
            CHECK(false);
            continue;
        }
        const agree_status is = agree_get_status(p->agree);
        CHECK(is.result == agree_get_status(first->agree).result);
        CHECK(is.thrown_out == agree_get_status(first->agree).thrown_out);
    }
    town_end();
}

// Somebody reloads the page, and is back in the same seat.
static void test_a_reload(void) {
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        begin_match(seed);
        pass_time(5000);
        const uint32_t seat = town.people[BEN].match.me;
        close_page(BEN);
        pass_time(1500);
        open_page(BEN);
        const uint32_t signed_to = town.people[BEN].signed_to;
        CHECK(signed_to > 0);
        play(BEN, true);
        pass_time(100);
        CHECK(town.people[BEN].view.stage == NET_RETURNING);
        CHECK(until(1 << BEN, NET_PLAYING, 30000));
        CHECK(until(FOUR, NET_PLAYING, 5000));
        CHECK(town.people[BEN].match.late && town.people[BEN].match.me == seat);
        CHECK(town.people[BEN].match.signed_before == signed_to);
        CHECK(town.people[ADA].connected == 1); // it is another page
        pass_time(1500);
        CHECK(lobby_and_match_agree(ADA));
        // Nothing they said twice looked like cheating.
        for (int i = 0; i < 4; ++i)
            CHECK(town.people[i].cheat_count == 0);
        end_match(FOUR);
    }
}

// Somebody leaves, and somebody who waits gets the seat; reloads; and is back.
static void test_a_newcomer(void) {
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        begin_match(seed);
        open_page(EVE);
        play(EVE, false);
        pass_time(3000);
        CHECK(town.people[EVE].view.stage == NET_WAITING);
        const uint32_t seat = town.people[CLEO].match.me;
        hear(&town.people[CLEO], NET_LEAVE, 0, 0, nullptr, 0);
        CHECK(until(1 << ADA, NET_SHORT, 8000));
        CHECK(until(0b11011, NET_PLAYING, 45000));
        CHECK(town.people[EVE].match.me == seat && town.people[EVE].match.late);
        const struct net_view_seat *eve = seen_by(ADA, EVE);
        CHECK(eve != nullptr && eve->name_length == 3 && memcmp(eve->name, "Eve", 3) == 0);
        pass_time(1500);
        CHECK(lobby_and_match_agree(ADA));
        // The lobby heard of it: the seat isn't offered again.
        open_page(FINN);
        play(FINN, false);
        pass_time(5000);
        CHECK(town.people[FINN].view.stage == NET_WAITING);
        // Only with the lobby's pass can somebody come back who didn't start.
        CHECK(town.people[EVE].net.has_pass && town.people[EVE].record_length > 0);
        close_page(EVE);
        pass_time(500);
        open_page(EVE);
        play(EVE, true);
        CHECK(until(0b11011, NET_PLAYING, 30000));
        CHECK(town.people[EVE].cheat_count == 0 && town.people[ADA].cheat_count == 0);
        close_page(FINN);
        end_match(0b11011);
    }
}

// Many packets are lost for a while, also those that measure the delay. It is measured
// again afterwards.
static void test_the_delay_changes(void) {
    begin_match(26);
    town.loss = 0.5;
    pass_time(10000);
    town.loss = 0;
    town.delay[ADA][BEN] = town.delay[BEN][ADA] = 70;
    pass_time(12000);
    CHECK_NEAR(seen_by(ADA, BEN)->delay, 70, 11);
    CHECK_NEAR(seen_by(ADA, CLEO)->delay, 20, 11);
    end_match(FOUR);
}

// Ben answers what nobody asked, to look nearer or further away than he is. And answers
// to a call that Ada never made, or gave up, don't cut the link they have.
static void test_answers_to_nothing(void) {
    begin_match(27);
    pass_time(3000);
    person *ada = &town.people[ADA];
    const uint32_t dials = ada->dials;
    CHECK(ada->net.seat < NET_PLAYERS - 1);
    for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat) {
        const net_link *link = &ada->net.links[seat];
        if (seat == ada->net.seat)
            continue;
        const double times[] = {ada->net.now - 5000, ada->net.now, NAN, -INFINITY, 0};
        for (int i = 0; i < 100; ++i) {
            uint8_t pong[13] = {2};
            memcpy(pong + 1, &times[i % 5], 8);
            memcpy(pong + 9, &link->boot, 4);
            hear(ada, NET_LINK_HEARD, seat, link->attempt, pong, sizeof pong);
        }
        if (seat < ada->net.seat)
            continue; // it is they who call
        const uint32_t words[] = {link->attempt + 1, link->boot, 7};
        lobby_message m = {.kind = LOBBY_SIGNAL,
                           .signal = {.peer = link->peer,
                                      .bytes = (const uint8_t *)words,
                                      .length = sizeof words}};
        memcpy(m.signal.match, ada->net.lineup.match, LOBBY_MATCH_SIZE);
        uint8_t bytes[LOBBY_MESSAGE_MAX];
        hear(ada, NET_LOBBY_HEARD, 0, 0, bytes, lobby_encode(&m, bytes, sizeof bytes));
    }
    pass_time(2000);
    CHECK(ada->dials == dials && ada->view.stage == NET_PLAYING);
    for (int i = BEN; i <= DAN; ++i)
        CHECK_NEAR(seen_by(ADA, i)->delay, 20, 11);
    end_match(FOUR);
}

// The lobby restarts. The match doesn't notice, and everyone is back in it soon,
// so that an empty seat can still be filled.
static void test_the_lobby_restarts(void) {
    begin_match(3);
    stop_lobby();
    for (int i = 0; i < 100; ++i) {
        pass_time(100);
        for (int p = 0; p < 4; ++p)
            CHECK(town.people[p].view.stage == NET_PLAYING);
    }
    // Told once a second, and as things are.
    const person *ada = &town.people[ADA];
    CHECK(ada->healths >= 9 && ada->healths <= 14);
    CHECK(ada->health.settled > 480 && ada->health.settled < ada->health.tick);
    CHECK(ada->health.rewound > 0 && ada->health.rewound < 15);
    CHECK(ada->health.usual > 0 && ada->health.usual < 15);
    CHECK(ada->health.waited > 0 && ada->health.waited < 300);
    CHECK(ada->health.jump == 35); // what match_moved() says, in 95 of 100 ticks
    const uint32_t dials = ada->dials;
    start_lobby();
    pass_time(20000);
    CHECK(ada->dials == dials); // the links between the players are as good as before
    for (int i = 0; i < 4; ++i) {
        CHECK(town.people[i].net.lobby == NET_LOBBY_IN);
        CHECK(town.people[i].started == 1 && town.people[i].connected == 0);
        for (uint32_t s = 0; s < 4; ++s)
            CHECK(s == town.people[i].net.seat || whom(&town.people[i], s) >= 0);
    }
    open_page(EVE);
    play(EVE, false);
    pass_time(1000);
    close_page(DAN);
    CHECK(until(0b10111, NET_PLAYING, 45000));
    CHECK(seen_by(ADA, EVE) != nullptr);
    end_match(0b10111);
}

// Two of four are gone: nobody can decide anything any more.
static void test_too_few(void) {
    begin_match(4);
    pass_time(4000);
    close_page(ADA);
    close_page(BEN);
    CHECK(until(0b1100, NET_PAUSED, 15000));
    const uint32_t seconds = town.people[CLEO].view.seconds;
    CHECK(seconds > 25 && seconds <= 30);
    pass_time(10000);
    CHECK_NEAR(seconds - town.people[CLEO].view.seconds, 10, 1);
    CHECK(until(0b1100, NET_OFFLINE, 25000));
    CHECK(town.people[CLEO].view.error == NET_ERROR_FEW);
    CHECK(town.people[CLEO].record_length == 0);
    town_end();
}

// The way between two breaks for a while, then for one player to all others.
static void test_links_that_break(void) {
    begin_match(5);
    pass_time(3000);
    const uint32_t dials = town.people[ADA].dials;
    town.blocked[ADA][BEN] = town.blocked[BEN][ADA] = true;
    pass_time(6000);
    CHECK(town.people[ADA].view.stage == NET_PLAYING);
    CHECK(seen_by(ADA, BEN)->quality == NET_POOR);
    town.blocked[ADA][BEN] = town.blocked[BEN][ADA] = false;
    pass_time(10000);
    CHECK(seen_by(ADA, BEN)->quality == NET_GOOD);
    CHECK(town.people[ADA].dials > dials);

    for (int i = 0; i < 4; ++i)
        town.blocked[DAN][i] = town.blocked[i][DAN] = true;
    pass_time(5000);
    for (int i = 0; i < 4; ++i)
        town.blocked[DAN][i] = town.blocked[i][DAN] = false;
    CHECK(until(FOUR, NET_PLAYING, 20000));
    // They are the same pages as before: nothing has to be said again.
    for (int i = 0; i < 4; ++i)
        CHECK(town.people[i].connected == 0 && town.people[i].cheat_count == 0);
    end_match(FOUR);
}

// A laptop is closed for a while.
static void test_a_sleep(void) {
    begin_match(6);
    pass_time(3000);
    town.people[BEN].asleep = true;
    pass_time(8000);
    CHECK(town.people[ADA].view.stage == NET_SHORT);
    town.people[BEN].asleep = false;
    CHECK(until(FOUR, NET_PLAYING, 20000));
    CHECK(town.people[BEN].started == 1);
    end_match(FOUR);
}

// A long sleep while the others can't be reached. The time I have for finding them again
// is counted from when I wake up.
static void test_a_long_sleep(void) {
    begin_match(23);
    pass_time(3000);
    for (int i = 0; i < 4; ++i)
        town.blocked[BEN][i] = town.blocked[i][BEN] = true;
    pass_time(8000);
    CHECK(town.people[BEN].net.held_since >= 0);
    town.people[BEN].asleep = true;
    pass_time(26000);
    for (int i = 0; i < 4; ++i)
        town.blocked[BEN][i] = town.blocked[i][BEN] = false;
    town.people[BEN].asleep = false;
    CHECK(until(FOUR, NET_PLAYING, 20000));
    end_match(FOUR);
}

// Asleep after a reload, while the links are still being made, for longer than coming back
// may take.
static void test_a_sleep_while_coming_back(void) {
    begin_match(24);
    pass_time(3000);
    close_page(BEN);
    open_page(BEN);
    play(BEN, true);
    for (int i = 0; i < 100 && !town.people[BEN].net.late; ++i)
        pass_time(10);
    CHECK(town.people[BEN].net.late && !town.people[BEN].net.playing);
    town.people[BEN].asleep = true;
    pass_time(46000);
    town.people[BEN].asleep = false;
    pass_time(500);
    CHECK(town.people[BEN].view.error != NET_ERROR_GONE);
    CHECK(until(FOUR, NET_PLAYING, 20000));
    end_match(FOUR);
}

// The page has no time for a few seconds, and what is for it is left out.
static void test_a_page_that_hangs(void) {
    begin_match(7);
    pass_time(3000);
    town.people[CLEO].stalled = true;
    pass_time(4000);
    town.people[CLEO].stalled = false;
    CHECK(until(FOUR, NET_PLAYING, 20000));
    CHECK(town.people[CLEO].view.stage == NET_PLAYING && town.people[CLEO].cheat_count == 0);
    end_match(FOUR);
}

// Signs two different moves for the same time. Everyone knows from then on.
static void test_a_cheat(void) {
    begin_match(8);
    pass_time(3000);
    open_page(EVE);
    play(EVE, false);
    town.people[DAN].two_faced = true;
    CHECK(until(1 << DAN, NET_OFFLINE, 20000));
    CHECK(town.people[DAN].view.error == NET_ERROR_OUT);
    CHECK(town.people[DAN].record_length == 0);
    for (int i = 0; i < 3; ++i) {
        CHECK(town.people[i].cheat_count == 1);
        CHECK(memcmp(town.people[i].cheats[0], town.people[DAN].key, 32) == 0);
    }
    const uint32_t seat = town.people[DAN].match.me;
    CHECK((town.people[ADA].view.seats[seat].flags & NET_SEAT_CHEATED) != 0);
    // Somebody else gets the seat. The cheat wants back in, and doesn't get it.
    play(DAN, false);
    CHECK(until(0b10111, NET_PLAYING, 60000));
    CHECK(seen_by(ADA, EVE) != nullptr && seen_by(ADA, DAN) == nullptr);
    close_page(DAN);
    end_match(0b10111);
}

// What the lobby says to everyone whose match runs, in place of the answer to a ping.
static lobby_message lie;
static bool lies(int to, lobby_message *m) {
    (void)to;
    if (m->kind == LOBBY_PONG && lie.kind != 0)
        *m = lie;
    return true;
}

static bool speaks_the_next_version(int to, lobby_message *m) {
    (void)to;
    if (m->kind == LOBBY_HI)
        m->hi.protocol = LOBBY_PROTOCOL + 1;
    return true;
}

// The lobby introduces players. It can't stop a match that runs, not even when it is
// replaced by a newer version, or lies.
static void test_a_match_does_not_need_the_lobby(void) {
    begin_match(10);
    stop_lobby();
    pass_time(500);
    town.meddle = speaks_the_next_version;
    start_lobby();
    pass_time(20000);
    for (int i = 0; i < 4; ++i) {
        CHECK(town.people[i].view.stage == NET_PLAYING && town.people[i].started == 1);
        CHECK(town.people[i].view.error == NET_FINE && town.people[i].record_length > 0);
    }
    const uint32_t calls = town.sockets;
    pass_time(60000);
    CHECK(town.sockets == calls); // it won't be another version tomorrow
    end_match(FOUR);

    const lobby_out_reason reasons[] = {LOBBY_OUT_SLOW, LOBBY_OUT_REPLACED, LOBBY_OUT_REMOVED,
                                        LOBBY_OUT_NO_MATCH};
    for (uint32_t i = 0; i < 4; ++i) {
        begin_match(11 + i);
        town.meddle = lies;
        lie = (lobby_message){.kind = LOBBY_OUT, .out.why = (uint8_t)reasons[i]};
        pass_time(40000); // everyone pings in that time
        for (int p = 0; p < 4; ++p)
            CHECK(town.people[p].view.stage == NET_PLAYING && town.people[p].started == 1);
        lie = (lobby_message){.kind = 0};
        end_match(FOUR);
    }
}

// Away for a few seconds, while somebody waits for a seat. Either it is given back, or
// the newcomer has it, and one is told at once: never something in between.
enum { SLEEPS, SLEEPS_AND_LOSES_THE_LOBBY, LOSES_THE_OTHERS, WAYS };

static bool is_away_and_keeps_the_seat(uint32_t way, double away) {
    begin_match(20);
    open_page(EVE);
    play(EVE, false);
    pass_time(3000);
    person *ben = &town.people[BEN];
    ben->asleep = way != LOSES_THE_OTHERS;
    ben->dead_socket = way == SLEEPS_AND_LOSES_THE_LOBBY ? ben->socket : 0;
    for (int i = 0; i < 4 && way == LOSES_THE_OTHERS; ++i)
        town.blocked[BEN][i] = town.blocked[i][BEN] = true;
    pass_time(away);
    ben->asleep = false;
    for (int i = 0; i < 4; ++i)
        town.blocked[BEN][i] = town.blocked[i][BEN] = false;
    pass_time(3000);
    CHECK(until(1 << ADA, NET_PLAYING, 20000));
    pass_time(10000);
    CHECK(town.people[ADA].view.stage == NET_PLAYING);
    CHECK(lobby_and_match_agree(ADA));
    const bool kept = ben->agree != nullptr;
    if (kept) {
        CHECK(ben->view.stage == NET_PLAYING && ben->started == 1);
        CHECK(town.people[EVE].view.stage == NET_WAITING);
    } else {
        CHECK(ben->view.stage == NET_OFFLINE && ben->view.error == NET_ERROR_GONE);
        CHECK(ben->record_length == 0);
        CHECK(town.people[EVE].view.stage == NET_PLAYING);
    }
    town_end();
    return kept;
}

static void test_away_while_somebody_waits(void) {
    for (uint32_t way = 0; way < WAYS; ++way) {
        CHECK(is_away_and_keeps_the_seat(way, 3000) || way == SLEEPS_AND_LOSES_THE_LOBBY);
        // Around the offer and the vote.
        for (double away = 5500; away <= 8500; away += 500)
            is_away_and_keeps_the_seat(way, away);
        CHECK(!is_away_and_keeps_the_seat(way, 12000));
    }
}

static bool not_to_ada(int to, lobby_message *m) {
    return to != ADA || m->kind != LOBBY_CAME || !m->came.fresh;
}

// The vote for Eve comes to nothing, because Ada never heard of her. Ben is back
// meanwhile, and gets his seat, although Finn waits for one too.
static void test_back_after_a_vote_that_failed(void) {
    begin_match(21);
    town.meddle = not_to_ada;
    open_page(EVE);
    play(EVE, false);
    pass_time(1000);
    open_page(FINN);
    play(FINN, false);
    pass_time(2000);
    town.people[BEN].asleep = true;
    pass_time(7500);
    CHECK(town.people[EVE].started == 1);
    town.people[BEN].asleep = false;
    pass_time(3000);
    CHECK(town.people[BEN].view.stage == NET_PAUSED && town.people[ADA].view.stage == NET_SHORT);
    CHECK(until(FOUR, NET_PLAYING, 20000));
    pass_time(5000);
    CHECK(lobby_and_match_agree(ADA) && town.people[BEN].started == 1);
    CHECK(town.people[FINN].started == 0 && town.people[EVE].view.stage == NET_WAITING);
    end_match(FOUR);
}

// The lobby hears who was voted in at once, not only when they start to drive. It gives
// up on them after a while, so every second counts.
static void test_the_lobby_is_told_at_once(void) {
    begin_match(25);
    open_page(EVE);
    play(EVE, false);
    hear(&town.people[DAN], NET_LEAVE, 0, 0, nullptr, 0);
    CHECK(until(1 << EVE, NET_RETURNING, 15000));
    const person *ada = &town.people[ADA];
    const uint32_t player = ada->net.player_of[town.people[EVE].net.seat];
    while (memcmp(agree_newest_seat_key(ada->agree, player), town.people[EVE].key, 32) != 0 &&
           town.now < 60000)
        pass_time(10);
    CHECK(memcmp(agree_seat_key(ada->agree, player), town.people[EVE].key, 32) != 0);
    pass_time(1000);
    CHECK(memcmp(agree_seat_key(ada->agree, player), town.people[EVE].key, 32) != 0);
    CHECK(town.people[EVE].net.has_pass);
    end_match(0b10111);
}

// Nobody in the match has the lobby while Eve is voted in. It is told later, so that she
// gets her pass.
static void test_a_vote_while_the_lobby_is_away(void) {
    begin_match(22);
    open_page(EVE);
    play(EVE, false);
    pass_time(3000);
    hear(&town.people[CLEO], NET_LEAVE, 0, 0, nullptr, 0);
    CHECK(until(1 << EVE, NET_RETURNING, 15000));
    pass_time(100);
    for (int i = 0; i < 100 && !agree_get_status(town.people[EVE].agree).seated; ++i) {
        for (int p = 0; p < 4; ++p) {
            person *who = &town.people[p];
            if (p == CLEO || who->net.lobby == NET_LOBBY_AWAY)
                continue;
            post((mail){.kind = SOCKET_CLOSES, .from = p, .socket = who->socket}, 0, nullptr, 0);
            who->socket = ++town.sockets;
            hear(who, NET_LOBBY_CLOSED, 0, 0, nullptr, 0);
        }
        pass_time(50);
    }
    CHECK(until(0b11011, NET_PLAYING, 10000));
    pass_time(5000);
    CHECK(lobby_and_match_agree(ADA));
    end_match(0b11011);
}

static bool not_to_dan(int to, lobby_message *m) {
    return to != DAN || m->kind != LOBBY_CAME || !m->came.fresh;
}

static void cut_off(int who, bool on) {
    for (int i = 0; i < PEOPLE; ++i)
        town.blocked[who][i] = town.blocked[i][who] = on;
}

// The lobby once named Eve for Ben's seat, but she wasn't voted in, and has left. When Ben
// is away again, or the others weren't there for a while, Dan, a cheat, proposes her all
// the same.
static void test_an_old_invitation(void) {
    // Whether Dan's turn comes at the right moment is a matter of luck. In these it does.
    static const uint32_t SEEDS[] = {100, 101, 111, 113, 114, 115};
    for (int i = 0; i < 6; ++i) {
        const uint32_t seed = SEEDS[i];
        enum { LATER, PAUSED, ASLEEP } how = i < 2 ? LATER : i < 4 ? PAUSED : ASLEEP;
        begin_match_of(3, seed);
        town.meddle = not_to_dan;
        const uint32_t seat = town.people[BEN].match.me;
        person *ada = &town.people[ADA], *dan = &town.people[DAN], *cleo = &town.people[CLEO];
        open_page(EVE);
        play(EVE, false);
        pass_time(3000);
        cut_off(BEN, true);
        pass_time(5000);
        CHECK(until(1 << EVE, NET_RETURNING, 5000));
        pass_time(1000);
        switch (how) {
        case LATER:
            cut_off(BEN, false);
            pass_time(20000);
            CHECK(ada->view.stage == NET_PLAYING && town.people[BEN].view.stage == NET_PLAYING);
            break;
        case PAUSED: // only two are left, and no time goes by in the match
            cut_off(CLEO, true);
            pass_time(15000);
            CHECK(ada->view.stage == NET_PAUSED);
            break;
        case ASLEEP: // and their clocks stand still
            ada->asleep = cleo->asleep = true;
            pass_time(15000);
            ada->asleep = cleo->asleep = false;
            break;
        }
        CHECK(town.people[EVE].view.stage == NET_WAITING);
        const seat_request asked = ada->agree->asked[seat];
        CHECK(memcmp(asked.key, town.people[EVE].key, 32) == 0);
        close_page(EVE);
        cut_off(CLEO, false);
        cut_off(BEN, how != PAUSED);
        for (int step = 0; step < 500; ++step) {
            dan->agree->asked[seat] = asked;
            dan->agree->has_asked[seat] = true;
            agree_invite(dan->agree, seat, asked.key);
            pass_time(10);
        }
        cut_off(BEN, false);
        pass_time(12000);
        CHECK(memcmp(agree_newest_seat_key(ada->agree, seat), town.people[BEN].key, 32) == 0);
        CHECK(town.people[BEN].view.stage == NET_PLAYING && ada->view.stage == NET_PLAYING);
        town_end();
    }
}

// Eve can only ask for the seat when the time for it is nearly over, and packets are lost,
// so the vote runs into the end of that time. She has the seat or not, the lobby thinks the
// same, and the match goes on.
static void test_a_late_request(void) {
    int seated = 0, refused = 0;
    for (uint32_t i = 0; i < 10; ++i) {
        begin_match_of(3, 200 + i);
        person *eve = &town.people[EVE], *ada = &town.people[ADA];
        open_page(EVE);
        play(EVE, false);
        cut_off(EVE, true);
        hear(&town.people[BEN], NET_LEAVE, 0, 0, nullptr, 0);
        CHECK(until(1 << EVE, NET_RETURNING, 15000));
        pass_time(4000 + 400 * i);
        cut_off(EVE, false);
        town.loss = 0.15;
        for (int wait = 0; wait < 80; ++wait) {
            pass_time(100);
            CHECK(!agree_get_status(ada->agree).held);
        }
        town.loss = 0;
        pass_time(6000);
        const bool sits = eve->agree != nullptr && agree_get_status(eve->agree).seated;
        seated += sits;
        refused += !sits;
        if (sits)
            CHECK(eve->view.stage == NET_PLAYING && lobby_and_match_agree(ADA));
        else
            // The lobby looks for the next one, or offers it to her again later.
            CHECK(eve->started == 1 && ada->view.stage == NET_SHORT);
        CHECK(agree_get_status(ada->agree).repairs == 0);
        town_end();
    }
    CHECK(seated > 2 && refused > 2);
}

// The lobby restarts while the others decide about Eve, and forgets that it has offered
// her a seat. Ben is only away for a moment, and asks for it. Whoever the match gives it
// to has it, and the other one is told.
static void test_the_lobby_restarts_during_a_vote(void) {
    const double downs[] = {500, 500, 500, 5000, 20000};
    for (int i = 0; i < 12; ++i) {
        begin_match_of(3, 29 + (uint32_t)i);
        open_page(EVE);
        play(EVE, false);
        pass_time(3000);
        cut_off(BEN, true);
        CHECK(until(1 << EVE, NET_RETURNING, 10000));
        const bool early = i % 3 == 0;
        cut_off(BEN, !early); // before the vote, or after it
        pass_time(i * 110);
        stop_lobby();
        pass_time(downs[i % 5]);
        start_lobby();
        cut_off(BEN, false);
        pass_time(35000);
        const person *ben = &town.people[BEN], *eve = &town.people[EVE];
        CHECK(!agree_get_status(town.people[ADA].agree).held);
        // When it was away for so long, it may not hear of the vote any more, and then neither
        // does Ben. The match goes on, and in Ben's place there is Eve or nobody.
        if (downs[i % 5] > 5000) {
            CHECK(ben->view.stage != NET_PLAYING);
            town_end();
            continue;
        }
        CHECK(lobby_and_match_agree(ADA) && town.people[ADA].view.stage == NET_PLAYING);
        CHECK((ben->view.stage == NET_PLAYING) != (eve->view.stage == NET_PLAYING));
        CHECK(ben->view.stage == NET_PLAYING || ben->view.error == NET_ERROR_GONE);
        CHECK(eve->view.stage == NET_PLAYING || eve->view.stage == NET_WAITING);
        town_end();
    }
}

// The same, but Dan, a cheat, keeps the vote from ending. The lobby gives Ben his seat back, while
// the others still vote on Eve: she keeps her connections until her time is over, and then
// he gets them.
static void test_the_lobby_restarts_and_nobody_is_voted_in(void) {
    for (uint32_t seed = 60; seed < 64; ++seed) {
        begin_match_of(3, seed);
        const person *ben = &town.people[BEN], *eve = &town.people[EVE];
        const uint32_t seat = ben->net.seat;
        bool *dan_knows = &town.people[DAN].agree->has_invited[ben->match.me];
        open_page(EVE);
        play(EVE, false);
        pass_time(3000);
        cut_off(BEN, true);
        CHECK(until(1 << EVE, NET_RETURNING, 10000));
        const uint32_t *refused = &town.people[ADA].agree->refused_clock;
        uint32_t refused_before = 0;
        for (int i = 0; i < 1100; ++i) {
            *dan_knows = false;
            if (i == 150) {
                stop_lobby();
                cut_off(BEN, false);
            }
            if (i == 170)
                start_lobby();
            if (i == 900)
                refused_before = *refused;
            pass_time(10);
            for (int who = ADA; who <= DAN && i > 150; ++who) {
                const net_link *link = &town.people[who].net.links[seat];
                CHECK(who == BEN || (link->open && link->boot == eve->net.me.boot));
            }
        }
        // For the last seconds nobody proposes her any more, only to be turned down.
        CHECK(refused_before != 0 && *refused == refused_before);
        CHECK(ben->net.lobby == NET_LOBBY_IN && ben->view.stage != NET_PLAYING);
        CHECK(until(1 << BEN, NET_PLAYING, 8000));
        pass_time(20000);
        CHECK(ben->view.stage == NET_PLAYING && eve->view.stage == NET_WAITING);
        CHECK(lobby_and_match_agree(ADA));
        town_end();
    }
}

// A lobby that lies: it names somebody else for the seat of a player who is there.
static void test_the_lobby_cannot_cut_links(void) {
    begin_match(30);
    pass_time(3000);
    person *ada = &town.people[ADA];
    const uint32_t dials = ada->dials;
    for (int i = 0; i < 60; ++i) {
        for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat) {
            lobby_message m = {.kind = LOBBY_CAME,
                               .came = {.seat = (uint8_t)seat,
                                        .fresh = i % 2 == 0,
                                        .peer = 900 + (uint32_t)i,
                                        .boot = 77}};
            memcpy(m.came.match, ada->net.lineup.match, LOBBY_MATCH_SIZE);
            memcpy(m.came.key, town.people[FINN].key, 32);
            uint8_t bytes[LOBBY_MESSAGE_MAX];
            hear(ada, NET_LOBBY_HEARD, 0, 0, bytes, lobby_encode(&m, bytes, sizeof bytes));
        }
        pass_time(100);
        CHECK(ada->view.stage == NET_PLAYING);
    }
    CHECK(ada->dials == dials);
    end_match(FOUR);
}

// With three left, a cheat claims that whoever the lobby sent has been voted in, and
// votes against them. Nobody but the cheat believes that, and whoever was turned away
// waits for another match.
static bool hides_newcomers(int to, lobby_message *m) {
    return to != DAN || m->kind != LOBBY_CAME;
}

static void test_a_cheat_who_speaks_for_newcomers(void) {
    begin_match(30);
    town.meddle = hides_newcomers;
    open_page(EVE);
    play(EVE, false);
    open_page(FINN);
    play(FINN, false);
    pass_time(3000);
    person *dan = &town.people[DAN];
    lobby_message seated = {.kind = LOBBY_SEATED,
                            .seated.seat = (uint8_t)town.people[CLEO].net.seat};
    hear(&town.people[CLEO], NET_LEAVE, 0, 0, nullptr, 0);
    memcpy(seated.seated.match, dan->net.lineup.match, LOBBY_MATCH_SIZE);
    uint8_t bytes[LOBBY_MESSAGE_MAX];
    uint32_t tried = 0;
    for (int i = 0; i < 400; ++i) {
        pass_time(100);
        for (int p = EVE; p <= FINN; ++p) {
            const person *who = &town.people[p];
            memcpy(seated.seated.key, who->key, 32);
            const uint32_t length = lobby_encode(&seated, bytes, sizeof bytes);
            post((mail){.kind = TO_LOBBY, .from = DAN, .socket = dan->socket}, 0, bytes, length);
            tried |= who->started != 0 ? 1u << p : 0u;
            CHECK(who->view.stage != NET_OFFLINE && !who->net.has_pass);
        }
    }
    CHECK(tried == (1u << EVE | 1u << FINN));
    town_end();
}

// Ada remembers Eve from another match, where she cheated. The lobby can't know that and
// offers her the seat, but Ada doesn't vote for her. With three left, that is enough.
static void test_a_newcomer_known_as_a_cheat(void) {
    begin_match(32);
    hear(&town.people[ADA], NET_CHEATER, 0, 0, town.people[EVE].key, 32);
    open_page(EVE);
    play(EVE, false);
    pass_time(3000);
    hear(&town.people[CLEO], NET_LEAVE, 0, 0, nullptr, 0);
    pass_time(15000);
    CHECK(town.people[EVE].started > 0 && town.people[BEN].invited > 0);
    CHECK(town.people[ADA].invited == 0 && seen_by(ADA, EVE) == nullptr);
    // Somebody else is welcome.
    open_page(FINN);
    play(FINN, false);
    CHECK(until(0b101011, NET_PLAYING, 45000));
    CHECK(seen_by(ADA, FINN) != nullptr);
    town_end();
}

// Even a lobby that gives a seat away for good only sends a newcomer back to waiting.
static bool nobody_is_offered_a_seat(int to, lobby_message *m) {
    (void)to;
    return m->kind != LOBBY_JOIN;
}

static void test_a_newcomer_who_is_sent_away(void) {
    begin_match(31);
    town.meddle = not_to_ada; // so she votes against it
    open_page(EVE);
    play(EVE, false);
    pass_time(3000);
    hear(&town.people[CLEO], NET_LEAVE, 0, 0, nullptr, 0);
    CHECK(until(1 << EVE, NET_RETURNING, 15000));
    town.meddle = nobody_is_offered_a_seat;
    const lobby_message out = {.kind = LOBBY_OUT, .out.why = LOBBY_OUT_REMOVED};
    uint8_t bytes[LOBBY_MESSAGE_MAX];
    const uint32_t length = lobby_encode(&out, bytes, sizeof bytes);
    hear(&town.people[EVE], NET_LOBBY_HEARD, 0, 0, bytes, length);
    CHECK(until(1 << EVE, NET_WAITING, 1000));
    pass_time(400);
    const person *eve = &town.people[EVE];
    CHECK(eve->view.error == NET_FINE && eve->net.lobby == NET_LOBBY_IN);
    CHECK(eve->agree == nullptr && eve->record_length == 0);
    town_end();
}

// Coming back too late, to a match that is over; or with an older version's record.
static void test_nothing_to_go_back_to(void) {
    begin_match(9);
    pass_time(2000);
    close_page(BEN);
    person *ben = &town.people[BEN];
    static uint8_t record[RECORD_MAX];
    const uint32_t length = ben->record_length;
    memcpy(record, ben->record, sizeof record);
    for (int i = 0; i < 4; ++i)
        if (i != BEN)
            hear(&town.people[i], NET_LEAVE, 0, 0, nullptr, 0);
    pass_time(2000);
    open_page(BEN);
    play(BEN, true);
    CHECK(until(1 << BEN, NET_OFFLINE, 80000));
    CHECK(ben->view.error != NET_FINE && ben->record_length == 0);

    memcpy(ben->record, record, sizeof record);
    ben->record_length = length;
    ben->build = 1;
    play(BEN, true);
    pass_time(100);
    CHECK(ben->view.stage == NET_OFFLINE && ben->record_length == 0);

    memcpy(ben->record, record, sizeof record);
    ben->record_length = length;
    ben->build = 0;
    town.now += 700000;
    play(BEN, true);
    pass_time(100);
    CHECK(ben->view.stage == NET_OFFLINE && ben->record_length == 0);
    town_end();
}

// A reload while the lobby is away: only it can show the way back. Not for ever.
static void test_no_way_back(void) {
    begin_match(33);
    stop_lobby();
    close_page(BEN);
    open_page(BEN);
    play(BEN, true);
    pass_time(40000);
    CHECK(town.people[BEN].view.stage == NET_RETURNING);
    pass_time(10000);
    CHECK(town.people[BEN].view.stage == NET_OFFLINE);
    CHECK(town.people[BEN].view.error == NET_ERROR_GONE && town.people[BEN].record_length == 0);
    town_end();
}

// A bad line, all of it: slow, and losing packets.
static void test_a_poor_line(void) {
    town_begin();
    town.loss = 0.05;
    for (int a = 0; a < PEOPLE; ++a)
        for (int b = 0; b < PEOPLE; ++b)
            town.delay[a][b] = 90;
    for (int i = 0; i < 4; ++i) {
        open_page(i);
        play(i, false);
    }
    CHECK(until(FOUR, NET_PLAYING, 20000));
    pass_time(5000);
    CHECK(seen_by(ADA, BEN)->quality == NET_FAIR);
    CHECK_NEAR(seen_by(ADA, BEN)->delay, 90, 11);
    end_match(FOUR);
}

// The page can still be signing for a match that is over when the next one begins. What
// comes then isn't for the new one, though agree counts from the start again.
static void test_signatures_of_the_last_match(void) {
    begin_match(28);
    pass_time(3000);
    person *ada = &town.people[ADA];
    const uint32_t asked = ada->agree->next_ticket;
    CHECK(asked > 100);
    for (int i = 0; i < 4; ++i)
        hear(&town.people[i], NET_LEAVE, 0, 0, nullptr, 0);
    CHECK(until(FOUR, NET_OFFLINE, 5000));
    for (int i = 0; i < 4; ++i)
        play(i, false);
    const uint8_t old[64] = {1, 2, 3};
    for (int i = 0; i < 2000 && ada->view.stage != NET_PLAYING; ++i)
        pass_time(10);
    CHECK(until(FOUR, NET_PLAYING, 15000));
    for (int i = 0; i < 300; ++i) {
        for (uint32_t ticket = 0; ticket < asked; ++ticket)
            hear(ada, NET_SIGNED, ticket, 0, old, sizeof old);
        pass_time(10);
    }
    for (int i = BEN; i < 4; ++i)
        CHECK(agree_get_status(town.people[i].agree).forged == 0);
    end_match(FOUR);
}

static uint32_t offers[PEOPLE];
static bool counts_offers(int to, lobby_message *m) {
    offers[to] += m->kind == LOBBY_JOIN && !m->join.back;
    return true;
}

// Friends take turns on one link. Whoever had a seat in the match before can't get another
// one, so they aren't sent there, and wait for the next match. After a restart the lobby has
// forgotten Eve, who isn't in the line-up. Then she turns it down herself.
static void test_turns_on_one_link(void) {
    for (int restart = 0; restart < 2; ++restart) {
        begin_match_of(4, 40);
        const person *cleo = &town.people[CLEO], *eve = &town.people[EVE];
        pass_time(3000);
        hear(&town.people[CLEO], NET_LEAVE, 0, 0, nullptr, 0);
        open_page(EVE);
        play(EVE, false);
        CHECK(until(0b11011, NET_PLAYING, 45000));
        pass_time(12000);
        hear(&town.people[EVE], NET_LEAVE, 0, 0, nullptr, 0);
        open_page(FINN);
        play(FINN, false);
        CHECK(until(0b101011, NET_PLAYING, 45000));
        play(CLEO, false);
        play(EVE, false);
        pass_time(12000);
        memset(offers, 0, sizeof offers);
        town.meddle = counts_offers;
        hear(&town.people[FINN], NET_LEAVE, 0, 0, nullptr, 0);
        if (restart == 1) {
            stop_lobby();
            pass_time(1000);
            start_lobby();
        }
        CHECK(until(1 << ADA, NET_SHORT, 8000));
        for (int i = 0; i < 90; ++i) {
            pass_time(1000);
            CHECK(town.people[ADA].view.stage == NET_SHORT);
            CHECK(cleo->view.stage != NET_OFFLINE && eve->view.stage != NET_OFFLINE);
        }
        CHECK(cleo->view.stage == NET_WAITING && cleo->started == 1 && offers[CLEO] == 0);
        CHECK(eve->view.stage == NET_WAITING && eve->started == 1);
        CHECK(restart == 1 ? offers[EVE] > 0 : offers[EVE] == 0);
        town_end();
    }
}

// A lobby that lies sends somebody as a newcomer into the match they have left. There they
// would no longer know what they have signed. Nor after a reload, when only the line-up
// says that they were in it.
static void test_a_newcomer_to_their_own_match(void) {
    for (int reload = 0; reload < 2; ++reload) {
        begin_match(41);
        pass_time(3000);
        person *cleo = &town.people[CLEO];
        lobby_message m = {.kind = LOBBY_JOIN,
                           .join = {.seat = (uint8_t)cleo->net.seat, .lineup = cleo->net.lineup}};
        hear(cleo, NET_LEAVE, 0, 0, nullptr, 0);
        if (reload == 1) {
            close_page(CLEO);
            open_page(CLEO);
        }
        play(CLEO, false);
        CHECK(until(1 << CLEO, NET_WAITING, 1000));
        pass_time(500);
        uint8_t bytes[LOBBY_MESSAGE_MAX];
        hear(cleo, NET_LOBBY_HEARD, 0, 0, bytes, lobby_encode(&m, bytes, sizeof bytes));
        pass_time(500);
        CHECK(cleo->view.stage == NET_WAITING && cleo->view.error == NET_FINE);
        CHECK(cleo->started == 1 && cleo->net.lobby == NET_LOBBY_IN);
        town_end();
    }
}

// Eve came later, reloads, and leaves while she still catches up. The lobby, which has
// restarted or lies, sends her there once more. She has signed something there.
static void test_a_newcomer_leaves_while_coming_back(void) {
    begin_match(1);
    open_page(EVE);
    play(EVE, false);
    pass_time(3000);
    hear(&town.people[CLEO], NET_LEAVE, 0, 0, nullptr, 0);
    CHECK(until(0b11011, NET_PLAYING, 45000));
    pass_time(1500);
    person *eve = &town.people[EVE];
    CHECK(eve->net.has_pass);
    close_page(EVE);
    pass_time(500);
    open_page(EVE);
    play(EVE, true);
    for (int i = 0; i < 3000 && !eve->net.playing; ++i)
        pass_time(STEP_MS);
    CHECK(eve->net.playing && !eve->net.seated);
    lobby_message m = {.kind = LOBBY_JOIN,
                       .join = {.seat = (uint8_t)eve->net.seat, .lineup = eve->net.lineup}};
    const uint32_t started = eve->started;
    hear(eve, NET_LEAVE, 0, 0, nullptr, 0);
    play(EVE, false);
    CHECK(until(1 << EVE, NET_WAITING, 1000));
    pass_time(500);
    uint8_t bytes[LOBBY_MESSAGE_MAX];
    hear(eve, NET_LOBBY_HEARD, 0, 0, bytes, lobby_encode(&m, bytes, sizeof bytes));
    pass_time(500);
    CHECK(eve->view.stage == NET_WAITING && eve->view.error == NET_FINE);
    CHECK(eve->started == started && eve->net.lobby == NET_LOBBY_IN);
    town_end();
}

int main(void) {
    test_a_reload();
    test_a_newcomer();
    test_the_delay_changes();
    test_answers_to_nothing();
    test_the_lobby_restarts();
    test_too_few();
    test_links_that_break();
    test_a_sleep();
    test_a_long_sleep();
    test_a_sleep_while_coming_back();
    test_a_page_that_hangs();
    test_a_cheat();
    test_a_match_does_not_need_the_lobby();
    test_away_while_somebody_waits();
    test_back_after_a_vote_that_failed();
    test_a_vote_while_the_lobby_is_away();
    test_the_lobby_is_told_at_once();
    test_an_old_invitation();
    test_a_late_request();
    test_the_lobby_restarts_during_a_vote();
    test_the_lobby_restarts_and_nobody_is_voted_in();
    test_the_lobby_cannot_cut_links();
    test_a_cheat_who_speaks_for_newcomers();
    test_a_newcomer_who_is_sent_away();
    test_a_newcomer_known_as_a_cheat();
    test_nothing_to_go_back_to();
    test_no_way_back();
    test_a_poor_line();
    test_signatures_of_the_last_match();
    test_turns_on_one_link();
    test_a_newcomer_to_their_own_match();
    test_a_newcomer_leaves_while_coming_back();
    return check_report();
}
