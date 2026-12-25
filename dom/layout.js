// layout.js — the numbers of app/src/game/hud.h and net/net.h, for the page. `task test`
// compares the two (tools/check-bridge.mjs), so they can't drift apart.
export const LAYOUT = {
  // game_screen
  game_screen: { TITLE: 0, PLAY: 1, PAUSED: 2, RESULTS: 3, GARAGE: 4 },
  // GAME_MENU_*
  game_menu: { PLAY: 1, PAUSE: 2, RESUME: 3, RESTART: 4, TITLE: 5, GARAGE: 6, NEXT: 7, SHAKE: 16, CAMERA: 17, WIDE: 18, ARENA: 19, CAR: 20, DISTANCE: 21, HEIGHT: 22, STEADY: 23, REVERSED: 24 },
  // ARENA_*
  arena: { BOARDWALK: 0, PROVING: 1, NEON_MILE: 2, DRYDOCK: 3, GLADEPORT: 4 },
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
    STAGE: 241,
    STAGES: 242,
    RUN_SCORE: 243,
    ARENA: 244,
    NEXT_ARENA: 245,
    BOSS: 246,
    BOSS_HERE: 247,
    BOSS_HIT: 248,
    BOLT: 249,
    LAMP: 250,
    LAMP_AT: 251,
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
  // NET_*: the messages of net/net.h
  net: {
    GO: 1,
    LEAVE: 2,
    CHEATER: 3,
    LOBBY_OPENED: 4,
    LOBBY_CLOSED: 5,
    LOBBY_HEARD: 6,
    LINK_OPENED: 7,
    LINK_CLOSED: 8,
    LINK_SIGNAL: 9,
    LINK_HEARD: 10,
    SIGNED: 11,
    LOBBY_OPEN: 32,
    LOBBY_SHUT: 33,
    LOBBY_SAY: 34,
    LINK_DIAL: 35,
    LINK_SHUT: 36,
    LINK_TOLD: 37,
    LINK_SEND: 38,
    SIGN: 39,
    KEEP: 40,
    CAUGHT: 41,
    VIEW: 42,
    HEALTH: 43,
    NO_BLOCK: 4294967295,
    NO_DELAY: 65535,
  },
  // net_stage
  net_stage: { OFFLINE: 0, WAITING: 1, MEETING: 2, RETURNING: 3, PLAYING: 4, SHORT: 5, PAUSED: 6, OVER: 7 },
  // net_error
  net_error: {
    FINE: 0,
    OLD: 1,
    FULL: 2,
    REFUSED: 3,
    LOST: 4,
    SLOW: 5,
    REPLACED: 6,
    GONE: 7,
    LINEUP: 8,
    FEW: 9,
    OUT: 10,
    BROKEN: 11,
    SIGN: 12,
  },
  // net_quality
  net_quality: { NO_LINK: 0, POOR: 1, FAIR: 2, GOOD: 3 },
  // NET_SEAT_*: bits
  net_seat: { READY: 1, HERE: 2, CHEATED: 4, SIGNED: 8 },
  // net_go. Byte offsets, as in the next three
  net_go: {
    KEY: 0,
    ROOM: 32,
    BUILD: 48,
    BOOT: 64,
    STRICT: 68,
    CHOICE: 72,
    SIGNED_BEFORE: 76,
    NAME_LENGTH: 80,
    NAME: 84,
    TURN: 116,
    SIZE: 120,
  },
  // net_view
  net_view: { STAGE: 0, ERROR: 4, WAITING: 8, SECONDS: 12, ME: 16, COUNT: 20, ROOM: 24, TURN: 40, SEATS: 44, SIZE: 236 },
  // net_view.seats[]
  net_view_seat: { FLAGS: 0, QUALITY: 4, DELAY: 8, NAME_LENGTH: 12, NAME: 16, SIZE: 48 },
  // net_health
  net_health: { TICK: 0, SETTLED: 4, REWOUND: 8, WAITED: 12, REPAIRS: 16, USUAL: 20, JUMP: 24, SIZE: 28 },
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
    BOSS: 31,
    SWALLOW: 32,
    CHEW: 33,
    SPIT: 34,
    CLOSE: 35,
    CRANE: 36,
    GRAB: 37,
    DROP: 38,
    STORM: 39,
    CHARGE: 40,
    BOLT: 41,
  },
  // sim_wheel_news: what there is to say about the Ferris wheel
  sim_wheel_news: { HURT: 0, BREAKS: 1, LANDS: 2, CRASHES: 3, SPLASHES: 4 },
  // sim_boss_news: and about a boss
  sim_boss_news: { WARNS: 0, SLAMS: 1, DROPS: 2, HURT: 3, FALLS: 4, OPENS: 5 },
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
export const NET = LAYOUT.net;
export const NET_STAGE = LAYOUT.net_stage;
export const NET_ERROR = LAYOUT.net_error;
export const NET_QUALITY = LAYOUT.net_quality;
export const NET_SEAT = LAYOUT.net_seat;
export const NET_GO = LAYOUT.net_go;
export const NET_VIEW = LAYOUT.net_view;
export const NET_VIEW_SEAT = LAYOUT.net_view_seat;
export const NET_HEALTH = LAYOUT.net_health;
export const PHASE = LAYOUT.sim_phase;
export const EVENT = LAYOUT.sim_event;
export const WHEEL = LAYOUT.sim_wheel_news;
export const BOSS = LAYOUT.sim_boss_news;
export const PICKUP = LAYOUT.sim_pickup;
