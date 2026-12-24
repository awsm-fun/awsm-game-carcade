// test_bots.c — whole matches between bots, without a screen: do they fight, get
// around, and stay on the pier? Also the tool for balancing:
//
//     app/build/release/test_bots 200      plays 200 matches and prints the averages

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "runtime/check.h"
#include "sim/nav.h"
#include "sim/sim.h"

static constexpr double TICKS = 5.0 * 60.0 * (double)SIM_HZ;

typedef struct tally {
    int matches;
    double wrecks, by[SIM_BY_FALL + 1], alone, damage[SIM_BY_FALL + 1];
    double pickups, launches, with[SIM_WEAPONS], parries, stuck, driven, best;
    double score[SIM_TEMPERS], won[SIM_TEMPERS];
} tally;

static void play(tally *t, uint32_t seed, int skill) {
    sim_setup setup = {.arena = ARENA_BOARDWALK, .seed = seed, .length = 5 * 60 * SIM_HZ};
    memset(setup.bots, skill, sizeof setup.bots);
    sim_start(&setup);
    const sim_match *m = sim_get();
    sim_input none[SIM_CARS] = {0};
    sim_events events;
    while (m->phase != SIM_PHASE_OVER) {
        sim_step(none, &events);
        for (int i = 0; i < events.count; ++i) {
            const sim_event *e = &events.list[i];
            if (e->type == SIM_EVENT_WRECK) {
                t->wrecks += 1.0;
                t->by[(int)e->value] += 1.0;
                t->alone += e->other < 0 ? 1.0 : 0.0;
            }
            t->pickups += e->type == SIM_EVENT_PICKUP;
            if (e->type == SIM_EVENT_LAUNCH) {
                t->launches += 1.0;
                t->with[e->other] += 1.0;
            }
            t->parries += e->type == SIM_EVENT_PARRY && e->value > 0.0f;
        }
        for (int c = 0; c < SIM_CARS; ++c) {
            float speed = b3Length(m->cars[c].velocity);
            t->driven += (double)speed / (double)(SIM_HZ * SIM_CARS);
            t->stuck += m->cars[c].wrecked == 0 && speed < 1.0f ? 1.0 / (double)SIM_CARS : 0.0;
        }
    }
    int leader = sim_leader(m);
    for (int c = 0; c < SIM_CARS; ++c) {
        t->score[m->cars[c].bot.temper] += m->cars[c].score;
    }
    if (leader >= 0) {
        t->won[m->cars[leader].bot.temper] += 1.0;
        t->best += m->cars[leader].score;
    }
    t->matches += 1;
}

static void print(const tally *t, int skill) {
    static const char *const HOW[] = {"gun",    "rocket",    "seeker", "pinball", "gum",  "zapper",
                                      "remote", "skyrocket", "blast",  "ram",     "wall", "fall"};
    double n = t->matches;
    printf("skill %d, %d matches: %.1f wrecks a match (%.1f without a rival's help):", skill,
           t->matches, t->wrecks / n, t->alone / n);
    for (int i = 0; i <= SIM_BY_FALL; ++i) {
        printf(" %s %.1f", HOW[i], t->by[i] / n);
    }
    printf(
        "\n  %.0f pickups, %.0f launches, %.1f parries; %.0f m driven, still %.0f%% of the time\n",
        t->pickups / n, t->launches / n, t->parries / n, t->driven / n,
        100.0 * t->stuck / n / TICKS);
    printf("  points: hunter %.0f, coward %.0f, trickster %.0f, brute %.0f; the winner %.0f\n",
           t->score[0] / n, t->score[1] / n, t->score[2] / n, t->score[3] / n, t->best / n);
}

int main(int argc, char **argv) {
    int matches = argc > 1 ? atoi(argv[1]) : 12; // fewer say little: matches differ a lot

    // One can get everywhere from every start.
    sim_start(&(sim_setup){.arena = ARENA_BOARDWALK, .seed = 1});
    const arena_spec *arena = arena_get_spec(ARENA_BOARDWALK);
    printf("the map has %d points\n", nav_count());
    for (int s = 0; s < arena->start_count; ++s) {
        const float *p = arena->starts[s].position;
        int start = nav_find((b3Vec3){p[0], p[1], p[2]});
        CHECK(start >= 0);
        int reach = nav_reach(start);
        for (int k = 0; k < arena->pickup_count; ++k) {
            const float *q = arena->pickups[k].position;
            int goal = nav_find((b3Vec3){q[0], q[1], q[2]});
            b3Vec3 next;
            if (goal < 0 || !nav_next(nav_position(start), start, goal, &next)) {
                printf("start %d (%d points): no way to pickup %d at %.0f %.0f %.0f\n", s, reach, k,
                       (double)q[0], (double)q[1], (double)q[2]);
                CHECK(false);
            }
        }
        CHECK(reach > nav_count() / 2);
    }

    double alone = 0.0;
    for (int skill = 1; skill <= 3; ++skill) {
        tally t = {0};
        for (int i = 0; i < matches; ++i) {
            play(&t, (uint32_t)(1000 * skill + i + 1), skill);
        }
        print(&t, skill);
        double n = t.matches;
        CHECK(t.wrecks / n > 10.0);
        alone += t.alone / n / 3.0;
        CHECK(t.stuck / n / TICKS < 0.15);
        CHECK(t.pickups / n > 20.0);
        for (int w = 0; w < SIM_WEAPONS; ++w) {
            CHECK(t.with[w] >= 1.0); // they know how to use each of them
        }
    }
    // Over all of them: it differs a lot from match to match.
    printf("%.1f falls a match without a rival's help\n", alone);
    CHECK(alone < 4.0);
    return check_report();
}
