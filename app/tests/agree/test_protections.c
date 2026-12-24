// Without a protection, the matches that need it have to go wrong. Otherwise
// they don't test it.

#include <stdint.h>
#include <stdio.h>

#include "agree/cases.h"
#include "runtime/check.h"

enum { SEEDS = 40 };

typedef struct needed {
    uint32_t off;
    const char *name;
    // `always` goes wrong every time. `sometimes` takes bad luck, such as the
    // one lost packet that mattered: one of the seeds has to have it.
    const char *always[10];
    const char *sometimes[4];
} needed;

static const needed NEEDED[] = {
    {WITHOUT_SIGN, "checking signatures", {"forge"}, {"history"}},
    {WITHOUT_FAIR, "refusing unfair lists", {"censor", "gang"}, {0}},
    {WITHOUT_VOTE,
     "voting",
     {"cutoff", "switch", "sleep", "history", "censor", "twoblocks", "liar", "gang"},
     {0}},
    {WITHOUT_AGAIN,
     "sending again",
     {"loss", "burst", "halves", "switch", "twoblocks"},
     {"evening", "phones"}},
    {WITHOUT_REPAIR, "repairing", {"glitch", "maths"}, {0}},
    {WITHOUT_PATIENCE, "waiting for a block to be over", {"early"}, {0}},
    {WITHOUT_STEADY, "judging only what can't change", {"neighbours"}, {0}},
    {WITHOUT_INVITE, "asking the lobby who is new", {"stranger", "friend"}, {0}},
    {WITHOUT_BOTH, "counting both votes of a liar", {0}, {"liar"}},
};

static void has_to_fail(const needed *n, const char *id) {
    const world_options options = {.off = n->off};
    const verdicts v = world_run(case_named(id), &options, false);
    printf("%s without %s: %s\n", id, n->name, v.ok ? "STILL FINE" : v.text + 3);
    CHECK(!v.ok);
}

static void has_to_fail_once(const needed *n, const char *id) {
    // On a poor line, where a vote gets lost now and then.
    static const link POOR = {.delay_ms = 70, .jitter = 0.6, .loss = 0.05, .twice = 0.1};
    const match_test *test = case_named(id);
    for (uint32_t seed = 1; seed <= SEEDS; ++seed) {
        world_options options = {.off = n->off, .seed = seed, .base = &POOR};
        const verdicts v = world_run(test, &options, false);
        if (v.ok)
            continue;
        printf("%s without %s, seed %u: %s\n", id, n->name, seed, v.text + 3);
        // And that is because of the protection, not of the seed.
        options.off = 0;
        const verdicts with = world_run(test, &options, false);
        printf("  and with it: %s\n", with.ok ? "fine" : with.text + 3);
        CHECK(with.ok);
        return;
    }
    printf("%s without %s: STILL FINE with %d seeds\n", id, n->name, SEEDS);
    CHECK(false);
}

int main(void) {
    for (uint32_t i = 0; i < sizeof NEEDED / sizeof *NEEDED; ++i) {
        for (const char *const *id = NEEDED[i].always; *id != nullptr; ++id)
            has_to_fail(&NEEDED[i], *id);
        for (const char *const *id = NEEDED[i].sometimes; *id != nullptr; ++id)
            has_to_fail_once(&NEEDED[i], *id);
    }
    return check_report();
}
