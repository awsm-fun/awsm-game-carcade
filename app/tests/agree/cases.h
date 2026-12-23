// cases.h — everything that can go wrong in a match, and has to come out right.

#ifndef TESTS_CASES_H
#define TESTS_CASES_H

#include "agree/world.h"

// Four groups, ended by an entry without an id.
extern const match_test CASES_NETWORK[];
extern const match_test CASES_PLAYERS[];
extern const match_test CASES_CHEATS[];
extern const match_test CASES_LIMITS[]; // beyond what can be survived

const match_test *case_named(const char *id);

// Runs a whole group, and prints what each measured. Returns how many failed.
int run_cases(const match_test *group, const world_options *options);

// Several network troubles at once, and one of the other cases. `out` has to
// live as long as the test runs.
typedef struct mixed_case {
    match_test test;
    const match_test *part;
    link base;
    char id[32];
} mixed_case;
void mix_case(uint32_t seed, mixed_case *out);

#endif
