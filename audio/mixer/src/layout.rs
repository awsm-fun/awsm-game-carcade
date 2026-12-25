//! The game's numbers, as app/src/game/hud.h and sound.h have them. `task test` compares
//! them (tools/check-bridge.mjs), so they can't drift apart.
#![allow(dead_code)]

// bridge.h mirror: begin
pub mod game_hud {
    pub const SCREEN: u32 = 0;
    pub const MATCH: u32 = 1;
    pub const PHASE: u32 = 2;
    pub const CLOCK: u32 = 3;
    pub const ME: u32 = 4;
    pub const LEADER: u32 = 5;
    pub const HEALTH: u32 = 8;
    pub const HEAT: u32 = 10;
    pub const JAMMED: u32 = 11;
    pub const WRECKED: u32 = 22;
    pub const THREAT: u32 = 25;
    pub const CARS: u32 = 32;
    pub const SOUND: u32 = 76;
    pub const BOSS: u32 = 250;
    pub const BOSS_HERE: u32 = 251;
    pub const BOSS_HIT: u32 = 252;
    pub const COUNT: u32 = 254;
}
pub mod game_hud_car {
    pub const HEALTH: u32 = 1;
    pub const SIZE: u32 = 11;
}
pub mod game_screen {
    pub const TITLE: u32 = 0;
    pub const PLAY: u32 = 1;
    pub const PAUSED: u32 = 2;
    pub const RESULTS: u32 = 3;
    pub const GARAGE: u32 = 4;
}
pub mod game_cue {
    pub const CAR: u32 = 0;
    pub const OTHER: u32 = 1;
    pub const NORMAL: u32 = 2;
    pub const MADE_OF: u32 = 5;
    pub const BOUNCE: u32 = 42;
}
pub mod sim_points {
    pub const DOUBLE_FOR: u32 = 60;
}
pub mod sim_phase {
    pub const FREE: u32 = 0;
    pub const COUNTDOWN: u32 = 1;
    pub const PLAY: u32 = 2;
    pub const OVER: u32 = 3;
}
pub mod sim_weapon {
    pub const ROCKET: u32 = 0;
    pub const SEEKER: u32 = 1;
    pub const PINBALL: u32 = 2;
    pub const GUM: u32 = 3;
    pub const ZAPPER: u32 = 4;
    pub const REMOTE: u32 = 5;
    pub const SKYROCKET: u32 = 6;
}
pub mod sim_shot {
    pub const PIP: u32 = 7;
    pub const HOOK: u32 = 8;
    pub const STAR: u32 = 9;
}
pub mod car_special {
    pub const HARPOON: u32 = 0;
    pub const PIPS: u32 = 1;
    pub const BALL: u32 = 2;
    pub const AFTERBURN: u32 = 3;
    pub const WIPEOUT: u32 = 4;
    pub const UNDERTOW: u32 = 5;
    pub const SUNROOF: u32 = 6;
    pub const COMPACTOR: u32 = 7;
}
pub mod sim_jackpot {
    pub const MOON: u32 = 1;
    pub const SWAP: u32 = 2;
    pub const TURBO: u32 = 3;
    pub const ARSENAL: u32 = 4;
    pub const TILT: u32 = 5;
}
pub mod sim_how {
    pub const FALL: u32 = 11;
    pub const SKYROCKET: u32 = 7;
    pub const ROOF: u32 = 20;
}
pub mod sim_event {
    pub const HIT: u32 = 0;
    pub const HOP: u32 = 1;
    pub const LAND: u32 = 2;
    pub const PLACED: u32 = 4;
    pub const PROP: u32 = 5;
    pub const SHOT: u32 = 6;
    pub const JAM: u32 = 7;
    pub const LAUNCH: u32 = 8;
    pub const BOUNCE: u32 = 9;
    pub const EXPLODE: u32 = 10;
    pub const HURT: u32 = 11;
    pub const SAVED: u32 = 12;
    pub const PARRY: u32 = 13;
    pub const WRECK: u32 = 14;
    pub const POINTS: u32 = 15;
    pub const PICKUP: u32 = 16;
    pub const PHASE: u32 = 17;
    pub const ZAP: u32 = 18;
    pub const STICK: u32 = 19;
    pub const SNAP: u32 = 20;
    pub const SPECIAL: u32 = 21;
    pub const HOOK: u32 = 22;
    pub const LOOSE: u32 = 23;
    pub const REELS: u32 = 24;
    pub const JACKPOT: u32 = 25;
    pub const BALL: u32 = 26;
    pub const WHEEL: u32 = 27;
    pub const TRAM: u32 = 28;
    pub const THROWN: u32 = 29;
    pub const BURST: u32 = 30;
    pub const BOSS: u32 = 31;
    pub const SWALLOW: u32 = 32;
    pub const CHEW: u32 = 33;
    pub const SPIT: u32 = 34;
    pub const CLOSE: u32 = 35;
    pub const CRANE: u32 = 36;
    pub const GRAB: u32 = 37;
    pub const CHARGE: u32 = 40;
    pub const BOLT: u32 = 41;
}
pub mod sim_boss {
    pub const CLAW: u32 = 1;
    pub const RUNAWAY: u32 = 2;
}
pub mod sim_boss_state {
    pub const AIMS: u32 = 1;
    pub const CHARGES: u32 = 2;
    pub const LIFTS: u32 = 5;
    pub const CARRIES: u32 = 6;
}
pub mod sim_boss_news {
    pub const SLAMS: u32 = 1;
    pub const DROPS: u32 = 2;
    pub const HURT: u32 = 3;
    pub const FALLS: u32 = 4;
}
pub mod sim_wheel_news {
    pub const HURT: u32 = 0;
    pub const BREAKS: u32 = 1;
    pub const LANDS: u32 = 2;
    pub const CRASHES: u32 = 3;
    pub const SPLASHES: u32 = 4;
}
pub mod arena {
    pub const NEON_MILE: u32 = 2;
    pub const DRYDOCK: u32 = 3;
    pub const GLADEPORT: u32 = 4;
}
pub mod car {
    pub const KINDS: u32 = 8;
}
pub mod game_sound {
    pub const EYE: u32 = 0;
    pub const TARGET: u32 = 3;
    pub const WATCHED: u32 = 6;
    pub const CARS: u32 = 7;
    pub const SHOT: u32 = 87;
    pub const SHOTS: u32 = 6;
    pub const FIRE: u32 = 141;
    pub const WHEEL: u32 = 145;
    pub const ARENA: u32 = 150;
    pub const TRAM: u32 = 151;
    pub const CRANE: u32 = 151;
    pub const STORM: u32 = 151;
    pub const WAITS: u32 = 160;
    pub const BOSS: u32 = 161;
    pub const COUNT: u32 = 169;
}
pub mod game_sound_boss {
    pub const STATE: u32 = 0;
    pub const AT: u32 = 1;
    pub const VELOCITY: u32 = 4;
    pub const LEFT: u32 = 7;
}
pub mod game_sound_storm {
    pub const AT: u32 = 0;
    pub const ON: u32 = 3;
    pub const STRIKES: u32 = 4;
    pub const WAY: u32 = 5;
    pub const UNTIL: u32 = 6;
    pub const BLOWS: u32 = 7;
    pub const RAIN: u32 = 8;
}
pub mod game_sound_crane {
    pub const AT: u32 = 0;
    pub const UNTIL: u32 = 3;
    pub const HOLDS: u32 = 4;
}
pub mod game_sound_tram {
    pub const GATE: u32 = 0;
    pub const NOSE: u32 = 1;
    pub const TAIL: u32 = 2;
    pub const UNTIL: u32 = 3;
    pub const SPEED: u32 = 4;
}
pub mod game_sound_wheel {
    pub const AT: u32 = 0;
    pub const THERE: u32 = 3;
    pub const ROLLS: u32 = 4;
}
pub mod game_sound_car {
    pub const AT: u32 = 0;
    pub const VELOCITY: u32 = 3;
    pub const KIND: u32 = 6;
    pub const SPEED: u32 = 7;
    pub const DRIVE: u32 = 8;
    pub const BOOST: u32 = 9;
    pub const WHEELS: u32 = 10;
    pub const SLIP_FRONT: u32 = 11;
    pub const SLIP_BACK: u32 = 12;
    pub const TREAD: u32 = 13;
    pub const SURFACE: u32 = 14;
    pub const SCRAPE: u32 = 15;
    pub const SCRAPE_ON: u32 = 16;
    pub const SUNK: u32 = 17;
    pub const HORN: u32 = 18;
    pub const WATER: u32 = 19;
    pub const SIZE: u32 = 20;
}
pub mod game_sound_shot {
    pub const KIND: u32 = 0;
    pub const SLOT: u32 = 1;
    pub const AT: u32 = 2;
    pub const VELOCITY: u32 = 5;
    pub const CLOSE: u32 = 8;
    pub const SIZE: u32 = 9;
}
pub mod game_sound_of {
    pub const WOOD: u32 = 0;
    pub const CONCRETE: u32 = 1;
    pub const METAL: u32 = 2;
    pub const SAND: u32 = 3;
    pub const CAR: u32 = 4;
    pub const CRATE: u32 = 5;
    pub const BARREL: u32 = 6;
    pub const BALL: u32 = 7;
    pub const BIN: u32 = 8;
    pub const PANEL: u32 = 9;
    pub const BUMPER: u32 = 10;
    pub const TYRE: u32 = 11;
}
// bridge.h mirror: end
