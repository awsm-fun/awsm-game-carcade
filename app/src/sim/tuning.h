// tuning.h — the numbers of the match that aren't one car's own (cars.c).

#ifndef SIM_TUNING_H
#define SIM_TUNING_H

// More than on earth: jumps are high but not slow.
static constexpr float SIM_GRAVITY = 17.0f;
static constexpr int SIM_SUB_STEPS = 4;
static constexpr float SIM_DT = 1.0f / 60.0f;

// ── Steering ──
static constexpr float STEER_RATE = 7.0f;     // of full lock a second, turning in
static constexpr float STEER_RETURN = 11.0f;  // letting go
static constexpr float DRIVE_RATE = 9.0f;     // the throttle
static constexpr float YAW_HELP = 9.0f;       // how firmly the nose is held to the line, 1/s
static constexpr float YAW_HELP_MOST = 16.0f; // rad/s²
static constexpr int HELD_AFTER = 15;         // ticks pushing against a wall
static constexpr float SCRAPE_GRIP = 0.3f;    // of the tyres while it scrapes round
static constexpr float SCRAPE = 13.0f;        // m/s it steers as if going, when held up

// ── Nowhere to go ──
static constexpr float STRANDED_ROOM = 2.0f; // m: moving less than this is getting nowhere
static constexpr int STRANDED_AFTER = 90;    // ticks forwards, and as many backwards
static constexpr int HUNG_AFTER = 45;        // the same with wheels in the air

// ── Slides ──
static constexpr float SLIDE_FROM_SPEED = 7.0f; // m/s
static constexpr float SLIDE_LEAVE = 0.14f;     // rad between nose and travel: straight again
static constexpr float SLIDE_ANGLE = 0.80f;     // rad the nose is let out to
static constexpr float SLIDE_CARRY = 0.80f;     // of the engine that pulls along the travel
static constexpr float GRIP_LEAVES = 9.0f;      // a second
static constexpr float GRIP_RETURNS = 2.6f;
static constexpr float COAST = 2.2f;       // m/s², nothing pressed
static constexpr float HANDBRAKE = 5.0f;   // m/s²
static constexpr float DOWNFORCE = 0.010f; // of the weight, for each m/s

// ── In the air ──
static constexpr float AIR_YAW = 5.0f; // rad/s²
static constexpr float AIR_PITCH = 4.0f;
static constexpr float AIR_LEVEL = 5.0f; // back towards level
static constexpr float AIR_CALM = 1.6f;  // 1/s, takes out tumbling

// ── Hop, turbo ──
static constexpr float HOP_SPEED = 6.8f;    // m/s up
static constexpr int HOP_WAIT = 120;        // ticks
static constexpr float TURBO_USE = 0.42f;   // of the meter, a second
static constexpr float TURBO_SLIDE = 0.24f; // back, a second of sliding
static constexpr float TURBO_AIR = 0.20f;
static constexpr float TURBO_CLOSE = 0.15f; // at once, for a near miss
static constexpr float CLOSE_BY = 3.6f;     // m, from one car's middle to the other's
static constexpr float CLOSE_FAST = 18.0f;  // m/s, between the two
static constexpr float TURBO_REST = 0.035f;

// ── Back on the wheels ──
static constexpr int RIGHT_AFTER = 45; // ticks lying down
static constexpr int RIGHT_TICKS = 50;
static constexpr float RIGHT_LIFT = 6.0f; // m/s

// ── The match ──
static constexpr uint32_t COUNTDOWN = 180;      // ticks
static constexpr uint32_t BOSS_ENDS = 150;      // ticks from a boss's fall to the end
static constexpr uint32_t DOUBLE_POINTS = 3600; // the last minute
static constexpr int WRECKED = 180;             // ticks out
static constexpr uint16_t BACK_SHIELD = 120;
static constexpr uint16_t PROP_BACK = 900; // a loose thing that fell off

// ── The gun ──
static constexpr int GUN_EVERY = 6; // ticks
static constexpr float GUN_DAMAGE = 2.3f;
static constexpr float GUN_RANGE = 75.0f;
static constexpr float GUN_CONE = 0.985f;  // cosine: it helps you aim this far
static constexpr float LIFT_CONE = 0.985f; // the same for the lift's lamps, seen from above
static constexpr float GUN_HEAT = 0.030f;  // a shot
static constexpr float GUN_COOL = 0.40f;   // a second

// ── What flies ──
static constexpr float ROCKET_SPEED = 62.0f; // m/s, and the car's own on top
static constexpr float ROCKET_DAMAGE = 34.0f;
static constexpr float ROCKET_CONE = 0.990f;
static constexpr float SEEKER_SPEED = 36.0f;
static constexpr float SEEKER_DAMAGE = 21.0f;
static constexpr float SEEKER_TURN = 2.7f; // rad/s
static constexpr float SEEKER_CONE = 0.60f;
static constexpr float PINBALL_SPEED = 44.0f;
static constexpr float PINBALL_DAMAGE = 14.0f;
static constexpr float PINBALL_GAIN = 8.0f; // with every bounce
static constexpr int PINBALL_BOUNCES = 7;
static constexpr float GUM_REACH = 2.1f; // m
static constexpr int GUM_LASTS = 1500;   // ticks, on the road
static constexpr int GUM_HOLDS = 80;     // ticks, a car
static constexpr float GUM_CRAWL = 2.0f; // m/s, meanwhile
static constexpr float GUM_SNAP = 9.0f;  // m/s, forwards, when it lets go
static constexpr float GUM_DAMAGE = 6.0f;
static constexpr float ZAPPER_RANGE = 34.0f; // m
static constexpr float ZAPPER_CONE = 0.80f;
static constexpr float ZAPPER_JUMP = 17.0f; // m, from one car to the next
static constexpr float ZAPPER_DAMAGE = 20.0f;
static constexpr float ZAPPER_FADES = 0.75f; // what is left of it with each jump
static constexpr float ZAPPER_TURBO = 0.4f;  // what it leaves in the meter
static constexpr float REMOTE_SPEED = 40.0f;
static constexpr float REMOTE_FALLS = 0.35f * SIM_GRAVITY; // m/s²
static constexpr float REMOTE_DAMAGE = 40.0f;
static constexpr float REMOTE_WIDE = 7.5f; // m
static constexpr int REMOTE_LASTS = 900;   // ticks, then it goes off by itself
static constexpr int SKYROCKETS = 5;
static constexpr float SKYROCKET_DAMAGE = 15.0f;
static constexpr float SKYROCKET_FAR = 85.0f; // m
static constexpr float SKYROCKET_TIME = 2.2f; // s in the air, the first
static constexpr float HIT_RADIUS = 1.75f;    // of a car, for what flies
static constexpr int WEAPON_EVERY = 24;       // ticks

// ── Special moves ──
static constexpr float SPECIAL_EVERY = 25.0f; // s
static constexpr float SPECIAL_START = 0.4f;
static constexpr float SPECIAL_HURT = 0.006f; // for each point of damage it takes
static constexpr float HOOK_SPEED = 80.0f;
static constexpr float HOOK_CONE = 0.93f;
static constexpr float HOOK_RANGE = 45.0f;
static constexpr uint16_t HOOK_LIFE = 36; // ticks
static constexpr float HOOK_DAMAGE = 10.0f;
static constexpr float HOOK_BACK = 0.6f; // of the charge, when it holds nobody
static constexpr int ROPE_LASTS = 330;   // ticks
static constexpr float ROPE_REEL = 6.0f; // m/s
static constexpr float ROPE_SHORT = 6.5f;
static constexpr float ROPE_TIGHT = 0.3f; // m that it may be too short
static constexpr int ROPE_HIDDEN = 24;    // ticks round a corner, and it breaks
static constexpr int PIPS = 6;
static constexpr int PIP_EVERY = 6; // ticks
static constexpr float PIP_SPEED = 25.0f;
static constexpr float PIP_TURN = 3.6f; // rad/s
static constexpr float PIP_RANGE = 70.0f;
static constexpr float PIP_DAMAGE = 4.0f;
static constexpr int BALL_LASTS = 540; // ticks, the last ones without the chain
static constexpr int BALL_FREE = 60;
static constexpr float BALL_RADIUS = 0.72f;
static constexpr float BALL_MASS = 620.0f; // kg
static constexpr float BALL_CHAIN = 5.0f;  // m
static constexpr float BALL_FROM = 4.0f;   // m/s that does nothing yet
static constexpr float BALL_DAMAGE = 3.1f; // a m/s above that
static constexpr float BALL_MOST = 45.0f;
static constexpr float BALL_OWN = 0.35f; // of it, to the car that swings it
static constexpr int BURN_TICKS = 96;
static constexpr float BURN_SPEED = 56.0f; // m/s
static constexpr float BURN_ACCEL = 55.0f;
static constexpr float BURN_RAM = 1.4f;    // how much harder it rams
static constexpr float BURN_TAKES = 0.35f; // of a ram
static constexpr float FLAME_EVERY = 2.6f; // m
static constexpr int FLAME_LASTS = 300;    // ticks
static constexpr float FLAME_REACH = 2.2f; // m
static constexpr int FLAME_BITES = 10;     // ticks
static constexpr float FLAME_DAMAGE = 4.0f;
static constexpr int WAVE_TICKS = 78;
static constexpr float WAVE_SPEED = 25.0f; // m/s, outwards
static constexpr float WAVE_BROAD = 2.4f;  // m, of it that throws
static constexpr float WAVE_HIGH = 2.5f;   // m: a car further up or down is out of reach
static constexpr float WAVE_UP = 8.5f;     // m/s, what it does to a car
static constexpr float WAVE_OUT = 4.0f;
static constexpr float WAVE_TUMBLE = 1.6f; // rad/s
static constexpr float WAVE_DAMAGE = 8.0f;
static constexpr float WAVE_FADES = 0.5f; // of the damage, at its end
static constexpr int POOL_TICKS = 114;
static constexpr float POOL_REACH = 16.0f; // m: from here on it pulls
static constexpr float POOL_PULL = 28.0f;  // m/s2, near its middle
static constexpr float POOL_EDGE = 0.45f;  // of that, at its edge: a turbo gets out of there
static constexpr float POOL_SPIN = 7.0f;   // m/s that the water goes, round and round
static constexpr float POOL_IN = 11.0f;    // and inwards, slower near the middle
static constexpr float POOL_GRIP = 0.4f;   // of tyres that float
static constexpr float POOL_BURST = 7.5f;  // m: whoever is this near flies
static constexpr float POOL_UP = 10.5f;    // m/s
static constexpr float POOL_OUT = 8.0f;
static constexpr float POOL_DAMAGE = 20.0f;
static constexpr int ROOF_SHOTS = 20;
static constexpr int ROOF_EVERY = 4; // ticks
static constexpr float ROOF_DAMAGE = 16.0f;
static constexpr int GULP_TICKS = 50;     // its mouth stays open
static constexpr float GULP_REACH = 1.9f; // m, between the two bumpers
static constexpr float GULP_WIDE = 1.7f;  // m, to either side
static constexpr int CHEW_TICKS = 72;
static constexpr int CHEW_EVERY = 18;
static constexpr float SPIT_SPEED = 25.0f; // m/s, and its own on top
static constexpr float SPIT_UP = 6.0f;
static constexpr int SPAT_TICKS = 75;       // whom it hits by then, it hits for the dustcart
static constexpr float SPIT_DAMAGE = 12.0f; // to the car itself
static constexpr float SPAT_DAMAGE = 12.0f; // to whom it hits

// ── The jackpot ──
static constexpr int REELS_TURN = 110;       // ticks
static constexpr int JACKPOT_LASTS = 720;    // ticks
static constexpr float MOON_GRAVITY = 0.28f; // of the usual
static constexpr float TILT_UP = 12.0f;      // m/s

// ── Parry, shield ──
static constexpr int PARRY_TICKS = 15;
static constexpr int PARRY_WAIT = 180;
static constexpr int SHIELD_TICKS = 180;

// ── Rams ──
static constexpr float RAM_FROM = 6.0f;    // m/s closing speed that does nothing yet
static constexpr float RAM_DAMAGE = 1.35f; // a m/s above that
static constexpr float RAM_MOST = 60.0f;
static constexpr int RAM_WAIT = 25; // ticks before the same two count again
static constexpr float WALL_FROM = 13.0f;
static constexpr float WALL_DAMAGE = 1.1f;
// ── The crane: ticks into each of its runs, and metres ──
static constexpr uint32_t CRANE_EVERY = 1200;
static constexpr float CRANE_CHOOSES = 120; // where the most cars are
static constexpr float CRANE_COMES = 420;   // over the mark
static constexpr float CRANE_WARNS = 240;   // for so long before it grabs
static constexpr float CRANE_DOWN = 435;    // it starts to come down
static constexpr float CRANE_GRABS = 480;
static constexpr float CRANE_CARRIES = 540; // sideways, while it still goes up
static constexpr float CRANE_UP = 640;
static constexpr float CRANE_LOWERS = 770;
static constexpr float CRANE_THERE = 830;
static constexpr float CRANE_OPENS = 900;  // what it holds hangs still by then
static constexpr float CRANE_WIDE = 4.0f;  // half of a mark
static constexpr float CRANE_OVER = 3.2f;  // the magnet over the mark when it grabs
static constexpr float CRANE_DROP = 7.0f;  // and over the ground when it opens
static constexpr float CRANE_ROPE = 1.0f;  // how short it pulls what it holds
static constexpr float CRANE_REEL = 3.0f;  // m/s
static constexpr float CRANE_CALM = 6.0f;  // 1/s, takes the swing out of what it holds
static constexpr float CRANE_TEARS = 1.0f; // stretched by so much, the rope lets go

// ── The storm ──
static constexpr float STORM_PUSH = 10.0f;   // m/s², on whoever is in the air
static constexpr int STORM_AIR = 6;          // ticks: a bump is no jump
static constexpr int STORM_CRACKLES = 180;   // ticks before it strikes
static constexpr float STORM_SETTLES = 0.5f; // s before it strikes: no more passing it on
static constexpr float STORM_LOW = 2.0f;     // m: up to here nobody is struck
static constexpr float STORM_DAMAGE = 40.0f;
static constexpr float STORM_JUMP = 7.0f; // m, to others, with half of it

static constexpr uint32_t BLAME = 360; // ticks a hit still counts for a fall

// ── Pickups ──
static constexpr float PICKUP_REACH = 2.6f; // m
static constexpr int PICKUP_BACK = 720;     // ticks
static constexpr int PICKUP_BACK_GOOD = 1200;
static constexpr int FAR_BEHIND = 250; // points: from here on one finds better things

#endif // SIM_TUNING_H
