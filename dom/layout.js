// layout.js — the numbers of app/src/game/hud.h, for the page. `task test`
// compares the two (tools/check-bridge.mjs), so they can't drift apart.
export const LAYOUT = {
  // game_screen
  game_screen: { TITLE: 0, PLAY: 1, PAUSED: 2, RESULTS: 3, GARAGE: 4 },
  // GAME_MENU_*
  game_menu: { PLAY: 1, PAUSE: 2, RESUME: 3, RESTART: 4, TITLE: 5, GARAGE: 6, SHAKE: 16, CAMERA: 17, WIDE: 18, ARENA: 19, CAR: 20 },
  // ARENA_*
  arena: { BOARDWALK: 0, PROVING: 1, NEON_MILE: 2 },
  // GAME_HUD_*: where each number is
  game_hud: {
    SCREEN: 0,
    MATCH: 1,
    PHASE: 2,
    CLOCK: 3,
    ME: 4,
    LEADER: 5,
    SKILL: 6,
    CAMERA: 7,
    HEALTH: 8,
    TURBO: 9,
    HEAT: 10,
    JAMMED: 11,
    WEAPON: 12,
    AMMO: 13,
    PARRY: 20,
    SHIELD: 21,
    WRECKED: 22,
    SPEED: 23,
    CHAIN: 24,
    THREAT: 25,
    THREAT_AT: 26,
    SPEED_MARKS: 27,
    ARMOUR_MARKS: 28,
    GRIP_MARKS: 29,
    SPECIAL: 30,
    SPECIAL_KIND: 31,
    CARS: 32,
    SOUND: 76, // for audio/mixer/src/layout.rs
  },
  // GAME_HUD_CAR_*: the same for each car
  game_hud_car: {
    SCORE: 0,
    HEALTH: 1,
    WRECKS: 2,
    DEATHS: 3,
    SEEN: 4,
    X: 5,
    Y: 6,
    ANGLE: 7,
    FAR: 8,
    TEMPER: 9,
    KIND: 10,
    SIZE: 11,
  },
  // GAME_CUE_*: what follows a cue's place
  game_cue: { CAR: 0, OTHER: 1, NORMAL: 2, MADE_OF: 5 },
  // ONLINE_*: the messages of a match with others (game/online.h)
  online: { START: 1, PACKET: 2, SIGNED: 3, CONNECTED: 4, SEND: 32, SIGN: 33 },
  // online_setup: what START carries. Byte offsets
  online_setup: {
    MATCH: 0,
    KEYS: 16,
    MY_KEY: 144,
    ME: 176,
    LATE: 180,
    SIGNED_BEFORE: 184,
    SEED: 188,
    ARENA: 192,
    CARS: 196,
    SIZE: 200,
  },
  // sim_phase
  sim_phase: { FREE: 0, COUNTDOWN: 1, PLAY: 2, OVER: 3 },
  // sim_event_type: what each cue is
  sim_event: {
    HIT: 0,
    HOP: 1,
    LAND: 2,
    RIGHT: 3,
    PLACED: 4,
    PROP: 5,
    SHOT: 6,
    JAM: 7,
    LAUNCH: 8,
    BOUNCE: 9,
    EXPLODE: 10,
    HURT: 11,
    SAVED: 12,
    PARRY: 13,
    WRECK: 14,
    POINTS: 15,
    PICKUP: 16,
    PHASE: 17,
    ZAP: 18,
    STICK: 19,
    SNAP: 20,
    SPECIAL: 21,
    HOOK: 22,
    LOOSE: 23,
    REELS: 24,
    JACKPOT: 25,
    BALL: 26,
    WHEEL: 27,
    TRAM: 28,
    THROWN: 29,
    BURST: 30,
  },
  // sim_wheel_news: what there is to say about the Ferris wheel
  sim_wheel_news: { HURT: 0, BREAKS: 1, LANDS: 2, CRASHES: 3, SPLASHES: 4 },
  // SIM_PICKUP_*: the weapons, then the rest
  sim_pickup: { ROCKET: 0, SEEKER: 1, PINBALL: 2, GUM: 3, ZAPPER: 4, REMOTE: 5, SKYROCKET: 6, REPAIR: 7, TURBO: 8, SHIELD: 9, JACKPOT: 10 },
  sim_jackpot: { NONE: 0, MOON: 1, SWAP: 2, TURBO: 3, ARSENAL: 4, TILT: 5 },
};

export const SCREEN = LAYOUT.game_screen;
export const ARENA = LAYOUT.arena;
export const MENU = LAYOUT.game_menu;
export const HUD = LAYOUT.game_hud;
export const CAR = LAYOUT.game_hud_car;
export const CUE = LAYOUT.game_cue;
export const ONLINE = LAYOUT.online;
export const ONLINE_SETUP = LAYOUT.online_setup;
export const PHASE = LAYOUT.sim_phase;
export const EVENT = LAYOUT.sim_event;
export const WHEEL = LAYOUT.sim_wheel_news;
export const PICKUP = LAYOUT.sim_pickup;
