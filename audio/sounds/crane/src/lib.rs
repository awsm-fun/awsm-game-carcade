//! The Drydock's crane: a magnet as wide as a truck, that takes whatever stands on its mark.
//!
//! **What makes the energy:** electric motors, and tons on a steel rope.
//! * **warns:** a horn at the mark, that yelps up, faster and faster, and stays up for the last
//!   moment. This is the time to leave.
//! * **runs and lifts:** the trolley's wheels on their rails, and the winch: a whine that goes
//!   up and down with the speed, over the ticking of the drum.
//! * **live:** the magnet is on. Iron that is pulled a hundred times a second hums, and what
//!   hangs from it buzzes along.
//! * **holds:** the rope creaks under the weight: it slips by a hair, holds, and slips again.
//! * **grab:** iron on tin, or only on the ground.
//! * **drop:** a relay falls, the hum dies, and the rope whips up.
//!
//! The horn is a voice of its own at the mark, the rest is where the magnet is.
//!
//! Aims at a gain of 1: the horn at -12 dB rms, most of it 500 .. 3000 Hz. The magnet at -30
//! alone and at -21 with something on it, most of it under 400 Hz. The winch at full speed at
//! -22, the trolley at -27. A catch peaks just under 0 and is 20 dB down in a third of a second,
//! an empty one is 5 dB less.

use dsp::*;

type Mode = (f32, f32, f32); // Hz, seconds, how loud

/// The magnet, struck: a plate of solid iron.
const PLATE: [Mode; 6] = [
    (131.0, 0.75, 0.9),
    (287.0, 0.70, 0.7),
    (613.0, 0.62, 0.55),
    (1147.0, 0.45, 0.4),
    (2190.0, 0.26, 0.28),
    (3710.0, 0.14, 0.16),
];
/// A steel rope as thick as an arm: where it creaks.
const ROPE: [Mode; 4] = [
    (418.0, 0.050, 0.8),
    (907.0, 0.036, 0.7),
    (1730.0, 0.024, 0.45),
    (2950.0, 0.014, 0.2),
];
const HUM: f32 = 100.0;

#[repr(usize)]
enum P {
    Warns,
    Runs,
    Lifts,
    Live,
    Holds,
    Grab,
    Catch,
    Drop,
    Still,
    Doppler,
    Air,
    Gain,
}

pub struct Crane {
    sr: f32,
    rng: Rng,
    counts: [f32; 2],
    stills: f32,
    left: f32, // seconds of what still sounds
    // The horn.
    yelp: f32, // 0 .. 1 in this one
    reed: f32,
    blows: f32,
    throat: [Svf; 2],
    // The motors.
    speeds: [f32; 2],
    whine: [f32; 3],
    roll: [Svf; 2],
    drum: f32,
    tick: Blow,
    // The magnet.
    hum: f32,
    live: f32,
    load: f32,
    buzz: Svf,
    rope: Modes<4>,
    slips: Blow,
    creaks: (f32, f32, f32), // seconds left of this one, slips a second, how far to the next
    // Blows.
    plate: Modes<6>,
    push: Blow,
    tin: Fade,
    tin_band: Svf,
    boom: Fade,
    boom_at: (f32, f32), // phase, Hz
    whip: (f32, Fade),   // seconds into it
    whip_band: Svf,
    out: Out,
}

impl Processor for Crane {
    const PARAMS: &'static [ParamDesc] = &[
        ParamDesc::new("warns", 0.0, 1.0, 0.0), // 0: it doesn't; up to 1: it comes down now
        ParamDesc::new("runs", 0.0, 100.0, 0.0), // m/s over the ground
        ParamDesc::new("lifts", -100.0, 100.0, 0.0), // m/s, up
        ParamDesc::new("live", 0.0, 1.0, 0.0),  // 1: the magnet is on
        ParamDesc::new("holds", 0.0, 1.0, 0.0), // 1: something hangs from it
        ParamDesc::new("grab", 0.0, 1.0e6, 0.0),
        ParamDesc::new("catch", 0.0, 1.0, 0.0), // 1: it came down on a car
        ParamDesc::new("drop", 0.0, 1.0e6, 0.0),
        ParamDesc::new("still", 0.0, 1.0e6, 0.0), // what sounds is over: a pause, another match
        ParamDesc::new("doppler", 0.5, 2.0, 1.0),
        ParamDesc::new("air", 0.0, 1.0, 0.0),
        ParamDesc::new("gain", 0.0, 4.0, 1.0),
    ];

    fn new(sr: f32) -> Self {
        Crane {
            sr,
            rng: Rng::new(0xc7a9),
            counts: [0.0; 2],
            stills: 0.0,
            left: 0.0,
            yelp: 0.0,
            reed: 0.0,
            blows: 0.0,
            throat: Default::default(),
            speeds: [0.0; 2],
            whine: [0.0; 3],
            roll: Default::default(),
            drum: 0.0,
            tick: Blow::default(),
            hum: 0.0,
            live: 0.0,
            load: 0.0,
            buzz: Svf::default(),
            rope: Modes::default(),
            slips: Blow::default(),
            creaks: (0.0, 0.0, 0.0),
            plate: Modes::default(),
            push: Blow::default(),
            tin: Fade::default(),
            tin_band: Svf::default(),
            boom: Fade::default(),
            boom_at: (0.0, 60.0),
            whip: (0.0, Fade::default()),
            whip_band: Svf::default(),
            out: Out::default(),
        }
    }

    fn process(&mut self, _input: &[&[f32]], output: &mut [&mut [f32]], params: &Params) {
        let p = |i: P| params.get(i as usize);
        let sr = self.sr;
        let frames = output.first().map_or(0, |c| c.len());
        let ends = p(P::Still) != self.stills;
        self.stills = p(P::Still);
        let warns = p(P::Warns);
        let speeds = [p(P::Runs), p(P::Lifts)];
        let (live, holds) = (p(P::Live), p(P::Holds));
        if warns > 0.0 || live > 0.0 || holds > 0.0 || speeds.iter().any(|v| v.abs() > 0.05) {
            if self.left <= 0.0 {
                self.out.jump();
            }
            self.left = self.left.max(1.5);
        }
        self.listen(params);
        if self.left <= 0.0 {
            silence(output);
            return;
        }
        self.left -= frames as f32 / sr;
        let gain = if ends { 0.0 } else { p(P::Gain) };
        self.out.set(p(P::Air), gain * LOUD, frames, sr);
        let doppler = p(P::Doppler);
        let [left, right] = output else { return };
        for (left, right) in left.chunks_mut(SLICE).zip(right.chunks_mut(SLICE)) {
            let n = left.len();
            let dt = n as f32 / sr;

            // The horn: each yelp climbs, and the last one stays up there.
            let last = warns > 0.88;
            if warns > 0.0 {
                self.yelp += dt * lerp(1.7, 6.0, warns);
                if self.yelp >= 1.0 {
                    self.yelp = if last { 1.0 } else { self.yelp - 1.0 };
                }
            } else {
                self.yelp = 0.0;
            }
            let blows = if warns > 0.0 && (last || self.yelp < 0.86) {
                1.0
            } else {
                0.0
            };
            self.blows = settle(self.blows + toward(0.006, n, sr) * (blows - self.blows));
            let reed = glide(520.0, 1040.0, smooth(self.yelp, 0.0, 0.7)) * doppler / sr;
            let throat_k = [SvfK::new(1350.0, 1.0, sr), SvfK::new(2600.0, 1.4, sr)];

            // Motors take a moment, and none turns as fast as the magnet falls.
            for (speed, to) in self.speeds.iter_mut().zip(speeds) {
                *speed = settle(*speed + toward(0.06, n, sr) * (to - *speed));
            }
            let [runs, lifts] = self.speeds.map(|v| v.abs() / (1.0 + v.abs() / 22.0));
            let revs = [31.0 * lifts, 74.5 * lifts, 47.0 * runs].map(|hz| hz * doppler / sr);
            let turns = [
                0.10 * (lifts / 10.0).min(1.0),
                0.055 * (lifts / 10.0).min(1.0),
                0.05 * (runs / 10.0).min(1.0),
            ];
            let roll_k = [
                SvfK::new(260.0 + 12.0 * runs, 0.8, sr),
                SvfK::new(1500.0 + 40.0 * runs, 0.9, sr),
            ];
            let rolls = 0.42 * (runs / 12.0).min(1.0);
            self.drum += dt * 1.6 * lifts;
            if self.drum >= 1.0 {
                self.drum -= 1.0;
                self.tick = Blow::new(0.0005, 0.10 * self.rng.range(0.6, 1.0), sr);
            }

            self.live = settle(self.live + toward(0.03, n, sr) * (live - self.live));
            self.load = settle(self.load + toward(0.05, n, sr) * (holds - self.load));
            let hums = 0.045 * self.live + 0.075 * self.load;
            let buzz_k = SvfK::new(1150.0, 1.6, sr);
            // Under a load that swings: slower when it hangs still.
            let strain = self.load * (0.35 + 0.065 * (runs + lifts));
            if self.creaks.0 <= 0.0 && self.rng.happens(2.6 * strain, dt) {
                let bend = self.rng.vary(1.0 + 0.10 * lifts / 15.0, 0.08);
                for (i, (hz, t, g)) in ROPE.into_iter().enumerate() {
                    self.rope.set(i, hz * bend, t, g, sr);
                }
                self.creaks = (self.rng.range(0.15, 0.6), self.rng.range(34.0, 70.0), 0.0);
            }
            if self.creaks.0 > 0.0 {
                self.creaks.0 -= dt;
                // It lets go more and more seldom, until it holds.
                self.creaks.1 *= 1.0 - 0.9 * dt;
                self.creaks.2 += self.creaks.1 * dt;
                if self.creaks.2 >= 1.0 {
                    self.creaks.2 -= self.rng.range(0.8, 1.2);
                    let force = 0.55 * strain.sqrt().min(1.2) * self.rng.range(0.5, 1.0);
                    self.slips = Blow::new(0.0007, force, sr);
                }
            }

            let whips = self.whip.1.level > 0.0;
            self.whip.0 += dt;
            let whip_k = SvfK::new(glide(700.0, 3600.0, (self.whip.0 / 0.16).min(1.0)), 1.6, sr);
            let tin_k = SvfK::new(1900.0, 0.7, sr);

            for (l, r) in left.iter_mut().zip(right.iter_mut()) {
                let (n1, n2) = (self.rng.bi(), self.rng.bi());
                let mut y = 0.0;
                let mut ears = [0.0; 2];
                if self.blows > 0.0 {
                    turn(&mut self.reed, reed);
                    let x = soft(4.0 * (sin1(self.reed) - 0.35));
                    let a = self.throat[0].run(x, &throat_k[0]);
                    let b = self.throat[1].run(x, &throat_k[1]);
                    y += self.blows * (0.10 * a.low + 0.42 * a.band + 0.34 * b.band);
                }
                for ((phase, step), loud) in self.whine.iter_mut().zip(revs).zip(turns) {
                    if loud > 0.0 {
                        turn(phase, step);
                        y += loud * soft(1.6 * sin1(*phase) + 0.5 * sin1((3.0 * *phase).fract()));
                    }
                }
                if rolls > 0.0 {
                    let low = self.roll[0].run(0.5 * (n1 + n2), &roll_k[0]).band;
                    y += rolls * (0.6 * low + 0.22 * self.roll[1].run(n2, &roll_k[1]).band);
                    ears[0] += 0.02 * rolls * n1;
                    ears[1] += 0.02 * rolls * n2;
                }
                if hums > 0.0 {
                    turn(&mut self.hum, HUM / sr);
                    let x = soft(2.6 * sin1(self.hum));
                    // The plate lets go for a moment in each half wave.
                    let edge = soft(9.0 * (sin1(self.hum).abs() - 0.86));
                    y += hums * x;
                    y += (0.4 * hums + 0.05 * self.load) * self.buzz.run(edge, &buzz_k).band;
                }
                y += self.rope.push(self.slips.step());
                y += self.plate.push(self.push.step() + self.tick.step());
                if self.tin.level > 0.0 {
                    y += self.tin_band.run(n1 * self.tin.step(), &tin_k).band;
                }
                if self.boom.level > 0.0 {
                    turn(&mut self.boom_at.0, self.boom_at.1 / sr);
                    self.boom_at.1 += (48.0 - self.boom_at.1) * (9.0 / sr);
                    y += self.boom.step() * sin1(self.boom_at.0);
                }
                if whips {
                    y += self.whip_band.run(n2 * self.whip.1.step(), &whip_k).band;
                }
                let (a, b) = self.out.run(y + ears[0], y + ears[1]);
                *l = a;
                *r = b;
            }
        }
        if ends {
            *self = Crane {
                rng: self.rng,
                counts: self.counts,
                stills: self.stills,
                ..Crane::new(sr)
            };
        }
    }
}

impl Crane {
    /// What happens to it now.
    fn listen(&mut self, params: &Params) {
        let p = |i: P| params.get(i as usize);
        let now = [P::Grab, P::Drop].map(p);
        let [grab, drop] = core::array::from_fn(|i| now[i] != self.counts[i] && now[i] != 0.0);
        self.counts = now;
        let sr = self.sr;
        if self.left <= 0.0 && (grab || drop) {
            self.out.jump();
        }
        if grab {
            let hard = if p(P::Catch) > 0.5 { 1.0 } else { 0.5 };
            self.strike(0.0009, 1.1 * hard);
            self.tin = Fade::new(0.9 * hard, 0.05 + 0.09 * hard, sr);
            self.boom = Fade::new(0.36 * hard, 0.22, sr);
            self.boom_at = (0.0, 128.0);
            self.left = self.left.max(1.6);
        }
        if drop {
            self.strike(0.0004, 0.35);
            self.tin = Fade::new(0.45, 0.012, sr);
            self.whip = (0.0, Fade::new(0.7, 0.24, sr));
            self.left = self.left.max(1.2);
        }
    }

    /// No two blows are the same.
    fn strike(&mut self, seconds: f32, force: f32) {
        for (i, (hz, t, g)) in PLATE.into_iter().enumerate() {
            let g = g * self.rng.range(0.7, 1.1);
            self.plate.set(i, self.rng.vary(hz, 0.02), t, g, self.sr);
        }
        self.push = Blow::new(seconds, force, self.sr);
    }
}

const LOUD: f32 = 0.9;

dsp::worklet!(Crane);

#[cfg(test)]
mod tests {
    use super::*;
    use dsp::measure::{param, report, run, Stereo, SR};

    fn at(name: &str) -> usize {
        param::<Crane>(name)
    }
    fn part(s: &Stereo, from: f32, to: f32) -> &[[f32; 2]] {
        &s[(from * SR) as usize..(to * SR) as usize]
    }

    #[test]
    fn the_horn_yelps_faster_and_faster_and_then_stays() {
        let s = run::<Crane>(5.0, |t, v| {
            v[at("warns")] = if t < 4.0 { (0.25 * t).max(0.01) } else { 0.0 };
        });
        // It is quiet between two yelps.
        let loud: Vec<f32> = s.chunks(480).map(|c| report(c).rms).collect();
        let gaps = |from: usize, to: usize| {
            (from + 1..to)
                .filter(|i| loud[*i] < -30.0 && loud[i - 1] >= -30.0)
                .count()
        };
        let [early, late, end] = [gaps(5, 160), gaps(160, 320), gaps(356, 399)];
        assert!(
            early >= 1 && late > early && end == 0,
            "{early} {late} {end}"
        );
        assert_eq!(s[s.len() - 1], [0.0; 2]);
    }

    #[test]
    fn a_catch_is_louder_than_the_bare_ground_and_a_load_creaks() {
        let grabs = |catch: f32| {
            run::<Crane>(3.0, |t, v| {
                v[at("live")] = 1.0;
                v[at("grab")] = f32::from(t > 0.5);
                v[at("catch")] = catch;
                v[at("holds")] = if t > 0.5 { catch } else { 0.0 };
            })
        };
        let (car, none) = (grabs(1.0), grabs(0.0));
        let hit = |s: &Stereo| report(part(s, 0.5, 0.6)).rms;
        assert!(hit(&car) > hit(&none) + 3.0, "{} {}", hit(&car), hit(&none));
        let hangs = |s: &Stereo| report(part(s, 2.0, 3.0)).rms;
        assert!(hangs(&car) > hangs(&none) + 3.0);
    }

    #[test]
    fn it_ends_and_what_ends_is_silent() {
        let s = run::<Crane>(4.0, |t, v| {
            v[at("runs")] = if t < 1.0 { 20.0 } else { 0.0 };
            v[at("holds")] = f32::from(t < 1.0);
            v[at("drop")] = f32::from(t > 1.0);
        });
        assert_eq!(s[s.len() - 1], [0.0; 2]);
        let s = run::<Crane>(2.0, |t, v| {
            v[at("holds")] = f32::from(t < 1.0);
            v[at("still")] = f32::from(t > 1.0);
        });
        assert_eq!(
            report(part(&s, 1.05, 2.0)).peak,
            report(&[[0.0; 2]; 480]).peak
        );
    }
}
