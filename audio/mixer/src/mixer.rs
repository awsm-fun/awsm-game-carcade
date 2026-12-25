//! Runs the voices, puts each of them around you, and mixes.
//!
//! **Direction** is left and right by equal power, as Web Audio's panner does it for a
//! stereo sound: what is in front of you keeps its width. How loud, how dull and how high
//! something is from there, the director tells the voice itself.

use awsm_audio_worklet::{ParamDesc, Params, Processor};
use dsp::settle;

use crate::director::{Cue, Director};
use crate::voices::{Bus, Family, Stage, Voice, BUSES, FAMILIES, V3};

/// Samples at a time, as the browser asks for them.
pub const BLOCK: usize = 128;
pub type Sides = [[f32; BLOCK]; 2];

/// The first number of a message says what it is; dom/audio.js has the same ones.
pub mod message {
    /// All the game's numbers, once a frame.
    pub const FRAME: u32 = 0;
    /// An event: sim_event_type, its value, where (3), GAME_CUE_* (6).
    pub const CUE: u32 = 1;
    /// A button of the page: see `button`.
    pub const BUTTON: u32 = 2;
    /// The settings, each 0 .. 1: everything, effects, engines, music.
    pub const VOLUMES: u32 = 3;
    /// The game is gone and another one may come, or nobody looks at the page.
    pub const FORGET: u32 = 4;
}

/// What a button of the page did; dom/audio.js has the same ones.
pub mod button {
    pub const MOVE: u32 = 0;
    pub const CHOOSE: u32 = 1;
    pub const BACK: u32 = 2;
}

trait Runs {
    fn run(&mut self, out: &mut Sides, values: &[f32]);
}
impl<P: Processor> Runs for P {
    fn run(&mut self, out: &mut Sides, values: &[f32]) {
        let [left, right] = out;
        self.process(
            &[],
            &mut [&mut left[..], &mut right[..]],
            &Params { values },
        );
    }
}

fn make(family: Family, sr: f32) -> Box<dyn Runs> {
    match family {
        Family::Engine => Box::new(engine::Engine::new(sr)),
        Family::Road => Box::new(road::Road::new(sr)),
        Family::Impact => Box::new(impact::Impact::new(sr)),
        Family::Weapon => Box::new(weapon::Weapon::new(sr)),
        Family::Flight => Box::new(flight::Flight::new(sr)),
        Family::Place => Box::new(place::Place::new(sr)),
        Family::Interface => Box::new(interface::Interface::new(sr)),
        Family::Music => Box::new(music::Music::new(sr)),
        Family::Wheel => Box::new(wheel::Wheel::new(sr)),
        Family::Tram => Box::new(tram::Tram::new(sr)),
        Family::Crane => Box::new(crane::Crane::new(sr)),
        Family::Storm => Box::new(storm::Storm::new(sr)),
        Family::Water => Box::new(water::Water::new(sr)),
        Family::Claw => Box::new(claw::Claw::new(sr)),
        Family::Runaway => Box::new(runaway::Runaway::new(sr)),
    }
}

struct Playing {
    runs: Box<dyn Runs>,
    params: &'static [ParamDesc],
    values: Vec<f32>,
    at: V3,
    /// Something new starts, at once where it is.
    jump: bool,
    /// left to left, right to left, left to right, right to right
    pan: [f32; 4],
}

struct Voices {
    families: Vec<Vec<Playing>>,
    ear: V3,
    ahead: V3,
}

impl Stage for Voices {
    fn set(&mut self, voice: Voice, param: &'static str, value: f32) {
        let v = &mut self.families[voice.family as usize][voice.index];
        let Some(i) = v.params.iter().position(|p| p.name == param) else {
            return;
        };
        let limits = &v.params[i];
        // What isn't a number changes nothing.
        if value.is_finite() {
            v.jump |= (param == "trigger" || param == "live") && value != v.values[i];
            v.values[i] = value.clamp(limits.min, limits.max);
        }
    }
    fn place(&mut self, voice: Voice, at: V3) {
        if !sound(at) {
            return;
        }
        self.families[voice.family as usize][voice.index].at = at;
    }
    fn listen(&mut self, at: V3, ahead: V3) {
        if !sound(at) || !sound(ahead) {
            return;
        }
        self.ear = at;
        self.ahead = ahead;
    }
}

/// A place there can be.
fn sound(at: V3) -> bool {
    at.iter().all(|x| x.is_finite())
}

/// How the two sides of a sound at `at` go to your ears.
fn pan(ear: V3, ahead: V3, at: V3) -> [f32; 4] {
    let to = [at[0] - ear[0], at[2] - ear[2]];
    let right = to[1] * ahead[0] - to[0] * ahead[2];
    let front = to[0] * ahead[0] + to[1] * ahead[2];
    let quarter = std::f32::consts::FRAC_PI_2;
    let mut turned = if right == 0.0 && front == 0.0 {
        0.0
    } else {
        right.atan2(front)
    };
    // Behind you is as far aside as in front of you.
    if turned.abs() > quarter {
        turned = turned.signum() * 2.0 * quarter - turned;
    }
    if turned <= 0.0 {
        let (sin, cos) = (turned + quarter).sin_cos();
        [1.0, cos, 0.0, sin]
    } else {
        let (sin, cos) = turned.sin_cos();
        [cos, 0.0, sin, 1.0]
    }
}

pub struct Mixer {
    sr: f32,
    samples: u64,
    director: Director,
    voices: Voices,
    /// As set, and as they are now: they never jump.
    volumes: [f32; BUSES],
    now: [f32; BUSES],
    everything: f32,
    master: master::Master,
}

impl Mixer {
    pub fn new(sr: f32) -> Self {
        let playing = |spec: &crate::voices::FamilySpec| Playing {
            runs: make(spec.family, sr),
            params: spec.params,
            // Nothing sounds before it was told how loud.
            values: spec
                .params
                .iter()
                .map(|p| if p.name == "gain" { 0.0 } else { p.default })
                .collect(),
            at: [0.0; 3],
            jump: true,
            pan: [1.0, 0.0, 0.0, 1.0],
        };
        Mixer {
            sr,
            samples: 0,
            director: Director::default(),
            voices: Voices {
                families: FAMILIES
                    .iter()
                    .map(|f| (0..f.voices).map(|_| playing(f)).collect())
                    .collect(),
                ear: [0.0; 3],
                ahead: [0.0, 0.0, 1.0],
            },
            volumes: [1.0; BUSES],
            now: [1.0; BUSES],
            everything: 1.0,
            master: master::Master::new(sr),
        }
    }

    pub fn director(&self) -> &Director {
        &self.director
    }

    /// A message of the page: see [`message`]. One that is too short is ignored.
    pub fn tell(&mut self, numbers: &[f32]) {
        let Some((kind, rest)) = numbers.split_first() else {
            return;
        };
        match *kind as u32 {
            message::FRAME => {
                let now = (self.samples as f64 / self.sr as f64) as f32;
                self.director.frame(&mut self.voices, rest, now);
            }
            message::CUE => {
                let [kind, value, x, y, z, more @ ..] = rest else {
                    return;
                };
                let Some(more) = more.first_chunk::<6>() else {
                    return;
                };
                // It would keep a voice for ever.
                if !rest.iter().all(|x| x.is_finite()) {
                    return;
                }
                let cue = Cue {
                    kind: *kind as u32,
                    value: *value,
                    at: [*x, *y, *z],
                    more: *more,
                };
                self.director.cue(&mut self.voices, &cue);
            }
            message::BUTTON => {
                let kind = match rest.first().map(|x| *x as u32) {
                    Some(button::MOVE) => interface::Kind::Move,
                    Some(button::CHOOSE) => interface::Kind::Choose,
                    Some(button::BACK) => interface::Kind::Back,
                    _ => return,
                };
                self.director.say(&mut self.voices, kind, 1.0);
            }
            message::VOLUMES => {
                let Some([all, effects, engines, music]) = rest.first_chunk() else {
                    return;
                };
                let set = |volume: &mut f32, x: &f32| {
                    // What isn't a number changes nothing.
                    if x.is_finite() {
                        // As loudness is heard, half way is a quarter of the pressure.
                        *volume = x.clamp(0.0, 1.0).powi(2);
                    }
                };
                set(&mut self.everything, all);
                set(&mut self.volumes[Bus::Effects as usize], effects);
                set(&mut self.volumes[Bus::Engines as usize], engines);
                set(&mut self.volumes[Bus::Music as usize], music);
            }
            message::FORGET => self.director.leave(&mut self.voices),
            _ => {}
        }
    }

    /// The next block. `watch` sees every voice's part, for measuring.
    pub fn run(
        &mut self,
        left: &mut [f32; BLOCK],
        right: &mut [f32; BLOCK],
        mut watch: impl FnMut(Family, usize, &Sides),
    ) {
        self.samples += BLOCK as u64;
        let toward = 1.0 - (-(BLOCK as f32) / (0.015 * self.sr)).exp();
        let mut mix: Sides = [[0.0; BLOCK]; 2];
        let before = self.now;
        for (now, to) in self.now.iter_mut().zip(self.volumes) {
            *now = settle(*now + toward * (to - *now));
        }
        let volume = |bus: Bus, i: usize| {
            let (a, b) = (before[bus as usize], self.now[bus as usize]);
            a + (b - a) * i as f32 / BLOCK as f32
        };

        for (spec, family) in FAMILIES.iter().zip(self.voices.families.iter_mut()) {
            for (index, v) in family.iter_mut().enumerate() {
                let mut out: Sides = [[0.0; BLOCK]; 2];
                v.runs.run(&mut out, &v.values);
                // Most voices are silent most of the time.
                if silent(&out) {
                    v.jump = true;
                    watch(spec.family, index, &out);
                    continue;
                }
                if spec.placed {
                    let to = pan(self.voices.ear, self.voices.ahead, v.at);
                    let from = if v.jump { to } else { v.pan };
                    v.jump = false;
                    for (p, (from, to)) in v.pan.iter_mut().zip(from.iter().zip(to)) {
                        *p = settle(from + toward * (to - from));
                    }
                    let [l, r] = &mut out;
                    for (i, (l, r)) in l.iter_mut().zip(r.iter_mut()).enumerate() {
                        let t = i as f32 / BLOCK as f32;
                        let g = |n: usize| from[n] + (v.pan[n] - from[n]) * t;
                        (*l, *r) = (*l * g(0) + *r * g(1), *l * g(2) + *r * g(3));
                    }
                }
                for (side, out) in mix.iter_mut().zip(&out) {
                    for (i, (sum, x)) in side.iter_mut().zip(out).enumerate() {
                        *sum += x * volume(spec.bus, i);
                    }
                }
                watch(spec.family, index, &out);
            }
        }
        self.director.played();
        let [l, r] = &mix;
        self.master.process(
            &[&l[..], &r[..]],
            &mut [&mut left[..], &mut right[..]],
            &Params {
                values: &[self.everything],
            },
        );
    }
}

/// Exactly nothing on both sides.
fn silent(sides: &Sides) -> bool {
    let bits = |side: &[f32; BLOCK]| side.iter().fold(0, |all, x| all | x.to_bits());
    // Without the sign: there are two zeros.
    (bits(&sides[0]) | bits(&sides[1])) << 1 == 0
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::layout::{game_cue, game_hud, game_screen, game_sound};
    use crate::layout::{game_sound_car, game_sound_shot};
    use crate::layout::{sim_boss, sim_event, sim_shot, sim_weapon};
    use crate::scene::{busy, car_at, cue, cue_message, frame_message, hang, hud, shot_at, storm};

    fn hears(at: V3) -> (f32, f32) {
        let g = pan([0.0; 3], [0.0, 0.0, 1.0], at);
        (g[0] + g[1], g[2] + g[3])
    }

    #[test]
    fn right_is_right() {
        // Looking along +Z, with Y up, +X is on the left.
        let (l, r) = hears([5.0, 0.0, 0.0]);
        assert!(l > 1.0 && r < 0.001, "{l} {r}");
        let (l, r) = hears([-5.0, 0.0, 0.0]);
        assert!(r > 1.0 && l < 0.001, "{l} {r}");
        for ahead in [5.0, -5.0] {
            let (l, r) = hears([0.0, 0.0, ahead]);
            assert!(
                (l - 1.0).abs() < 0.001 && (r - 1.0).abs() < 0.001,
                "{l} {r}"
            );
        }
        let (l, r) = hears([0.0; 3]);
        assert!(
            (l - 1.0).abs() < 0.001 && (r - 1.0).abs() < 0.001,
            "{l} {r}"
        );
    }

    /// The loudest sample that comes out. All of them have to be numbers.
    fn loudest(mixer: &mut Mixer, blocks: usize) -> f32 {
        parts(mixer, blocks).0
    }

    /// That, and the loudest of each family.
    fn parts(mixer: &mut Mixer, blocks: usize) -> (f32, [f32; FAMILIES.len()]) {
        let peak = |most: f32, sides: &Sides, what: &str| {
            sides.iter().flatten().fold(most, |most, x| {
                assert!(x.is_finite(), "{what}: {x}");
                most.max(x.abs())
            })
        };
        let (mut all, mut each) = (0.0, [0.0; FAMILIES.len()]);
        for _ in 0..blocks {
            let [mut l, mut r] = [[0.0; BLOCK]; 2];
            mixer.run(&mut l, &mut r, |family, _, out| {
                let family = family as usize;
                each[family] = peak(each[family], out, FAMILIES[family].name);
            });
            all = peak(all, &[l, r], "all");
        }
        (all, each)
    }

    #[test]
    fn it_is_silent_until_something_happens_and_when_it_is_turned_off() {
        let mut mixer = Mixer::new(48_000.0);
        assert_eq!(loudest(&mut mixer, 50), 0.0);
        mixer.tell(&[message::BUTTON as f32, 1.0]);
        assert!(loudest(&mut mixer, 50) > 0.01);
        mixer.tell(&[message::VOLUMES as f32, 1.0, 0.0, 1.0, 1.0]);
        loudest(&mut mixer, 200);
        mixer.tell(&[message::BUTTON as f32, 1.0]);
        assert!(loudest(&mut mixer, 50) < 1.0e-4);
        // Nothing at all, and not nearly nothing.
        loudest(&mut mixer, 200);
        assert_eq!(mixer.now[Bus::Effects as usize], 0.0);
    }

    #[test]
    fn nonsense_does_no_harm() {
        let mut mixer = Mixer::new(48_000.0);
        for bad in [f32::NAN, f32::INFINITY, -f32::INFINITY, -1.0e30] {
            for kind in 0..7 {
                mixer.tell(&[]);
                mixer.tell(&[kind as f32]);
                mixer.tell(&[kind as f32, bad, f32::INFINITY]);
                mixer.tell(&vec![bad; 300]);
                let mut long = vec![bad; 300];
                long[0] = kind as f32;
                mixer.tell(&long);
                loudest(&mut mixer, 2);
            }
        }
        // Then it goes on as if nothing had been.
        mixer.tell(&[message::VOLUMES as f32, 1.0, 1.0, 1.0, 1.0]);
        let (all, each) = play(&mut mixer);
        assert!(all > 0.1, "{all}");
        for (family, peak) in FAMILIES.iter().zip(each) {
            assert!(peak > HEARD, "{}: {peak}", family.name);
        }
    }

    #[test]
    fn nothing_is_nothing_and_everything_else_is_not() {
        let mut out: Sides = [[0.0; BLOCK]; 2];
        out[1][3] = -0.0;
        assert!(silent(&out));
        out[1][BLOCK - 1] = 1.0e-30;
        assert!(!silent(&out));
    }

    #[test]
    fn the_music_has_a_volume_of_its_own() {
        let after = |music: f32| {
            let mut mixer = Mixer::new(48_000.0);
            mixer.tell(&[message::VOLUMES as f32, 1.0, 0.0, 0.0, music]);
            loudest(&mut mixer, 400);
            mixer.tell(&frame_message(&busy(game_screen::PLAY)));
            loudest(&mut mixer, 1500)
        };
        assert!(after(1.0) > 0.01, "only the music is on");
        assert!(after(0.0) < 1.0e-4, "nothing is on");
    }

    #[test]
    fn a_volume_that_is_no_number_changes_nothing() {
        let mut mixer = Mixer::new(48_000.0);
        let volumes = [message::VOLUMES as f32, 1.0, 1.0, 0.0, 1.0];
        mixer.tell(&volumes);
        mixer.tell(&[volumes[0], f32::NAN, f32::NAN, f32::INFINITY, f32::NAN]);
        assert_eq!(mixer.everything, 1.0);
        assert_eq!(mixer.volumes, [1.0, 0.0, 1.0]);
        mixer.tell(&[message::BUTTON as f32, 1.0]);
        assert!(loudest(&mut mixer, 50) > 0.01);
    }

    #[test]
    fn an_event_that_is_no_number_keeps_no_voice() {
        for (value, x) in [(f32::INFINITY, 3.0), (f32::NAN, 3.0), (6.0, f32::NAN)] {
            let mut mixer = Mixer::new(48_000.0);
            mixer.tell(&frame_message(&busy(game_screen::PLAY)));
            for _ in 0..20 {
                mixer.tell(&cue_message(&cue(
                    sim_event::EXPLODE,
                    1,
                    value,
                    [x, 0.0, 0.0],
                )));
            }
            parts(&mut mixer, 700);
            mixer.tell(&frame_message(&busy(game_screen::PLAY)));
            mixer.tell(&cue_message(&cue(
                sim_event::EXPLODE,
                1,
                6.0,
                [3.0, 0.0, 0.0],
            )));
            let weapon = parts(&mut mixer, 50).1[Family::Weapon as usize];
            assert!(weapon > 0.1, "{value} {x}: {weapon}");
        }
    }

    /// -50 dB: what every family has to reach.
    const HEARD: f32 = 0.003;

    /// How many kinds of event the game has.
    const EVENTS: usize = sim_event::BOLT as usize + 1;

    /// Three seconds in which everything there is happens.
    fn play(mixer: &mut Mixer) -> (f32, [f32; FAMILIES.len()]) {
        let (mut all, mut each) = (0.0f32, [0.0f32; FAMILIES.len()]);
        let mut hud = busy(game_screen::PLAY);
        for frame in 0..9 * EVENTS {
            // The tram in one of the rounds, the crane in the next, and then the storm.
            if frame == 3 * EVENTS {
                hang(&mut hud);
            } else if frame == 6 * EVENTS {
                storm(&mut hud);
            }
            // One boss after the other.
            let bosses = [sim_boss::CLAW, sim_boss::RUNAWAY];
            hud[game_hud::BOSS as usize] = bosses[frame / 3 / EVENTS % 2] as f32;
            mixer.tell(&frame_message(&hud));
            let near = [3.0, 0.0, 4.0];
            let mut happens = |kind: u32, value: f32, other: i32, made_of: u32| {
                let mut cue = cue(kind, (frame % 4) as i32, value, near);
                cue.more[game_cue::OTHER as usize] = other as f32;
                cue.more[game_cue::MADE_OF as usize] = made_of as f32;
                mixer.tell(&cue_message(&cue));
            };
            if frame % 6 == 0 {
                happens(sim_event::SHOT, 20.0, -1, frame as u32 / 6 % 9);
            }
            // The others in turn, each with other numbers the next time.
            if frame % 3 == 1 {
                let (kind, round) = ((frame / 3 % EVENTS) as u32, frame / 3 / EVENTS);
                let other = round as i32;
                let value = [2.0, 7.0, 16.0][round];
                happens(kind, value, other, frame as u32 % 12);
            }
            let (a, e) = parts(mixer, 6);
            all = all.max(a);
            for (most, x) in each.iter_mut().zip(e) {
                *most = most.max(x);
            }
        }
        (all, each)
    }

    #[test]
    fn every_weapon_is_heard() {
        // Fired, or what it does then. A rival does it, beside me.
        let events = [
            (sim_event::LAUNCH, sim_weapon::ROCKET, 0.0),
            (sim_event::LAUNCH, sim_weapon::SEEKER, 0.0),
            (sim_event::LAUNCH, sim_weapon::PINBALL, 0.0),
            (sim_event::LAUNCH, sim_weapon::GUM, 0.0),
            (sim_event::LAUNCH, sim_weapon::REMOTE, 0.0),
            (sim_event::LAUNCH, sim_weapon::SKYROCKET, 0.0),
            (sim_event::ZAP, 2, 12.0),
            (sim_event::STICK, 2, sim_weapon::GUM as f32),
            (sim_event::STICK, 2, sim_weapon::REMOTE as f32),
            (sim_event::SNAP, 2, 0.0),
            (sim_event::SPECIAL, 0, 0.0),
            (sim_event::SPECIAL, 1, 0.0),
            (sim_event::SPECIAL, 2, 0.0),
            (sim_event::SPECIAL, 3, 0.0),
            (sim_event::HOOK, 2, 0.0),
            (sim_event::LOOSE, 2, 0.0),
            (sim_event::BALL, 2, 9.0),
        ];
        for (kind, other, value) in events {
            let mut mixer = Mixer::new(48_000.0);
            mixer.tell(&frame_message(&hud(game_screen::PLAY)));
            parts(&mut mixer, 100);
            mixer.tell(&frame_message(&hud(game_screen::PLAY)));
            let mut cue = cue(kind, 1, value, [4.0, 0.0, 3.0]);
            cue.more[game_cue::OTHER as usize] = other as f32;
            mixer.tell(&cue_message(&cue));
            let weapon = parts(&mut mixer, 40).1[Family::Weapon as usize];
            assert!(weapon > 0.03, "{kind} {other} {value}: {weapon}");
        }
        // In the air, but for gum and lightning.
        for (weapon, heard) in [
            (sim_weapon::ROCKET, true),
            (sim_weapon::SEEKER, true),
            (sim_weapon::PINBALL, true),
            (sim_weapon::GUM, false),
            (sim_weapon::ZAPPER, false),
            (sim_weapon::REMOTE, true),
            (sim_weapon::SKYROCKET, true),
            (sim_shot::PIP, true),
            (sim_shot::HOOK, true),
        ] {
            let mut mixer = Mixer::new(48_000.0);
            let mut numbers = hud(game_screen::PLAY);
            numbers[shot_at(0, game_sound_shot::KIND)] = weapon as f32 + 1.0;
            numbers[shot_at(0, game_sound_shot::AT)] = 4.0;
            mixer.tell(&frame_message(&numbers));
            let flight = parts(&mut mixer, 200).1[Family::Flight as usize];
            assert_eq!(flight > HEARD, heard, "{weapon}: {flight}");
        }
    }

    #[test]
    fn every_family_is_heard_and_a_pause_is_silent() {
        let mut mixer = Mixer::new(48_000.0);
        let (all, each) = play(&mut mixer);
        for (family, peak) in FAMILIES.iter().zip(each) {
            assert!(peak > HEARD, "{}: {peak}", family.name);
        }
        assert!(all > 0.1 && all <= master::CEILING + 1.0e-4, "{all}");

        // In a pause only the chimes ring out.
        mixer.tell(&frame_message(&busy(game_screen::PAUSED)));
        parts(&mut mixer, 2);
        let (_, each) = parts(&mut mixer, 2);
        for (family, peak) in FAMILIES.iter().zip(each) {
            if family.family != Family::Interface {
                assert!(peak < 1.0e-6, "{}: {peak}", family.name);
            }
        }
        parts(&mut mixer, 1000);
        assert_eq!(parts(&mut mixer, 10), (0.0, [0.0; FAMILIES.len()]));
    }

    #[test]
    fn after_a_pause_the_world_comes_back_softly_but_a_blow_at_once() {
        let mut mixer = Mixer::new(48_000.0);
        // How loud road, place and a shot are in the first 16 ms after it.
        let mut resume = |pause: bool| {
            play(&mut mixer);
            if pause {
                // Nobody has to tell it anything while it lasts.
                mixer.tell(&frame_message(&busy(game_screen::PAUSED)));
                parts(&mut mixer, 400);
            } else {
                parts(&mut mixer, 1000);
            }
            mixer.tell(&frame_message(&busy(game_screen::PLAY)));
            let shot = cue(sim_event::SHOT, 0, 20.0, [0.0; 3]);
            mixer.tell(&cue_message(&shot));
            let (_, each) = parts(&mut mixer, 6);
            for _ in 0..20 {
                mixer.tell(&frame_message(&busy(game_screen::PLAY)));
                parts(&mut mixer, 6);
            }
            let (_, later) = parts(&mut mixer, 40);
            let of = |family: Family| (each[family as usize], later[family as usize]);
            (of(Family::Road), of(Family::Place), of(Family::Weapon))
        };
        let [on, paused] = [false, true].map(&mut resume);
        for ((on, _), (first, later)) in [(on.0, paused.0), (on.1, paused.1)] {
            assert!(first < 0.1 * on, "{first} {on}");
            assert!(later > 0.4 * on, "{later} {on}");
        }
        assert!(paused.2 .0 > 0.7 * on.2 .0, "{paused:?} {on:?}");

        // At 40 m/s most of it is wind.
        let mut fast = busy(game_screen::PLAY);
        for number in [
            game_sound_car::VELOCITY + 2,
            game_sound_car::SPEED,
            game_sound_car::TREAD,
        ] {
            fast[car_at(0, number)] = 40.0;
        }
        // The loudest of so many frames.
        let drive = |mixer: &mut Mixer, frames: usize| {
            (0..frames).fold(0.0f32, |most, _| {
                mixer.tell(&frame_message(&fast));
                most.max(parts(mixer, 6).1[Family::Road as usize])
            })
        };
        drive(&mut mixer, 60);
        let on = drive(&mut mixer, 30);
        mixer.tell(&frame_message(&busy(game_screen::PAUSED)));
        parts(&mut mixer, 400);
        let first = drive(&mut mixer, 2);
        let later = drive(&mut mixer, 50);
        assert!(
            first < 0.15 * on && later > 0.6 * on,
            "{first} {later} {on}"
        );

        // The tyres' voice also plays the landings.
        let mut lands = |pause: bool| {
            if pause {
                mixer.tell(&frame_message(&busy(game_screen::PAUSED)));
            }
            parts(&mut mixer, 1000);
            mixer.tell(&frame_message(&hud(game_screen::PLAY)));
            mixer.tell(&cue_message(&cue(sim_event::LAND, 0, 9.0, [0.0; 3])));
            parts(&mut mixer, 12).1[Family::Road as usize]
        };
        let [on, paused] = [false, true].map(&mut lands);
        assert!(on > 0.05 && paused > 0.8 * on, "{paused} {on}");
    }

    /// Two ways to stop the world: the pause menu, and nobody looks at the page.
    const STOPS: [&[f32]; 2] = [&[], &[message::FORGET as f32]];
    fn stop(mixer: &mut Mixer, how: &[f32], hud: &[f32], blocks: usize) {
        if how.is_empty() {
            let mut paused = hud.to_vec();
            paused[game_hud::SCREEN as usize] = game_screen::PAUSED as f32;
            mixer.tell(&frame_message(&paused));
        } else {
            mixer.tell(how);
        }
        parts(mixer, blocks);
    }

    /// What the place and its people play, for so many blocks.
    fn place(mixer: &mut Mixer, blocks: usize) -> Vec<f32> {
        let mut all = Vec::new();
        for _ in 0..blocks {
            let [mut l, mut r] = [[0.0; BLOCK]; 2];
            mixer.run(&mut l, &mut r, |family, _, out| {
                if family == Family::Place {
                    all.extend(out.iter().flatten());
                }
            });
        }
        all
    }

    fn wreck(car: i32, by: i32) -> Vec<f32> {
        let mut wreck = cue(sim_event::WRECK, car, 0.0, [9.0, 0.0, 0.0]);
        wreck.more[game_cue::OTHER as usize] = by as f32;
        cue_message(&wreck)
    }

    #[test]
    fn the_crowd_shouts_about_the_best_of_what_happens_at_once() {
        let after = |wrecks: &[(i32, i32)]| {
            let mut mixer = Mixer::new(48_000.0);
            mixer.tell(&frame_message(&hud(game_screen::PLAY)));
            place(&mut mixer, 100);
            mixer.tell(&frame_message(&hud(game_screen::PLAY)));
            for (car, by) in wrecks {
                mixer.tell(&wreck(*car, *by));
            }
            place(&mut mixer, 400)
        };
        let (mine, rivals, myself) = ((2, 0), (3, 1), (0, 0));
        let cheer = after(&[mine]);
        assert!(cheer != after(&[rivals]) && cheer != after(&[myself]));
        // One blast takes both, or somebody else gets one in the same moment.
        for other in [myself, rivals] {
            assert!(cheer == after(&[mine, other]), "mine, then {other:?}");
            assert!(cheer == after(&[other, mine]), "{other:?}, then mine");
        }
    }

    #[test]
    fn the_crowd_sees_what_ends_a_pause_and_forgets_what_was_before() {
        let rms = |x: &[f32]| (x.iter().map(|x| x * x).sum::<f32>() / x.len() as f32).sqrt();
        let waits = |yes: bool| {
            let mut hud = hud(game_screen::PLAY);
            hud[(game_hud::SOUND + game_sound::WAITS) as usize] = f32::from(yes);
            frame_message(&hud)
        };
        // Half a second with a wreck in it or without, two of waiting, and then?
        let after = |before: bool, cue_first: Option<bool>| {
            let mut mixer = Mixer::new(48_000.0);
            let goes_on = |mixer: &mut Mixer, wait: bool, frames: usize| {
                let mut all = Vec::new();
                for _ in 0..frames {
                    mixer.tell(&waits(wait));
                    all.extend(place(mixer, 6));
                }
                all
            };
            goes_on(&mut mixer, false, 30);
            if before {
                mixer.tell(&wreck(2, 0));
            }
            goes_on(&mut mixer, false, 50);
            assert_eq!(rms(&goes_on(&mut mixer, true, 120)[60_000..]), 0.0);
            match cue_first {
                Some(true) => {
                    mixer.tell(&wreck(2, 0));
                    mixer.tell(&waits(false));
                }
                Some(false) => {
                    mixer.tell(&waits(false));
                    mixer.tell(&wreck(2, 0));
                }
                None => {}
            }
            let all = goes_on(&mut mixer, false, 90);
            rms(&all[all.len() / 2..])
        };
        let quiet = after(false, None);
        assert!(after(true, None) < 1.5 * quiet, "that was before");
        for cue_first in [true, false] {
            let cheer = after(false, Some(cue_first));
            assert!(cheer > 2.0 * quiet, "{cue_first}: {cheer} {quiet}");
        }
    }

    #[test]
    fn nothing_starts_again_after_the_world_stood_still() {
        let going = busy(game_screen::PLAY);
        // For most of a second, 60 times a second, the loudest of each family.
        let goes_on = |mixer: &mut Mixer| {
            let mut most = [0.0f32; FAMILIES.len()];
            for _ in 0..45 {
                mixer.tell(&frame_message(&going));
                let (_, each) = parts(mixer, 6);
                most.iter_mut().zip(each).for_each(|(m, x)| *m = m.max(x));
            }
            most
        };
        for how in STOPS {
            let mut mixer = Mixer::new(48_000.0);
            play(&mut mixer);
            goes_on(&mut mixer);
            goes_on(&mut mixer);
            let before = goes_on(&mut mixer);
            stop(&mut mixer, how, &going, 20);
            let after = goes_on(&mut mixer);
            for (i, family) in FAMILIES.iter().enumerate() {
                let (before, after) = (before[i], after[i]);
                // The music starts a bar when it is told to.
                assert!(
                    family.family == Family::Music || after < 1.5 * before + 0.003,
                    "{} {how:?}: {before} {after}",
                    family.name
                );
            }
        }
    }

    #[test]
    fn the_trams_horn_blows_once_also_if_the_world_stood_still() {
        for how in STOPS {
            let mut mixer = Mixer::new(48_000.0);
            let mut hud = hud(game_screen::PLAY);
            // How loud it is between 100 and 400 Hz, from so many seconds into its pass on.
            let mut pass = |mixer: &mut Mixer, from: f32, seconds: f32| {
                let mut heard: Vec<[f32; 2]> = Vec::new();
                for frame in 0..(seconds * 62.5) as usize {
                    let into = from + frame as f32 / 62.5;
                    let nose = 60.0 - 24.0 * into;
                    let tram = (game_hud::SOUND + game_sound::TRAM) as usize;
                    hud[tram..tram + 5].copy_from_slice(&[60.0, nose, nose + 24.0, -into, -24.0]);
                    mixer.tell(&frame_message(&hud));
                    for _ in 0..6 {
                        let [mut l, mut r] = [[0.0; BLOCK]; 2];
                        mixer.run(&mut l, &mut r, |family, _, out| {
                            if family == Family::Tram {
                                heard.extend((0..BLOCK).map(|i| [out[0][i], out[1][i]]));
                            }
                        });
                    }
                }
                let r = dsp::measure::report(&heard);
                (r.rms + r.bands[1], hud.clone())
            };
            let horn = pass(&mut mixer, 0.0, 1.0).0;
            pass(&mut mixer, 1.0, 1.0);
            let (rolls, now) = pass(&mut mixer, 2.0, 1.0);
            assert!(horn > rolls + 10.0, "{horn} {rolls}");
            stop(&mut mixer, how, &now, 20);
            let after = pass(&mut mixer, 3.0, 1.0).0;
            assert!(after < rolls + 3.0, "{how:?}: {rolls} {after}");
        }
    }

    #[test]
    fn who_comes_back_to_the_page_hears_nothing_old() {
        let mut mixer = Mixer::new(48_000.0);
        let before = play(&mut mixer).0;
        mixer.tell(&[message::BUTTON as f32, button::CHOOSE as f32]);
        parts(&mut mixer, 4);
        mixer.tell(&[message::FORGET as f32]);
        parts(&mut mixer, 2);
        let (all, each) = parts(&mut mixer, 100);
        assert!(all < 1.0e-6, "{all} {each:?}");
        // The first frames may still be from before the pause.
        for _ in 0..2 {
            mixer.tell(&frame_message(&busy(game_screen::PLAY)));
            let blip = loudest(&mut mixer, 6);
            assert!(blip < 0.1 * before, "{blip} {before}");
        }
        // A match that goes on is back in a moment.
        assert!(play(&mut mixer).0 > 0.5 * before);
    }
}
