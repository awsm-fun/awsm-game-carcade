// sim.h — the match: everything that decides what happens, and nothing else.
//
// One function, sim_step(), takes the players' inputs for one tick and moves
// the match on by a 60th of a second. It gives exactly the same result in every
// browser, and the match can be saved, restored and played again from there
// (rollback). That is what makes a game without a server possible. So, in this
// folder:
//
//   * + - * / , square root and Box3D's own maths (b3ComputeCosSin and
//     friends) only. No sinf() from a C library: they differ.
//   * No clock, no input but sim_input, and no random numbers but sim_random().
//   * Nothing about cameras, effects, sound, the HUD or settings. Those look at
//     sim_get() and at the events, and never change them. This folder is a
//     library of its own that links only Box3D, so it can't reach them.
//
// Units are metres, kilograms, seconds and radians. +Y is up. A car faces its
// own +Z, and its left is +X.
//
// There is one match at a time (see block.h). It is started with sim_start().

#ifndef SIM_H
#define SIM_H

#include <box3d/box3d.h>
#include <stddef.h>
#include <stdint.h>

#include "sim/arena.h"
#include "sim/cars.h"

enum {
    SIM_HZ = 60,
    SIM_CARS = 4,
    SIM_WHEELS = 4,  // front left, front right, rear left, rear right
    SIM_PROPS = 96,  // loose things, at most
    SIM_SHOTS = 48,  // in the air, or lying around, at once
    SIM_CARRIED = 3, // kinds of weapon in a car
    SIM_PICKUPS = 24,
    SIM_FLAMES = 32, // patches of burning road
    SIM_HELD = 10,   // things that hang from the crane at once
    SIM_EVENTS = 64, // in one tick, at most; more are dropped, the same in every browser
};

// What a shape is, for rays and collisions. Each car has a bit of its own, so
// that its wheels don't stand on itself.
static constexpr uint64_t SIM_CATEGORY_WORLD = 1u << 0;
static constexpr uint64_t SIM_CATEGORY_PROP = 1u << 1;
static constexpr uint64_t SIM_CATEGORY_GHOST = 1u << 2; // nothing stands on it
static constexpr uint64_t SIM_CATEGORY_TRAM = 1u << 3;
static constexpr uint64_t SIM_CATEGORY_CAR = 1u << 4; // << the car's index

// What a body is: its user data. 0 is the arena.
enum {
    SIM_TAG_CAR = 1,
    SIM_TAG_BALL = 10, // a wrecking ball: + its car's index
    SIM_TAG_TRAM = 50,
    SIM_TAG_PROP = 100,
};

// ── Input ──────────────────────────────────────────────────────────────────

// What one player does in one tick: whole numbers, so that everyone reads the
// same thing. This is all that is ever sent of a player.
typedef struct sim_input {
    int8_t steer; // -127 left .. 127 right
    int8_t drive; // -127 brake, then reverse .. 127 full throttle
    uint16_t buttons;
} sim_input;

static_assert(sizeof(sim_input) == 4, "sent as it is");

enum {
    SIM_BUTTON_HANDBRAKE = 1u << 0,
    SIM_BUTTON_TURBO = 1u << 1,
    SIM_BUTTON_HOP = 1u << 2,
    SIM_BUTTON_FIRE = 1u << 3,   // the machine gun, held
    SIM_BUTTON_WEAPON = 1u << 4, // the chosen pickup
    SIM_BUTTON_SPECIAL = 1u << 5,
    SIM_BUTTON_PARRY = 1u << 6,
    SIM_BUTTON_NEXT = 1u << 7, // choose another weapon
    SIM_BUTTON_PREVIOUS = 1u << 8,
    SIM_BUTTON_FIRST = 1u << 9, // choose one directly: << 0, 1, 2 of those it carries
    SIM_BUTTON_HORN = 1u << 12, // does nothing but make a noise
};

// ── Weapons and pickups ────────────────────────────────────────────────────

typedef enum sim_weapon {
    SIM_WEAPON_ROCKET,    // straight, fast, hurts most
    SIM_WEAPON_SEEKER,    // follows, for less
    SIM_WEAPON_PINBALL,   // bounces off walls, and gains with each bounce
    SIM_WEAPON_GUM,       // a patch behind the car: wheels stick, then snap free
    SIM_WEAPON_ZAPPER,    // lightning, from one car to the next
    SIM_WEAPON_REMOTE,    // sticks to what it hits, and goes off at the next press
    SIM_WEAPON_SKYROCKET, // a volley over the walls
    SIM_WEAPONS,
} sim_weapon;

// What flies: a weapon (the same numbers), or part of a special move.
enum {
    SIM_SHOT_PIP = SIM_WEAPONS,
    SIM_SHOT_HOOK,
    SIM_SHOT_STAR, // a firework out of a sunroof
    SIM_SHOT_KINDS,
};

// What lies on the ground: a weapon (the same numbers), or one of these.
enum {
    SIM_PICKUP_REPAIR = SIM_WEAPONS,
    SIM_PICKUP_TURBO,
    SIM_PICKUP_SHIELD,
    SIM_PICKUP_JACKPOT,
    SIM_PICKUP_KINDS,
};

// What the slot machine's reels can say. It happens to everyone.
typedef enum sim_jackpot {
    SIM_JACKPOT_NONE,
    SIM_JACKPOT_MOON,    // hardly any gravity
    SIM_JACKPOT_SWAP,    // everyone's weapons go to somebody else
    SIM_JACKPOT_TURBO,   // the meter stays full
    SIM_JACKPOT_ARSENAL, // three weapons for everyone
    SIM_JACKPOT_TILT,    // up they go
    SIM_JACKPOTS,
} sim_jackpot;

// How a car was hurt or wrecked.
typedef enum sim_how {
    SIM_BY_GUN,
    SIM_BY_ROCKET, // in the order of sim_weapon
    SIM_BY_SEEKER,
    SIM_BY_PINBALL,
    SIM_BY_GUM,
    SIM_BY_ZAPPER,
    SIM_BY_REMOTE,
    SIM_BY_SKYROCKET,
    SIM_BY_BLAST, // another car's wreck
    SIM_BY_RAM,
    SIM_BY_WALL, // thrown into the arena
    SIM_BY_FALL,
    SIM_BY_PIP,
    SIM_BY_HOOK,
    SIM_BY_BALL,
    SIM_BY_FIRE,
    SIM_BY_WHEEL, // the Ferris wheel
    SIM_BY_TRAM,
    SIM_BY_WAVE,
    SIM_BY_POOL,
    SIM_BY_ROOF,
    SIM_BY_COMPACTOR,
    SIM_BY_BOLT, // lightning
    SIM_HOWS,
} sim_how;

// ── Events ─────────────────────────────────────────────────────────────────

// Something that happened in a tick, for the drawing and the sound. A tick that
// is played again after a rewind reports its events again, with the same tick
// and index: whoever listens acts on each only once.
typedef enum sim_event_type {
    SIM_EVENT_HIT,    // a car hit something: value = closing speed, other = car, prop or -1
    SIM_EVENT_HOP,    // a car hopped
    SIM_EVENT_LAND,   // a car's wheels are down again: value = speed downwards
    SIM_EVENT_RIGHT,  // a car rolls itself back onto its wheels
    SIM_EVENT_PLACED, // a car is somewhere else at once: don't glide there
    SIM_EVENT_PROP,   // a loose thing was knocked: other = its index, value = speed

    SIM_EVENT_SHOT,    // the gun: from `where` along `normal`, value = how far, other = car or -1
    SIM_EVENT_JAM,     // the gun overheated
    SIM_EVENT_LAUNCH,  // other = sim_weapon
    SIM_EVENT_BOUNCE,  // a pinball, off a wall: value = how often so far
    SIM_EVENT_EXPLODE, // value = how wide, other = sim_how, car = whose
    SIM_EVENT_HURT,    // value = damage, other = by whom or -1
    SIM_EVENT_SAVED,   // a shield or a parry took it: other = by whom or -1
    SIM_EVENT_PARRY,   // the bumper flashes; value = 1 when it threw something back
    SIM_EVENT_WRECK,   // other = by whom or -1, value = sim_how
    SIM_EVENT_POINTS,  // value = how many, other = for a wreck: the multiplier;
                       // 0: for helping; -1: from a boss
    SIM_EVENT_PICKUP,  // other = SIM_PICKUP_*
    SIM_EVENT_PHASE,   // value = the new sim_phase
    SIM_EVENT_ZAP,     // from `where` along `normal`, value = how far, other = car or -1
    SIM_EVENT_STICK,   // value = the sim_weapon that sticks now, other = to which car or -1
    SIM_EVENT_SNAP,    // a car comes loose from the gum
    SIM_EVENT_SPECIAL, // other = CAR_SPECIAL_*
    SIM_EVENT_HOOK,    // the harpoon holds a car (other), or hit something else (-1)
    SIM_EVENT_LOOSE,   // the rope is off, or the ball's chain
    SIM_EVENT_REELS,   // someone pulled the lever: other = sim_jackpot, value = s until it counts
    SIM_EVENT_JACKPOT, // and now it does: value = s it lasts
    SIM_EVENT_BALL,    // a wrecking ball hit something: other = car or -1, value = speed
    SIM_EVENT_WHEEL,   // the Ferris wheel: other = sim_wheel_news, car = who shot it loose or -1
    SIM_EVENT_TRAM,    // it is announced: value = seconds until it comes in at `where`
    SIM_EVENT_THROWN,  // a wave or a whirlpool threw a car: other = whose, value = how hard, 0 .. 1
    SIM_EVENT_BURST,   // the whirlpool of a car burst
    SIM_EVENT_BOSS,    // other = sim_boss_news, car = whom it is about or -1
    SIM_EVENT_SWALLOW, // a dustcart swallowed a car (other)
    SIM_EVENT_CHEW,    // and bites on it; other = -1: it caught nobody, and shuts on air
    SIM_EVENT_SPIT,    // and out it goes, along the normal
    SIM_EVENT_CLOSE,   // a near miss, and turbo for it: other = who came by, value = m between them
    SIM_EVENT_CRANE,   // its mark lights up: value = seconds until it grabs at `where`
    SIM_EVENT_GRAB,    // it has a car now, or (car = -1) came down on none
    SIM_EVENT_DROP,    // a car falls off it
    SIM_EVENT_STORM,   // it is announced: value = seconds until it blows, normal = where to
    SIM_EVENT_CHARGE,  // it is on this car now, the highest: value = seconds until it strikes
    SIM_EVENT_BOLT,    // lightning strikes a car, or (car = -1) the tower
    SIM_EVENT_TYPES,
} sim_event_type;

typedef struct sim_event {
    uint32_t tick;
    uint8_t type;  // sim_event_type
    int8_t car;    // whose, or -1
    int16_t other; // by type
    float value;
    b3Vec3 where;
    b3Vec3 normal;
} sim_event;

typedef struct sim_events {
    int count;
    sim_event list[SIM_EVENTS];
} sim_events;

// What there is to say about the Ferris wheel, and what `value` is then.
typedef enum sim_wheel_news {
    SIM_WHEEL_HURT,   // its hub was hit: how much is left, 0 .. 1
    SIM_WHEEL_BREAKS, // it gives way: seconds until it falls
    SIM_WHEEL_LANDS,  // speed
    SIM_WHEEL_CRASHES,
    SIM_WHEEL_SPLASHES,
} sim_wheel_news;

// ── State ──────────────────────────────────────────────────────────────────

typedef struct sim_wheel {
    b3JointId joint; // to what it stands on, or null in the air
    b3BodyId on;
    b3Vec3 contact; // where it touches, world
    b3Vec3 normal;
    float length;    // the suspension now: 0 pushed in .. the spec's travel
    float grip;      // sideways friction the joint was made with
    float slip;      // sideways speed of the tyre over the ground, m/s
    float spin;      // how fast it turns, rad/s (for drawing and sound)
    float turned;    // the front ones: how far, radians, + is left
    uint8_t surface; // ARENA_SURFACE_*
} sim_wheel;

// What a bot has on its mind. See bots.c.
typedef struct sim_bot {
    uint8_t skill;  // 0: a person drives; 1 easy .. 3 hard
    uint8_t temper; // SIM_TEMPER_*
    int8_t rival;   // whom it is after, or -1
    int8_t pickup;  // or what it is getting, or -1
    uint16_t think; // ticks until it thinks again
    uint16_t stuck; // how long it has not moved
    int16_t back;   // ticks left of reversing; below 0: of going forwards again
    uint16_t fire;  // ticks left of holding the gun's button
    uint16_t wait;  // before the next weapon
    int16_t node;   // where it is on the map, or -1
    uint8_t leaves; // which way it goes off the crane's mark, or 0
    bool direct;    // it drives straight at what it wants
    uint8_t leap;   // the jump it is about to take, + 1, or 0
    float wander;   // how far off it steers, now
    b3Vec3 aim;     // where it drives to
} sim_bot;

enum {
    SIM_TEMPER_HUNTER,
    SIM_TEMPER_COWARD,
    SIM_TEMPER_TRICKSTER,
    SIM_TEMPER_BRUTE,
    SIM_TEMPERS,
};

typedef struct sim_car {
    uint8_t kind; // CAR_*
    b3BodyId body;
    sim_wheel wheels[SIM_WHEELS];
    int grounded; // wheels down

    float steer; // where the front wheels are, -1 left .. 1 right
    float drive; // the throttle after smoothing, -1 .. 1
    float turbo; // 0 .. 1
    bool boosting;
    bool drifting;
    bool held_up;       // pushing against a wall, and steering away from it
    uint8_t held_ticks; // how long it has pushed and not moved
    // Asked to move and getting nowhere: since it was last at another place, for
    // how many ticks it was driven forwards, and how many backwards.
    b3Vec3 anchor;
    uint16_t tried_forward, tried_back;
    float grip_back; // 1 = the rear holds, towards 0 = it slides freely
    bool afloat;     // in a whirlpool: for the next tick its wheels hardly hold

    uint16_t buttons;  // last tick's, to see a press
    uint16_t hop_wait; // ticks until it can hop again
    uint16_t air_ticks;
    uint16_t down_ticks; // how long it has been lying on its side or roof
    uint16_t righting;   // ticks left of rolling back onto its wheels

    // Read after the physics, for this tick's rules, the drawing and the bots.
    b3Vec3 position, velocity, angular;
    b3Quat rotation;
    float speed; // along its own nose

    // ── The fight ──
    float health; // of its spec's
    float heat;   // the gun's, 0 .. 1
    bool jammed;  // until it has cooled down
    uint8_t gun_wait, weapon_wait;
    uint8_t ammo[SIM_WEAPONS];
    int8_t weapon; // the chosen one, or -1
    uint8_t parry; // ticks left of the flash
    uint8_t parry_wait;
    uint8_t gummed;   // ticks its wheels still stick
    uint16_t shield;  // ticks left
    uint16_t wrecked; // ticks until it is back; 0: it drives
    uint8_t ram_wait[SIM_CARS];
    uint8_t touched[SIM_CARS]; // ticks: no near miss now, they have just touched or had one

    float special;         // 0 .. 1, and 1 is ready
    uint16_t special_left; // ticks it still goes on
    int8_t hooked;         // the car on its rope, or -1
    uint8_t rope_hidden;   // ticks that something has been between the two
    float rope_length;
    b3JointId rope; // to the hooked car, or to its ball
    b3BodyId ball;
    b3Vec3 special_at;   // where the wave or the whirlpool started
    uint8_t special_met; // whom it has thrown: a bit for each car
    int8_t meal;         // whom it has between its teeth, or -1
    int8_t inside;       // whose teeth it is between itself, or -1
    uint8_t spat;        // ticks that it still flies as somebody's shot
    int8_t spat_by;      // and whose

    int32_t score;
    uint16_t wrecks, deaths;
    uint8_t streak;            // wrecks since its last own
    uint8_t chain;             // wrecks in quick succession
    uint16_t chain_left;       // ticks to add another
    float damage_by[SIM_CARS]; // since it last came back
    int8_t last_by;            // who hurt it last, or -1
    uint32_t last_tick;
    sim_bot bot;
} sim_car;

// Not there to be hit, aimed at or driven: a wreck, or between somebody's teeth.
static inline bool sim_is_out(const sim_car *car) {
    return car->wrecked > 0 || car->inside >= 0;
}

typedef struct sim_prop {
    uint8_t kind; // ARENA_PROP_*
    b3BodyId body;
    uint16_t gone; // ticks until it is back: it fell off
} sim_prop;

// On the crane.
typedef struct sim_held {
    uint8_t tag; // SIM_TAG_CAR or SIM_TAG_PROP + its index; 0: nothing
    b3JointId joint;
    float rope; // m
} sim_held;

typedef struct sim_shot {
    bool live;
    uint8_t kind; // sim_weapon or SIM_SHOT_*
    int8_t owner;
    int8_t target; // a seeker's, or -1
    uint8_t bounces;
    bool stuck; // gum or a remote that lies still
    int8_t on;  // the car it is stuck to, or -1
    uint16_t age;
    float damage;
    b3Vec3 position, velocity;
    b3Vec3 normal; // of what it is stuck to; on a car: the place, as the car sees it
} sim_shot;

typedef struct sim_flame {
    int8_t owner;
    uint16_t left; // ticks
    b3Vec3 position;
} sim_flame;

typedef struct sim_pickup {
    uint8_t kind;  // SIM_PICKUP_*
    uint16_t wait; // ticks until it is there again; 0: take it
} sim_pickup;

// The Ferris wheel. See wheel.h.
enum {
    SIM_WHEEL_NONE, // not in this arena
    SIM_WHEEL_UP,
    SIM_WHEEL_CREAKS,
    SIM_WHEEL_FALLS,
    SIM_WHEEL_OUT, // rolls to the shore
    SIM_WHEEL_RESTS,
    SIM_WHEEL_BACK, // and from there into the sea
    SIM_WHEEL_GONE,
};

typedef struct sim_big_wheel {
    uint8_t state;
    int8_t by;      // who shot it last, or -1
    uint16_t ticks; // left of creaking, or of resting
    float health;
    float way; // along its route, m
    float speed;
    float height;            // of its middle
    float rise;              // how fast that grows
    uint8_t threw[SIM_CARS]; // ticks in which it isn't said again that a shield held
} sim_big_wheel;

// Who waits at the end of an arena in Arcade, in a match of its own. Never online.
// boss.h, claw.h, runaway.h, lift.h
enum { SIM_BOSS_NONE, SIM_BOSS_CLAW, SIM_BOSS_RUNAWAY, SIM_BOSS_LIFT };

typedef enum sim_boss_state {
    SIM_BOSS_LOOKS, // for whom it is after
    SIM_BOSS_AIMS,  // it stands still, and strikes next
    SIM_BOSS_CHARGES,
    SIM_BOSS_LIES, // it missed, or hit a wall
    SIM_BOSS_RISES,
    SIM_BOSS_LIFTS, // it has a car
    SIM_BOSS_CARRIES,
    SIM_BOSS_SETS_DOWN, // on the quay, where nothing happens to it
    SIM_BOSS_BEATEN,
} sim_boss_state;

typedef enum sim_boss_news {
    SIM_BOSS_WARNS, // value = seconds until it strikes at `where`
    SIM_BOSS_SLAMS, // car = whom it caught, or -1
    SIM_BOSS_DROPS, // car = whom it held
    SIM_BOSS_HURT,  // value = how often now
    SIM_BOSS_FALLS, // value = seconds that were left
    SIM_BOSS_OPENS, // now it can be hurt
} sim_boss_news;

typedef struct sim_boss {
    uint8_t kind, state;
    uint8_t hit;     // a bit for each of its weak places that is done
    int8_t holds;    // a car, or -1
    uint8_t rammed;  // the runaway: a bit for each car this charge has hit
    uint16_t ticks;  // in this state, or left of it
    uint16_t near;   // ticks it has been near its prey. A charging runaway: 1 if a wall is ahead
    b3Vec3 at, to;   // where it is, and where it carries a car, or goes
    float way, fast; // the runaway: where it looks (rad), and its speed
    // The lift: where it set off, how many ticks that takes, and what its lamp has taken.
    b3Vec3 from;
    uint16_t whole;
    float harm;
    uint8_t shut; // so often it still comes down before it opens the shutters of its lamps
} sim_boss;

typedef enum sim_phase {
    SIM_PHASE_FREE,      // no clock and no end: driving around, or waiting for others
    SIM_PHASE_COUNTDOWN, // everyone stands still
    SIM_PHASE_PLAY,
    SIM_PHASE_OVER,
} sim_phase;

typedef struct sim_match {
    uint32_t tick;
    uint32_t random;
    b3WorldId world;
    uint8_t arena; // ARENA_*
    sim_car cars[SIM_CARS];
    int prop_count;
    sim_prop props[SIM_PROPS];
    sim_shot shots[SIM_SHOTS];
    uint8_t jackpot;        // sim_jackpot
    int8_t jackpot_by;      // who pulled
    uint16_t jackpot_reels; // ticks they still turn
    uint16_t jackpot_left;  // ticks it still holds
    int next_flame;
    sim_flame flames[SIM_FLAMES];
    sim_big_wheel wheel;
    int pickup_count;
    sim_pickup pickups[SIM_PICKUPS];
    uint8_t phase;  // sim_phase
    uint32_t clock; // ticks left of it
    uint32_t length;
    sim_boss boss;
    b3BodyId tram;      // null: there is none in this arena
    b3BodyId magnet;    // the crane's; the same
    uint8_t crane_mark; // which one it takes from, this time
    bool crane_rests;   // it stands still, in the garage, and there is no storm either
    sim_held held[SIM_HELD];
    int8_t bolt; // whom the lightning is on, -1: the tower, -2: it isn't there. See storm.h
} sim_match;

typedef struct sim_setup {
    uint8_t arena;
    uint8_t cars[SIM_CARS]; // CAR_*
    uint8_t bots[SIM_CARS]; // 0: a person; 1 .. 3: a bot, and how good
    uint32_t seed;
    uint32_t length; // ticks; 0: no countdown, no clock, no end
    uint8_t boss;    // SIM_BOSS_*
    // Only for the garage: where each car starts, null for the arena's own places, and whether
    // the special moves are ready at once. The crane and the storm rest then: they would
    // come for them.
    const arena_place *places;
    bool ready;
} sim_setup;

// Starts a match, dropping the one before it.
void sim_start(const sim_setup *setup);

// One tick. `events` (may be null) is emptied first.
void sim_step(const sim_input inputs[SIM_CARS], sim_events *events);

// Who leads, or -1 while two share it or nobody has points.
int sim_leader(const sim_match *match);

// What a ray through the arena hits first, for the camera. Loose things and cars
// don't count. Returns false if nothing; changes nothing.
bool sim_look(b3Vec3 from, b3Vec3 along, float *fraction, b3Vec3 *normal);

// What the last tick's physics cost, for the stats panel.
b3Profile sim_profile(void);

// The match as it is. Don't keep the pointer across sim_start().
const sim_match *sim_get(void);

// Saving and restoring: about 1 MB, a few hundredths of a millisecond.
size_t sim_save_size(void);
size_t sim_save(void *to, size_t capacity); // bytes written, 0 if it doesn't fit
void sim_restore(const void *from);

// Every player's must be the same. It covers positions, rotations and speeds of
// everything that moves and the rules' state, never the memory itself, which
// holds pointers.
uint64_t sim_hash(void);

#endif // SIM_H
