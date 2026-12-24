//! Water where no water should be: Big Kahuna's wave, and Riptide's whirlpool.
//!
//! **What makes the energy:** some tons of water that fall over themselves, or that turn.
//! * **wave:** it runs outwards, and the voice stands where it is nearest to you. A deep roar
//!   that throbs as it topples, foam that hisses on top, and the air that is shut into its
//!   curl. When it is over it draws back over the boards.
//! * **pool:** a drain as big as a car. It slurps once in every turn, and turns faster and
//!   faster; bubbles come up, more and more; and the hole in the middle sings higher until it
//!   bursts. That is the warning: what you hear says how long you still have. The burst
//!   itself is the weapon voice's.
//!
//! Aims at a gain of 1: the wave is at -15 dB rms, most of it under 500 Hz, and there within
//! 0.1 s. The whirlpool begins 10 dB under that and ends as loud, with twice as many slurps
//! a second and its hole an octave higher.

use dsp::*;

#[repr(usize)]
enum P {
    Wave,
    Pool,
    Still,
    Air,
    Gain,
}

/// One bubble: a small tone that rises as it comes up.
#[derive(Clone, Copy, Default)]
struct Bubble {
    phase: f32,
    hz: f32,
    level: f32,
}

pub struct Water {
    sr: f32,
    rng: Rng,
    stills: f32,
    left: f32, // seconds of what still runs off
    wave: f32, // 0 .. 1, what is there of it now
    pool: f32,
    far: f32, // how far on the whirlpool is
    foam: f32,
    round: f32,
    topple: f32,
    deep: [Svf; 2],
    roar: [Svf; 2],
    hiss: [OnePole; 2],
    grain: OnePole,
    curl: Svf,
    slurp: [Svf; 2],
    hole: [f32; 2],
    bubbles: [Bubble; 4],
    next: usize,
    out: Out,
}

impl Processor for Water {
    const PARAMS: &'static [ParamDesc] = &[
        ParamDesc::new("wave", 0.0, 1.0, 0.0), // how much of a wave there is
        ParamDesc::new("pool", 0.0, 1.0, 0.0), // 0: none; how near the whirlpool is to bursting
        ParamDesc::new("still", 0.0, 1.0e6, 0.0), // a pause, another match: silent at once
        ParamDesc::new("air", 0.0, 1.0, 0.0),
        ParamDesc::new("gain", 0.0, 4.0, 1.0),
    ];

    fn new(sr: f32) -> Self {
        Water {
            sr,
            rng: Rng::new(0x5ea5),
            stills: 0.0,
            left: 0.0,
            wave: 0.0,
            pool: 0.0,
            far: 0.0,
            foam: 0.0,
            round: 0.0,
            topple: 0.0,
            deep: Default::default(),
            roar: Default::default(),
            hiss: Default::default(),
            grain: OnePole::default(),
            curl: Svf::default(),
            slurp: Default::default(),
            hole: [0.0; 2],
            bubbles: Default::default(),
            next: 0,
            out: Out::default(),
        }
    }

    fn process(&mut self, _input: &[&[f32]], output: &mut [&mut [f32]], params: &Params) {
        let p = |i: P| params.get(i as usize);
        let sr = self.sr;
        let frames = output.first().map_or(0, |c| c.len());
        let ends = p(P::Still) != self.stills;
        self.stills = p(P::Still);
        let (wave, pool) = (p(P::Wave), p(P::Pool));
        if wave > 0.0 || pool > 0.0 {
            if self.left <= 0.0 {
                self.out.jump();
            }
            self.left = 1.6;
        }
        if self.left <= 0.0 {
            silence(output);
            return;
        }
        self.left -= frames as f32 / sr;
        if pool > 0.0 {
            self.far = pool;
        }
        let gain = if ends { 0.0 } else { p(P::Gain) };
        self.out.set(p(P::Air), gain * LOUD, frames, sr);
        let [left, right] = output else { return };
        for (left, right) in left.chunks_mut(SLICE).zip(right.chunks_mut(SLICE)) {
            self.slice(wave, pool, left, right);
        }
        if ends {
            *self = Water {
                rng: self.rng,
                stills: self.stills,
                ..Water::new(sr)
            };
        }
    }
}

impl Water {
    fn slice(&mut self, wave: f32, pool: f32, left: &mut [f32], right: &mut [f32]) {
        let sr = self.sr;
        let n = left.len();
        let dt = n as f32 / sr;
        let near = |now: f32, to: f32, up: f32, down: f32| {
            now + toward(if to > now { up } else { down }, n, sr) * (to - now)
        };
        self.wave = settle(near(self.wave, wave, 0.03, 0.09));
        self.foam = settle(near(self.foam, wave, 0.06, 0.30));
        self.pool = settle(near(self.pool, f32::from(pool > 0.0), 0.12, 0.03));

        // It topples again and again, never quite regularly.
        turn(&mut self.topple, self.rng.vary(7.0, 0.5) * dt);
        let throb = 0.75 + 0.25 * sin1(self.topple);
        let deep_k = SvfK::new(125.0, 0.8, sr);
        let roar_k = SvfK::new(360.0 + 90.0 * throb, 0.7, sr);
        let curl_k = SvfK::new(210.0 + 60.0 * throb, 5.0, sr);
        let hiss_k = [OnePole::k(2300.0, sr), OnePole::k(6500.0, sr)];
        let grain_k = OnePole::k(240.0, sr);

        // One slurp for every turn, sharp where the lip closes.
        let far = self.far;
        turn(&mut self.round, lerp(2.1, 5.4, far) * dt);
        let lip = smooth(self.round, 0.0, 0.09) * (1.0 - self.round).powi(2);
        let slurp_k = SvfK::new(glide(260.0, 760.0, 0.35 * far + 0.65 * lip), 3.2, sr);
        let hole = glide(74.0, 156.0, far) * (1.0 + 0.06 * sin1(self.round));
        let pool_loud = self.pool * glide(0.32, 1.0, far);
        if self.pool > 0.05 && self.rng.happens(lerp(9.0, 34.0, far), dt) {
            self.next = (self.next + 1) % self.bubbles.len();
            self.bubbles[self.next] = Bubble {
                phase: 0.0,
                hz: self.rng.range(240.0, 820.0) * (1.0 + 0.4 * far),
                level: self.rng.range(0.25, 1.0),
            };
        }
        let rise = 1.0 + 9.0 * dt;
        let fades = decay(0.075, sr);

        for (l, r) in left.iter_mut().zip(right.iter_mut()) {
            let noise = [self.rng.bi(), self.rng.bi()];
            let mut ears = [0.0f32; 2];
            if self.wave + self.foam > 1.0e-4 {
                let grain = (self.grain.low(self.rng.bi(), grain_k) * 9.0)
                    .abs()
                    .min(1.6);
                for (e, ear) in ears.iter_mut().enumerate() {
                    let deep = self.deep[e].run(noise[e], &deep_k).low;
                    let roar = self.roar[e].run(noise[e], &roar_k);
                    let dull = self.hiss[0].high(noise[e], hiss_k[0]);
                    *ear += self.wave * throb * (5.5 * deep + 3.4 * roar.low);
                    *ear += 0.30 * self.foam * (0.5 + 0.5 * grain) * dull;
                }
                let curl = self.curl.run(noise[0] + noise[1], &curl_k).band;
                ears = ears.map(|x| x + 1.1 * self.wave * curl);
            }
            if self.pool > 1.0e-4 {
                let mut y = 0.0;
                turn(&mut self.hole[0], hole / sr);
                turn(&mut self.hole[1], 1.51 * hole / sr);
                y += 0.30 * soft(1.6 * sin1(self.hole[0])) + 0.12 * sin1(self.hole[1]);
                for (e, ear) in ears.iter_mut().enumerate() {
                    let wet = self.slurp[e].run(noise[e], &slurp_k);
                    *ear += pool_loud * (0.25 + 1.5 * lip) * (0.8 * wet.band + 0.35 * wet.low);
                }
                for bubble in &mut self.bubbles {
                    turn(&mut bubble.phase, bubble.hz / sr);
                    y += 0.34 * bubble.level * sin1(bubble.phase);
                    bubble.level = settle(bubble.level * fades);
                }
                ears = ears.map(|x| x + pool_loud * y);
            }
            let (a, b) = self.out.run(ears[0], ears[1]);
            *l = a;
            *r = b;
        }
        for bubble in &mut self.bubbles {
            bubble.hz = (bubble.hz * rise).min(2600.0);
        }
    }
}

const LOUD: f32 = 0.6;

dsp::worklet!(Water);

#[cfg(test)]
mod tests {
    use super::*;
    use dsp::measure::{param, report, run, Stereo, SR};

    fn at(name: &str) -> usize {
        param::<Water>(name)
    }
    fn part(s: &Stereo, from: f32, to: f32) -> &[[f32; 2]] {
        &s[(from * SR) as usize..(to * SR) as usize]
    }
    fn pool() -> Stereo {
        run::<Water>(4.0, |t, v| {
            v[at("pool")] = if t < 1.9 { 0.01 + t / 1.95 } else { 0.0 };
        })
    }

    #[test]
    fn a_wave_is_there_at_once_and_runs_off() {
        let s = run::<Water>(4.0, |t, v| v[at("wave")] = f32::from(t < 1.3));
        let [first, whole, off] =
            [(0.0, 0.1), (0.2, 1.3), (1.5, 1.7)].map(|(a, b)| report(part(&s, a, b)).rms);
        assert!(first > whole - 6.0, "{first} {whole}");
        assert!(off < whole - 6.0 && off > whole - 30.0, "{off} {whole}");
        assert_eq!(s[s.len() - 1], [0.0; 2]);
    }

    #[test]
    fn a_whirlpool_says_how_long_you_have() {
        let s = pool();
        let [early, late, over] =
            [(0.2, 0.7), (1.3, 1.8), (2.1, 2.3)].map(|(a, b)| report(part(&s, a, b)).rms);
        assert!(late > early + 5.0, "{early} {late}");
        assert!(over < late - 30.0, "{over}");
    }

    #[test]
    fn it_can_be_told_to_be_still() {
        let s = run::<Water>(1.0, |t, v| {
            v[at("wave")] = f32::from(t < 0.3);
            v[at("pool")] = 0.5 * f32::from(t < 0.3);
            v[at("still")] = f32::from(t >= 0.3);
        });
        assert!(report(part(&s, 0.0, 0.3)).rms > -30.0);
        assert!(part(&s, 0.31, 0.99).iter().all(|x| *x == [0.0; 2]));
    }

    /// It is one voice for a whole match.
    #[test]
    fn the_tenth_whirlpool_sounds_like_the_first() {
        let s = run::<Water>(80.0, |t, v| {
            let t = t % 8.0;
            v[at("pool")] = if t < 1.9 { 0.01 + t / 1.95 } else { 0.0 };
            v[at("wave")] = f32::from((4.0..5.3).contains(&t));
        });
        assert!(s.iter().flatten().all(|x| x.is_finite()));
        let [first, last] = [0.0, 72.0].map(|from| report(part(&s, from, from + 6.0)));
        assert!(
            (first.rms - last.rms).abs() < 1.5,
            "{} {}",
            first.rms,
            last.rms
        );
    }
}
