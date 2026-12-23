//! What is fired and what blows up. Each is known by its first tenth of a second.
//!
//! * **Gun:** a heavy thing bolted to the bonnet. A crack, a thump you feel through the
//!   car, and the clatter of its bolt. Ten of them a second, each a little different.
//! * **Rocket:** a clunk, then fire: a roar that opens and leaves you.
//! * **Seeker:** a cough of air, then two quick notes: it has seen somebody.
//! * **Pinball:** a spring is pulled and let go, and a steel ball rings.
//! * **Explosion:** the front of the wave, then fire that gets darker, a drop you feel, and
//!   what comes down again. Wider ones are lower and longer.
//! * **Bumper:** a blade of chrome drawn past your ear. When it hits: the biggest bell on
//!   the pier.
//!
//! Aims at a gain of 1: a shot peaks at -8 dB, its crack within 1 ms, -20 dB after 60 ms,
//! so that the next one has room. An explosion of 5 m peaks at -1, 0.9 .. 1.6 s to -40 dB,
//! most of it under 400 Hz; a small one is 6 dB less and shorter. The bumper's bell rings
//! 600 Hz up, over everything, for a second.

use dsp::*;

#[derive(Clone, Copy, PartialEq, Debug)]
#[repr(u32)]
pub enum Kind {
    Shot = 0,
    Jam = 1,
    /// Launches, in the order of sim_weapon.
    Rocket = 2,
    Seeker = 3,
    Pinball = 4,
    /// `power`: metres wide.
    Explosion = 5,
    Splash = 6,
    Flash = 7,
    Parry = 8,
    /// A shield took it.
    Saved = 9,
    /// Somebody took something.
    Pickup = 10,
    /// The steel ball off a wall. `power`: how often so far.
    Bounce = 11,
}

#[repr(usize)]
enum P {
    Trigger,
    Kind,
    Power,
    Near,
    Air,
    Gain,
}

/// A rush of gas or air: noise through a band that moves.
#[derive(Clone, Copy, Default)]
struct Rush {
    age: f32,
    rise: f32,
    fall: f32, // to a thousandth
    hz: (f32, f32),
    time: f32, // of the sweep
    wide: f32,
    level: f32,
    /// How ragged: 0 smooth, 1 torn to bits.
    torn: f32,
    band: Svf,
    k: SvfK,
}

/// A tone that slides: the drop of an explosion, a thump, a chirp.
#[derive(Clone, Copy, Default)]
struct Drop {
    age: f32, // below 0: still to come
    phase: f32,
    hz: (f32, f32),
    time: f32,
    fall: f32,
    level: f32,
    /// Harmonics, for what isn't a thump.
    edge: f32,
}

const NONE: f32 = 1.0e9;

pub struct Weapon {
    sr: f32,
    rng: Rng,
    trigger: f32,
    crack: Fade,
    crack_high: OnePole,
    rushes: [Rush; 3],
    drops: [Drop; 4],
    bell: Modes<6>,
    clatter: Modes<5>,
    blow: Blow,
    second: (f32, Blow), // a later blow, and seconds until then
    tail: Fade,
    tail_low: [OnePole; 2],
    tail_hz: f32,
    debris: Fade,
    debris_after: f32,
    rubble: Modes<4>,
    rubble_blow: Blow,
    ragged: OnePole,
    left: f32,
    out: Out,
}

impl Processor for Weapon {
    const PARAMS: &'static [ParamDesc] = &[
        ParamDesc::new("trigger", 0.0, 1.0e6, 0.0),
        ParamDesc::new("kind", 0.0, 11.0, 0.0),
        ParamDesc::new("power", 0.0, 12.0, 1.0),
        ParamDesc::new("near", 0.0, 1.0, 1.0), // 1: it is on your own car
        ParamDesc::new("air", 0.0, 1.0, 0.0),
        ParamDesc::new("gain", 0.0, 4.0, 1.0),
    ];

    fn new(sr: f32) -> Self {
        Weapon {
            sr,
            rng: Rng::new(0x9001),
            trigger: 0.0,
            crack: Fade::default(),
            crack_high: OnePole::default(),
            rushes: Default::default(),
            drops: [Drop {
                age: NONE,
                ..Default::default()
            }; 4],
            bell: Modes::default(),
            clatter: Modes::default(),
            blow: Blow::default(),
            second: (0.0, Blow::default()),
            tail: Fade::default(),
            tail_low: Default::default(),
            tail_hz: 300.0,
            debris: Fade::default(),
            debris_after: 0.0,
            rubble: Modes::default(),
            rubble_blow: Blow::default(),
            ragged: OnePole::default(),
            left: 0.0,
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
                self.fire(
                    p(P::Kind).max(0.0) as u32,
                    p(P::Power),
                    p(P::Near).clamp(0.0, 1.0),
                );
            }
        }
        if self.left <= 0.0 {
            silence(output);
            return;
        }
        self.left -= frames as f32 / sr;
        self.out.set(p(P::Air), p(P::Gain) * LOUD, frames, sr);
        let [left, right] = output else { return };
        for (left, right) in left.chunks_mut(SLICE).zip(right.chunks_mut(SLICE)) {
            self.slice(left, right);
        }
    }
}

impl Weapon {
    fn slice(&mut self, left: &mut [f32], right: &mut [f32]) {
        let sr = self.sr;
        let dt = left.len() as f32 / sr;
        let mut envelopes = [(0.0f32, 0.0f32); 3];
        for (rush, envelope) in self.rushes.iter_mut().zip(envelopes.iter_mut()) {
            if rush.level <= 0.0 {
                continue;
            }
            let at = |t: f32| {
                if t < 0.0 {
                    return 0.0;
                }
                rush.level
                    * smooth(t, 0.0, rush.rise)
                    * (-6.9 * (t - rush.rise).max(0.0) / rush.fall).exp()
            };
            *envelope = (at(rush.age), at(rush.age + dt));
            let t = (rush.age.max(0.0) / rush.time).min(1.0);
            rush.k = SvfK::new(glide(rush.hz.0, rush.hz.1, t.sqrt()), rush.wide, sr);
            rush.age += dt;
            if rush.age > rush.rise + rush.fall {
                rush.level = 0.0;
            }
        }
        let mut steps = [(0.0f32, 0.0f32, 0.0f32); 4];
        for (drop, step) in self.drops.iter_mut().zip(steps.iter_mut()) {
            if drop.age >= 0.0 && drop.age < NONE {
                let at = |t: f32| drop.level * (t / 0.0025).min(1.0) * (-6.9 * t / drop.fall).exp();
                *step = (
                    (drop.hz.1 + (drop.hz.0 - drop.hz.1) * (-drop.age / drop.time).exp()) / sr,
                    at(drop.age),
                    at(drop.age + dt),
                );
            }
            drop.age = if drop.age > drop.fall {
                NONE
            } else {
                drop.age + dt
            };
        }
        self.second.0 -= dt;
        self.debris_after -= dt;
        let tail_k = OnePole::k(self.tail_hz, sr);
        let ragged_k = OnePole::k(70.0, sr);
        let crack_k = OnePole::k(900.0, sr);
        let part = 1.0 / left.len() as f32;

        for (i, (l, r)) in left.iter_mut().zip(right.iter_mut()).enumerate() {
            let part = part * i as f32;
            let noise = self.rng.bi();
            let mut y = 0.0;
            let sharp = self.crack.step() * noise;
            y += 0.8 * self.crack_high.high(sharp, crack_k) + 0.4 * sharp;

            let gust = (self.ragged.low(self.rng.bi(), ragged_k) * 16.0).abs();
            for (rush, (from, to)) in self.rushes.iter_mut().zip(envelopes) {
                if from + to > 0.0 {
                    let b = rush
                        .band
                        .run(noise * lerp(1.0, gust.min(2.2), rush.torn), &rush.k);
                    y += lerp(from, to, part) * (b.band + 0.5 * b.low);
                }
            }
            for (drop, (step, from, to)) in self.drops.iter_mut().zip(steps) {
                if step > 0.0 {
                    turn(&mut drop.phase, step);
                    let x = sin1(drop.phase);
                    y += lerp(from, to, part) * lerp(x, soft(3.0 * x) + 0.4 * x * x, drop.edge);
                }
            }
            let mut push = self.blow.step();
            if self.second.0 <= 0.0 {
                push += self.second.1.step();
            }
            y += self.bell.push(push) + self.clatter.push(push);

            let debris = if self.debris_after <= 0.0 {
                self.debris.step()
            } else {
                0.0
            };
            if debris > 0.003 && self.rng.happens(6.0 + 42.0 * debris, 1.0 / sr) {
                self.rubble_blow = Blow::new(
                    self.rng.range(0.0008, 0.003),
                    0.45 * debris.sqrt() * self.rng.range(0.15, 1.0),
                    sr,
                );
            }
            y += self.rubble.push(self.rubble_blow.step());

            // What stays in the air is all around.
            let tail = self.tail.step();
            let a = 3.0 * tail * self.tail_low[0].low(noise, tail_k);
            let b = 3.0 * tail * self.tail_low[1].low(self.rng.bi(), tail_k);
            let (a, b) = self.out.run(y + a, y + b);
            *l = a;
            *r = b;
        }
    }

    fn rush(
        &mut self,
        i: usize,
        level: f32,
        rise: f32,
        fall: f32,
        hz: (f32, f32),
        time: f32,
        wide: f32,
        torn: f32,
    ) {
        self.rushes[i] = Rush {
            age: 0.0,
            rise,
            fall,
            hz,
            time,
            wide,
            level,
            torn,
            ..self.rushes[i]
        };
    }

    fn drop(
        &mut self,
        i: usize,
        after: f32,
        level: f32,
        hz: (f32, f32),
        time: f32,
        fall: f32,
        edge: f32,
    ) {
        self.drops[i] = Drop {
            age: -after,
            phase: 0.0,
            hz,
            time,
            fall,
            level,
            edge,
        };
    }

    fn ring(&mut self, modes: [(f32, f32, f32); 6]) {
        for (i, (hz, t, g)) in modes.into_iter().enumerate() {
            self.bell.set(i, hz, t, g, self.sr);
        }
    }

    fn metal(&mut self, modes: [(f32, f32, f32); 5]) {
        for (i, (hz, t, g)) in modes.into_iter().enumerate() {
            let hz = self.rng.vary(hz, 0.03);
            self.clatter.set(i, hz, t, g, self.sr);
        }
    }

    fn fire(&mut self, kind: u32, power: f32, near: f32) {
        let sr = self.sr;
        let v = self.rng.vary(1.0, 0.05);
        let loud = self.rng.range(0.85, 1.05);
        if self.left <= 0.0 {
            self.out.jump();
        }
        if kind != Kind::Shot as u32 {
            // It has the voice to itself. The gun goes on ringing into its next shot.
            self.rushes = Default::default();
            self.drops = [Drop {
                age: NONE,
                ..Default::default()
            }; 4];
            self.bell.still();
            self.clatter.still();
            self.crack = Fade::default();
            self.tail = Fade::default();
            self.debris = Fade::default();
            self.blow = Blow::default();
            self.second = (0.0, Blow::default());
        }
        let mut goes_on = 0.8f32;
        match kind {
            0 => {
                self.crack = Fade::new(0.85 * loud, 0.022 * v, sr);
                self.rush(
                    0,
                    0.72 * loud,
                    0.0008,
                    0.085,
                    (2300.0 * v, 420.0),
                    0.035,
                    0.6,
                    0.3,
                );
                self.drop(
                    0,
                    0.0,
                    (0.35 + 0.45 * near) * loud,
                    (190.0 * v, 74.0),
                    0.014,
                    0.085,
                    0.25,
                );
                self.metal([
                    (870.0, 0.035, 0.5),
                    (1420.0, 0.03, 0.5),
                    (2310.0, 0.025, 0.42),
                    (3650.0, 0.02, 0.3),
                    (5400.0, 0.012, 0.18),
                ]);
                self.second = (
                    0.026 * v,
                    Blow::new(0.0007, (0.10 + 0.24 * near) * loud, sr),
                );
                self.tail = Fade::new(0.05, 0.35, sr);
                self.tail_hz = 900.0;
                goes_on = 0.4;
            }
            1 => {
                // It chokes, and hisses.
                self.metal([
                    (520.0, 0.08, 0.7),
                    (910.0, 0.07, 0.7),
                    (1530.0, 0.05, 0.5),
                    (2440.0, 0.04, 0.3),
                    (3900.0, 0.03, 0.2),
                ]);
                self.blow = Blow::new(0.0016, 0.6, sr);
                self.second = (0.085, Blow::new(0.0012, 0.5, sr));
                self.rush(0, 0.34, 0.05, 1.1, (5200.0, 2600.0), 0.9, 0.7, 0.25);
                self.drop(0, 0.0, 0.3, (130.0, 70.0), 0.03, 0.14, 0.4);
                goes_on = 1.3;
            }
            2 => {
                self.metal([
                    (310.0, 0.07, 0.7),
                    (640.0, 0.05, 0.5),
                    (1180.0, 0.04, 0.3),
                    (2050.0, 0.03, 0.2),
                    (3300.0, 0.02, 0.1),
                ]);
                self.blow = Blow::new(0.0018, 0.6, sr);
                self.crack = Fade::new(0.5, 0.03, sr);
                self.rush(0, 1.25, 0.035, 0.75, (480.0 * v, 1500.0), 0.22, 0.55, 0.6);
                self.rush(1, 0.5, 0.012, 0.35, (3800.0, 1800.0), 0.3, 0.6, 0.5);
                self.drop(0, 0.0, 0.85, (140.0, 46.0), 0.05, 0.32, 0.2);
                self.tail = Fade::new(0.12, 1.0, sr);
                self.tail_hz = 420.0;
                goes_on = 1.2;
            }
            3 => {
                self.drop(0, 0.0, 0.75, (230.0, 82.0), 0.02, 0.13, 0.1);
                self.rush(0, 0.85, 0.006, 0.26, (1900.0, 700.0), 0.12, 0.7, 0.2);
                self.rush(1, 0.35, 0.12, 0.6, (1700.0, 4200.0), 0.4, 1.1, 0.35);
                self.drop(1, 0.055, 0.17, (1180.0, 1190.0), 0.01, 0.07, 0.6);
                self.drop(2, 0.125, 0.20, (1770.0, 1782.0), 0.01, 0.11, 0.6);
                goes_on = 0.8;
            }
            4 => {
                // Plunger, spring, ball.
                self.metal([
                    (196.0, 0.16, 0.8),
                    (433.0, 0.12, 0.5),
                    (802.0, 0.10, 0.4),
                    (1391.0, 0.07, 0.25),
                    (2300.0, 0.05, 0.15),
                ]);
                self.ring([
                    (1244.0 * v, 0.75, 0.24),
                    (2489.0 * v, 0.55, 0.14),
                    (3391.0 * v, 0.40, 0.12),
                    (4710.0 * v, 0.28, 0.07),
                    (6020.0 * v, 0.2, 0.04),
                    (318.0, 0.09, 0.5),
                ]);
                self.blow = Blow::new(0.0022, 0.42, sr);
                self.second = (0.045, Blow::new(0.0007, 0.95, sr));
                self.drop(0, 0.045, 0.7, (165.0, 66.0), 0.025, 0.16, 0.2);
                self.rush(0, 0.3, 0.05, 0.22, (900.0, 1900.0), 0.1, 1.2, 0.3);
                goes_on = 1.0;
            }
            5 => self.explode(power, v),
            6 => {
                // A car into the sea: a hole in the water, a wall of it, and rain.
                self.drop(0, 0.0, 0.95, (120.0, 38.0), 0.09, 0.55, 0.0);
                self.drop(1, 0.23, 0.6, (62.0, 128.0), 0.12, 0.35, 0.0);
                self.rush(0, 1.1, 0.02, 0.9, (1300.0, 420.0), 0.5, 0.5, 0.35);
                self.rush(1, 0.75, 0.16, 1.7, (2600.0, 1500.0), 1.2, 0.5, 0.7);
                self.rush(2, 0.35, 0.5, 2.0, (4200.0, 3000.0), 1.5, 0.6, 0.9);
                self.tail = Fade::new(0.2, 2.4, sr);
                self.tail_hz = 340.0;
                goes_on = 2.8;
            }
            7 => {
                self.rush(0, 0.5, 0.07, 0.2, (1500.0, 5200.0), 0.12, 1.6, 0.1);
                self.ring([
                    (1870.0 * v, 0.30, 0.10),
                    (2790.0 * v, 0.26, 0.10),
                    (4130.0 * v, 0.22, 0.08),
                    (5480.0 * v, 0.18, 0.05),
                    (7010.0, 0.1, 0.03),
                    (0.0, 0.0, 0.0),
                ]);
                self.blow = Blow::new(0.0005, 0.9, sr);
                goes_on = 0.6;
            }
            8 => {
                // A chrome bar, free at both ends: 1, 2.76, 5.40, 8.93.
                let f = 622.0;
                self.ring([
                    (f, 2.1, 0.62),
                    (f * 1.003, 1.9, 0.30),
                    (f * 2.756, 1.4, 0.42),
                    (f * 5.404, 0.8, 0.26),
                    (f * 8.933, 0.3, 0.10),
                    (f * 0.5, 0.35, 0.3),
                ]);
                self.metal([
                    (170.0, 0.12, 0.8),
                    (402.0, 0.08, 0.5),
                    (930.0, 0.06, 0.4),
                    (3300.0, 0.03, 0.3),
                    (6100.0, 0.02, 0.2),
                ]);
                self.blow = Blow::new(0.0005, 0.95, sr);
                self.crack = Fade::new(0.5, 0.02, sr);
                self.drop(0, 0.0, 0.6, (210.0, 58.0), 0.03, 0.24, 0.15);
                self.rush(0, 0.7, 0.10, 0.32, (900.0, 4800.0), 0.2, 1.0, 0.2);
                goes_on = 1.7;
            }
            9 => {
                // Soft and glassy: it sinks in and is gone.
                let f = self.rng.vary(740.0, 0.06);
                self.ring([
                    (f, 0.30, 0.22),
                    (f * 1.52, 0.26, 0.16),
                    (f * 2.31, 0.2, 0.12),
                    (f * 3.17, 0.14, 0.07),
                    (f * 4.4, 0.1, 0.04),
                    (190.0, 0.09, 0.35),
                ]);
                self.blow = Blow::new(0.0012, 0.75, sr);
                self.rush(0, 0.16, 0.004, 0.16, (2600.0, 900.0), 0.1, 1.2, 0.0);
                goes_on = 0.5;
            }
            10 => {
                // A token in the slot.
                self.ring([
                    (2093.0 * v, 0.24, 0.13),
                    (3520.0 * v, 0.20, 0.11),
                    (5274.0 * v, 0.14, 0.07),
                    (7900.0, 0.08, 0.04),
                    (420.0, 0.05, 0.3),
                    (0.0, 0.0, 0.0),
                ]);
                self.blow = Blow::new(0.0006, 0.7, sr);
                self.second = (0.075, Blow::new(0.0005, 0.85, sr));
                goes_on = 0.5;
            }
            _ => {
                // Higher with every wall: you can hear how dangerous it has become.
                let up = 2f32.powf(power.clamp(0.0, 8.0) * 2.0 / 12.0) * 830.0;
                self.ring([
                    (up, 0.7, 0.30),
                    (up * 2.01, 0.5, 0.16),
                    (up * 2.74, 0.4, 0.12),
                    (up * 4.05, 0.25, 0.07),
                    (260.0, 0.10, 0.5),
                    (147.0, 0.13, 0.5),
                ]);
                self.blow = Blow::new(0.0007, 0.9, sr);
                self.crack = Fade::new(0.3, 0.015, sr);
                goes_on = 0.9;
            }
        }
        self.left = self.left.max(goes_on);
    }

    fn explode(&mut self, wide: f32, v: f32) {
        let sr = self.sr;
        let size = ramp(wide, 2.0, 7.0);
        self.crack = Fade::new(0.95, 0.03 + 0.03 * size, sr);
        self.rush(
            0,
            1.5 + 0.7 * size,
            0.003,
            0.55 + 0.95 * size,
            (lerp(2400.0, 1500.0, size) * v, lerp(260.0, 110.0, size)),
            0.35 + 0.3 * size,
            0.5,
            0.45,
        );
        self.rush(
            1,
            0.8,
            0.045,
            0.3 + 0.35 * size,
            (900.0, 240.0),
            0.3,
            0.6,
            0.6,
        );
        self.rush(
            2,
            0.22 + 0.2 * size,
            0.12,
            1.1 + 1.0 * size,
            (2600.0, 900.0),
            1.2,
            0.5,
            1.0,
        );
        self.drop(
            0,
            0.0,
            0.85 + 0.3 * size,
            (lerp(190.0, 135.0, size) * v, lerp(56.0, 36.0, size)),
            0.05 + 0.03 * size,
            0.4 + 0.6 * size,
            0.2,
        );
        self.drop(1, 0.055, 0.6 * size, (88.0, 44.0), 0.09, 0.6, 0.3);
        for (i, (hz, t, g)) in [
            (270.0, 0.06, 0.5),
            (610.0, 0.05, 0.4),
            (1190.0, 0.04, 0.25),
            (2350.0, 0.03, 0.15),
        ]
        .into_iter()
        .enumerate()
        {
            let hz = self.rng.vary(hz, 0.1);
            self.rubble.set(i, hz, t, g, sr);
        }
        self.debris = Fade::new(0.25 + 0.75 * size, 1.0 + 1.3 * size, sr);
        self.debris_after = 0.18 + 0.2 * size;
        self.tail = Fade::new(0.16 + 0.24 * size, 1.4 + 1.8 * size, sr);
        self.tail_hz = lerp(380.0, 210.0, size);
        self.left = self.left.max(1.8 + 1.9 * size);
    }
}

const LOUD: f32 = 0.55;

dsp::worklet!(Weapon);
