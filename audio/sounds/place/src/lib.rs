//! The place when nobody shoots.
//!
//! **The pier:** the sea all around and under it, and gulls.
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
//!
//! **The street** after rain, at night:
//!
//! * **City:** far away and everywhere, a breath of traffic. Now and then one car goes by
//!   behind the houses, its tyres hissing on the wet road.
//! * **Neon:** two signs hum, twice as high as the mains, one with a loose contact. Like the
//!   gulls they stay where they are when you turn.
//! * **Drops** still fall from the awnings.
//!
//! Aims at a gain of 1: the same -30 dB rms, so that no arena is louder than the other; most
//! of it under 400 Hz, the signs 6 to 10 dB under the city.
//!
//! **The dock** ([dock]): generators, wind over steel, a container that is set down far away.
//!
//! Aims at a gain of 1: -30 dB rms again, lower than the pier, and with a bang 10 dB over it now
//! and then.
//!
//! **The swamp** ([swamp]): rain, insects, frogs, and a storm that is still far away.
//!
//! Aims at a gain of 1: -32 dB rms, with the frogs 10 dB over it, 200 .. 1500 Hz, and the insects
//! under it, over 3 kHz. In the wind the animals are gone within a second; back after five.
//!
//! In all of them **people watch** ([crowd]): they cheer when somebody is wrecked, and sigh when he did
//! it himself.
//!
//! Aims at a gain of 1: nothing for a third of a second, all of them within another half; a
//! cheer -10 dB rms, most of it 400 .. 1600 Hz, gone after 3 s. A sigh is 3 dB less, has its
//! middle an octave lower, and is gone after 2.

use dsp::*;

mod crowd;
mod dock;
mod swamp;
use crowd::Crowd;
use dock::Dock;
use swamp::{Swamp, Weather};

#[repr(usize)]
enum P {
    Where,
    Sea,
    Gulls,
    Turn,
    Joy,
    Much,
    Trigger,
    Soft,
    Wind,
    Rain,
    Under,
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
    street: Street,
    dock: Dock,
    crowd: Crowd,
    trigger: f32,
    soft: f32,
    swamp: Swamp,
    out: Out,
}

impl Processor for Place {
    const PARAMS: &'static [ParamDesc] = &[
        ParamDesc::new("where", 0.0, 3.0, 0.0), // 0 the pier, 1 a street, 2 a dock, 3 a swamp
        ParamDesc::new("sea", 0.0, 1.0, 0.7),   // how near the edge you are
        ParamDesc::new("gulls", 0.0, 1.0, 1.0), // how many: none, some
        ParamDesc::new("turn", -1.0, 1.0, 0.0), // where you look, in turns
        ParamDesc::new("joy", 0.0, 1.0, 1.0),   // the crowd: 0 sighs, 1 cheers
        ParamDesc::new("much", 0.0, 1.0, 1.0),
        ParamDesc::new("trigger", 0.0, 1.0e6, 0.0),
        ParamDesc::new("soft", 0.0, 1.0, 1.0), // the place itself, as it comes back after a pause
        ParamDesc::new("wind", 0.0, 1.0, 0.0), // the storm's: the animals hide from it
        ParamDesc::new("rain", 0.0, 1.0, 0.3),
        ParamDesc::new("under", 0.0, 1.0, 0.0), // 1: you have a roof over you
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
            street: Street::default(),
            dock: Dock::default(),
            crowd: Crowd::default(),
            trigger: 0.0,
            soft: 0.0,
            swamp: Swamp::default(),
            out: Out::default(),
        }
    }

    fn process(&mut self, _input: &[&[f32]], output: &mut [&mut [f32]], params: &Params) {
        let p = |i: P| params.get(i as usize);
        let sr = self.sr;
        let frames = output.first().map_or(0, |c| c.len());
        if p(P::Trigger) != self.trigger {
            self.trigger = p(P::Trigger);
            if self.trigger != 0.0 {
                self.crowd.sees(p(P::Joy), p(P::Much), &mut self.rng);
            }
        }
        if p(P::Gain) <= 0.0 {
            // Nobody cheers on after a pause.
            self.crowd.leaves();
            // It comes back as loud as it then is, and not as it was.
            self.out.jump();
            self.soft = p(P::Soft);
            silence(output);
            return;
        }
        self.out.set(p(P::Air), p(P::Gain) * LOUD, frames, sr);
        let dt = frames as f32 / sr;
        let step = (p(P::Soft) - self.soft) / frames.max(1) as f32;
        if p(P::Where) > 0.5 {
            let street = p(P::Where) < 1.5;
            let dock = p(P::Where) < 2.5;
            let turned = p(P::Turn);
            let weather = Weather {
                wind: p(P::Wind),
                rain: p(P::Rain),
                under: p(P::Under),
            };
            let [left, right] = output else { return };
            for (left, right) in left.chunks_mut(SLICE).zip(right.chunks_mut(SLICE)) {
                if street {
                    self.street.run(left, right, turned, &mut self.rng, sr);
                } else if dock {
                    self.dock.run(left, right, turned, &mut self.rng, sr);
                } else {
                    self.swamp
                        .run(left, right, turned, weather, &mut self.rng, sr);
                }
                self.softly(left, right, step);
                self.crowd.run(left, right, turned, &mut self.rng, sr);
                for (l, r) in left.iter_mut().zip(right.iter_mut()) {
                    (*l, *r) = self.out.run(*l, *r);
                }
            }
            return;
        }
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
                let (l, r) = ears(g.side, turned);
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
                left[i] = ears[0] + cries[0][i];
                right[i] = ears[1] + cries[1][i];
            }
            self.softly(left, right, step);
            self.crowd.run(left, right, turned, &mut self.rng, sr);
            for (l, r) in left.iter_mut().zip(right.iter_mut()) {
                (*l, *r) = self.out.run(*l, *r);
            }
        }
    }
}

/// A neon sign.
#[derive(Clone, Copy, Default)]
struct Sign {
    phase: f32,
    /// 1: lit. A loose contact makes it stutter.
    lit: f32,
    off: f32, // seconds until it is lit again
    buzz: Svf,
}

#[derive(Clone, Copy, Default)]
struct Street {
    breath: [f32; 2],
    far: [[OnePole; 2]; 2],
    passes: f32, // where in passing a car is, 0 .. 1; under 0: seconds until it comes
    lasts: f32,
    way: f32,
    side: f32,
    wet: Svf,
    signs: [Sign; 2],
    drop: Fade,
    drop_at: (f32, f32), // phase, Hz
    drop_side: f32,
}

/// How much of a sound from there each ear gets. `side`: turns, in the world.
fn ears(side: f32, turned: f32) -> (f32, f32) {
    let side = sin1((side - turned).rem_euclid(1.0)); // -1 left, 1 right
    ((0.5 * (1.0 - side)).sqrt(), (0.5 * (1.0 + side)).sqrt())
}

impl Street {
    fn run(&mut self, left: &mut [f32], right: &mut [f32], turned: f32, rng: &mut Rng, sr: f32) {
        let dt = left.len() as f32 / sr;
        let mut swell = 0.0;
        for (b, every) in self.breath.iter_mut().zip([9.1, 14.3]) {
            turn(b, dt / every);
            swell += 0.5 + 0.5 * sin1(*b);
        }
        let city = 0.55 + 0.25 * swell;
        let far_k = [OnePole::k(210.0, sr), OnePole::k(420.0, sr)];

        // A car behind the houses.
        if self.passes < 0.0 {
            self.passes = (self.passes + dt).min(0.0);
        } else {
            if self.lasts > 0.0 {
                self.passes += dt / self.lasts;
            }
            if self.passes >= 1.0 || self.lasts == 0.0 {
                self.passes = -rng.range(4.0, 13.0);
                self.lasts = rng.range(2.6, 4.5);
                self.side = rng.uni();
                self.way = if rng.uni() < 0.5 { -0.3 } else { 0.3 };
            }
        }
        let t = self.passes.max(0.0);
        let hiss = 0.055 * (smooth(t, 0.0, 0.5) * (1.0 - smooth(t, 0.5, 1.0))).powi(2);
        let hiss_k = SvfK::new(lerp(1250.0, 950.0, t), 0.6, sr);
        let hiss_at = ears(self.side + self.way * (t - 0.5), turned);

        // The signs.
        let mut hum = [0.0; 2];
        let mut hum_at = [(0.0, 0.0); 2];
        for (i, sign) in self.signs.iter_mut().enumerate() {
            sign.off -= dt;
            let loose = i == 1;
            if loose && rng.happens(if sign.lit > 0.5 { 0.25 } else { 6.0 }, dt) {
                sign.off = rng.range(0.02, 0.12);
            }
            let lit = if sign.off > 0.0 { 0.0 } else { 1.0 };
            sign.lit += toward(0.003, left.len(), sr) * (lit - sign.lit);
            hum[i] = 0.030 * sign.lit;
            hum_at[i] = ears([0.13, 0.61][i], turned);
        }
        let buzz_k = SvfK::new(1900.0, 0.8, sr);

        if rng.happens(0.9, dt) {
            self.drop = Fade::new(rng.range(0.01, 0.05), 0.05, sr);
            self.drop_at = (0.0, rng.range(900.0, 2100.0));
            self.drop_side = rng.uni();
        }
        let drop_at = ears(self.drop_side, turned);

        for (l, r) in left.iter_mut().zip(right.iter_mut()) {
            let mut out = [0.0; 2];
            for (e, out) in out.iter_mut().enumerate() {
                let far = self.far[e][0].low(rng.bi(), far_k[0]);
                *out = 0.62 * city * self.far[e][1].low(far, far_k[1]);
            }
            if hiss > 0.0 {
                let y = hiss * self.wet.run(rng.bi(), &hiss_k).band;
                out[0] += hiss_at.0 * y;
                out[1] += hiss_at.1 * y;
            }
            for (i, sign) in self.signs.iter_mut().enumerate() {
                turn(&mut sign.phase, [120.0, 120.4][i] / sr);
                // The gas lights up anew in every half wave: a hum with a sharp edge.
                let edge = soft(12.0 * (sin1(sign.phase) - 0.88));
                let y =
                    hum[i] * (0.55 * sin1(sign.phase) + 2.6 * sign.buzz.run(edge, &buzz_k).band);
                out[0] += hum_at[i].0 * y;
                out[1] += hum_at[i].1 * y;
            }
            if self.drop.level > 0.0 {
                turn(&mut self.drop_at.0, self.drop_at.1 / sr);
                self.drop_at.1 *= 1.0 + 9.0 / sr;
                let y = self.drop.step() * sin1(self.drop_at.0);
                out[0] += drop_at.0 * y;
                out[1] += drop_at.1 * y;
            }
            (*l, *r) = (out[0], out[1]);
        }
    }
}

impl Place {
    /// The place comes back softly after a pause. The people in it don't: they shout about
    /// something that has only just happened.
    fn softly(&mut self, left: &mut [f32], right: &mut [f32], step: f32) {
        if step == 0.0 && self.soft == 1.0 {
            return;
        }
        for (l, r) in left.iter_mut().zip(right.iter_mut()) {
            self.soft = (self.soft + step).clamp(0.0, 1.0);
            *l *= self.soft;
            *r *= self.soft;
        }
    }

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

    /// They have to see it first, and a sigh is no cheer.
    #[test]
    fn people_cheer_and_sigh_and_stop() {
        let [none, sigh, cheer] = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0)].map(|(trigger, joy)| {
            run::<Place>(6.0, |t, v| {
                v[param::<Place>("gulls")] = 0.0;
                v[param::<Place>("joy")] = joy;
                v[param::<Place>("trigger")] = if t > 1.0 { trigger } else { 0.0 };
            })
        });
        let rms = |s: &[[f32; 2]], from: f32, to: f32| {
            report(&s[(48_000.0 * from) as usize..(48_000.0 * to) as usize]).rms
        };
        for s in [&sigh, &cheer] {
            assert!((rms(s, 1.0, 1.25) - rms(&none, 1.0, 1.25)).abs() < 3.0);
            assert!((rms(s, 5.0, 6.0) - rms(&none, 5.0, 6.0)).abs() < 3.0);
        }
        let [n, s, c] = [&none, &sigh, &cheer].map(|x| rms(x, 1.6, 2.4));
        assert!(s > n + 5.0 && c > s + 1.5, "{n} {s} {c}");
        let [s, c] = [&sigh, &cheer].map(|x| report(&x[77_000..115_000]).centre);
        assert!(c > 1.5 * s, "{s} {c}");
    }

    /// The next thing happens while a cheer dies away. They look first, but nobody shuts up for it.
    #[test]
    fn a_cheer_dies_away_by_itself_whatever_comes_next() {
        let [one, two] = [1.0, 2.0].map(|last| {
            run::<Place>(5.0, |t, v| {
                v[param::<Place>("where")] = 1.0;
                v[param::<Place>("much")] = 0.5;
                v[param::<Place>("trigger")] = match t {
                    t if t < 1.0 => 0.0,
                    t if t < 3.0 => 1.0,
                    _ => last,
                };
            })
        });
        let rms = |s: &[[f32; 2]], from: f32, to: f32| {
            report(&s[(48_000.0 * from) as usize..(48_000.0 * to) as usize]).rms
        };
        for i in 0..4 {
            let from = 3.0 + 0.07 * i as f32;
            let [one, two] = [&one, &two].map(|s| rms(s, from, from + 0.07));
            assert!((one - two).abs() < 6.0, "{from} s: {one} {two}");
        }
        let [one, two] = [&one, &two].map(|s| rms(s, 3.8, 4.4));
        assert!(two > one + 6.0, "{one} {two}");
    }

    /// Another arena must not turn the volume up.
    #[test]
    fn the_others_are_as_quiet_as_the_pier_and_lower() {
        let [pier, street, dock, swamp] = [0.0, 1.0, 2.0, 3.0].map(|x| {
            report(&run::<Place>(60.0, |_, v| {
                v[param::<Place>("where")] = x;
            }))
        });
        for other in [street, dock] {
            assert!((pier.rms - other.rms).abs() < 3.0, "{}", other.rms);
            assert!(other.centre < 0.6 * pier.centre, "{}", other.centre);
        }
        // It has insects in it, so it is only as quiet.
        assert!((pier.rms - swamp.rms).abs() < 3.0, "{}", swamp.rms);
    }
}
