// test_tram.c — the tram of Neon Mile: on time, unstoppable, and fair about who
// gets the points.

#include <stdio.h>
#include <string.h>

#include "runtime/check.h"
#include "sim/drive.h"
#include "sim/sim.h"
#include "sim/tram.h"

static sim_input in[SIM_CARS];
static sim_events events;
static int seen[SIM_EVENT_TYPES];
static sim_event last[SIM_EVENT_TYPES];

static sim_match *match(void) {
    return (sim_match *)(uintptr_t)sim_get();
}

static void run(int ticks) {
    for (int t = 0; t < ticks; ++t) {
        sim_step(in, &events);
        for (int i = 0; i < events.count; ++i) {
            seen[events.list[i].type] += 1;
            last[events.list[i].type] = events.list[i];
        }
    }
}

static void begin(uint8_t arena, uint8_t skill) {
    sim_setup setup = {.arena = arena, .seed = 3};
    memset(setup.bots, skill, sizeof setup.bots);
    sim_start(&setup);
    memset(in, 0, sizeof in);
    memset(seen, 0, sizeof seen);
}

static void put(int car, float x, float z, float yaw) {
    car_place(&match()->cars[car], (b3Vec3){x, 0.05f, z}, arena_yaw(yaw));
}

// Runs until this many seconds before the next one comes in.
static void run_until(float before) {
    tram_now now;
    do {
        run(1);
        CHECK(tram_look(sim_get(), &now));
    } while (now.until > before || now.until < 0.0f);
}

static void test_the_timetable(void) {
    const arena_tram *tram = &arena_get_spec(ARENA_NEON_MILE)->tram;
    begin(ARENA_NEON_MILE, 0);
    float way = 0.0f;
    for (int i = 0; i < 4; ++i) {
        // It says so first, from where, and for how long.
        while (seen[SIM_EVENT_TRAM] == i) {
            run(1);
        }
        CHECK(sim_get()->tick == (uint32_t)(tram->every / 2 + i * tram->every));
        const sim_event *said = &last[SIM_EVENT_TRAM];
        CHECK_NEAR(said->value, (float)tram->warn / (float)SIM_HZ, 0.02);
        CHECK(said->normal.x == -way || i == 0); // the other way every time
        way = said->normal.x;
        CHECK(said->where.x == (way > 0.0f ? tram->from : tram->to));
        // Then it is where the timetable says, whatever stands there.
        for (int t = 0; t < tram->every - 1; ++t) {
            run(1);
            tram_now now;
            CHECK(tram_look(sim_get(), &now));
            CHECK(now.there == b3Body_IsEnabled(sim_get()->tram));
            if (now.there) {
                CHECK_NEAR((float)b3Body_GetPosition(sim_get()->tram).x, now.middle, 0.01);
                CHECK(now.way == way);
            }
        }
    }
    begin(ARENA_BOARDWALK, 0);
    run(2000);
    tram_now now;
    CHECK(!tram_look(sim_get(), &now) && seen[SIM_EVENT_TRAM] == 0);
}

static void test_the_rails_are_free(void) {
    const arena_tram *tram = &arena_get_spec(ARENA_NEON_MILE)->tram;
    begin(ARENA_NEON_MILE, 0);
    for (int side = -1; side <= 1; ++side) {
        for (float y = 0.3f; y < 3.7f; y += 0.4f) {
            float fraction;
            b3Vec3 normal;
            b3Vec3 from = {tram->from + 0.1f, y, (float)side * (tram->half[2] + 0.2f)};
            CHECK(!sim_look(from, (b3Vec3){tram->to - tram->from - 0.2f, 0.0f, 0.0f}, &fraction,
                            &normal));
        }
    }
}

static void test_it_wrecks(void) {
    // Whoever pushed the car there gets the points; without anyone it's an own goal.
    for (int by = -1; by <= 1; by += 2) {
        begin(ARENA_NEON_MILE, 0);
        match()->phase = SIM_PHASE_PLAY; // points count
        match()->clock = 100000;
        run_until(1.0f);
        put(0, 0.0f, 0.4f, 0.5f);
        put(2, 5.0f, 4.2f, 0.0f); // right beside it nothing happens
        run_until(0.1f);
        match()->cars[0].last_by = (int8_t)by;
        match()->cars[0].last_tick = sim_get()->tick;
        for (int t = 0; t < 360 && seen[SIM_EVENT_WRECK] == 0; ++t) {
            match()->cars[0].last_tick = sim_get()->tick;
            run(1);
        }
        CHECK(seen[SIM_EVENT_WRECK] == 1);
        CHECK((int)last[SIM_EVENT_WRECK].value == SIM_BY_TRAM);
        CHECK(last[SIM_EVENT_WRECK].car == 0 && last[SIM_EVENT_WRECK].other == by);
        CHECK(sim_get()->cars[1].score == (by == 1 ? 150 : 0));
        run(60);
        CHECK(sim_get()->cars[2].wrecked == 0);
        CHECK(sim_get()->cars[2].health > 0.0f);
    }
}

// A dustcart stands beside the rails with a car in its mouth. That one isn't in the world:
// the tram goes through it, and it is spat out as it was.
static void test_not_the_one_inside(void) {
    begin(ARENA_NEON_MILE, 0);
    match()->cars[0].kind = CAR_MULCH;
    run_until(0.1f);
    tram_now now;
    do { // until it is half a second away
        run(1);
        CHECK(tram_look(sim_get(), &now));
    } while (!now.there || !tram_comes_by(sim_get(), 0.0f, 0.0f, 0.5f));
    memset(seen, 0, sizeof seen);
    put(0, 0.0f, -4.6f, 0.0f);
    put(1, 0.0f, -1.4f, 0.0f);
    put(2, 30.0f, 9.0f, 0.0f);
    put(3, -30.0f, 9.0f, 0.0f);
    match()->cars[0].special = 1.0f;
    in[0].buttons = SIM_BUTTON_SPECIAL;
    run(1);
    in[0].buttons = 0;
    bool passed = false;
    for (int t = 0; t < 60; ++t) {
        run(1);
        tram_look(sim_get(), &now);
        passed |= sim_get()->cars[1].inside == 0 && b3AbsFloat(now.middle) < 12.0f;
    }
    CHECK(seen[SIM_EVENT_SWALLOW] == 1 && passed);
    CHECK(seen[SIM_EVENT_WRECK] == 0 && sim_get()->cars[1].wrecked == 0);
}

// Between the tram and the wall that it leaves through: a car with a shield, one without,
// a wreck and a loose thing. They get out of its way, and none is fired across the town.
static void test_nothing_is_squeezed(void) {
    enum { SHIELD, PLAIN, WRECK, PROP, SORTS };
    const arena_tram *tram = &arena_get_spec(ARENA_NEON_MILE)->tram;
    float fastest[SORTS] = {0}, nearest = 100.0f;
    for (int sort = 0; sort < SORTS; ++sort) {
        for (int kind = 0; kind < CAR_KINDS; ++kind) {
            for (int far = 1; far <= 13; far += 2) {
                for (int side = -1; side <= 1; ++side) {
                    sim_setup setup = {.arena = ARENA_NEON_MILE, .seed = 3};
                    memset(setup.cars, kind, sizeof setup.cars);
                    sim_start(&setup);
                    memset(in, 0, sizeof in);
                    run_until(1.0f);
                    tram_now now;
                    CHECK(tram_look(sim_get(), &now));
                    float exit = now.way > 0.0f ? tram->to : tram->from;
                    b3Vec3 at = {exit - now.way * ((float)far + 0.5f), 0.05f, 0.9f * (float)side};
                    b3BodyId body = match()->cars[0].body;
                    if (sort == PROP) {
                        body = match()->props[0].body;
                        at.y = 0.6f;
                        b3Body_SetTransform(body, b3ToPos(at), b3Quat_identity);
                        b3Body_SetAwake(body, true);
                    } else {
                        // Along the rails, across and in between.
                        put(0, at.x, at.z, 0.5f * (float)(far + side));
                        match()->cars[0].shield = 0;
                        match()->cars[0].wrecked = sort == WRECK ? 10000 : 0;
                    }
                    for (int t = 0; t < 600; ++t) {
                        match()->cars[0].shield = sort == SHIELD ? 60 : 0;
                        run(1);
                        if (sort != WRECK && match()->cars[0].wrecked == 1) {
                            break; // about to come back elsewhere
                        }
                        b3Vec3 now_at = b3ToVec3(b3Body_GetPosition(body));
                        float speed = b3Length(b3Body_GetLinearVelocity(body));
                        fastest[sort] = b3MaxFloat(fastest[sort], speed);
                        // On end against the wall, its middle is a little past the face.
                        CHECK(now_at.x > tram->from - 1.0f && now_at.x < tram->to + 1.0f);
                        CHECK(now_at.y > -1.0f);
                    }
                    // It lies beside the rails then, and not in front of the wall.
                    if (sort == PROP) {
                        float z = b3AbsFloat(b3ToVec3(b3Body_GetPosition(body)).z);
                        nearest = b3MinFloat(nearest, z);
                    }
                }
            }
        }
    }
    printf("before the exit: at most %.0f m/s with a shield, %.0f without, %.0f as a wreck, "
           "%.0f for a crate, which ends %.1f m beside\n",
           (double)fastest[SHIELD], (double)fastest[PLAIN], (double)fastest[WRECK],
           (double)fastest[PROP], (double)nearest);
    CHECK(nearest > tram->half[2]);
    for (int sort = 0; sort < SORTS; ++sort) {
        CHECK(fastest[sort] < 40.0f);
    }
}

static void test_a_shield_only_flies(void) {
    begin(ARENA_NEON_MILE, 0);
    run_until(0.5f);
    put(0, 10.0f, 0.0f, 0.0f);
    float high = 0.0f, far = 0.0f;
    for (int t = 0; t < 420; ++t) {
        match()->cars[0].shield = 60;
        run(1);
        high = b3MaxFloat(high, sim_get()->cars[0].position.y);
        far = b3MaxFloat(far, b3AbsFloat(sim_get()->cars[0].position.z));
    }
    CHECK(seen[SIM_EVENT_WRECK] == 0 && seen[SIM_EVENT_SAVED] > 0);
    CHECK(high > 1.0f && far > 4.0f);
}

// What is shot at its side goes off there. A remote doesn't stay behind in the air.
static void test_shots_meet_it(void) {
    static const int8_t WEAPONS[] = {SIM_WEAPON_ROCKET, SIM_WEAPON_REMOTE};
    for (size_t w = 0; w < sizeof WEAPONS; ++w) {
        begin(ARENA_NEON_MILE, 0);
        run_until(0.1f);
        put(0, 0.0f, 9.0f, 3.14159f); // and nobody else near
        run(40);
        tram_now now;
        while (tram_look(sim_get(), &now) && b3AbsFloat(now.middle) > 5.0f) {
            run(1);
        }
        sim_car *car = &match()->cars[0];
        car->ammo[WEAPONS[w]] = 1;
        car->weapon = WEAPONS[w];
        in[0].buttons = SIM_BUTTON_WEAPON;
        run(1);
        in[0].buttons = 0;
        memset(seen, 0, sizeof seen);
        run(20);
        CHECK(seen[SIM_EVENT_EXPLODE] == 1 && seen[SIM_EVENT_STICK] == 0);
        CHECK(last[SIM_EVENT_EXPLODE].where.z > 1.0f && last[SIM_EVENT_EXPLODE].where.z < 2.0f);
    }
}

// Most of the time.
static void test_bots_get_out_of_the_way(void) {
    for (int skill = 1; skill <= 3; ++skill) {
        int caught = 0, crossings = 0;
        for (int turn = 0; turn < 10; ++turn) {
            begin(ARENA_NEON_MILE, (uint8_t)skill);
            match()->random += (uint32_t)(turn * 977);
            run_until(1.5f);
            for (int c = 0; c < SIM_CARS; ++c) {
                put(c, -45.0f + 25.0f * (float)c, 0.0f, 0.7f * (float)(turn + c));
                match()->cars[c].shield = 0;
            }
            for (int t = 0; t < 600; ++t) {
                run(1);
                for (int i = 0; i < events.count; ++i) {
                    caught += events.list[i].type == SIM_EVENT_WRECK &&
                              (int)events.list[i].value == SIM_BY_TRAM;
                }
            }
            crossings += SIM_CARS;
        }
        printf("skill %d: the tram caught %d of %d bots that stood on its rails\n", skill, caught,
               crossings);
        CHECK(caught * 3 < crossings);
    }
}

int main(void) {
    test_the_timetable();
    test_the_rails_are_free();
    test_it_wrecks();
    test_not_the_one_inside();
    test_a_shield_only_flies();
    test_nothing_is_squeezed();
    test_shots_meet_it();
    test_bots_get_out_of_the_way();
    return check_report();
}
