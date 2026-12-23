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
    test_real_signatures();
    test_sticks();
    test_end();
    test_catching_up();
    test_cheats_on_poor_lines();
    test_mixes();
    return check_report();
}
