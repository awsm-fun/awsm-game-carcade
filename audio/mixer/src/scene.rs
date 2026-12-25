//! A match for the tests, as the page would tell of it.

use crate::director::Cue;
use crate::layout::{
    arena, game_hud, game_hud_car, game_sound, game_sound_boss, game_sound_car, game_sound_shot,
    sim_boss, sim_boss_state, sim_phase, sim_weapon,
};
use crate::mixer::message;
use crate::voices::V3;

/// Where a number of a car or of a thing in the air is.
pub fn car_at(car: usize, number: u32) -> usize {
    (game_hud::SOUND + game_sound::CARS + number) as usize + car * game_sound_car::SIZE as usize
}
pub fn shot_at(shot: usize, number: u32) -> usize {
    (game_hud::SOUND + game_sound::SHOT + number) as usize + shot * game_sound_shot::SIZE as usize
}

/// A match that runs: I am car 0 and look along +Z, the others are 20 m away.
pub fn hud(screen: u32) -> Vec<f32> {
    let mut hud = vec![0.0; game_hud::COUNT as usize];
    hud[game_hud::SCREEN as usize] = screen as f32;
    hud[game_hud::PHASE as usize] = sim_phase::PLAY as f32;
    hud[game_hud::CLOCK as usize] = 100.0;
    hud[game_hud::HEALTH as usize] = 1.0;
    hud[game_hud::LEADER as usize] = -1.0;
    let sound = game_hud::SOUND as usize;
    hud[sound + 1] = 3.0;
    hud[sound + 2] = -6.0;
    hud[sound + game_sound::TARGET as usize + 1] = 1.0;
    for (car, at) in [[0.0, 0.0], [20.0, 0.0], [-20.0, 0.0], [0.0, 90.0]]
        .into_iter()
        .enumerate()
    {
        let health = game_hud::CARS + car as u32 * game_hud_car::SIZE + game_hud_car::HEALTH;
        hud[health as usize] = 1.0;
        hud[car_at(car, game_sound_car::AT)] = at[0];
        hud[car_at(car, game_sound_car::AT) + 2] = at[1];
        hud[car_at(car, game_sound_car::WHEELS)] = 1.0;
    }
    hud
}

/// The same with everybody busy: they pull, slide and scrape, and one of each weapon flies,
/// the tram comes by, and a boss is there.
pub fn busy(screen: u32) -> Vec<f32> {
    let mut hud = hud(screen);
    for car in 0..4 {
        let mut set = |number, value| hud[car_at(car, number)] = value;
        let far = car as f32;
        set(game_sound_car::VELOCITY + 2, 18.0 + far);
        set(game_sound_car::SPEED, 18.0 + far);
        set(game_sound_car::TREAD, 19.0 + far);
        set(game_sound_car::DRIVE, 1.0);
        set(game_sound_car::BOOST, (car % 2) as f32);
        set(game_sound_car::SLIP_BACK, 4.0 * far);
        set(game_sound_car::SURFACE, far);
        set(game_sound_car::SCRAPE, 5.0 * far);
        set(game_sound_car::SCRAPE_ON, far);
        set(game_sound_car::WATER, 10.0 * far - 0.5);
    }
    // The tram is beside me.
    let tram = (game_hud::SOUND + game_sound::TRAM) as usize;
    hud[tram..tram + 5].copy_from_slice(&[60.0, -10.0, 14.0, -3.0, -24.0]);
    // And the claw comes down on me.
    hud[game_hud::BOSS as usize] = sim_boss::CLAW as f32;
    hud[game_hud::BOSS_HERE as usize] = 1.0;
    let boss = (game_hud::SOUND + game_sound::BOSS) as usize;
    hud[boss + game_sound_boss::STATE as usize] = sim_boss_state::AIMS as f32;
    hud[boss + game_sound_boss::AT as usize + 1] = 6.0;
    hud[boss + game_sound_boss::VELOCITY as usize] = 18.0;
    hud[boss + game_sound_boss::LEFT as usize] = 0.4;
    let flying = [
        sim_weapon::ROCKET,
        sim_weapon::SEEKER,
        sim_weapon::PINBALL,
        sim_weapon::REMOTE,
        sim_weapon::SKYROCKET,
    ];
    for (shot, weapon) in flying.into_iter().enumerate() {
        hud[shot_at(shot, game_sound_shot::KIND)] = weapon as f32 + 1.0;
        hud[shot_at(shot, game_sound_shot::SLOT)] = shot as f32;
        hud[shot_at(shot, game_sound_shot::AT)] = 5.0 * (shot as f32 - 1.0);
        hud[shot_at(shot, game_sound_shot::VELOCITY) + 2] = 40.0;
        hud[shot_at(shot, game_sound_shot::CLOSE)] = 0.5;
    }
    hud
}

/// The same in the Drydock: something hangs from the crane, and it comes down once more.
pub fn hang(hud: &mut [f32]) {
    let sound = game_hud::SOUND as usize;
    hud[sound + game_sound::ARENA as usize] = arena::DRYDOCK as f32;
    let crane = sound + game_sound::CRANE as usize;
    hud[crane..crane + 5].copy_from_slice(&[4.0, 6.0, 4.0, 0.5, 2.0]);
}

/// And in Gladeport: the storm blows, and its lightning is on me.
pub fn storm(hud: &mut [f32]) {
    let sound = game_hud::SOUND as usize;
    hud[sound + game_sound::ARENA as usize] = arena::GLADEPORT as f32;
    let storm = sound + game_sound::STORM as usize;
    let news = [0.0, 1.0, 0.0, 1.0, 1.5, 2.8, 0.0, 2.5, 1.0];
    hud[storm..storm + news.len()].copy_from_slice(&news);
}

pub fn cue(kind: u32, car: i32, value: f32, at: V3) -> Cue {
    Cue {
        kind,
        value,
        at,
        more: [car as f32, -1.0, 0.0, 1.0, 0.0, 0.0],
    }
}

/// As dom/audio.js sends them.
pub fn frame_message(hud: &[f32]) -> Vec<f32> {
    [&[message::FRAME as f32], hud].concat()
}
pub fn cue_message(cue: &Cue) -> Vec<f32> {
    let head = [message::CUE as f32, cue.kind as f32, cue.value];
    [&head[..], &cue.at, &cue.more].concat()
}
