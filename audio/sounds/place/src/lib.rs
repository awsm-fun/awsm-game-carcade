//! The pier when nobody shoots: the sea all around and under it, and gulls.
//!
//! * **Sea:** far surf is one long breath, never quite still. Under the boards water slaps
//!   at the posts, one here, one there.
//! * **Gulls:** seldom, and never the same call twice. A gull is a pipe that is blown too
//!   hard: a note that jumps up and slides down, with a rough edge. They stay where they
//!   are when you turn.
//!
//! Aims at a gain of 1: the sea -30 dB rms, both ears different, most of it 100 .. 1600 Hz,
//! breathing by 6 dB in 7 to 12 s. A gull peaks 8 dB over it, at 1 .. 4 kHz, and there are
//! never more than two at once.

use dsp::*;

#[repr(usize)]
enum P {
    Sea,
    Gulls,
    Turn,
    Air,
    Gain,
}

#[derive(Clone, Copy, Default)]
struct Gull {
    calls: u32,
    /// Seconds into this call; below 0 the pause before it.
    at: f32,
    long: f32,
    hz: f32,
    phase: f32,
    side: f32, // turns, in the world
    far: f32,
    rough: f32,
    beak: Svf,
}

pub struct Place {
    sr: f32,
    rng: Rng,
    breath: [f32; 3],
    surf: [[Svf; 2]; 2],
    dull: [OnePole; 2],
    slow: [OnePole; 2],
    wash: [Svf; 2],
    slap: [Fade; 2],
    slap_band: [Svf; 2],
    slap_hz: [f32; 2],
    gulls: [Gull; 2],
    quiet: f32, // until the next gull
    out: Out,
}

impl Processor for Place {
    const PARAMS: &'static [ParamDesc] = &[
        ParamDesc::new("sea", 0.0, 1.0, 0.7), // how near the edge you are
        ParamDesc::new("gulls", 0.0, 1.0, 1.0), // how many: none, some
        ParamDesc::new("turn", -1.0, 1.0, 0.0), // where you look, in turns
        ParamDesc::new("air", 0.0, 1.0, 0.0),
        ParamDesc::new("gain", 0.0, 4.0, 1.0),
    ];

    fn new(sr: f32) -> Self {
        Place {
            sr,
            rng: Rng::new(0x5ea),
            breath: [0.1, 0.45, 0.8],
            surf: Default::default(),
            dull: Default::default(),
            slow: Default::default(),
            wash: Default::default(),
            slap: Default::default(),
            slap_band: Default::default(),
            slap_hz: [300.0; 2],
            gulls: Default::default(),
            quiet: 3.0,
            out: Out::default(),
        }
    }

    fn process(&mut self, _input: &[&[f32]], output: &mut [&mut [f32]], params: &Params) {
        let p = |i: P| params.get(i as usize);
        let sr = self.sr;
        let frames = output.first().map_or(0, |c| c.len());
        if p(P::Gain) <= 0.0 {
            // It comes back as loud as it then is, and not as it was.
            self.out.jump();
            silence(output);
            return;
        }
        self.out.set(p(P::Air), p(P::Gain) * LOUD, frames, sr);
        let dt = frames as f32 / sr;
        let sea = p(P::Sea).clamp(0.0, 1.0);

        // Three swells that never line up.
        let mut swell = 0.0;
        for (b, every) in self.breath.iter_mut().zip([7.3, 11.9, 17.1]) {
            turn(b, dt / every);
            let up = 0.5 + 0.5 * sin1(*b);
            swell += up * up / 2.2;
        }
        let surf_low = SvfK::new(210.0 + 90.0 * swell, 0.5, sr);
        let surf_high = SvfK::new(620.0 + 560.0 * swell, 0.45, sr);
        let wash = SvfK::new(2300.0, 0.6, sr);
        let surf = 0.55 + 0.75 * swell;
        let foam = 0.06 * smooth(swell, 0.5, 1.2);
        for i in 0..2 {
            if self.rng.happens(0.55 * (0.4 + sea), dt) {
                self.slap[i] = Fade::new(
                    self.rng.range(0.05, 0.30) * sea,
                    self.rng.range(0.12, 0.4),
                    sr,
                );
                self.slap_hz[i] = self.rng.range(170.0, 520.0);
            }
        }
        let slaps = [
            SvfK::new(self.slap_hz[0], 1.4, sr),
            SvfK::new(self.slap_hz[1], 1.4, sr),
        ];
        let slow_k = OnePole::k(8.0, sr);
        let dull_k = OnePole::k(520.0, sr);
        self.flock(p(P::Gulls), dt);

        let [left, right] = output else { return };
        let turned = p(P::Turn);
        for (left, right) in left.chunks_mut(SLICE).zip(right.chunks_mut(SLICE)) {
            let mut cry = [0.0; SLICE];
            let mut cries = [[0.0; SLICE]; 2];
            for g in self.gulls.iter_mut() {
                if !g.call(&mut cry[..left.len()], &mut self.rng, sr) {
                    continue;
                }
                let side = sin1((g.side - turned).rem_euclid(1.0)); // -1 left, 1 right
                let (l, r) = ((0.5 * (1.0 - side)).sqrt(), (0.5 * (1.0 + side)).sqrt());
                for i in 0..left.len() {
                    cries[0][i] += l * cry[i];
                    cries[1][i] += r * cry[i];
                }
            }
            for i in 0..left.len() {
                let mut ears = [0.0; 2];
                for (e, ear) in ears.iter_mut().enumerate() {
                    let noise = self.rng.bi();
                    // Water is never even.
                    let uneven = 1.0 + 9.0 * self.slow[e].low(self.rng.bi(), slow_k);
                    let deep = self.dull[e].low(noise, dull_k);
                    let s = &mut self.surf[e];
                    *ear = surf
                        * uneven
                        * (0.26 * s[0].run(deep, &surf_low).band
                            + 0.30 * s[1].run(deep, &surf_high).band)
                        + foam * self.wash[e].run(noise, &wash).band;
                }
                for s in 0..2 {
                    let y = self.slap_band[s]
                        .run(self.rng.bi() * self.slap[s].step(), &slaps[s])
                        .band;
                    ears[s] += 0.8 * y;
                    ears[1 - s] += 0.35 * y;
                }
                let (a, b) = self.out.run(ears[0] + cries[0][i], ears[1] + cries[1][i]);
                left[i] = a;
                right[i] = b;
            }
        }
    }
}

impl Place {
    /// Now and then one of them has something to say.
    fn flock(&mut self, many: f32, dt: f32) {
        self.quiet -= dt * many;
        if self.quiet > 0.0 {
            return;
        }
        self.quiet = self.rng.range(4.0, 15.0);
        let rng = &mut self.rng;
        let Some(g) = self.gulls.iter_mut().find(|g| g.calls == 0) else {
            return;
        };
        let laughs = rng.uni() < 0.35;
        *g = Gull {
            calls: if laughs {
                rng.range(4.0, 8.0)
            } else {
                rng.range(1.0, 4.0)
            } as u32,
            at: -0.05,
            long: if laughs {
                rng.range(0.15, 0.22)
            } else {
                rng.range(0.38, 0.75)
            },
            hz: rng.range(820.0, 1180.0),
            phase: 0.0,
            side: rng.uni(),
            far: rng.uni(),
            rough: rng.range(0.2, 0.8),
            beak: Svf::default(),
        };
    }
}

impl Gull {
    fn call(&mut self, to: &mut [f32], rng: &mut Rng, sr: f32) -> bool {
        if self.calls == 0 {
            return false;
        }
        let dt = to.len() as f32 / sr;
        let from = self.level();
        self.at += dt;
        if self.at >= self.long {
            self.calls -= 1;
            // Each a little lower and shorter than the last.
            self.at = -self.long * rng.range(0.25, 0.7);
            self.hz *= rng.range(0.94, 1.01);
            self.long *= rng.range(0.85, 1.05);
        }
        let until = self.level();
        if from <= 0.0 && until <= 0.0 {
            to.fill(0.0);
            return self.calls > 0;
        }
        let t = (self.at / self.long).clamp(0.0, 1.0);
        // Up at once, over, and a long way down.
        let bend = 0.72 + 0.62 * smooth(t, 0.0, 0.16) - 0.46 * smooth(t, 0.35, 1.0);
        let hz = self.hz * bend * (1.0 + 0.006 * rng.bi());
        let beak = SvfK::new(
            lerp(
                1700.0,
                2700.0,
                smooth(t, 0.0, 0.3) - 0.6 * smooth(t, 0.5, 1.0),
            ),
            1.8,
            sr,
        );
        let part = 1.0 / to.len() as f32;
        let loud = 0.085 * lerp(1.0, 0.35, self.far);
        for (i, y) in to.iter_mut().enumerate() {
            // The rough edge: the pipe also gives half its note.
            turn(&mut self.phase, 0.5 * hz / sr);
            let whole = (2.0 * self.phase).fract();
            let x = sin1(whole);
            let edge = x + 0.55 * sin1((2.0 * whole).fract()) + 0.3 * sin1((3.0 * whole).fract());
            let x = edge * (1.0 + self.rough * sin1(self.phase)) + 0.15 * rng.bi();
            let b = self.beak.run(x, &beak);
            *y = loud * lerp(from, until, part * i as f32) * (b.band + 0.25 * b.low);
        }
        true
    }

    fn level(&self) -> f32 {
        if self.calls == 0 || self.at <= 0.0 {
            return 0.0;
        }
        let t = self.at / self.long;
        smooth(t, 0.0, 0.10) * (1.0 - smooth(t, 0.55, 1.0))
    }
}

const LOUD: f32 = 1.0;

dsp::worklet!(Place);

#[cfg(test)]
mod tests {
    use super::*;
    use dsp::measure::{param, report, run};

    #[test]
    fn it_comes_back_from_silence_without_a_thump() {
        let s = run::<Place>(1.5, |t, v| {
            v[param::<Place>("gulls")] = 0.0;
            v[param::<Place>("gain")] = match t {
                t if t < 0.5 => 1.0,
                t if t < 1.0 => 0.0,
                _ => 0.01,
            };
        });
        let (before, after) = (report(&s[..20_000]).peak, report(&s[47_000..49_000]).peak);
        assert!(after < before - 25.0, "{after} {before}");
    }
}
