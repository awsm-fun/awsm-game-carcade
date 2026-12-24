// Matches over lines that are full. After something has gone wrong for a moment, the match
// has to find its pace again: if it sends the more the worse it gets, it never does.

#include <stdio.h>

#include "agree/cases.h"
#include "runtime/check.h"

enum { FROM = 600 };

static struct {
    double rate; // bytes a tick on every line. A match needs about 250
    uint32_t ticks;
    uint8_t frozen; // a bit for each player; nobody: it is the lines that are slow
} trouble;

static bool is_trouble(const world *w) {
    return w->now >= FROM && w->now < FROM + trouble.ticks;
}

static void link_full([[maybe_unused]] const world *w, link *l, uint32_t, uint32_t) {
    l->rate = is_trouble(w) && trouble.frozen == 0 ? 40.0 : trouble.rate;
}

static void each_freeze(world *w) {
    for (uint32_t p = 0; p < PLAYERS; ++p)
        if (w->now == FROM && (trouble.frozen >> p & 1) != 0)
            w->frozen_until[p] = FROM + trouble.ticks;
}

static uint32_t highest_round(const world *w) {
    uint32_t round = 0;
    const agree *a = w->players[0]->a;
    for (uint32_t block = 0; block < a->next; ++block)
        if (a->log[block].is.round > round)
            round = a->log[block].is.round;
    return round;
}

static void test_a_moment_of_trouble(void) {
    static const struct {
        const char *name;
        uint32_t ticks;
        uint8_t frozen;
    } TROUBLES[] = {{"slow lines", 60, 0},
                    {"all freeze", 40, 0xf},
                    {"all freeze", 90, 0xf},
                    {"one freezes", 90, 1}};
    static const double RATES[] = {400, 700};
    printf("a moment of trouble on lines with little room\n");
    for (int i = 0; i < 8; ++i) {
        trouble.rate = RATES[i % 2];
        trouble.ticks = TROUBLES[i / 2].ticks;
        trouble.frozen = TROUBLES[i / 2].frozen;
        static const match_test TEST = {
            .id = "trouble", .name = "", .length = 3000, .link = link_full, .each = each_freeze};
        world *w = world_create(&TEST, &(world_options){.seed = 1 + (uint32_t)i, .sign_ticks = 1});
        const uint32_t end = FROM + trouble.ticks + 900;
        uint32_t settled = 0;
        while (w->now < end) {
            world_tick(w);
            if (w->now == end - 300)
                settled = w->players[0]->a->next;
        }
        // It had ten seconds to find its pace, and that is 50 blocks in the last five.
        settled = w->players[0]->a->next - settled;
        printf("   %-11s %2u ticks, %3.0f bytes a tick: %2u blocks in 5 s, up to round %u\n",
               TROUBLES[i / 2].name, trouble.ticks, trouble.rate, settled, highest_round(w));
        CHECK(settled >= 47);
        CHECK(highest_round(w) <= 3);
        world_destroy(w);
    }
}

// Everything comes late for five seconds. That is no reason to send ever more.
static void link_late(const world *w, link *l, uint32_t, uint32_t) {
    if (w->now >= FROM && w->now < FROM + 300)
        l->delay_ms = 600;
}

static void test_no_flood(void) {
    static const match_test TEST = {.id = "late", .name = "", .length = 3000, .link = link_late};
    world *w = world_create(&TEST, &(world_options){.sign_ticks = 1});
    uint64_t calm = 0;
    uint64_t most = 0;
    uint64_t before = 0;
    while (w->now < FROM + 360) {
        world_tick(w);
        if (w->now % 60 != 0)
            continue;
        const uint64_t sent = w->sent[0] - before;
        before = w->sent[0];
        if (w->now == FROM)
            calm = sent;
        if (w->now > FROM && sent > most)
            most = sent;
    }
    printf("all is 600 ms late: at most %.1f times as much is sent\n", (double)most / (double)calm);
    CHECK((double)most < 4.5 * (double)calm);
    world_destroy(w);
}

// With three left, every single vote is needed. One that got lost has to be there soon.
static void link_lossy([[maybe_unused]] const world *w, link *l, uint32_t, uint32_t) {
    l->delay_ms = 150;
    l->jitter = 0.0;
    l->loss = 0.1;
}

static void each_quit(world *w) {
    if (w->now == 120)
        world_leave(w, 1);
}

static void test_three_on_poor_lines(void) {
    static const match_test TEST = {
        .id = "three", .name = "", .length = 3000, .link = link_lossy, .each = each_quit};
    uint32_t longest = 0;
    uint32_t held = 0;
    for (uint32_t seed = 1; seed <= 6; ++seed) {
        world *w = world_create(&TEST, &(world_options){.seed = seed});
        while (w->now < 1500) {
            world_tick(w);
            if (w->now <= 500)
                continue;
            held += agree_get_status(w->players[0]->a).held;
            if (w->now - w->last_moved > longest)
                longest = w->now - w->last_moved;
        }
        world_destroy(w);
    }
    printf("three on poor lines: %u ms without a settled block, held for %u ticks\n",
           longest * 1000 / 60, held);
    CHECK(longest * 1000 / 60 < 1600);
    CHECK(held == 0);
}

// Cheats are caught there too, though the proof may get lost at first.
static void test_cases_on_full_lines(void) {
    printf("other matches on lines with little room\n");
    static const char *const IDS[] = {"halves", "liar", "twoblocks", "back"};
    static const link BASE = {.delay_ms = 60, .jitter = 0.3, .rate = 700};
    for (int i = 0; i < 4; ++i)
        CHECK(world_run(case_named(IDS[i]), &(world_options){.base = &BASE}, true).ok);
}

int main(void) {
    test_a_moment_of_trouble();
    test_no_flood();
    test_three_on_poor_lines();
    test_cases_on_full_lines();
    return check_report();
}
