//! The end of the mix. Everything runs through it once, and nothing leaves it louder than
//! `CEILING`, however many cars blow up at once.
//!
//! It looks 64 samples (1.3 ms) ahead, so that it is already down when a loud thing comes:
//! that way a peak is turned down and not cut off. It lets go within a fifth of a second.
//!
//! Aims: quiet things pass unchanged; an input 12 dB too loud leaves at -1 dBFS, its peaks
//! never over it.

use dsp::*;

pub const CEILING: f32 = 0.891; // -1 dBFS
const AHEAD: usize = 4; // slices

pub struct Master {
    sr: f32,
    wait: [[[f32; 2]; SLICE]; AHEAD],
    need: [f32; AHEAD + 1],
    held: [f32; AHEAD],
    at: usize,
    gain: f32,
    release: f32,
    level: f32,
}

impl Processor for Master {
    const PARAMS: &'static [ParamDesc] = &[ParamDesc::new("gain", 0.0, 2.0, 1.0)];

    fn new(sr: f32) -> Self {
        Master {
            sr,
            wait: [[[0.0; 2]; SLICE]; AHEAD],
            need: [1.0; AHEAD + 1],
            held: [1.0; AHEAD],
            at: 0,
            gain: 1.0,
            release: 1.0,
            level: 0.0,
        }
    }

    fn process(&mut self, input: &[&[f32]], output: &mut [&mut [f32]], params: &Params) {
        let [left, right] = output else { return };
        let (Some(in_left), Some(in_right)) = (input.first(), input.get(1)) else {
            return;
        };
        // It would stay in the level for good.
        let goal = match params.get(0) {
            gain if gain.is_finite() => gain.clamp(0.0, 2.0),
            _ => self.level,
        };
        let let_go = toward(0.07, SLICE, self.sr);
        let step = (goal - self.level) / left.len() as f32;
        let slices = left.chunks_mut(SLICE).zip(right.chunks_mut(SLICE));
        for ((l, r), (il, ir)) in slices.zip(in_left.chunks(SLICE).zip(in_right.chunks(SLICE))) {
            let i = self.at % AHEAD;
            let old = self.wait[i];
            let mut peak = 0.0f32;
            for (n, w) in self.wait[i].iter_mut().enumerate().take(l.len()) {
                self.level += step;
                // Something that isn't a number would stay in here for good.
                let clean = |x: f32| if x.is_finite() { x } else { 0.0 };
                *w = [clean(il[n]) * self.level, clean(ir[n]) * self.level];
                peak = peak.max(w[0].abs()).max(w[1].abs());
            }
            self.need[self.at % (AHEAD + 1)] = if peak > CEILING { CEILING / peak } else { 1.0 };
            // The least of all that is still waiting; up again slowly.
            let least = self.need.iter().fold(1.0f32, |m, x| m.min(*x));
            self.release = least.min(self.release + let_go * (1.0 - self.release));
            self.held[i] = self.release;
            let from = self.gain;
            self.gain = self.held.iter().sum::<f32>() / AHEAD as f32;
            for (n, x) in old.iter().enumerate().take(l.len()) {
                let g = lerp(from, self.gain, n as f32 / SLICE as f32);
                l[n] = x[0] * g;
                r[n] = x[1] * g;
            }
            self.at = (self.at + 1) % (AHEAD * (AHEAD + 1));
        }
    }
}

dsp::worklet!(Master);

#[cfg(test)]
mod tests {
    use super::*;

    fn run(input: impl Fn(usize) -> f32, blocks: usize) -> Vec<f32> {
        let mut m = Master::new(48_000.0);
        let mut out = Vec::new();
        for b in 0..blocks {
            let x: Vec<f32> = (0..128).map(|i| input(b * 128 + i)).collect();
            let (mut l, mut r) = ([0.0; 128], [0.0; 128]);
            m.process(&[&x, &x], &mut [&mut l, &mut r], &Params { values: &[1.0] });
            out.extend(l);
        }
        out
    }

    #[test]
    fn quiet_things_pass_and_loud_ones_stay_under_the_ceiling() {
        let quiet = |i: usize| 0.3 * (i as f32 * 0.05).sin();
        let out = run(quiet, 20);
        for (i, x) in out.iter().enumerate().skip(256) {
            assert!((x - quiet(i - 64)).abs() < 1.0e-4);
        }
        // From nothing to far too much, again and again.
        let out = run(
            |i| {
                if i % 3000 < 700 {
                    4.0 * (i as f32 * 0.31).sin()
                } else {
                    0.02
                }
            },
            400,
        );
        let peak = out.iter().fold(0.0f32, |m, x| m.max(x.abs()));
        assert!(peak <= CEILING + 1.0e-4 && peak > 0.7, "{peak}");
    }

    #[test]
    fn one_bad_number_is_gone_at_once() {
        let out = run(|i| if i == 300 { f32::NAN } else { 0.1 }, 10);
        assert!(out.iter().all(|x| x.is_finite()));
        assert!((out[1200] - 0.1).abs() < 0.001);
    }

    #[test]
    fn a_level_that_is_no_number_changes_nothing() {
        let mut m = Master::new(48_000.0);
        let x = [0.1; 128];
        let (mut l, mut r) = ([0.0; 128], [0.0; 128]);
        for gain in [1.0, f32::NAN, f32::INFINITY, 1.0] {
            for _ in 0..3 {
                m.process(
                    &[&x, &x],
                    &mut [&mut l, &mut r],
                    &Params { values: &[gain] },
                );
            }
            assert!(l.iter().all(|x| (x - 0.1).abs() < 0.001), "{gain}");
        }
    }
}
