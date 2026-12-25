//! The people who watch.
//!
//! **What moves:** air in a few hundred throats. **What rings:** their mouths. One hears no
//! one in particular, so each side has two groups of a few voices that share a mouth, and
//! behind them the breath of all the others. Everyone starts at another moment, shouts on
//! another note, and shouts again while there is a reason to.
//!
//! * **A cheer:** open mouths, notes that jump up and hold, hands, and now and then someone
//!   who can whistle.
//! * **A sigh,** when somebody wrecked himself: rounder mouths, lower notes that sink, no
//!   hands.
//!
//! People need a moment to see what happened, which leaves the bang alone.

use crate::ears;
use dsp::*;

const GROUPS: usize = 4;
const THROATS: usize = 5;
/// Softer than that, nobody shouts any more.
const QUIET: f32 = 1.0e-4;
/// Where the groups stand: turns, in the world.
const SIDES: [f32; GROUPS] = [0.06, 0.31, 0.55, 0.82];

#[derive(Clone, Copy, Default)]
struct Throat {
    phase: f32,
    hz: f32,
    /// Seconds into this shout; below 0 before it.
    at: f32,
    long: f32,
    loud: f32,
}

#[derive(Clone, Copy, Default)]
struct Group {
    throats: [Throat; THROATS],
    mouth: [Svf; 3],
    open: f32, // 0 .. 1, each a little different
    hands: Fade,
    palm: Svf,
    palm_hz: f32,
}

#[derive(Clone, Copy, Default)]
pub struct Crowd {
    /// What has just happened, as `sees` was told, and seconds until they have seen it.
    next: Option<(f32, f32)>,
    sees: f32,
    /// How much longer they have a reason to shout.
    goes_on: f32,
    much: f32,
    joy: f32,
    /// It never jumps: a sigh can turn into a cheer.
    mood: f32,
    loud: f32,
    groups: [Group; GROUPS],
    whistle: (f32, f32, f32), // phase, seconds into it, Hz
}

impl Crowd {
    /// Something happened. `joy`: 0 a pity, 1 what they came for. `much`: 0 .. 1.
    pub fn sees(&mut self, joy: f32, much: f32, rng: &mut Rng) {
        let new = (joy, much.clamp(0.0, 1.0));
        match &mut self.next {
            // They look anyway, and shout about the best of it.
            Some(next) if *next >= new => {}
            Some(next) => *next = new,
            None => {
                self.next = Some(new);
                self.sees = rng.range(0.28, 0.40);
            }
        }
    }

    /// Now they have seen it. What they still shout about something else goes on into this.
    fn shout(&mut self, joy: f32, much: f32, rng: &mut Rng) {
        let busy = self.goes_on > 0.0;
        // While they cheer nobody sighs.
        if busy && joy < self.joy {
            return;
        }
        self.much = if busy { self.much.max(much) } else { much };
        self.joy = joy;
        if !busy {
            self.whistle.1 = -rng.range(0.7, 1.4);
        }
        if self.loud < QUIET {
            self.mood = joy;
            for g in self.groups.iter_mut() {
                g.open = rng.uni();
                for t in g.throats.iter_mut() {
                    *t = Throat {
                        at: -rng.range(0.0, 0.45),
                        phase: rng.uni(),
                        ..Default::default()
                    };
                    t.begins(joy, rng);
                }
            }
        }
        self.goes_on = self.goes_on.max(lerp(0.5, 1.0 + 1.3 * joy, much));
    }

    pub fn leaves(&mut self) {
        *self = Crowd::default();
    }

    /// Adds itself. False when nobody makes a sound.
    pub fn run(
        &mut self,
        left: &mut [f32],
        right: &mut [f32],
        turned: f32,
        rng: &mut Rng,
        sr: f32,
    ) {
        let dt = left.len() as f32 / sr;
        if let Some((joy, much)) = self.next {
            self.sees -= dt;
            if self.sees <= 0.0 {
                self.next = None;
                self.shout(joy, much, rng);
            }
        }
        if self.goes_on <= 0.0 && self.loud < QUIET {
            self.loud = 0.0;
            return;
        }
        self.goes_on = (self.goes_on - dt).max(0.0);
        // They are up at once, and stop one by one.
        let shouts = self.goes_on > 0.0;
        let to = if shouts {
            lerp(0.45, 1.0, self.much)
        } else {
            0.0
        };
        let from = self.loud;
        let slow = if shouts { 0.16 } else { 0.42 };
        self.loud = settle(self.loud + toward(slow, left.len(), sr) * (to - self.loud));
        let step = (self.loud - from) / left.len() as f32;

        self.mood = settle(self.mood + toward(0.1, left.len(), sr) * (self.joy - self.mood));
        let joy = self.mood;
        let loud_as = lerp(1.15, 1.5, joy);
        for (g, side) in self.groups.iter_mut().zip(SIDES) {
            let open = 0.75 + 0.5 * g.open;
            let mouth = [
                SvfK::new(lerp(390.0, 760.0, joy) * open, 3.2, sr),
                SvfK::new(lerp(830.0, 1300.0, joy) * open, 3.6, sr),
                SvfK::new(lerp(2300.0, 2850.0, joy), 2.6, sr),
            ];
            let mut hz = [0.0; THROATS];
            let mut loud = [0.0; THROATS];
            for (i, t) in g.throats.iter_mut().enumerate() {
                t.at += dt;
                if t.at > t.long {
                    t.at = -rng.range(0.02, 0.3);
                    t.begins(joy, rng);
                }
                hz[i] = t.note(joy) / sr;
                loud[i] = t.level();
            }
            if joy > 0.5 && rng.happens(17.0 * self.loud, dt) {
                g.hands = Fade::new(rng.range(0.15, 0.6), rng.range(0.03, 0.06), sr);
                g.palm_hz = rng.range(850.0, 1900.0);
            }
            let palm = SvfK::new(g.palm_hz.max(500.0), 1.2, sr);
            let (l, r) = ears(side, turned);
            // Nobody stands at one point: a group is a stretch of railing.
            let (l, r) = (0.12 + 0.88 * l, 0.12 + 0.88 * r);
            let mut now = from;
            for (a, b) in left.iter_mut().zip(right.iter_mut()) {
                now += step;
                let mut voices = 0.0;
                for (i, t) in g.throats.iter_mut().enumerate() {
                    turn(&mut t.phase, hz[i]);
                    // The cords open slowly and shut fast.
                    voices += loud[i] * (6.75 * t.phase * t.phase * (1.0 - t.phase) - 0.5625);
                }
                let breath = rng.bi();
                let x = 0.8 * voices + 0.5 * breath;
                let [low, mid, high] = &mut g.mouth;
                let y = 0.75 * low.run(x, &mouth[0]).band
                    + mid.run(x, &mouth[1]).band
                    + 0.8 * high.run(x, &mouth[2]).band;
                let hand = g.palm.run(breath * g.hands.step(), &palm).band;
                let y = now * (loud_as * y + 1.8 * hand);
                *a += l * y;
                *b += r * y;
            }
        }
        // Whoever can whistle does it when it was really something.
        if joy > 0.5 && self.much > 0.7 {
            let (phase, at, hz) = &mut self.whistle;
            *at += dt;
            if *at > 0.42 {
                *at = -rng.range(0.8, 2.0);
                *hz = 0.0;
            } else if *at > 0.0 {
                if *hz == 0.0 {
                    *hz = rng.range(1750.0, 2150.0);
                }
                let t = *at / 0.42;
                let note = *hz * (1.0 + 0.42 * smooth(t, 0.1, 0.45) - 0.5 * smooth(t, 0.55, 1.0));
                let loud = 0.22 * self.loud * (1.0 - (2.0 * t - 1.0).powi(4));
                let (l, r) = ears(0.4, turned);
                for (a, b) in left.iter_mut().zip(right.iter_mut()) {
                    turn(phase, note / sr);
                    let y = loud * sin1(*phase);
                    *a += l * y;
                    *b += r * y;
                }
            }
        }
    }
}

impl Throat {
    fn begins(&mut self, joy: f32, rng: &mut Rng) {
        // Men and women, and a few children.
        self.hz = glide(150.0, 430.0, rng.uni()) * lerp(0.8, 1.15, joy);
        self.long = lerp(rng.range(0.9, 1.5), rng.range(0.45, 1.3), joy);
        self.loud = rng.range(0.35, 1.0);
    }

    fn note(&self, joy: f32) -> f32 {
        let t = (self.at / self.long).clamp(0.0, 1.0);
        let cheers = 0.78 + 0.34 * smooth(t, 0.0, 0.3) - 0.22 * smooth(t, 0.7, 1.0);
        let sighs = 1.1 - 0.42 * smooth(t, 0.1, 1.0);
        self.hz * lerp(sighs, cheers, joy)
    }

    fn level(&self) -> f32 {
        if self.at <= 0.0 {
            return 0.0;
        }
        let t = self.at / self.long;
        self.loud * smooth(t, 0.0, 0.12) * (1.0 - smooth(t, 0.6, 1.0))
    }
}
