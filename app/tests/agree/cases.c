// cases.c — see cases.h. The players are A to D, seats 0 to 3. B is the one
// that things happen to.

#include "agree/cases.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "agree/wire.h"

enum { A = 1, B = 2, C = 4, D = 8 };

static bool between(uint32_t from, uint32_t to, uint32_t x, uint32_t y) {
    return (from == x && to == y) || (from == y && to == x);
}

static bool within(uint32_t now, uint32_t start, uint32_t end) {
    return now >= start && now < end;
}

// --- Connections -------------------------------------------------------------

static void link_slow(const world *w, link *l, uint32_t from, uint32_t to) {
    (void)w, (void)from, (void)to;
    l->delay_ms = 150;
}

static void link_jitter(const world *w, link *l, uint32_t from, uint32_t to) {
    (void)w, (void)from, (void)to;
    l->delay_ms = 30;
    l->jitter = 4;
}

static void link_loss(const world *w, link *l, uint32_t from, uint32_t to) {
    (void)w, (void)from, (void)to;
    l->loss = 0.1;
}

static void link_burst(const world *w, link *l, uint32_t from, uint32_t to) {
    (void)from, (void)to;
    l->cut |= w->now % 240 < 20;
}

static void link_twice(const world *w, link *l, uint32_t from, uint32_t to) {
    (void)w, (void)from, (void)to;
    l->twice = 0.5;
}

static void link_laggy(const world *w, link *l, uint32_t from, uint32_t to) {
    (void)w;
    l->delay_ms = 40;
    if (from == 1 || to == 1) {
        l->delay_ms = 180;
        l->loss = 0.05;
    }
}

static void link_blocked(const world *w, link *l, uint32_t from, uint32_t to) {
    (void)w;
    l->cut |= between(from, to, 0, 1);
}

static void link_go_between(const world *w, link *l, uint32_t from, uint32_t to) {
    (void)w;
    l->cut |= between(from, to, 0, 2);
}

static void link_cutoff(const world *w, link *l, uint32_t from, uint32_t to) {
    l->cut |= (from == 1 || to == 1) && within(w->now, 300, 600);
}

static void link_halves(const world *w, link *l, uint32_t from, uint32_t to) {
    l->cut |= (from < 2) != (to < 2) && within(w->now, 300, 450);
}

typedef struct line {
    double delay_ms, jitter, loss;
} line;
static const line FIBRE = {12, 0.2, 0};
static const line WIFI = {22, 0.8, 0.005};
static const line PHONE = {45, 1.2, 0.02};
static const line HOTEL = {50, 1.5, 0.03};

static void join_lines(link *l, line x, line y) {
    l->delay_ms = x.delay_ms + y.delay_ms;
    l->jitter = (x.jitter + y.jitter) / 2.0;
    l->loss = x.loss + y.loss - x.loss * y.loss;
}

static void link_evening(const world *w, link *l, uint32_t from, uint32_t to) {
    (void)w;
    const line lines[PLAYERS] = {FIBRE, WIFI, PHONE, HOTEL};
    join_lines(l, lines[from], lines[to]);
}

static void link_phones(const world *w, link *l, uint32_t from, uint32_t to) {
    (void)w, (void)from, (void)to;
    join_lines(l, PHONE, PHONE);
}

static void link_switch(const world *w, link *l, uint32_t from, uint32_t to) {
    const line lines[PLAYERS] = {FIBRE, w->now < 300 ? WIFI : PHONE, WIFI, WIFI};
    join_lines(l, lines[from], lines[to]);
    l->cut |= (from == 1 || to == 1) && within(w->now, 300, 450);
}

static void link_hidden(const world *w, link *l, uint32_t from, uint32_t to) {
    (void)w;
    const line lines[PLAYERS] = {FIBRE, WIFI, WIFI, WIFI};
    join_lines(l, lines[from], lines[to]);
}

static void link_sleep(const world *w, link *l, uint32_t from, uint32_t to) {
    l->cut |= (from == 1 || to == 1) && within(w->now, 300, 780);
}

// --- Things that happen ------------------------------------------------------

static void each_quit(world *w) {
    if (w->now == 300)
        world_leave(w, 1);
}

static void each_back(world *w) {
    if (w->now == 300)
        world_leave(w, 1);
    if (w->now == 540)
        world_join(w, 1, false);
}

static void each_late(world *w) {
    if (w->now == 0)
        world_leave(w, 1);
    if (w->now == 360)
        world_join(w, 1, false);
}

static void each_keeper_quits(world *w) {
    if (w->now == 330)
        world_leave(w, agree_timekeeper(w->players[0]->a, w->players[0]->a->next + 2, 0));
}

static void each_freeze(world *w) {
    if (w->now % 240 == 200)
        w->frozen_until[1] = w->now + 30;
}

static void each_clock(world *w) {
    if (w->now == 0)
        w->frozen_until[1] = 15;
}

static void each_glitch(world *w) {
    if (w->now != 300)
        return;
    // Everything from the last settled block on is damaged.
    player *b = w->players[1];
    for (uint32_t i = 0; i < AGREE_SAVES; ++i) {
        if (!b->a->saves[i].here || b->a->saves[i].tick + BLOCK_TICKS < b->a->next * BLOCK_TICKS)
            continue;
        b->saves[i].cars[2].x += 9.0;
        b->saves[i].cars[0].health -= 5.0;
    }
    b->live.cars[2].x += 9.0;
}

static void each_hidden(world *w) {
    if (within(w->now, 300, 600) && w->now % 60 == 0)
        w->frozen_until[1] = w->now + 59;
}

static void each_sleep(world *w) {
    if (w->now == 300)
        w->frozen_until[1] = 780;
}

static void each_fill(world *w) {
    if (w->now == 200)
        world_leave(w, 1);
    if (w->now == 420)
        world_join(w, 1, true);
}

static void each_swap(world *w) {
    if (w->now == 420)
        world_join(w, 1, true);
}

// The lobby picks somebody, and they ask.
static void world_pick(world *w, uint32_t seat, const key_pair *key) {
    world_invite(w, seat, key);
    world_ask(w, seat, key);
}

static void each_race(world *w) {
    if (w->now == 200)
        world_leave(w, 1);
    // Somebody asks for the seat, gets it, and is never heard of again.
    const key_pair ghost = world_key(w, 99);
    if (w->now == 300)
        world_pick(w, 1, &ghost);
    if (w->now == 700)
        world_join(w, 1, true);
}

// The newcomer asks before the others hear from the lobby.
static void each_hasty(world *w) {
    const key_pair hasty = world_key(w, 99);
    if (w->now == 200)
        world_leave(w, 1);
    if (w->now == 400)
        world_ask(w, 1, &hasty);
    if (w->now == 420)
        world_join_as(w, 1, &hasty, 0);
}

// The cheat doesn't go away. It keeps talking until its seat has changed hands.
static void each_stay(world *w) {
    const key_pair next = world_key(w, 99);
    if (w->now == 150)
        world_pick(w, 1, &next);
    const agree *a = w->players[0]->a;
    if (w->connection[1] == 0 && a->seats[1].count > 1 &&
        a->tick >= a->seats[1].is[1].from * BLOCK_TICKS)
        world_join_as(w, 1, &next, 0);
}

// One player leaves. Later a cheat is thrown out, so that two are left, and asks
// for its old seat with a key that nobody will ever play with.
static void each_vacant(world *w) {
    if (w->now == 120)
        world_leave(w, 3);
    if (w->now == 700)
        w->players[1]->evil.two_moves = true;
    const key_pair ghost = world_key(w, 99);
    if (w->now == 1000)
        world_pick(w, 1, &ghost);
}

// Long before anyone leaves, somebody asks for the seat whom the lobby never picked.
static void each_stranger(world *w) {
    const key_pair stranger = world_key(w, 99);
    if (w->now >= 60 && w->now % 20 == 0)
        world_ask(w, 1, &stranger);
    each_fill(w);
}

// Somebody asks for two seats with the same key, and gets the first one that is
// empty. Much later the other one is needed for somebody else.
static void each_greedy(world *w) {
    const key_pair greedy = world_key(w, 99);
    if (w->now == 100)
        world_leave(w, 1);
    if (w->now == 120) {
        world_pick(w, 1, &greedy);
        world_pick(w, 3, &greedy);
    }
    const agree *a = w->players[0]->a;
    if (w->connection[1] == 0 && a->seats[1].count > 1 &&
        a->tick >= a->seats[1].is[1].from * BLOCK_TICKS)
        world_join_as(w, 1, &greedy, 0);
    if (w->now == 1000)
        world_leave(w, 3);
    if (w->now == 1100)
        world_join(w, 3, true);
}

// Everyone has to know who really wants the seat. Otherwise it is up to the few
// who do, and one of them may be a cheat.
static bool d_was_heard(const world *w) {
    for (uint32_t p = 0; p < 3; ++p) {
        const agree *a = w->players[p]->a;
        if (a->seats[3].count != 2 ||
            memcmp(a->asked[3].key, a->seats[3].is[1].key, KEY_BYTES) != 0)
            return false;
    }
    return true;
}

static bool clocks_agree(const world *w) {
    uint32_t first = UINT32_MAX;
    uint32_t last = 0;
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        if ((world_honest(w) >> p & 1) == 0)
            continue;
        const uint32_t tick = w->players[p]->a->tick;
        first = tick < first ? tick : first;
        last = tick > last ? tick : last;
    }
    return last - first <= 3;
}

static bool b_has_changed(const world *w) {
    return w->players[0]->a->seats[1].count == 2;
}

static void each_all_sleep(world *w) {
    for (uint32_t p = 0; w->now == 300 && p < PLAYERS; ++p)
        w->frozen_until[p] = 540;
}

static void each_others_sleep(world *w) {
    for (uint32_t p = 0; w->now == 300 && p < PLAYERS; ++p)
        if (p != 1)
            w->frozen_until[p] = 540;
}

static void each_churn(world *w) {
    for (uint32_t i = 0; i < 3; ++i) {
        if (w->now == 200 + i * 600)
            world_leave(w, i + 1);
        if (w->now == 320 + i * 600)
            world_join(w, i + 1, true);
    }
}

static void each_half(world *w) {
    if (w->now == 300) {
        world_leave(w, 1);
        world_leave(w, 2);
    }
}

// --- What else has to be true ------------------------------------------------

static bool has_repaired(const world *w) {
    const agree_status s = agree_get_status(w->players[1]->a);
    return s.repairs > 0 && !s.broken;
}

static bool has_noticed(const world *w) {
    return agree_get_status(w->players[1]->a).repairs > 0;
}

// The newcomer has the seat, and a say.
static bool is_seated(const world *w, uint32_t seat) {
    agree *a = w->players[0]->a;
    uint8_t voters;
    return a->seats[seat].count > 1 && agree_voters_of(a, a->next, &voters) &&
           (voters >> seat & 1) != 0 &&
           memcmp(a->seats[seat].is[a->seats[seat].count - 1].key, w->players[seat]->key.open,
                  KEY_BYTES) == 0;
}

// The lobby's pick has the seat, and nobody had it in between.
static bool only_b_is_seated(const world *w) {
    return is_seated(w, 1) && w->players[0]->a->seats[1].count == 2;
}

// Nobody new, and yet no pause.
static bool nobody_is_seated(const world *w) {
    return w->players[0]->a->seats[1].count == 1;
}

static bool b_is_seated(const world *w) {
    return is_seated(w, 1);
}

static bool ghost_had_the_seat(const world *w) {
    return w->players[0]->a->seats[1].count == 3 && is_seated(w, 1);
}

static bool all_are_seated(const world *w) {
    return is_seated(w, 1) && is_seated(w, 2) && is_seated(w, 3);
}

static bool enough_voters(const world *w) {
    return w->fewest_voters >= 3;
}

static bool d_sees_b_seated(const world *w) {
    return w->players[3]->a->seats[1].count == 2 && w->players[2]->a->seats[1].count == 2;
}

static uint32_t sum_honest(const world *w, uint32_t (*of)(const agree_status *)) {
    uint32_t sum = 0;
    for (uint32_t p = 0; p < PLAYERS; ++p)
        if ((world_honest(w) >> p & 1) != 0) {
            const agree_status s = agree_get_status(w->players[p]->a);
            sum += of(&s);
        }
    return sum;
}

static uint32_t illegal_of(const agree_status *s) {
    return s->illegal;
}
static uint32_t forged_of(const agree_status *s) {
    return s->forged;
}
static uint32_t unfair_of(const agree_status *s) {
    return s->unfair;
}
static uint32_t dropped_of(const agree_status *s) {
    return s->dropped;
}

static bool were_illegal(const world *w) {
    return sum_honest(w, illegal_of) > 0;
}
static bool were_forged(const world *w) {
    return sum_honest(w, forged_of) > 0;
}
static bool were_unfair(const world *w) {
    return sum_honest(w, unfair_of) > 0;
}
static bool were_dropped(const world *w) {
    return sum_honest(w, dropped_of) > 0;
}

static uint32_t nonsense_of(const agree_status *s) {
    return s->nonsense;
}
static bool were_nonsense(const world *w) {
    return sum_honest(w, nonsense_of) > 0;
}

static bool b_is_out(const world *w) {
    for (uint32_t p = 0; p < PLAYERS; ++p)
        if ((world_honest(w) >> p & 1) != 0 &&
            (agree_get_status(w->players[p]->a).thrown_out & B) == 0)
            return false;
    return true;
}

// --- The cases ---------------------------------------------------------------

const match_test CASES_NETWORK[] = {
    {.id = "clean", .name = "Ordinary connection"},
    {.id = "slow", .name = "Everyone far apart", .link = link_slow},
    {.id = "jitter", .name = "Uneven delay, packets out of order", .link = link_jitter},
    {.id = "loss", .name = "1 in 10 packets lost", .link = link_loss},
    {.id = "burst", .name = "Short blackouts", .gap_ms = 400, .link = link_burst},
    {.id = "dup", .name = "Packets arrive twice", .link = link_twice},
    {.id = "laggy", .name = "One player on a bad line", .link = link_laggy},
    {.id = "blocked", .name = "Two players can't connect directly", .link = link_blocked},
    {.id = "cutoff",
     .name = "One player cut off, then back",
     .skip = {300, 840},
     .link = link_cutoff},
    {.id = "halves",
     .name = "Network splits in half, then heals",
     .skip = {300, 630},
     .gap_ms = 2600,
     .link = link_halves},
    {.id = "evening", .name = "Fibre, Wi-Fi, a phone and hotel Wi-Fi", .link = link_evening},
    {.id = "phones", .name = "Four phones on mobile data", .link = link_phones},
    {.id = "switch",
     .name = "A phone goes from Wi-Fi to mobile data",
     .skip = {300, 630},
     .link = link_switch},
    {0},
};

const match_test CASES_PLAYERS[] = {
    {.id = "quit", .name = "A player closes the tab", .each = each_quit},
    {.id = "back", .name = "A player reloads and returns", .skip = {300, 780}, .each = each_back},
    {.id = "late", .name = "A player joins late", .skip = {0, 600}, .each = each_late},
    {.id = "keeperquits", .name = "The timekeeper leaves mid-turn", .each = each_keeper_quits},
    {.id = "freeze", .name = "A browser freezes now and then", .each = each_freeze},
    {.id = "clock", .name = "A clock starts out wrong", .each = each_clock},
    {.id = "drift", .name = "A clock runs fast", .drift = 0.02},
    {.id = "glitch",
     .name = "A one-off calculation error",
     .skip = {300, 420},
     .each = each_glitch,
     .expect = has_repaired,
     .expectation = "B repairs its own copy"},
    {.id = "maths",
     .name = "A browser that does maths differently",
     .sick = B,
     .evil = {.maths = true},
     .expect = has_noticed,
     .expectation = "B notices it is wrong"},
    {.id = "hidden",
     .name = "A player switches to another tab",
     .skip = {300, 720},
     .link = link_hidden,
     .each = each_hidden},
    {.id = "sleep",
     .name = "A laptop goes to sleep",
     .length = 1200,
     .skip = {300, 930},
     .link = link_sleep,
     .each = each_sleep},
    {.id = "fill",
     .name = "Someone new takes an empty seat",
     .length = 1080,
     .skip = {200, 700},
     .each = each_fill,
     .expect = b_is_seated,
     .expectation = "the newcomer is in and voting"},
    {.id = "swap",
     .name = "A thrown-out cheat is replaced",
     .length = 1080,
     .skip = {0, 700},
     .bad = B,
     .evil = {.two_moves = true},
     .each = each_swap,
     .expect = b_is_seated,
     .expectation = "the newcomer is in and voting"},
    {.id = "race",
     .name = "The seat goes to someone who never shows up",
     .length = 1500,
     .skip = {200, 1260},
     .each = each_race,
     .expect = ghost_had_the_seat,
     .expectation = "first the one who vanished, then the newcomer"},
    {.id = "history",
     .name = "A newcomer is told a false history",
     .length = 1080,
     .skip = {200, 700},
     .bad = D,
     .evil = {.false_history = true},
     .each = each_fill,
     .expect = b_is_seated,
     .expectation = "the newcomer is in and voting"},
    {.id = "churn",
     .name = "Players keep leaving and being replaced",
     .length = 2400,
     .skip = {200, 2000},
     .gap_ms = 700,
     .each = each_churn,
     .expect = all_are_seated,
     .expectation = "all three newcomers are in"},
    // These come on top of the original 44.
    {.id = "greedy",
     .name = "One key asks for two seats",
     .length = 2100,
     .skip = {100, 1700},
     .each = each_greedy,
     .expect = d_was_heard,
     .expectation = "everyone hears who wants the second one"},
    {.id = "stranger",
     .name = "Somebody whom the lobby didn't pick asks first",
     .length = 1080,
     .skip = {200, 700},
     .each = each_stranger,
     .expect = only_b_is_seated,
     .expectation = "only the lobby's pick gets the seat"},
    {.id = "hasty",
     .name = "Somebody asks before the others know that the lobby picked them",
     .length = 1080,
     .skip = {200, 700},
     .each = each_hasty,
     .expect = only_b_is_seated,
     .expectation = "the newcomer is in and voting"},
    {.id = "lostlobby",
     .name = "One player has lost the lobby, and doesn't know the newcomer",
     .length = 1500,
     .skip = {200, 500},
     .lost_lobby = C,
     .each = each_fill,
     .expect = nobody_is_seated,
     .expectation = "the seat stays empty, and the match goes on"},
    {.id = "allsleep",
     .name = "All four sleep at once, as on one computer",
     .length = 1200,
     .skip = {300, 720},
     .gap_ms = 4000,
     .each = each_all_sleep,
     .expect = enough_voters,
     .expectation = "never fewer than three voters"},
    {.id = "othersleep",
     .name = "Everyone but a cheat sleeps",
     .length = 1200,
     .skip = {300, 720},
     .gap_ms = 4000,
     .bad = B,
     .each = each_others_sleep,
     .expect = enough_voters,
     .expectation = "never fewer than three voters"},
    {0},
};

const match_test CASES_CHEATS[] = {
    {.id = "speed", .name = "Speed and health hack", .bad = B, .evil = {.speed = true}},
    {.id = "illegal",
     .name = "Impossible moves",
     .bad = B,
     .evil = {.illegal = true},
     .expect = were_illegal,
     .expectation = "refused on arrival"},
    {.id = "forge",
     .name = "Moves in someone else's name",
     .bad = B,
     .evil = {.forge = true},
     .expect = were_forged,
     .expectation = "false signatures refused"},
    {.id = "replay", .name = "Old packets sent again", .bad = B, .evil = {.replay = true}},
    {.id = "twomoves",
     .name = "Different moves to different players",
     .bad = B,
     .evil = {.two_moves = true},
     .expect = b_is_out,
     .expectation = "B is thrown out"},
    {.id = "wait", .name = "Waiting to see your move first", .bad = B, .evil = {.wait = 8}},
    {.id = "censor",
     .name = "Leaving out a rival's moves",
     .bad = B,
     .evil = {.censor = true},
     .expect = were_unfair,
     .expectation = "the others refuse its blocks"},
    {.id = "twoblocks",
     .name = "Different rulings to different players",
     .bad = B,
     .evil = {.two_blocks = true},
     .expect = b_is_out,
     .expectation = "B is thrown out"},
    {.id = "silent", .name = "Refusing to rule or vote", .bad = B, .evil = {.silent = true}},
    {.id = "liar",
     .name = "Voting both ways",
     .bad = B,
     .evil = {.liar = true},
     .expect = b_is_out,
     .expectation = "B is thrown out"},
    {.id = "lieclock", .name = "Lying about the time", .bad = B, .evil = {.clock = 60}},
    {.id = "liestate",
     .name = "Lying about the game state",
     .bad = B,
     .evil = {.false_state = true}},
    {.id = "flood",
     .name = "Flooding everyone with junk",
     .bad = B,
     .evil = {.flood = true},
     .expect = were_dropped,
     .expectation = "the flood is cut off"},
    // These come on top of the original 44.
    {.id = "early",
     .name = "Ruling on blocks before they are played",
     .bad = B,
     .evil = {.early = true}},
    {.id = "garble",
     .name = "Damaged packets",
     .bad = B,
     .evil = {.garble = true},
     .expect = were_nonsense,
     .expectation = "some can't be read"},
    {.id = "crafted",
     .name = "A list made to divide the others",
     .length = 1200,
     .bad = B,
     .evil = {.crafted = true}},
    {.id = "twoproofs",
     .name = "A go-between passes a list on with another proof",
     .length = 1200,
     .bad = B,
     .evil = {.two_proofs = true},
     .link = link_go_between},
    {.id = "stays",
     .name = "A thrown-out cheat keeps talking",
     .length = 1500,
     .skip = {0, 900},
     .bad = B,
     .evil = {.two_moves = true, .ahead = true},
     .each = each_stay,
     .expect = b_is_seated,
     .expectation = "the newcomer is in and voting"},
    {.id = "parting",
     .name = "A cheat signs two stories for when its seat is someone else's",
     .length = 1500,
     .skip = {0, 900},
     .bad = B,
     .evil = {.parting = true},
     .each = each_stay,
     .expect = b_is_seated,
     .expectation = "the newcomer is in and voting"},
    {.id = "vacant",
     .name = "A thrown-out cheat has its seat given to nobody",
     .length = 2100,
     .gap_ms = 600, // with one gone, every vote is needed to throw out the next
     .bad = B,
     .each = each_vacant,
     .expect = b_has_changed,
     .expectation = "the seat has changed hands"},
    {.id = "friend",
     .name = "A cheat proposes its own second key for the empty seat",
     .length = 1080,
     .skip = {200, 700},
     .gap_ms = 700,
     .bad = D,
     .evil = {.friend = true},
     .each = each_fill,
     .expect = only_b_is_seated,
     .expectation = "only the lobby's pick gets the seat"},
    {.id = "neighbours",
     .name = "Two blocks give the same seat away",
     .length = 1080,
     .skip = {200, 700},
     .gap_ms = 700,
     .bad = A,
     .evil = {.refuse_once = true},
     .each = each_fill,
     .expect = d_sees_b_seated,
     .expectation = "the newcomer has the seat"},
    {.id = "farclock",
     .name = "Claiming to be at the end of time",
     .bad = B,
     .evil = {.far = true},
     .expect = clocks_agree,
     .expectation = "the others' clocks stay together"},
    {0},
};

const match_test CASES_LIMITS[] = {
    {.id = "half", .name = "Half the players leave at once", .stops = true, .each = each_half},
    {.id = "gang",
     .name = "Two cheats out of four work together",
     .stops = true,
     .bad = B | C,
     .evil = {.censor = true, .gang = true}},
    {0},
};

const match_test *case_named(const char *id) {
    const match_test *groups[] = {CASES_NETWORK, CASES_PLAYERS, CASES_CHEATS, CASES_LIMITS};
    for (int g = 0; g < 4; ++g)
        for (const match_test *t = groups[g]; t->id != nullptr; ++t)
            if (strcmp(t->id, id) == 0)
                return t;
    return nullptr;
}

int run_cases(const match_test *group, const world_options *options) {
    int failed = 0;
    for (const match_test *t = group; t->id != nullptr; ++t)
        failed += !world_run(t, options, true).ok;
    return failed;
}

// --- Mixes -------------------------------------------------------------------

void mix_case(uint32_t seed, mixed_case *out) {
    static const char *const PARTS[] = {
        "quit",   "back",    "keeperquits", "freeze",   "clock",    "drift",   "glitch",
        "speed",  "illegal", "forge",       "replay",   "twomoves", "censor",  "twoblocks",
        "silent", "liar",    "lieclock",    "liestate", "flood",    "blocked", "cutoff"};
    uint32_t s = seed * 7919 + 13;
    double r[5];
    for (int i = 0; i < 5; ++i) {
        s = (s * 1103515245u + 12345u) & 0x7fffffffu;
        r[i] = s / 2147483647.0;
    }
    *out = (mixed_case){0};
    const uint32_t count = sizeof PARTS / sizeof *PARTS;
    uint32_t part = (uint32_t)(r[4] * count);
    out->part = case_named(PARTS[part < count ? part : count - 1]);
    out->base = (link){.delay_ms = 20 + (double)(uint32_t)(r[0] * 90),
                       .jitter = r[1] * 0.8,
                       .loss = r[2] * 0.06,
                       .twice = r[3] * 0.3};
    out->test = *out->part;
    out->test.gap_ms += 500;
    snprintf(out->id, sizeof out->id, "%u:%s", seed, out->part->id);
    out->test.id = out->id;
}
