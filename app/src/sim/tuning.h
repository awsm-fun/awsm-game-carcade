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
static constexpr float TURBO_REST = 0.035f;

// ── Back on the wheels ──
static constexpr int RIGHT_AFTER = 45; // ticks lying down
static constexpr int RIGHT_TICKS = 50;
static constexpr float RIGHT_LIFT = 6.0f; // m/s

// ── The match ──
static constexpr uint32_t COUNTDOWN = 180;      // ticks
static constexpr uint32_t DOUBLE_POINTS = 3600; // the last minute
static constexpr int WRECKED = 180;             // ticks out
static constexpr uint16_t BACK_SHIELD = 120;
static constexpr uint16_t PROP_BACK = 900; // a loose thing that fell off

// ── The gun ──
static constexpr int GUN_EVERY = 6; // ticks
static constexpr float GUN_DAMAGE = 2.3f;
static constexpr float GUN_RANGE = 75.0f;
static constexpr float GUN_CONE = 0.985f; // cosine: it helps you aim this far
static constexpr float GUN_HEAT = 0.030f; // a shot
static constexpr float GUN_COOL = 0.40f;  // a second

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
static constexpr float REMOTE_DAMAGE = 40.0f;
static constexpr float REMOTE_WIDE = 7.5f; // m
static constexpr int REMOTE_LASTS = 900;   // ticks, then it goes off by itself
static constexpr int SKYROCKETS = 5;
static constexpr float SKYROCKET_DAMAGE = 15.0f;
static constexpr float SKYROCKET_FAR = 85.0f; // m
static constexpr float SKYROCKET_TIME = 2.2f; // s in the air, the first
static constexpr float HIT_RADIUS = 1.75f;    // of a car, for what flies
static constexpr int WEAPON_EVERY = 24;       // ticks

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
static constexpr uint32_t BLAME = 360; // ticks a hit still counts for a fall

// ── Pickups ──
static constexpr float PICKUP_REACH = 2.6f; // m
static constexpr int PICKUP_BACK = 720;     // ticks
static constexpr int PICKUP_BACK_GOOD = 1200;

#endif // SIM_TUNING_H
