// Matches with a cheat in them, and what is too much to survive (cases.c).

#include "agree/cases.h"
#include "runtime/check.h"

int main(void) {
    CHECK(run_cases(CASES_CHEATS, nullptr) == 0);
    CHECK(run_cases(CASES_LIMITS, nullptr) == 0);
    return check_report();
}
