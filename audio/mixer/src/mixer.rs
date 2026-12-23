//! Runs the voices, puts each of them around you, and mixes.
//!
//! **Direction** is left and right by equal power, as Web Audio's panner does it for a
//! stereo sound: what is in front of you keeps its width. How loud, how dull and how high
//! something is from there, the director tells the voice itself.

use awsm_audio_worklet::{ParamDesc, Params, Processor};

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
    /// A button of the page: 0 the next one, 1 chosen, 2 back.
    pub const BUTTON: u32 = 2;
    /// The settings, each 0 .. 1: everything, effects, engines, music.
    pub const VOLUMES: u32 = 3;
    /// The game is gone; another one may come.
    pub const FORGET: u32 = 4;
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
                let cue = Cue {
                    kind: *kind as u32,
                    value: *value,
                    at: [*x, *y, *z],
                    more: *more,
                };
                self.director.cue(&mut self.voices, &cue);
            }
            message::BUTTON => {
                use interface::Kind::{Back, Choose, Move};
                let which = rest.first().map_or(0, |x| *x as usize).min(2);
                self.director
                    .say(&mut self.voices, [Move, Choose, Back][which], 1.0);
            }
            message::VOLUMES => {
                let Some([all, effects, engines, music]) = rest.first_chunk() else {
                    return;
                };
                // As loudness is heard, half way is a quarter of the pressure.
                let heard = |x: &f32| x.clamp(0.0, 1.0).powi(2);
                self.everything = heard(all);
                self.volumes[Bus::Effects as usize] = heard(effects);
                self.volumes[Bus::Engines as usize] = heard(engines);
                self.volumes[Bus::Music as usize] = heard(music);
            }
            message::FORGET => self.director.forget(&mut self.voices),
            _ => {}
        }
    }

    /// The next block. `music` comes from elsewhere on the page. `watch` sees every
    /// voice's part, for measuring.
    pub fn run(
        &mut self,
        music: &Sides,
        left: &mut [f32; BLOCK],
        right: &mut [f32; BLOCK],
        mut watch: impl FnMut(Family, usize, &Sides),
    ) {
        self.samples += BLOCK as u64;
        let toward = 1.0 - (-(BLOCK as f32) / (0.015 * self.sr)).exp();
        let mut mix: Sides = [[0.0; BLOCK]; 2];
        let before = self.now;
        for (now, to) in self.now.iter_mut().zip(self.volumes) {
            *now += toward * (to - *now);
        }
        let volume = |bus: Bus, i: usize| {
            let (a, b) = (before[bus as usize], self.now[bus as usize]);
            a + (b - a) * i as f32 / BLOCK as f32
        };

        for (spec, family) in FAMILIES.iter().zip(self.voices.families.iter_mut()) {
            for (index, v) in family.iter_mut().enumerate() {
                let mut out: Sides = [[0.0; BLOCK]; 2];
                v.runs.run(&mut out, &v.values);
                if spec.placed {
                    let to = pan(self.voices.ear, self.voices.ahead, v.at);
                    let from = if v.jump { to } else { v.pan };
                    v.jump = false;
                    for (p, (from, to)) in v.pan.iter_mut().zip(from.iter().zip(to)) {
                        *p = from + toward * (to - from);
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
        for (side, music) in mix.iter_mut().zip(music) {
            for (i, (sum, x)) in side.iter_mut().zip(music).enumerate() {
                *sum += x * volume(Bus::Music, i);
            }
        }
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

#[cfg(test)]
mod tests {
    use super::*;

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

    fn loudest(mixer: &mut Mixer, blocks: usize) -> f32 {
        let mut most = 0.0f32;
        for _ in 0..blocks {
            let (mut l, mut r) = ([0.0; BLOCK], [0.0; BLOCK]);
            mixer.run(&[[0.0; BLOCK]; 2], &mut l, &mut r, |_, _, _| {});
            most = l.iter().chain(&r).fold(most, |m, x| m.max(x.abs()));
        }
        most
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
    }

    #[test]
    fn nonsense_does_no_harm() {
        let mut mixer = Mixer::new(48_000.0);
        for kind in 0..7 {
            mixer.tell(&[]);
            mixer.tell(&[kind as f32]);
            mixer.tell(&[kind as f32, f32::NAN, f32::INFINITY]);
            mixer.tell(&vec![f32::NAN; 300]);
            let mut long = vec![f32::NAN; 300];
            long[0] = kind as f32;
            mixer.tell(&long);
        }
        mixer.tell(&[message::BUTTON as f32, 1.0]);
        let loud = loudest(&mut mixer, 50);
        assert!(loud.is_finite() && loud <= 1.0, "{loud}");
    }
}
