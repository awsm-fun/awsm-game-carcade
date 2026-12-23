// YOUR GAME: start here
//
// test_float.c — this build's arithmetic is the browser's, to the last bit.
// Every player must compute the same match, and a native test only says
// something about the wasm build if both round alike. Fails without
// -ffp-contract=off (CMakeLists.txt): clang would then fuse a * b + c into one
// operation that rounds once instead of twice, on CPUs that have it.

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "golden/fp.h"
#include "runtime/check.h"

static uint64_t bits(double value) {
    uint64_t out;
    memcpy(&out, &value, sizeof out);
    return out;
}

int main(void) {
    // Mirrored in tools/lab-golden.mjs, fp().
    double x = 0.1;
    double y = 0.7;
    double v = 1.3;
    for (int i = 0; i < 2000; ++i) {
        double d = sqrt(x * x + y * y);
        v = v * 0.97 + x * y * 0.16;
        x = x * 0.99 + v * 0.013 - y * 0.021;
        y = y * 0.98 + d * 0.017 - v * x * 0.011;
    }
    CHECK(bits(x) == GOLDEN_FP[0]);
    CHECK(bits(y) == GOLDEN_FP[1]);
    CHECK(bits(v) == GOLDEN_FP[2]);
    return check_report();
}
