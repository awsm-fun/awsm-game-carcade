// The match tests play a tiny game of their own. It has to do what it always
// did, to the last bit: three matches of 30 seconds, compared every second.

#include <stdint.h>
#include <string.h>

#include "agree/arena.h"
#include "golden/step.h"
#include "runtime/check.h"

static uint64_t bits(double x) {
    uint64_t b;
    memcpy(&b, &x, sizeof b);
    return b;
}

static void check_state(const arena *s, const golden_check *expected) {
    for (int i = 0; i < ARENA_CARS; ++i) {
        const arena_car *k = &s->cars[i];
        const golden_car *g = &expected->cars[i];
        CHECK(bits(k->x) == g->x && bits(k->y) == g->y);
        CHECK(bits(k->vx) == g->vx && bits(k->vy) == g->vy);
        CHECK(bits(k->health) == g->health && bits(k->turbo) == g->turbo);
        CHECK(k->angle == g->angle && k->reload == g->reload && k->dead == g->dead);
        CHECK(k->hit == g->hit && k->safe == g->safe && k->by == g->by && k->score == g->score);
    }
    CHECK(s->missile_count == expected->missile_count);
    for (int i = 0; i < s->missile_count; ++i) {
        const arena_missile *m = &s->missiles[i];
        const golden_missile *g = &expected->missiles[i];
        CHECK(bits(m->x) == g->x && bits(m->y) == g->y);
        CHECK(m->angle == g->angle && m->owner == g->owner && m->ticks_left == g->ticks_left);
    }
}

int main(void) {
    static_assert((int)ARENA_MISSILES == (int)GOLDEN_MAX_MISSILES);
    for (int m = 0; m < GOLDEN_MATCHES; ++m) {
        arena s;
        arena_start(&s);
        for (int t = 0; t < GOLDEN_TICKS; ++t) {
            arena_step(&s, &GOLDEN[m].inputs[t * ARENA_CARS], ARENA_FAIR);
            if ((t + 1) % GOLDEN_CHECK_EVERY == 0)
                check_state(&s, &GOLDEN[m].checks[t / GOLDEN_CHECK_EVERY]);
        }
    }
    return check_report();
}
