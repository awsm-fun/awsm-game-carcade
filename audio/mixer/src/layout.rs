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
    pub const CARS: u32 = 30;
    pub const SOUND: u32 = 74;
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
}
pub mod game_cue {
    pub const CAR: u32 = 0;
    pub const OTHER: u32 = 1;
    pub const NORMAL: u32 = 2;
    pub const MADE_OF: u32 = 5;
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
pub mod sim_how {
    pub const SKYROCKET: u32 = 7;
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
    pub const SAVED: u32 = 12;
    pub const PARRY: u32 = 13;
    pub const WRECK: u32 = 14;
    pub const POINTS: u32 = 15;
    pub const PICKUP: u32 = 16;
    pub const PHASE: u32 = 17;
    pub const ZAP: u32 = 18;
    pub const STICK: u32 = 19;
    pub const SNAP: u32 = 20;
}
pub mod game_sound {
    pub const EYE: u32 = 0;
    pub const TARGET: u32 = 3;
    pub const WATCHED: u32 = 6;
    pub const CARS: u32 = 7;
    pub const SHOT: u32 = 79;
    pub const SHOTS: u32 = 6;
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
    pub const SIZE: u32 = 18;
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
}
// bridge.h mirror: end
