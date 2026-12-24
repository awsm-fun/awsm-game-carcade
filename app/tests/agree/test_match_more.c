// Matches with slow signatures, real ones, an end, and random mixes of trouble.

#include <stdint.h>
#include <string.h>

#include "agree/cases.h"
#include "runtime/check.h"

static void run(const char *id, const world_options *options) {
    CHECK(world_run(case_named(id), options, true).ok);
}

// The page signs in its own time: late, out of order, and once in a while an
// answer never comes.
static void test_signing(void) {
    printf("signatures take 2 to 5 ticks\n");
    const world_options slow = {.sign_ticks = 2, .sign_shuffled = true};
    run("clean", &slow);
    run("fill", &slow);
    run("quit", &slow);
    run("twomoves", &slow);
    printf("and 1 in 50 never comes\n");
    // That is no fun to play, but it goes on.
    const world_options lossy = {.sign_ticks = 1, .sign_shuffled = true, .sign_loss = 0.02};
    CHECK(world_run(case_named("clean"), &lossy, true).safe);
    CHECK(world_run(case_named("back"), &lossy, true).safe);
}

// The page of some players signs nothing for a while. What it was asked for meanwhile is
// signed afterwards, or never, because it slept. The connections are fine, so the match
// has to go on after that, with nothing missing.
static struct {
    uint8_t who; // a bit for each
    uint32_t ticks;
    bool sleeps;
} busy;

static void each_busy(world *w) {
    enum { FROM = 400 };
    if (w->now == 120 && busy.who == 1)
        world_leave(w, 1); // so that every vote is needed
    if (w->now < FROM || w->now >= FROM + busy.ticks)
        return;
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        if ((busy.who >> p & 1) == 0)
            continue;
        if (busy.sleeps)
            w->players[p]->answer_count = 0;
        for (uint32_t i = 0; i < w->players[p]->answer_count; ++i)
            if (w->players[p]->answers[i].due < FROM + busy.ticks)
                w->players[p]->answers[i].due = FROM + busy.ticks;
    }
}

static bool goes_on(const world *w) {
    return w->now - w->last_moved < 60;
}

static void test_busy_pages(void) {
    static const uint32_t SECONDS[] = {2, 3, 10};
    for (int i = 0; i < 12; ++i) {
        busy.who = i / 6 == 0 ? 0xf : 1;
        busy.ticks = 60 * SECONDS[i % 3];
        busy.sleeps = i / 3 % 2 == 1;
        printf("%s: nothing is signed for %u seconds%s\n",
               busy.who == 1 ? "one of three" : "all four", busy.ticks / 60,
               busy.sleeps ? ", or ever after" : "");
        const match_test test = {.id = "busy",
                                 .name = "a busy page",
                                 .length = 1080 + busy.ticks,
                                 .skip = {110, 700 + busy.ticks},
                                 .gap_ms = busy.ticks * 1000 / 60 + 1000,
                                 .each = each_busy,
                                 .expect = goes_on,
                                 .expectation = "the match goes on"};
        const world_options options = {.seed = 1 + (uint32_t)i, .sign_ticks = 1};
        CHECK(world_run(&test, &options, true).ok);
    }
}

// One request that is never answered, while the others are: it is asked for again and
// again, but less and less often.
static struct {
    uint32_t tickets[ANSWERS_MAX], count;
    uint32_t calls; // for the first ticket
} page;

static void page_signs(void *, uint32_t ticket, uint32_t, const uint8_t *, uint32_t) {
    page.calls += ticket == 0;
    if (ticket != 0 && page.count < ANSWERS_MAX)
        page.tickets[page.count++] = ticket;
}

static void page_sends(void *, uint32_t, const uint8_t *, uint32_t) {
}

static bool page_believes(void *, const uint8_t *, const uint8_t *, const uint8_t *, uint32_t) {
    return true;
}

static void test_asking_again(void) {
    printf("one signature never comes\n");
    // On its own nothing is ever settled, so the first request stays needed.
    world *w = world_create(case_named("clean"), &(world_options){.seed = 1});
    agree_setup setup = w->players[0]->a->setup;
    setup.host = (agree_host){nullptr, page_sends, page_signs, page_believes};
    agree *a = agree_create(&setup);
    static const uint8_t SIGNATURE[AGREE_SIGNATURE_BYTES] = {1};
    memset(&page, 0, sizeof page);
    for (uint32_t tick = 0; tick < 600; ++tick) {
        agree_step(a, tick * 1000.0 / 60.0, (agree_input){0});
        const uint32_t count = page.count;
        page.count = 0;
        for (uint32_t i = 0; i < count; ++i)
            agree_signed(a, page.tickets[i], SIGNATURE);
    }
    printf("   asked %u times in 10 seconds\n", page.calls);
    CHECK(page.calls >= 10 && page.calls <= 14);
    agree_destroy(a);
    world_destroy(w);
}

static void test_real_signatures(void) {
    printf("real signatures\n");
    static const char *const IDS[] = {"clean", "forge", "twomoves"};
    for (int i = 0; i < 3; ++i) {
        match_test test = *case_named(IDS[i]);
        test.length = 360; // they are slow
        const world_options real = {.real_signatures = true};
        CHECK(world_run(&test, &real, true).ok);
    }
}

static void test_sticks(void) {
    printf("inputs that change in every tick\n");
    const world_options sticks = {.sticks = true};
    run("clean", &sticks);
    run("phones", &sticks);
}

// At the end everyone has the same result, signed by all.
static void test_end(void) {
    printf("the end\n");
    static const char *const IDS[] = {"clean", "loss", "glitch", "liestate"};
    for (int i = 0; i < 4; ++i) {
        const match_test *test = case_named(IDS[i]);
        const world_options options = {.last_tick = 600};
        world *w = world_create(test, &options);
        while (w->now < 900)
            world_tick(w);
        const uint8_t honest = world_honest(w);
        const agree_status first = agree_get_status(w->players[0]->a);
        for (uint32_t p = 0; p < PLAYERS; ++p) {
            if ((honest >> p & 1) == 0)
                continue;
            const agree_status s = agree_get_status(w->players[p]->a);
            CHECK(s.over);
            CHECK(!s.held);
            CHECK(s.settled_tick == 600 && s.game_tick == 600);
            CHECK(s.result == first.result && s.result != 0);
            CHECK(s.result == arena_hash(&w->players[p]->live));
            CHECK((s.result_signers & honest) == honest);
        }
        CHECK(w->splits == 0);
        world_destroy(w);
    }
}

// After a long absence there is a lot to catch up with. A step never does more
// than its share, and nobody else is held up by it.
static uint32_t most_played;
static void watch_steps(world *w) {
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        const uint32_t played = agree_get_status(w->players[p]->a).played;
        if (w->on[p] && played > most_played)
            most_played = played;
    }
}

static void test_catching_up(void) {
    printf("catching up\n");
    const world_options options = {.also = watch_steps};
    run("fill", &options);
    run("sleep", &options);
    CHECK(most_played > 1);
    CHECK(most_played <= AGREE_STEP_TICKS);
}

// One cheat on a poor line, where a lost packet decides who knows what. That is
// where a match could get stuck for good: some players locked on a list that
// the others will never vote for.
static void test_cheats_on_poor_lines(void) {
    printf("cheats on poor lines\n");
    static const link POOR = {.delay_ms = 70, .jitter = 0.6, .loss = 0.05, .twice = 0.1};
    static const char *const IDS[] = {"liar", "twoblocks", "twomoves", "censor",
                                      "swap", "stays",     "parting",  "twoproofs"};
    for (int i = 0; i < 8; ++i)
        for (uint32_t seed = 15; seed <= 20; ++seed) {
            const world_options options = {.seed = seed, .base = &POOR};
            const verdicts v = world_run(case_named(IDS[i]), &options, false);
            if (!v.safe)
                printf("%s, seed %u:%s\n", IDS[i], seed, v.text);
            CHECK(v.safe);
        }
}

// A cheat first votes for a newcomer like everyone, and then spoils the second vote. All are
// bound to that list, but before it comes up again, the time for the newcomer is over. The
// first votes come with it, and have to be enough, or the match would stand still for good.
static void each_lapse(world *w) {
    if (w->now == 200)
        world_leave(w, 1);
    if (w->now == 420)
        world_join(w, 1, true);
    const uint32_t block = w->players[3]->refused;
    if (block == 0 || w->mark != 0)
        return;
    const voting *v = agree_voting_on(w->players[0]->a, block);
    if (v == nullptr || v->valid_round == 0)
        return;
    w->mark = block;
    for (uint32_t p = 0; p < PLAYERS; ++p)
        w->players[p]->a->invited_at[1] -= AGREE_ACCEPT_TICKS + 1;
}

static bool lapsed_and_went_on(const world *w) {
    const agree *a = w->players[0]->a;
    return w->mark != 0 && a->next > w->mark + 20 && a->seats[1].count == 2;
}

static void test_an_invitation_ends_during_a_vote(void) {
    printf("an invitation ends during a vote\n");
    static const match_test LAPSE = {.id = "lapse",
                                     .name = "an invitation ends during a vote",
                                     .length = 1200,
                                     .skip = {200, 700},
                                     .gap_ms = 700,
                                     .bad = 1 << 3,
                                     .evil = {.refuse_once = true},
                                     .each = each_lapse,
                                     .expect = lapsed_and_went_on,
                                     .expectation = "the match went on"};
    for (uint32_t seed = 1; seed <= 6; ++seed) {
        const world_options options = {.seed = seed};
        const verdicts v = world_run(&LAPSE, &options, false);
        if (!v.ok)
            printf("seed %u:%s\n", seed, v.text);
        CHECK(v.ok);
    }
}

// Several troubles at once can be more than what is comfortable to play, now
// and then. But nothing may ever break.
static void test_mixes(void) {
    printf("random mixes\n");
    int uncomfortable = 0;
    for (uint32_t seed = 1; seed <= 30; ++seed) {
        mixed_case m;
        mix_case(seed, &m);
        const world_options options = {.seed = seed, .base = &m.base};
        const verdicts v = world_run(&m.test, &options, true);
        CHECK(v.safe);
        uncomfortable += !v.ok;
    }
    CHECK(uncomfortable <= 1);
}

int main(void) {
    test_signing();
    test_busy_pages();
    test_asking_again();
    test_real_signatures();
    test_sticks();
    test_end();
    test_catching_up();
    test_cheats_on_poor_lines();
    test_an_invitation_ends_during_a_vote();
    test_mixes();
    return check_report();
}
