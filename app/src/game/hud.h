// hud.h — what the page is told: the numbers it shows over the picture, what just
// happened, and which screen is open. And what its buttons ask for.
//
// The page (dom/hud.js, dom/screens.js) decides how it looks and never what is
// true. dom/layout.js has the same numbers; `task test` compares the two.

#ifndef GAME_HUD_H
#define GAME_HUD_H

#include "runtime/runtime.h"

// Which screen is open.
typedef enum game_screen {
    GAME_SCREEN_TITLE, // bots fight behind it
    GAME_SCREEN_PLAY,
    GAME_SCREEN_PAUSED,
    GAME_SCREEN_RESULTS,
} game_screen;

// BRIDGE_EV_MENU: what a button of the page asks for.
enum {
    GAME_MENU_PLAY = 1, // against bots; value: how good they are, 1 .. 3
    GAME_MENU_PAUSE = 2,
    GAME_MENU_RESUME = 3,
    GAME_MENU_RESTART = 4,
    GAME_MENU_TITLE = 5,
    // Settings.
    GAME_MENU_SHAKE = 16,  // value: percent
    GAME_MENU_CAMERA = 17, // value: follow_mode
    GAME_MENU_WIDE = 18,   // value: field of view, percent
};

// The numbers of the HUD, by place.
enum {
    GAME_HUD_SCREEN,                              // game_screen
    GAME_HUD_MATCH,                               // counts up with every match
    GAME_HUD_PHASE,                               // sim_phase
    GAME_HUD_CLOCK,                               // seconds left of it
    GAME_HUD_ME,                                  // which car is mine
    GAME_HUD_LEADER,                              // or -1
    GAME_HUD_SKILL,                               // of the bots
    GAME_HUD_CAMERA,                              // follow_mode
    GAME_HUD_HEALTH,                              // 0 .. 1
    GAME_HUD_TURBO,                               // 0 .. 1
    GAME_HUD_HEAT,                                // 0 .. 1
    GAME_HUD_JAMMED,                              // 0 or 1
    GAME_HUD_WEAPON,                              // sim_weapon, or -1
    GAME_HUD_AMMO,                                // one for each sim_weapon
    GAME_HUD_PARRY = GAME_HUD_AMMO + SIM_WEAPONS, // 0 .. 1: ready
    GAME_HUD_SHIELD,                              // seconds left
    GAME_HUD_WRECKED,                             // seconds until I am back
    GAME_HUD_SPEED,                               // m/s
    GAME_HUD_CHAIN,                               // wrecks in quick succession
    GAME_HUD_THREAT,                              // 1: something flies at me
    GAME_HUD_THREAT_AT, // from where, radians to the right of where the camera looks
    GAME_HUD_CARS,      // GAME_HUD_CAR_* of the first car
};

// For each car.
enum {
    GAME_HUD_CAR_SCORE,
    GAME_HUD_CAR_HEALTH, // 0 .. 1; 0: wrecked
    GAME_HUD_CAR_WRECKS,
    GAME_HUD_CAR_DEATHS,
    GAME_HUD_CAR_SEEN,  // 1: in the picture, 0: behind or beside
    GAME_HUD_CAR_X,     // in the picture: -1 left .. 1 right
    GAME_HUD_CAR_Y,     // -1 bottom .. 1 top
    GAME_HUD_CAR_ANGLE, // radians to the right of where the camera looks
    GAME_HUD_CAR_FAR,   // metres
    GAME_HUD_CAR_TEMPER,
    GAME_HUD_CAR_SIZE,
};

enum { GAME_HUD_COUNT = GAME_HUD_CARS + SIM_CARS * GAME_HUD_CAR_SIZE };
static_assert(GAME_HUD_COUNT <= BRIDGE_HUD_WORDS, "more numbers than the bridge holds");

// Every event of the match goes to the page as a cue: its id is the
// sim_event_type, its value the event's, and after `where` come these.
enum {
    GAME_CUE_CAR,
    GAME_CUE_OTHER,
    GAME_CUE_NORMAL, // three
    GAME_CUE_MORE = GAME_CUE_NORMAL + 3,
};

// After every step.
void hud_step(runtime_state *runtime, const game_state *game);
void hud_send_events(runtime_state *runtime, const sim_events *events);

#endif // GAME_HUD_H
