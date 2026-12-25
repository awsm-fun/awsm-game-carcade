// test_lift.c — the Drydock's boss: that it can be beaten by whoever knows how, and what
// it does to whoever doesn't.

#include <stdio.h>

#include "driver.h"
#include "runtime/check.h"
#include "sim/arena.h"
#include "sim/boss.h"
#include "sim/cars.h"
#include "sim/crane.h"
#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/lift.h"
#include "sim/sim.h"
#include "sim/tuning.h"

static constexpr uint32_t LENGTH = 120 * SIM_HZ;

static int news[SIM_BOSS_OPENS + 1], wrecks, beaten_at;
static int longest_held, held, tried;

static sim_match *match(void) {
    return (sim_match *)(uintptr_t)sim_get();
}

static sim_car *car(int i) {
    return &match()->cars[i];
}

static void step(sim_input mine) {
    sim_events events;
    b3Vec3 before = match()->boss.at;
    sim_step((sim_input[SIM_CARS]){mine}, &events);
    CHECK(b3Distance(match()->boss.at, before) < 1.0f); // however quick it is, it never jumps
    held = match()->boss.holds >= 0 ? held + 1 : 0;
    longest_held = held > longest_held ? held : longest_held;
    for (int i = 0; i < events.count; ++i) {
        const sim_event *event = &events.list[i];
        if (event->type == SIM_EVENT_BOSS) {
            news[event->other] += 1;
            if (event->other == SIM_BOSS_FALLS) {
                beaten_at = (int)(match()->tick - COUNTDOWN);
            }
        } else if (event->type == SIM_EVENT_WRECK && event->car == 0) {
            wrecks += 1;
        }
    }
}

static void start(int kind, uint32_t seed, int bots) {
    uint8_t b = (uint8_t)bots;
    sim_start(&(sim_setup){.arena = ARENA_DRYDOCK,
                           .cars = {(uint8_t)kind, CAR_ZEST, CAR_REPO, CAR_COMET},
                           .bots = {0, b, b, b},
                           .seed = seed,
                           .length = LENGTH,
                           .boss = SIM_BOSS_LIFT});
    for (int i = 0; i <= SIM_BOSS_OPENS; ++i) {
        news[i] = 0;
    }
    wrecks = beaten_at = longest_held = held = 0;
    for (uint32_t t = 0; t <= COUNTDOWN; ++t) {
        step((sim_input){0});
    }
}

// Turns to the nearest lamp, and shoots when it is about there.
static sim_input aims(void) {
    const sim_car *me = car(0);
    b3Vec3 nose = car_nose(me);
    float off = 9.0f;
    for (int i = 0; i < BOSS_LIVES; ++i) {
        b3Vec3 to = b3Sub(lift_lamp(&match()->boss, i), me->position);
        float turn = b3Atan2(nose.x * to.z - nose.z * to.x, nose.x * to.x + nose.z * to.z);
        if (((match()->boss.hit >> i) & 1) == 0 && b3AbsFloat(turn) < b3AbsFloat(off)) {
            off = turn;
        }
    }
    off += 0.35f * me->angular.y; // where it will be when it stops
    return (sim_input){.steer = (int8_t)(off > 0.1f    ? 127
                                         : off < -0.1f ? -127
                                                       : 0),
                       .buttons = b3AbsFloat(off) < 0.3f ? SIM_BUTTON_FIRE : 0};
}

// Whoever knows how is gone when its shutters are down. When they are up it stands in the
// open, lets itself be caught, and shoots.
static sim_input knows(int *next) {
    b3Vec3 out;
    if (match()->boss.shut > 0) {
        sim_input input = knows_nothing(next);
        if (lift_comes_by(match(), car(0)->position, &out)) {
            input = (sim_input){.drive = car(0)->speed < -1.0f ? -127 : 127,
                                .buttons = SIM_BUTTON_TURBO};
        }
        return input;
    }
    return match()->boss.holds == 0 ? aims() : drive_to((b3Vec3){14.0f, 0.0f, -4.0f}, true);
}

static constexpr b3Vec3 OPEN = {-48.0f, 0.0f, -4.0f};

// A match in which nobody else is near, and it shows its lamps.
static void alone(int kind) {
    start(kind, 3, 0);
    for (int i = 1; i < SIM_CARS; ++i) {
        car_place(car(i), (b3Vec3){60.0f + 5.0f * (float)i, 0.02f, -52.0f}, arena_yaw(0.0f));
    }
    match()->boss.shut = 0;
}

// Lets it come down on `at` while car `who` stands `beside` that, and says whom it caught.
static int slam_at(b3Vec3 at, int who, float beside, float yaw) {
    sim_boss *boss = &match()->boss;
    boss->at = (b3Vec3){at.x, LIFT_HIGH, at.z};
    boss->to = (b3Vec3){at.x, at.y + 3.0f, at.z};
    boss->state = SIM_BOSS_AIMS;
    boss->ticks = 34;
    boss->holds = -1;
    car_place(car(who), (b3Vec3){at.x + beside, at.y + 0.02f, at.z}, arena_yaw(yaw));
    for (int t = 0; t < 34; ++t) {
        step((sim_input){0});
    }
    return boss->holds;
}

// Until it holds nobody any more, and whoever fell lies somewhere.
static void to_the_end(sim_input does) {
    for (int t = 0; t < 700 && (match()->boss.holds >= 0 || car(0)->grounded < 3) && wrecks == 0;
         ++t) {
        step(does);
    }
}

static void test_what_a_slam_does(void) {
    // On it: caught, carried up, and dropped into the dock. Nobody gets points for it.
    alone(CAR_MARLIN);
    CHECK(slam_at(OPEN, 0, 1.0f, 0.0f) == 0 && news[SIM_BOSS_SLAMS] == 1);
    float highest = 0.0f;
    for (int t = 0; t < 700 && wrecks == 0; ++t) {
        step((sim_input){0});
        highest = b3MaxFloat(highest, car(0)->position.y);
    }
    CHECK(highest > 20.0f && wrecks == 1 && news[SIM_BOSS_DROPS] == 1 && match()->boss.hit == 0);
    CHECK(car(0)->score == -50 && car(1)->score == 0);
    // Beside it: nothing. With a shield: it can't take it.
    alone(CAR_MARLIN);
    CHECK(slam_at(OPEN, 0, 5.5f, 0.0f) == -1 && match()->boss.state == SIM_BOSS_LIES);
    car(0)->shield = 200;
    CHECK(slam_at(OPEN, 0, 1.0f, 0.0f) == -1);
    // Two on it: it takes whoever it is after, even if a bot is nearer.
    alone(CAR_MARLIN);
    match()->cars[1].bot.skill = 1;
    car_place(car(1), b3Add(OPEN, (b3Vec3){0.0f, 0.02f, 0.0f}), arena_yaw(1.6f));
    CHECK(slam_at(OPEN, 0, 2.8f, 0.0f) == 0);
}

// A bot is the wrong one: it is set down on the quay, and none of its shots breaks a lamp.
static void test_a_bot(void) {
    alone(CAR_MARLIN);
    car_place(car(0), (b3Vec3){60.0f, 0.02f, -52.0f}, arena_yaw(0.0f));
    match()->cars[1].bot.skill = 3;
    CHECK(slam_at(OPEN, 1, 0.5f, 0.3f) == 1);
    b3Vec3 way;
    for (int t = 0; t < 400 && match()->boss.holds >= 0; ++t) {
        step((sim_input){0});
        car(1)->rotation = arena_yaw(0.2f); // the lamps are right ahead of it
        CHECK(lift_aim(match(), 1, car_muzzle(car(1)), GUN_RANGE, &way) < 0);
    }
    CHECK(match()->boss.holds < 0 && match()->boss.hit == 0);
    for (int t = 0; t < 240; ++t) {
        step((sim_input){0});
    }
    CHECK(car(1)->deaths == 0 && car(1)->grounded > 2 && car(1)->position.y > -0.5f);
}

// One ride in which it does `does` while it faces the lamps. Returns whether one broke.
static bool ride(int kind, float yaw, sim_input does, int weapon) {
    alone(kind);
    car(0)->special = 1.0f;
    CHECK(slam_at(OPEN, 0, 0.5f, yaw) == 0);
    // Only now, and only this: there are rockets to pick up where it is caught.
    for (int i = 0; i < SIM_WEAPONS; ++i) {
        car(0)->ammo[i] = i == weapon ? 2 : 0;
    }
    car(0)->weapon = (int8_t)weapon;
    for (int t = 0; t < 700 && match()->boss.holds == 0; ++t) {
        sim_input input = aims();
        bool now = input.buttons != 0 && match()->boss.state == SIM_BOSS_CARRIES;
        // Not at once again: a second press sets off a remote, also in the air.
        input.buttons = now && t % 60 < 3 ? does.buttons : 0;
        if (does.buttons == SIM_BUTTON_FIRE && now) {
            input.buttons = SIM_BUTTON_FIRE;
        }
        step(input);
    }
    return match()->boss.hit != 0;
}

// Whatever a car has to shoot with is good for a lamp.
static void test_every_weapon(void) {
    for (int kind = 0; kind < CAR_KINDS; ++kind) {
        CHECK(ride(kind, 2.0f, (sim_input){.buttons = SIM_BUTTON_FIRE}, -1));
        CHECK(car(0)->score == 100 && news[SIM_BOSS_HURT] == 1);
        to_the_end((sim_input){0});
        CHECK(wrecks == 0 && car(0)->position.y > -0.5f); // that is the reward
    }
    // Wherever one looked when it took hold: all of it, but gum, which only sticks to the road.
    for (int weapon = 0; weapon < SIM_WEAPONS; ++weapon) {
        int broke = 0;
        for (int i = 0; i < 24; ++i) {
            broke += ride(i % CAR_KINDS, 0.26f * (float)i,
                          (sim_input){.buttons = SIM_BUTTON_WEAPON}, weapon)
                         ? 1
                         : 0;
        }
        printf("weapon %d breaks a lamp in %d of 24 rides\n", weapon, broke);
        CHECK(weapon == SIM_WEAPON_GUM ? broke == 0 : broke >= 22);
    }
    CHECK(!ride(CAR_MARLIN, 2.0f, (sim_input){.buttons = SIM_BUTTON_WEAPON}, -1));
    CHECK(!ride(CAR_MARLIN, 2.0f, (sim_input){0}, -1));
}

// The special moves on the ropes. Zest's shots find a lamp, Stretch's fireworks may, and what
// grabs or pushes doesn't. Whatever one does up there, the ride ends, and one can drive on.
static void test_every_move(void) {
    for (int kind = 0; kind < CAR_KINDS; ++kind) {
        bool broke = ride(kind, 2.0f, (sim_input){.buttons = SIM_BUTTON_SPECIAL}, -1);
        printf("%s's move %s a lamp\n", car_get_spec(kind)->name, broke ? "breaks" : "leaves");
        CHECK(kind == CAR_STRETCH || broke == (kind == CAR_ZEST));
        CHECK(match()->boss.holds < 0 && !crane_holds(match(), 0));
        for (int t = 0; t < 900 && (sim_is_out(car(0)) || car(0)->wrecked > 0 || t < 400); ++t) {
            step((sim_input){0});
        }
        b3Vec3 before = car(0)->position;
        CHECK(!sim_is_out(car(0)) && car(0)->meal < 0 && car(0)->inside < 0);
        float went = 0.0f;
        for (int t = 0; t < 120; ++t) {
            step((sim_input){.drive = 127});
            went = b3MaxFloat(went, b3Distance(before, car(0)->position));
        }
        CHECK(went > 5.0f);
    }
}

// Someone who wakes up late, sees everything nearly half a second late, and keeps the key down
// until it looks right: up there that has to be good enough.
static void test_a_slow_player(void) {
    static float seen[32];
    int broke = 0;
    for (int from = 0; from < 16; ++from) {
        alone(from % CAR_KINDS);
        CHECK(slam_at(OPEN, 0, 0.5f, 0.4f * (float)from) == 0);
        for (int t = 0; t < 700 && match()->boss.holds == 0; ++t) {
            b3Vec3 nose = car_nose(car(0)), to = b3Sub(lift_cab(&match()->boss), car(0)->position);
            seen[t % 32] = b3Atan2(nose.x * to.z - nose.z * to.x, nose.x * to.x + nose.z * to.z);
            float off = t > 90 ? seen[(t - 27) % 32] : 0.0f;
            step((sim_input){.steer = (int8_t)(off > 0.25f    ? 127
                                               : off < -0.25f ? -127
                                                              : 0),
                             .buttons = t > 90 && b3AbsFloat(off) < 0.5f ? SIM_BUTTON_FIRE : 0});
        }
        broke += match()->boss.hit != 0 ? 1 : 0;
    }
    printf("a slow player breaks a lamp in %d of 16 rides\n", broke);
    CHECK(broke >= 12);
}

// From the ground nobody can hurt it, and with its shutters down nobody at all.
static void test_when_it_is_safe(void) {
    alone(CAR_MARLIN);
    b3Vec3 way;
    for (int t = 0; t < 600; ++t) {
        sim_boss *boss = &match()->boss;
        boss->at = (b3Vec3){-10.0f, LIFT_HIGH, -30.0f};
        boss_turn_to(boss, SIM_BOSS_LOOKS, 0);
        car_place(car(0), (b3Vec3){-6.0f, 0.02f, -4.0f}, arena_yaw(0.0f));
        CHECK(lift_aim(match(), 0, car_muzzle(car(0)), GUN_RANGE, &way) < 0);
        step((sim_input){.buttons = SIM_BUTTON_FIRE});
    }
    CHECK(match()->boss.hit == 0);
    alone(CAR_MARLIN);
    match()->boss.shut = 2;
    CHECK(slam_at(OPEN, 0, 0.5f, 0.3f) == 0);
    for (int t = 0; t < 700 && wrecks == 0; ++t) {
        step(aims());
    }
    CHECK(wrecks == 1 && match()->boss.hit == 0);
}

static void test_what_can_happen_up_there(void) {
    // Wrecked: it falls off, and the lift goes on.
    alone(CAR_MARLIN);
    CHECK(slam_at(OPEN, 0, 0.5f, 0.0f) == 0);
    for (int t = 0; t < 100; ++t) {
        step((sim_input){0});
    }
    fight_wreck(match(), 0, 1, SIM_BY_GUN, nullptr);
    step((sim_input){0});
    CHECK(match()->boss.holds < 0 && !crane_holds(match(), 0));
    CHECK(match()->boss.state == SIM_BOSS_RISES && car(1)->score == 100);
    // In low gravity, the longest car: it doesn't tear itself off, and doesn't swing far.
    alone(CAR_STRETCH);
    match()->jackpot = SIM_JACKPOT_MOON;
    match()->jackpot_left = 1000;
    b3World_SetGravity(match()->world, (b3Vec3){0.0f, -SIM_GRAVITY * MOON_GRAVITY, 0.0f});
    CHECK(slam_at(OPEN, 0, 0.5f, 0.0f) == 0);
    for (int t = 0; t < 200; ++t) {
        step((sim_input){0});
        const sim_boss *boss = &match()->boss;
        CHECK(crane_holds(match(), 0));
        b3Vec3 off = b3Sub(car(0)->position, boss->at);
        CHECK(t < 40 || b3Length((b3Vec3){off.x, 0.0f, off.z}) < 3.5f);
    }
    // A dustcart with somebody in its mouth: that lets go, and only the dustcart is taken.
    alone(CAR_MULCH);
    car(0)->meal = 1;
    car(1)->inside = 0;
    car(0)->special_left = CHEW_TICKS;
    b3Body_Disable(car(1)->body);
    CHECK(slam_at(OPEN, 0, 0.5f, 3.1f) == 0); // it spits away from the dock
    CHECK(car(0)->meal < 0 && car(1)->inside < 0);
    to_the_end((sim_input){0});
    CHECK(car(1)->deaths == 0);
    // When the time is up it lets go, wherever it is.
    alone(CAR_MARLIN);
    CHECK(slam_at(OPEN, 0, 0.5f, 0.0f) == 0);
    match()->clock = 30;
    for (int t = 0; t < 30; ++t) {
        step((sim_input){0});
    }
    CHECK(match()->phase == SIM_PHASE_OVER && match()->boss.holds < 0 && !crane_holds(match(), 0));
}

// The third lamp is the last.
static void test_the_end(void) {
    alone(CAR_MARLIN);
    match()->boss.hit = 3;
    uint32_t left = match()->clock / SIM_HZ;
    CHECK(slam_at(OPEN, 0, 0.5f, 2.0f) == 0);
    for (int t = 0; t < 400 && news[SIM_BOSS_FALLS] == 0; ++t) {
        step(aims());
    }
    CHECK(match()->boss.state == SIM_BOSS_BEATEN && news[SIM_BOSS_FALLS] == 1);
    CHECK(car(0)->score > 1100 && car(0)->score <= 1100 + 10 * (int)left);
    for (uint32_t t = 0; t < BOSS_ENDS; ++t) {
        step((sim_input){0});
    }
    // It sets down who won, on the quay, and then its magnet falls into the dock.
    CHECK(match()->phase == SIM_PHASE_OVER && wrecks == 0 && news[SIM_BOSS_DROPS] == 1);
    CHECK(match()->boss.holds < 0 && match()->boss.at.y < -4.0f);
    CHECK(car(0)->grounded > 2 && car(0)->position.y > -0.5f && car(0)->position.y < 1.0f);
}

// What a car stands on there: the ground, a container, the ship's deck.
static float floor_at(float x, float z) {
    float part;
    b3Vec3 normal;
    bool any = sim_look((b3Vec3){x, LIFT_HIGH, z}, (b3Vec3){0.0f, -40.0f, 0.0f}, &part, &normal);
    return any ? LIFT_HIGH - 40.0f * part : -40.0f;
}

// Wherever it catches somebody, whom it sets down comes to stand on the quay: who broke a
// lamp, at once or later, and a bot it took by mistake.
static bool is_set_down(b3Vec3 at, int who, int lamps, int after) {
    alone(CAR_MARLIN);
    match()->boss.hit = (uint8_t)((1 << lamps) - 1);
    at.y = floor_at(at.x, at.z);
    if (at.y < -4.1f) {
        return true; // the dock itself: nobody drives there
    }
    if (who == 1) {
        car(1)->bot.skill = 2;
        car_place(car(0), (b3Vec3){60.0f, 0.02f, -52.0f}, arena_yaw(0.0f));
    }
    if (slam_at(at, who, 0.5f, 0.3f * (at.x + at.z)) != who) {
        return true; // nobody can be caught there
    }
    int deaths = car(who)->deaths;
    for (int t = 0; t < after && who == 0; ++t) {
        step((sim_input){0});
    }
    if (who == 0) {
        sim_events events = {0};
        lift_hurt(match(), lamps, 100.0f, &events);
    }
    for (int t = 0, loose = 0; t < 900 && loose < 150; ++t) { // before it comes again
        step((sim_input){0});
        loose += match()->boss.holds < 0 ? 1 : 0;
    }
    tried += 1;
    return car(who)->deaths == deaths && car(who)->wrecked == 0 && car(who)->position.y > -0.5f;
}

static void test_it_sets_down_safely(void) {
    static const struct {
        int who, lamps, after;
        const char *says;
    } HOW[] = {{0, 0, 1, "the first lamp, at once"},
               {0, 0, 90, "the first lamp, later"},
               {0, 2, 90, "the last lamp"},
               {1, 0, 0, "a bot"}};
    int bad = 0;
    for (float z = -56.0f; z < -10.0f; z += 9.0f) {
        for (float x = -72.0f; x < 73.0f; x += 16.0f) {
            for (size_t i = 0; i < sizeof HOW / sizeof HOW[0]; ++i) {
                b3Vec3 at = {x, 0.0f, z};
                if (!is_set_down(at, HOW[i].who, HOW[i].lamps, HOW[i].after)) {
                    printf("caught at %.0f %.0f, %s: wrecked\n", x, z, HOW[i].says);
                    bad += 1;
                }
            }
        }
    }
    printf("%d of %d were set down badly\n", bad, tried);
    CHECK(bad == 0 && tried > 200);
}

// Whether a wall is between `from` and lamp 1.
static bool wall_before(b3Vec3 from) {
    float part;
    b3Vec3 normal;
    return sim_look(from, b3Sub(lift_lamp(&match()->boss, 1), from), &part, &normal);
}

// Through a wall nothing reaches a lamp, not even lightning: not from the low road, nor from
// beside the ship's deckhouse. What flies may go around it. `after` ticks on the ropes, it
// shoots once, right at the lamp in the middle, and the others are out.
static bool breaks_from(float x, float z, int weapon, int after, bool *wall) {
    alone(weapon < 0 ? CAR_ZEST : CAR_MARLIN);
    CHECK(slam_at((b3Vec3){x, floor_at(x, z), z}, 0, 0.5f, 0.0f) == 0);
    match()->boss.hit = 5;
    for (int t = 0; t < after; ++t) {
        step((sim_input){0});
    }
    for (int i = 0; i < SIM_WEAPONS; ++i) {
        car(0)->ammo[i] = i == weapon ? 1 : 0;
    }
    car(0)->weapon = (int8_t)weapon;
    car(0)->special = 1.0f;
    b3Vec3 to = b3Sub(lift_lamp(&match()->boss, 1), car(0)->position);
    car_place(car(0), car(0)->position, arena_yaw(b3Atan2(to.x, to.z)));
    *wall = wall_before(car_muzzle(car(0)));
    step((sim_input){.buttons = weapon < 0 ? SIM_BUTTON_SPECIAL : SIM_BUTTON_WEAPON});
    for (int t = 0; t < 90 && match()->boss.hit == 5; ++t) {
        sim_shot last[SIM_SHOTS];
        for (int i = 0; i < SIM_SHOTS; ++i) {
            last[i] = match()->shots[i];
        }
        step((sim_input){0});
        for (int i = 0; i < SIM_SHOTS && match()->boss.hit != 5; ++i) { // the last bit was clear
            CHECK(!last[i].live || match()->shots[i].live || !wall_before(last[i].position));
        }
    }
    return match()->boss.hit != 5;
}

static void test_a_wall_between(void) {
    static const float PLACES[][2] = {
        {-24.0f, 7.0f}, {36.0f, 22.0f}, {0.0f, 7.0f}, {14.0f, -20.0f}};
    static const int KINDS[] = {SIM_WEAPON_ZAPPER, SIM_WEAPON_SEEKER, SIM_WEAPON_PINBALL,
                                SIM_WEAPON_ROCKET, -1};
    int behind[5] = {0}, broke[5] = {0};
    for (size_t p = 0; p < sizeof PLACES / sizeof PLACES[0]; ++p) {
        for (int k = 0; k < 5; ++k) {
            for (int after = 1; after < 60; after += 8) {
                bool wall, hit = breaks_from(PLACES[p][0], PLACES[p][1], KINDS[k], after, &wall);
                CHECK(k > 0 || !wall || !hit); // lightning goes straight
                behind[k] += wall ? 1 : 0;
                broke[k] += hit ? 1 : 0;
            }
        }
    }
    for (int k = 0; k < 5; ++k) {
        printf("weapon %d: %d of 32 behind a wall, %d broke the lamp\n", KINDS[k], behind[k],
               broke[k]);
        CHECK(behind[k] > 3 && broke[k] > 3);
    }
}

// The third lamp with hardly any time left: it counts, and everything still comes to its end.
// Neither the magnet nor the cab ever jumps.
static void test_the_last_moment(void) {
    static const int LEFT[] = {1, 60, 120, 400};
    for (size_t i = 0; i < sizeof LEFT / sizeof LEFT[0]; ++i) {
        alone(CAR_MARLIN);
        match()->boss.hit = 3;
        CHECK(slam_at((b3Vec3){-60.0f, 0.0f, -4.0f}, 0, 0.5f, 2.0f) == 0);
        for (int t = 0; t < 150; ++t) {
            step((sim_input){0});
        }
        match()->clock = (uint32_t)LEFT[i];
        sim_events events = {0};
        lift_hurt(match(), 2, 100.0f, &events);
        CHECK(car(0)->score >= 1100 && match()->boss.state == SIM_BOSS_BEATEN);
        b3Vec3 cab = lift_cab(&match()->boss);
        bool torn = false;
        for (int t = 0; t < 400; ++t) {
            step((sim_input){0});
            b3Vec3 now = lift_cab(&match()->boss);
            CHECK(b3Distance(now, cab) < 1.0f);
            torn |= lift_is_torn(match());
            cab = now;
        }
        CHECK(torn && match()->phase == SIM_PHASE_OVER && match()->boss.at.y < -4.0f);
        CHECK(car(0)->deaths == 0 && car(0)->position.y > -0.5f && car(0)->score >= 1100);
    }
}

// Beaten with time to spare by whoever knows the answer, in any car, among bots. Whoever only
// drives around never does, and nobody hangs there for long.
static void test_whole_matches(void) {
    int beaten = 0, all = 0, wrecked = 0, next = 0, by_nobody = 0;
    float took = 0.0f;
    for (int kind = 0; kind < CAR_KINDS; ++kind) {
        for (uint32_t seed = 1; seed <= 6; ++seed) {
            start(kind, seed, 1 + (int)seed % 3);
            while (match()->phase == SIM_PHASE_PLAY && beaten_at == 0) {
                step(knows(&next));
            }
            all += 1;
            wrecked += wrecks;
            beaten += beaten_at > 0 ? 1 : 0;
            took += (float)beaten_at * SIM_DT;
            CHECK(longest_held <= 465); // the whole way past the lamps, and down to the quay
            CHECK(news[SIM_BOSS_OPENS] > news[SIM_BOSS_HURT] - 1 && news[SIM_BOSS_OPENS] > 0);
        }
        start(kind, 9, 2);
        while (match()->phase == SIM_PHASE_PLAY) {
            step(knows_nothing(&next));
        }
        by_nobody += match()->boss.hit != 0 ? 1 : 0;
    }
    printf("beaten %d times of %d, after %.0f s; %.1f wrecks a match\n", beaten, all,
           took / (float)beaten, (float)wrecked / (float)all);
    CHECK(10 * beaten >= 9 * all);
    CHECK(took / (float)beaten > 50.0f && took / (float)beaten < 90.0f);
    CHECK(by_nobody == 0);
}

int main(void) {
    test_what_a_slam_does();
    test_a_bot();
    test_every_weapon();
    test_every_move();
    test_a_slow_player();
    test_when_it_is_safe();
    test_what_can_happen_up_there();
    test_the_end();
    test_it_sets_down_safely();
    test_a_wall_between();
    test_the_last_moment();
    test_whole_matches();
    return check_report();
}
