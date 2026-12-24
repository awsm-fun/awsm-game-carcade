// test_bots.c — whole matches between bots, each in another car, without a screen:
// do they fight, get around, and stay on the pier? Also the tool for balancing:
//
//     app/build/release/test_bots 200      plays 200 matches at each skill and prints
//                                          the averages, and how often each car wins
//                                          the matches it is in
//
// The goal is that no car wins more than 35% of them.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "runtime/check.h"
#include "sim/drive.h"
#include "sim/nav.h"
#include "sim/sim.h"

static constexpr double TICKS = 5.0 * 60.0 * (double)SIM_HZ;

typedef struct tally {
    int matches;
    double wrecks, by[SIM_HOWS], alone, damage[SIM_HOWS];
    double pickups, launches, with[SIM_WEAPONS], parries, stuck, driven, best;
    double score[SIM_TEMPERS], won[SIM_TEMPERS];
    struct {
        double played, won, score, wrecks, deaths, falls, still, specials;
    } cars[CAR_KINDS];
} tally;

static void play(tally *t, uint8_t arena, uint32_t seed, int skill) {
    sim_setup setup = {.arena = arena, .seed = seed, .length = 5 * 60 * SIM_HZ};
    memset(setup.bots, skill, sizeof setup.bots);
    // Every car takes every seat, and meets every other. The seed deals out the tempers.
    // A shuffled deck goes round until it comes out even, so that all of them play equally
    // often: with six cars that takes three matches.
    int round = CAR_KINDS;
    while (round % SIM_CARS != 0) {
        round += CAR_KINDS;
    }
    round /= SIM_CARS;
    uint8_t deck[CAR_KINDS];
    uint32_t dice = (uint32_t)(1000 * skill + t->matches / round) * 2654435761u + 77u;
    for (int k = 0; k < CAR_KINDS; ++k) {
        dice ^= dice << 13;
        dice ^= dice >> 17;
        dice ^= dice << 5;
        int at = (int)(dice % (uint32_t)(k + 1));
        deck[k] = deck[at];
        deck[at] = (uint8_t)k;
    }
    for (int c = 0; c < SIM_CARS; ++c) {
        setup.cars[c] = deck[(t->matches % round * SIM_CARS + c) % CAR_KINDS];
        t->cars[setup.cars[c]].played += 1.0;
    }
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
                t->cars[m->cars[e->car].kind].falls += e->other < 0 ? 1.0 : 0.0;
            }
            t->pickups += e->type == SIM_EVENT_PICKUP;
            if (e->type == SIM_EVENT_LAUNCH) {
                t->launches += 1.0;
                t->with[e->other] += 1.0;
            }
            if (e->type == SIM_EVENT_SPECIAL) {
                t->cars[m->cars[e->car].kind].specials += 1.0;
            }
            t->parries += e->type == SIM_EVENT_PARRY && e->value > 0.0f;
        }
        for (int c = 0; c < SIM_CARS; ++c) {
            float speed = b3Length(m->cars[c].velocity);
            t->driven += (double)speed / (double)(SIM_HZ * SIM_CARS);
            bool still = m->cars[c].wrecked == 0 && speed < 1.0f;
            t->stuck += still ? 1.0 / (double)SIM_CARS : 0.0;
            t->cars[m->cars[c].kind].still += still ? 1.0 : 0.0;
        }
    }
    int leader = sim_leader(m);
    for (int c = 0; c < SIM_CARS; ++c) {
        const sim_car *car = &m->cars[c];
        t->score[car->bot.temper] += car->score;
        t->cars[car->kind].score += car->score;
        t->cars[car->kind].wrecks += car->wrecks;
        t->cars[car->kind].deaths += car->deaths;
    }
    if (leader >= 0) {
        t->cars[m->cars[leader].kind].won += 1.0;
        t->won[m->cars[leader].bot.temper] += 1.0;
        t->best += m->cars[leader].score;
    }
    t->matches += 1;
}

static void print_cars(const tally *t) {
    for (int k = 0; k < CAR_KINDS; ++k) {
        double n = t->cars[k].played > 0.0 ? t->cars[k].played : 1.0;
        printf(
            "  %-10s wins %4.1f%%: %4.0f points, %.1f wrecks, is wrecked %.1f times (%.1f alone), "
            "still %.0f%%, %.1f specials\n",
            car_get_spec(k)->name, 100.0 * t->cars[k].won / n, t->cars[k].score / n,
            t->cars[k].wrecks / n, t->cars[k].deaths / n, t->cars[k].falls / n,
            100.0 * t->cars[k].still / n / TICKS, t->cars[k].specials / n);
    }
}

static void print(const tally *t, int skill) {
    static const char *const HOW[] = {
        "gun",   "rocket", "seeker", "pinball", "gum",  "zapper",   "remote", "skyrocket",
        "blast", "ram",    "wall",   "fall",    "pip",  "hook",     "ball",   "fire",
        "wheel", "tram",   "wave",   "pool",    "roof", "compactor",
        "bolt"};
    static_assert(sizeof HOW / sizeof HOW[0] == SIM_HOWS);
    double n = t->matches;
    printf("skill %d, %d matches: %.1f wrecks a match (%.1f without a rival's help):", skill,
           t->matches, t->wrecks / n, t->alone / n);
    for (int i = 0; i < SIM_HOWS; ++i) {
        printf(" %s %.1f", HOW[i], t->by[i] / n);
    }
    printf(
        "\n  %.0f pickups, %.0f launches, %.1f parries; %.0f m driven, still %.0f%% of the time\n",
        t->pickups / n, t->launches / n, t->parries / n, t->driven / n,
        100.0 * t->stuck / n / TICKS);
    printf("  points: hunter %.0f, coward %.0f, trickster %.0f, brute %.0f; the winner %.0f\n",
           t->score[0] / n, t->score[1] / n, t->score[2] / n, t->score[3] / n, t->best / n);
    print_cars(t);
}

// One can get everywhere from every start.
static void test_the_map(uint8_t which) {
    sim_start(&(sim_setup){.arena = which, .seed = 1});
    const arena_spec *arena = arena_get_spec(which);
    printf("%s: the map has %d points\n", arena->name, nav_count());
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
}

// They take the jumps that the arena knows when what they want is behind one, and most of
// them get across.
static void test_they_jump(uint8_t which) {
    const arena_spec *arena = arena_get_spec(which);
    for (int i = 0; i < arena->leap_count; ++i) {
        const arena_leap *leap = &arena->leaps[i];
        b3Vec3 edge = {leap->edge[0], 0.0f, leap->edge[2]};
        b3Vec3 there = {leap->there[0], leap->there[1], leap->there[2]};
        b3Vec3 way = b3Normalize((b3Vec3){there.x - edge.x, 0.0f, there.z - edge.z});
        int jumped = 0, across = 0;
        for (uint8_t kind = 0; kind < CAR_KINDS; ++kind) {
            sim_start(&(sim_setup){.arena = which, .seed = 5, .cars = {kind}, .bots = {3}});
            sim_match *m = (sim_match *)(uintptr_t)sim_get();
            for (int p = 0; p < m->pickup_count; ++p) {
                m->pickups[p].wait = UINT16_MAX; // nothing to do but to go for the rival
            }
            b3Vec3 start = b3MulSub(edge, leap->run - 6.0f, way);
            start.y = 0.05f;
            car_place(&m->cars[0], start, arena_yaw(b3Atan2(way.x, way.z)));
            for (int c = 1; c < SIM_CARS; ++c) {
                b3Vec3 at = b3MulAdd(there, 3.0f * (float)c, way);
                car_place(&m->cars[c], at, arena_yaw(0.0f));
            }
            bool jumps = false, lands = false;
            sim_input none[SIM_CARS] = {0};
            sim_events events;
            for (int t = 0; t < 8 * SIM_HZ && !lands && m->cars[0].wrecked == 0; ++t) {
                sim_step(none, &events);
                const sim_car *car = &m->cars[0];
                float past = b3Dot(b3Sub(car->position, edge), way);
                jumps |= car->bot.leap == i + 1 && car->grounded == 0 && past > 0.0f;
                lands = jumps && car->grounded >= 2;
            }
            jumped += jumps;
            across += lands;
        }
        printf("%s, jump %d: %d of %d cars take it, %d get across\n", arena->name, i, jumped,
               CAR_KINDS, across);
        CHECK(jumped >= CAR_KINDS - 1 && across >= jumped - 1);
    }
}

static void test_matches(uint8_t arena, int matches) {
    double alone = 0.0;
    tally all = {0};
    for (int skill = 1; skill <= 3; ++skill) {
        tally t = {0};
        for (int i = 0; i < matches; ++i) {
            play(&t, arena, (uint32_t)(1000 * skill + i + 1), skill);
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
        all.matches += t.matches;
        for (int k = 0; k < CAR_KINDS; ++k) {
            // And what their own car can do.
            CHECK(t.cars[k].specials >= t.cars[k].played);
            all.cars[k].specials += t.cars[k].specials;
            all.cars[k].played += t.cars[k].played;
            all.cars[k].won += t.cars[k].won;
            all.cars[k].score += t.cars[k].score;
            all.cars[k].wrecks += t.cars[k].wrecks;
            all.cars[k].deaths += t.cars[k].deaths;
            all.cars[k].falls += t.cars[k].falls;
            all.cars[k].still += t.cars[k].still;
        }
    }
    printf("all %d matches:\n", all.matches);
    print_cars(&all);
    // Over all of them: it differs a lot from match to match.
    printf("%.1f falls a match without a rival's help\n", alone);
    CHECK(alone < 4.0);
    // The same seeds give the same matches, so this changes only when the game does. So few
    // can't tell 30% from 35%, but they show a car that is unbeatable, or hopeless: points
    // tell that sooner than wins, now that each car is only in some of the matches. A car that
    // wins 31% in the long run wins 10 of 18 once in 40 times, but hardly ever 20 of 36.
    double points = 0.0;
    for (int k = 0; k < CAR_KINDS; ++k) {
        points += all.cars[k].score / (double)(all.matches * SIM_CARS);
    }
    for (int k = 0; k < CAR_KINDS; ++k) {
        CHECK(all.cars[k].won < 0.55 * all.cars[k].played);
        CHECK(all.cars[k].score > 0.6 * points * all.cars[k].played);
    }
}

// Whatever holds it, on its wheels or in the air: it tries both ways, and so it is
// fetched back.
static void test_held_bots_come_back(void) {
    for (int high = 0; high <= 3; high += 3) {
        for (int skill = 1; skill <= 3; ++skill) {
            sim_setup setup = {.arena = ARENA_BOARDWALK, .seed = 5};
            memset(setup.bots, skill, sizeof setup.bots);
            sim_start(&setup);
            sim_match *m = (sim_match *)(uintptr_t)sim_get();
            sim_input none[SIM_CARS] = {0};
            sim_events events;
            // All of them, or a rival that comes near makes it back up.
            b3Vec3 at[SIM_CARS];
            b3Quat turn[SIM_CARS];
            for (int c = 0; c < SIM_CARS; ++c) {
                at[c] = b3Add(m->cars[c].position, (b3Vec3){0.0f, (float)high, 0.0f});
                turn[c] = m->cars[c].rotation;
            }
            int ticks = 0;
            do {
                for (int c = 0; c < SIM_CARS; ++c) {
                    b3Body_SetTransform(m->cars[c].body, b3ToPos(at[c]), turn[c]);
                    b3Body_SetLinearVelocity(m->cars[c].body, b3Vec3_zero);
                    b3Body_SetAngularVelocity(m->cars[c].body, b3Vec3_zero);
                    m->cars[c].shield = 60; // nor does anybody end its wait
                }
                sim_step(none, &events);
                ticks += 1;
            } while (b3Distance(m->cars[0].position, at[0]) < 2.0f && ticks < 1800);
            CHECK(ticks < 1800 && m->cars[0].deaths == 0);
        }
    }
}

int main(int argc, char **argv) {
    static const uint8_t PLAYED[] = {ARENA_BOARDWALK, ARENA_NEON_MILE, ARENA_DRYDOCK,
                                     ARENA_GLADEPORT};
    test_held_bots_come_back();
    constexpr int MATCHES = 24; // at each skill. Fewer say little: matches differ a lot
    int matches = argc > 1 ? atoi(argv[1]) : MATCHES;
    for (size_t i = 0; i < sizeof PLAYED; ++i) {
        test_the_map(PLAYED[i]);
        test_they_jump(PLAYED[i]);
        test_matches(PLAYED[i], matches);
    }
    return check_report();
}
