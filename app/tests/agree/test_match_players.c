// Matches in which players leave, return, join, or have trouble with their browser (cases.c).

#include "agree/cases.h"
#include "runtime/check.h"

int main(void) {
    CHECK(run_cases(CASES_PLAYERS, nullptr) == 0);
    return check_report();
}
