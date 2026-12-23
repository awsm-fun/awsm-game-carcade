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
static constexpr int HUNG_AFTER = 120;       // ticks either way, with wheels in the air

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

#endif // SIM_TUNING_H
