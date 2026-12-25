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
//! * **Gum:** a wet lump that leaves the hand and slaps down. Caught in it, you hear it
//!   stretch, and then let go: a rubber band as long as a car.
//! * **Zapper:** a hundred sparks a second, each a tiny bang. Every jump to the next car
//!   comes a moment later, and higher.
//! * **Remote:** a tin with a magnet: a throw, a clack, and it holds.
//! * **Skyrockets:** five tubes, one right after the other, and stars that crackle on the way down.
//!
//! The special moves are heavier than any weapon, each of one material:
//!
//! * **Harpoon:** iron and rope. A gas shot, a rope that runs out, a bite, a creak that rises
//!   as the rope pulls tight, and a whip's crack when it parts.
//! * **Pips:** six eggs hatch: pop, pop, pop, each with a chirp.
//! * **Wrecking ball:** a chain rattles out and stops dead. The ball is 620 kg of steel: a bell
//!   too heavy to ring for long. Slow, it thuds; fast, it clangs.
//! * **Afterburn:** a gas cooker as big as a car lights. The engine does the rest.
//! * **Sunroof:** a small motor slides it open, and twenty mortars cough, one after the other.
//! * **Compactor:** a pump, and jaws. What is between them crunches: tin and glass. Then the
//!   pump lets go of all its air at once: ptoo. With nobody in them they shut on air, clang.
//! * **Thrown:** by a wave or a whirlpool. The slap of water against a floor of tin. The water
//!   itself is another voice; only the whirlpool's **burst** is here, a geyser.
//!
//! What Gladeport's bog does with a car:
//!
//! * **Bog:** no splash. A flat, heavy slap without any spray, then it sucks, and what air there
//!   was in the car comes up in bubbles, each slower than the last.
//! * **Maw:** something down there has heard it. It rises through the mud with a growl, and
//!   its jaws shut: two rows of wood, once.
//!
//! And one that is none: **a car that just misses you.** Two tons push the air aside and pull it
//! back, right beside your ear: a slap you feel more than hear, and a gust that falls in pitch as
//! it goes away. Then your turbo takes a gulp of it, and that is the reward: two notes, a fifth
//! apart, that jump up by more than an octave. No warning sounds like that.
//!
//! Aims at a gain of 1: a shot peaks at -8 dB, its crack within 1 ms, -20 dB after 60 ms,
//! so that the next one has room. An explosion of 5 m peaks at -1, 0.9 .. 1.6 s to -40 dB,
//! most of it under 400 Hz; a small one is 6 dB less and shorter. The bumper's bell rings
//! 600 Hz up, over everything, for a second. The bolt is as loud as a rocket's launch, with
//! its middle over 2.5 kHz; gum stays under 1.6 kHz and, but for a car that is caught,
//! 6 dB under that. A near miss is there within 10 ms and gone in a fifth of a second; at
//! 50 m/s it is 6 dB louder than at 20. The gulp in it is as loud at any speed, 1 .. 4 kHz, and
//! after the slap 12 dB or more over the air.

use dsp::*;

#[derive(Clone, Copy, PartialEq, Debug)]
#[repr(u32)]
pub enum Kind {
    Shot = 0,
    Jam = 1,
    // Launches.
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
    /// Gum is thrown.
    Gum = 12,
    /// It lands. `power`: 1 if it has caught a car.
    Splat = 13,
    /// It lets go of a car.
    Snap = 14,
    /// The zapper's bolt. `power`: which jump, 0 for the first.
    Zap = 15,
    /// A remote is thrown.
    Toss = 16,
    /// It holds. `power`: 1 on a car.
    Clamp = 17,
    /// Five skyrockets leave.
    Volley = 18,
    /// One of them bursts: an explosion, and stars. `power`: metres wide.
    Stars = 19,
    // The special moves.
    /// The harpoon leaves, and its rope runs out behind it.
    Harpoon = 20,
    /// It hits. `power`: 1 if it holds a car, and the rope pulls tight.
    Bite = 21,
    /// What held is off. `power`: 0 a rope, 1 a chain.
    Part = 22,
    /// Six pips hatch, one every tenth of a second.
    Pips = 23,
    /// A wrecking ball drops to the end of its chain.
    Chain = 24,
    /// It hits something. `power`: how fast, 1 is 25 m/s.
    Clang = 25,
    /// The afterburner lights.
    Ignite = 26,
    /// Water throws a car. `power`: how hard, 0 .. 1.
    Thrown = 27,
    /// The whirlpool bursts.
    Burst = 28,
    /// A sunroof opens, and twenty stars leave.
    Roof = 29,
    /// The dustcart opens its mouth.
    Jaws = 30,
    /// It shuts, with a car in it.
    Swallow = 31,
    Chew = 32,
    Spit = 33,
    /// It shuts on nothing.
    Shut = 34,
    /// A car races past and doesn't touch. `power`: how fast, 1 is 50 m/s. `near`: it missed me.
    Close = 35,
    /// A car goes down in mud.
    Bog = 36,
    /// What lives in it comes up and snaps, `power` seconds later.
    Maw = 37,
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
    /// How often it comes again, and after how long.
    again: (u32, f32),
}

/// Sparks: small bangs, one after the other, never quite regular.
#[derive(Clone, Copy, Default)]
struct Sparks {
    after: f32,
    rate: f32, // a second
    level: Fade,
    next: f32, // seconds
    bang: Fade,
}

const NONE: f32 = 1.0e9;

#[cfg_attr(test, derive(Clone))]
pub struct Weapon {
    sr: f32,
    rng: Rng,
    trigger: f32,
    crack: Fade,
    crack_high: OnePole,
    rushes: [Rush; 3],
    drops: [Drop; 6],
    bell: Modes<6>,
    clatter: Modes<5>,
    blow: Blow,
    second: (f32, Blow), // a later blow, and seconds until then
    tail: Fade,
    tail_low: [OnePole; 2],
    tail_hz: f32,
    debris: Fade,
    debris_after: f32,
    dense: f32, // how many pieces, and how thin
    rubble: Modes<4>,
    rubble_blow: Blow,
    ragged: OnePole,
    sparks: Sparks,
    sparks_band: [OnePole; 2],
    left: f32,
    out: Out,
}

impl Processor for Weapon {
    const PARAMS: &'static [ParamDesc] = &[
        ParamDesc::new("trigger", 0.0, 1.0e6, 0.0),
        ParamDesc::new("kind", 0.0, 37.0, 0.0),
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
            }; 6],
            bell: Modes::default(),
            clatter: Modes::default(),
            blow: Blow::default(),
            second: (0.0, Blow::default()),
            tail: Fade::default(),
            tail_low: Default::default(),
            tail_hz: 300.0,
            debris: Fade::default(),
            debris_after: 0.0,
            dense: 1.0,
            rubble: Modes::default(),
            rubble_blow: Blow::default(),
            ragged: OnePole::default(),
            sparks: Sparks::default(),
            sparks_band: Default::default(),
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
        let mut steps = [(0.0f32, 0.0f32, 0.0f32); 6];
        for (drop, step) in self.drops.iter_mut().zip(steps.iter_mut()) {
            if drop.age >= 0.0 && drop.age < NONE {
                let at = |t: f32| drop.level * (t / 0.0025).min(1.0) * (-6.9 * t / drop.fall).exp();
                *step = (
                    (drop.hz.1 + (drop.hz.0 - drop.hz.1) * (-drop.age / drop.time).exp()) / sr,
                    at(drop.age),
                    at(drop.age + dt),
                );
            }
            drop.age = if drop.again.0 > 0 && drop.age >= drop.again.1 {
                drop.again.0 -= 1;
                0.0
            } else if drop.again.0 == 0 && drop.age > drop.fall {
                NONE
            } else {
                drop.age + dt
            };
        }
        self.second.0 -= dt;
        self.debris_after -= dt;
        self.spark(dt);
        let tail_k = OnePole::k(self.tail_hz, sr);
        let ragged_k = OnePole::k(70.0, sr);
        let crack_k = OnePole::k(900.0, sr);
        let sparks_k = [OnePole::k(1300.0, sr), OnePole::k(4200.0, sr)];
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
            if debris > 0.003
                && self
                    .rng
                    .happens(self.dense * (6.0 + 42.0 * debris), 1.0 / sr)
            {
                self.rubble_blow = Blow::new(
                    self.rng.range(0.0008, 0.003) / self.dense.sqrt(),
                    0.45 * debris.sqrt() * self.rng.range(0.15, 1.0),
                    sr,
                );
            }
            y += self.rubble.push(self.rubble_blow.step());

            let spark = self.sparks.bang.step() * noise;
            let dull = self.sparks_band[1].low(spark, sparks_k[1]);
            y += 1.6 * self.sparks_band[0].high(dull, sparks_k[0]) + 0.5 * dull + 0.12 * spark;

            // What stays in the air is all around.
            let tail = self.tail.step();
            let a = 3.0 * tail * self.tail_low[0].low(noise, tail_k);
            let b = 3.0 * tail * self.tail_low[1].low(self.rng.bi(), tail_k);
            let (a, b) = self.out.run(y + a, y + b);
            *l = a;
            *r = b;
        }
    }

    fn spark(&mut self, dt: f32) {
        let s = &mut self.sparks;
        s.after -= dt;
        if s.after > 0.0 || s.level.level < 0.002 {
            return;
        }
        s.next -= dt;
        if s.next <= 0.0 {
            s.next += self.rng.vary(1.0 / s.rate, 0.4);
            let level = s.level.level * self.rng.range(0.45, 1.0);
            s.bang = Fade::new(level, self.rng.range(0.006, 0.016), self.sr);
            // What it jumps to hums along.
            self.blow = Blow::new(0.0006, 0.5 * level, self.sr);
        }
        for _ in 0..SLICE {
            s.level.step();
        }
    }

    fn sparks(&mut self, after: f32, level: f32, seconds: f32, rate: f32) {
        self.sparks = Sparks {
            after,
            rate,
            level: Fade::new(level, seconds, self.sr),
            ..Default::default()
        };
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
            again: (0, 0.0),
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
        if kind != Kind::Shot as u32 || self.left <= 0.0 {
            // It has the voice to itself, and nothing of the last one is left in what rings.
            // Only the gun goes on ringing into its next shot.
            self.rushes = Default::default();
            self.drops = [Drop {
                age: NONE,
                ..Default::default()
            }; 6];
            self.bell = Modes::default();
            self.clatter = Modes::default();
            self.rubble = Modes::default();
            self.rubble_blow = Blow::default();
            self.crack_high = OnePole::default();
            self.ragged = OnePole::default();
            self.sparks_band = Default::default();
            self.tail_low = Default::default();
            self.crack = Fade::default();
            self.tail = Fade::default();
            self.debris = Fade::default();
            self.dense = 1.0;
            self.blow = Blow::default();
            self.second = (0.0, Blow::default());
            self.sparks = Sparks::default();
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
            12 => {
                // Out of the hand: a smack, and the air closing behind a wet lump.
                self.drop(0, 0.0, 0.42, (150.0 * v, 330.0), 0.05, 0.12, 0.1);
                self.rush(0, 2.0, 0.004, 0.14, (420.0, 1250.0 * v), 0.07, 2.2, 0.3);
                self.rush(1, 0.7, 0.05, 0.2, (900.0, 420.0), 0.12, 1.4, 0.2);
                goes_on = 0.4;
            }
            13 => {
                let caught = power.clamp(0.0, 1.0);
                self.drop(
                    0,
                    0.0,
                    0.42 + 0.5 * caught,
                    (210.0 * v, 72.0),
                    0.025,
                    0.14,
                    0.1,
                );
                self.rush(
                    0,
                    2.1 + 2.0 * caught,
                    0.003,
                    0.13,
                    (1300.0 * v, 330.0),
                    0.06,
                    1.8,
                    0.6,
                );
                self.rush(1, 0.9, 0.05, 0.18, (480.0, 1300.0), 0.12, 2.6, 0.5);
                goes_on = 0.5;
                if caught > 0.5 {
                    // It stretches: two strands that rub, tighter and tighter.
                    self.drop(1, 0.09, 0.46, (118.0 * v, 236.0), 0.45, 1.1, 1.0);
                    self.drop(2, 0.12, 0.36, (127.0 * v, 281.0), 0.5, 1.1, 1.0);
                    self.rush(2, 0.9, 0.35, 0.5, (420.0, 1100.0), 0.8, 2.4, 1.0);
                    goes_on = 1.3;
                }
            }
            14 => {
                self.crack = Fade::new(0.7, 0.02, sr);
                self.drop(0, 0.0, 0.66, (640.0 * v, 118.0), 0.09, 0.75, 0.35);
                self.drop(1, 0.0, 0.38, (655.0 * v, 126.0), 0.095, 0.7, 0.35);
                self.drop(2, 0.0, 0.6, (170.0, 60.0), 0.03, 0.16, 0.1);
                self.rush(0, 0.5, 0.003, 0.12, (2200.0, 600.0), 0.07, 1.2, 0.4);
                goes_on = 0.7;
            }
            15 => {
                let jump = power.clamp(0.0, 4.0);
                let up = 1.0 + 0.16 * jump;
                let after = 0.05 * jump;
                let level = 1.0 / (1.0 + 0.35 * jump);
                self.sparks(after, 3.0 * level, 0.8, 104.0 * up * v);
                self.ring([
                    (1210.0 * up, 0.05, 0.25),
                    (2730.0 * up, 0.04, 0.25),
                    (4380.0 * up, 0.03, 0.2),
                    (6900.0 * up, 0.02, 0.15),
                    (208.0 * up, 0.08, 0.35),
                    (104.0 * up, 0.12, 0.35),
                ]);
                self.drop(0, after, 0.5 * level, (260.0 * up, 58.0), 0.02, 0.16, 0.3);
                self.drop(
                    1,
                    after,
                    0.16 * level,
                    (3400.0 * up, 900.0),
                    0.05,
                    0.16,
                    0.8,
                );
                if jump == 0.0 {
                    // The first has to break through the air.
                    self.crack = Fade::new(1.0, 0.035, sr);
                    self.tail = Fade::new(0.10, 0.8, sr);
                    self.tail_hz = 700.0;
                }
                goes_on = 1.0 + after;
            }
            16 => {
                self.metal([
                    (640.0, 0.05, 0.4),
                    (1130.0, 0.045, 0.4),
                    (1980.0, 0.035, 0.3),
                    (3050.0, 0.025, 0.2),
                    (4700.0, 0.015, 0.1),
                ]);
                self.blow = Blow::new(0.0008, 0.75, sr);
                self.drop(0, 0.0, 0.5, (170.0, 78.0), 0.025, 0.11, 0.1);
                self.rush(0, 0.8, 0.02, 0.2, (800.0, 1700.0), 0.1, 1.2, 0.2);
                goes_on = 0.4;
            }
            17 => {
                // The magnet pulls it in: a clack, and the tin rings against what it holds.
                let car = power.clamp(0.0, 1.0);
                self.metal([
                    (430.0, 0.05 + 0.10 * car, 0.4 + 0.3 * car),
                    (890.0, 0.05 + 0.08 * car, 0.5),
                    (1640.0, 0.05, 0.45),
                    (2870.0, 0.035, 0.35),
                    (4300.0, 0.02, 0.2),
                ]);
                self.blow = Blow::new(0.0006, 0.9 + 0.1 * car, sr);
                self.second = (0.028, Blow::new(0.0005, 0.35, sr));
                self.crack = Fade::new(0.3, 0.01, sr);
                self.drop(0, 0.0, 0.3 + 0.35 * car, (150.0, 84.0), 0.02, 0.1, 0.1);
                goes_on = 0.4;
            }
            18 => {
                // Five tubes: the thumps one by one, the fire together.
                for i in 0..4 {
                    let after = 0.052 * i as f32;
                    let hz = self.rng.vary(230.0 + 24.0 * i as f32, 0.05);
                    self.drop(i, after, 0.8, (hz, 74.0), 0.025, 0.12, 0.25);
                }
                self.second = (0.208, Blow::new(0.0016, 0.5, sr));
                self.metal([
                    (260.0, 0.07, 0.7),
                    (540.0, 0.06, 0.5),
                    (1010.0, 0.04, 0.3),
                    (1900.0, 0.03, 0.2),
                    (3100.0, 0.02, 0.1),
                ]);
                self.rush(0, 2.4, 0.012, 0.85, (1500.0 * v, 3300.0), 0.4, 0.8, 0.9);
                self.rush(1, 1.5, 0.10, 0.75, (700.0, 1500.0), 0.3, 0.7, 0.8);
                self.crack = Fade::new(0.35, 0.03, sr);
                goes_on = 1.1;
            }
            19 => {
                self.explode(power, v);
                self.ring([
                    (2600.0 * v, 0.02, 0.3),
                    (3900.0 * v, 0.015, 0.3),
                    (5700.0 * v, 0.012, 0.2),
                    (1500.0, 0.02, 0.2),
                    (0.0, 0.0, 0.0),
                    (0.0, 0.0, 0.0),
                ]);
                self.sparks(0.22, 0.8, 1.9, 48.0);
                goes_on = 1.9;
            }
            20 => {
                self.crack = Fade::new(1.0, 0.03, sr);
                self.drop(0, 0.0, 0.8, (260.0 * v, 62.0), 0.022, 0.16, 0.3);
                self.metal([
                    (390.0, 0.09, 0.7),
                    (870.0, 0.07, 0.5),
                    (1720.0, 0.05, 0.35),
                    (2900.0, 0.03, 0.2),
                    (4600.0, 0.02, 0.1),
                ]);
                self.blow = Blow::new(0.0009, 0.8, sr);
                self.rush(0, 1.3, 0.004, 0.22, (2600.0, 700.0), 0.1, 0.8, 0.2);
                // Rope over an iron edge, slower and slower.
                self.rush(1, 1.7, 0.05, 0.9, (2100.0, 1050.0), 0.6, 2.2, 1.0);
                self.drop(1, 0.04, 0.10, (310.0, 150.0), 0.35, 0.5, 1.0);
                goes_on = 0.9;
            }
            21 => {
                let holds = power.clamp(0.0, 1.0);
                self.metal([
                    (285.0, 0.05 + 0.12 * holds, 0.7),
                    (640.0, 0.05 + 0.08 * holds, 0.6),
                    (1310.0, 0.06, 0.45),
                    (2480.0, 0.05, 0.35),
                    (4100.0, 0.04, 0.2),
                ]);
                self.blow = Blow::new(0.0009 + 0.0006 * holds, 1.1 + 0.1 * holds, sr);
                self.crack = Fade::new(0.4 + 0.4 * holds, 0.02, sr);
                goes_on = 0.5;
                if holds > 0.5 {
                    self.drop(0, 0.0, 0.8, (180.0 * v, 64.0), 0.03, 0.2, 0.2);
                    // The slack is out: strand on strand, higher as it pulls tight.
                    self.second = (0.13, Blow::new(0.003, 0.5, sr));
                    self.drop(1, 0.12, 0.30, (74.0 * v, 158.0), 0.35, 1.1, 1.0);
                    self.drop(2, 0.14, 0.18, (111.0 * v, 243.0), 0.38, 1.0, 1.0);
                    self.rush(1, 1.3, 0.30, 0.7, (340.0, 1250.0), 0.8, 3.0, 1.0);
                    goes_on = 1.4;
                }
            }
            22 => {
                if power > 0.5 {
                    // Loose links, one on the other.
                    self.metal([
                        (940.0, 0.05, 0.5),
                        (1580.0, 0.045, 0.5),
                        (2360.0, 0.04, 0.4),
                        (3420.0, 0.03, 0.3),
                        (5100.0, 0.02, 0.2),
                    ]);
                    self.blow = Blow::new(0.0006, 1.5, sr);
                    self.links(0.05, 0.75, 0.5);
                    self.drop(0, 0.0, 0.45, (170.0 * v, 70.0), 0.03, 0.14, 0.2);
                    self.crack = Fade::new(0.4, 0.015, sr);
                } else {
                    self.crack = Fade::new(1.0, 0.018, sr);
                    self.drop(0, 0.0, 0.5, (980.0 * v, 140.0), 0.03, 0.28, 0.6);
                    self.drop(1, 0.0, 0.5, (210.0, 74.0), 0.025, 0.14, 0.1);
                    self.rush(0, 1.7, 0.003, 0.3, (5200.0, 900.0), 0.16, 1.1, 0.3);
                }
                goes_on = 0.9;
            }
            23 => {
                for i in 0..6 {
                    let after = 0.1 * (i + 1) as f32;
                    // No two alike, and each other one higher.
                    let hz = self.rng.vary(if i % 2 == 0 { 620.0 } else { 830.0 }, 0.08);
                    self.drop(i, after, 0.72, (hz * 0.55, hz * 1.7), 0.03, 0.11, 0.3);
                }
                self.metal([
                    (480.0, 0.05, 0.5),
                    (1020.0, 0.04, 0.4),
                    (1890.0, 0.03, 0.3),
                    (2900.0, 0.02, 0.2),
                    (4300.0, 0.015, 0.1),
                ]);
                // The lid.
                self.blow = Blow::new(0.0012, 0.6, sr);
                self.rush(0, 0.35, 0.1, 0.8, (900.0, 1900.0), 0.6, 1.2, 0.5);
                goes_on = 1.0;
            }
            24 => {
                self.metal([
                    (860.0, 0.05, 0.4),
                    (1490.0, 0.045, 0.4),
                    (2270.0, 0.035, 0.35),
                    (3380.0, 0.03, 0.25),
                    (5000.0, 0.02, 0.15),
                ]);
                self.links(0.0, 0.9, 0.55);
                self.blow = Blow::new(0.0012, 0.5, sr);
                // The end of the chain.
                self.drop(0, 0.30, 0.8, (165.0 * v, 52.0), 0.05, 0.42, 0.5);
                self.second = (0.30, Blow::new(0.0009, 1.2, sr));
                self.rush(0, 0.6, 0.28, 0.3, (700.0, 320.0), 0.4, 0.8, 0.6);
                goes_on = 1.2;
            }
            25 => {
                let hard = power.clamp(0.05, 1.0);
                let loud = loud * hard.powf(1.1);
                // Bright only when it is quick.
                let f = 96.0 * v;
                self.ring([
                    (f, 0.35 + 0.5 * hard, 1.0),
                    (f * 2.31, 0.3 + 0.6 * hard, 0.75),
                    (f * 4.17, 0.25 + 0.6 * hard, 0.5),
                    (f * 6.62, 0.2 + 0.5 * hard, 0.35),
                    (f * 9.55, 0.12 + 0.4 * hard, 0.22),
                    (f * 14.8, 0.05 + 0.25 * hard, 0.12),
                ]);
                self.blow = Blow::new(lerp(0.0045, 0.0006, hard), 1.35 * loud, sr);
                self.crack = Fade::new(0.8 * loud * hard, 0.03, sr);
                self.drop(0, 0.0, 0.6 * loud, (130.0, 42.0), 0.045, 0.34, 0.2);
                self.rush(0, 1.2 * loud, 0.003, 0.25, (1100.0, 260.0), 0.12, 0.6, 0.6);
                goes_on = 0.5 + 0.7 * hard;
            }
            26 => {
                self.metal([
                    (720.0, 0.03, 0.4),
                    (1390.0, 0.025, 0.4),
                    (2510.0, 0.02, 0.3),
                    (3900.0, 0.015, 0.2),
                    (5600.0, 0.01, 0.1),
                ]);
                self.blow = Blow::new(0.0006, 0.5, sr);
                self.rush(0, 2.8, 0.075, 1.1, (150.0 * v, 520.0), 0.35, 0.6, 0.55);
                self.rush(1, 0.8, 0.10, 0.8, (1200.0, 2600.0), 0.4, 0.7, 0.8);
                self.drop(0, 0.035, 0.95, (54.0, 92.0 * v), 0.12, 0.6, 0.35);
                self.tail = Fade::new(0.14, 1.2, sr);
                self.tail_hz = 380.0;
                goes_on = 1.4;
            }
            27 => {
                let hard = 0.4 + 0.6 * power.clamp(0.0, 1.0);
                self.drop(0, 0.0, 0.85 * hard, (175.0 * v, 58.0), 0.03, 0.24, 0.1);
                self.rush(
                    0,
                    1.7 * hard,
                    0.003,
                    0.3,
                    (1700.0 * v, 480.0),
                    0.12,
                    0.7,
                    0.5,
                );
                self.rush(1, 0.6 * hard, 0.10, 0.8, (3300.0, 2100.0), 0.6, 0.6, 0.9);
                self.metal([
                    (165.0, 0.10, 0.6),
                    (370.0, 0.08, 0.5),
                    (810.0, 0.05, 0.3),
                    (1500.0, 0.03, 0.2),
                    (2600.0, 0.02, 0.1),
                ]);
                self.blow = Blow::new(0.0022, 0.7 * hard, sr);
                goes_on = 1.0;
            }
            28 => {
                // Up it goes, all of it: first the push from below, then a column, then rain.
                self.drop(0, 0.0, 1.05, (112.0 * v, 40.0), 0.08, 0.7, 0.2);
                self.drop(1, 0.04, 0.5, (90.0, 260.0), 0.12, 0.3, 0.1);
                self.rush(0, 2.0, 0.006, 0.7, (420.0, 1700.0 * v), 0.25, 0.6, 0.4);
                self.rush(1, 0.8, 0.07, 1.1, (2100.0, 3600.0), 0.5, 0.6, 0.6);
                self.rush(2, 0.45, 0.45, 1.5, (4000.0, 2600.0), 1.2, 0.6, 0.95);
                self.crack = Fade::new(0.6, 0.03, sr);
                self.tail = Fade::new(0.18, 1.8, sr);
                self.tail_hz = 320.0;
                goes_on = 2.3;
            }
            29 => {
                // Every fifteenth of a second, as the stars leave; two tubes that take turns.
                for (i, hz) in [(0, 250.0), (1, 310.0)] {
                    let after = 0.067 * (i + 1) as f32;
                    self.drop(i, after, 0.62, (hz * v, 84.0), 0.02, 0.1, 0.3);
                    self.drops[i].again = (9, 0.133);
                }
                self.metal([
                    (560.0, 0.05, 0.4),
                    (1240.0, 0.04, 0.35),
                    (2150.0, 0.03, 0.25),
                    (3300.0, 0.02, 0.15),
                    (4900.0, 0.015, 0.1),
                ]);
                self.blow = Blow::new(0.0010, 0.5, sr);
                self.drop(2, 0.0, 0.10, (190.0, 265.0), 0.06, 0.4, 1.0);
                self.rush(0, 0.9, 0.05, 1.7, (1500.0, 2900.0), 0.5, 1.1, 0.95);
                goes_on = 1.8;
            }
            30 => {
                self.metal([
                    (190.0, 0.12, 0.7),
                    (415.0, 0.10, 0.6),
                    (890.0, 0.07, 0.4),
                    (1730.0, 0.05, 0.3),
                    (2900.0, 0.03, 0.15),
                ]);
                self.blow = Blow::new(0.0014, 0.8, sr);
                // Open as far as it goes: a dull stop, against rubber.
                self.second = (0.27, Blow::new(0.0045, 0.7, sr));
                self.drop(0, 0.0, 0.42, (58.0, 124.0 * v), 0.16, 0.9, 1.0);
                self.drop(1, 0.0, 0.16, (175.0, 371.0 * v), 0.16, 0.8, 0.8);
                self.rush(0, 0.45, 0.06, 0.5, (3600.0, 2200.0), 0.4, 0.8, 0.3);
                goes_on = 1.0;
            }
            31 => {
                self.metal([
                    (118.0, 0.26, 1.0),
                    (263.0, 0.20, 0.8),
                    (587.0, 0.14, 0.6),
                    (1190.0, 0.09, 0.4),
                    (2440.0, 0.05, 0.3),
                ]);
                self.blow = Blow::new(0.0012, 1.3, sr);
                self.crack = Fade::new(0.7, 0.03, sr);
                self.drop(0, 0.0, 0.95, (150.0 * v, 44.0), 0.04, 0.35, 0.3);
                // Down it goes.
                self.drop(1, 0.12, 0.42, (420.0, 105.0), 0.09, 0.3, 0.2);
                self.crunch(0.02, 0.5, 0.7);
                self.rush(0, 1.0, 0.004, 0.45, (1400.0, 420.0), 0.3, 0.8, 1.0);
                goes_on = 0.9;
            }
            34 => {
                // Steel on steel, and nothing between them that would keep it from ringing.
                self.metal([
                    (205.0, 0.22, 0.8),
                    (437.0, 0.26, 0.8),
                    (962.0, 0.22, 0.7),
                    (1870.0, 0.15, 0.55),
                    (3260.0, 0.09, 0.4),
                ]);
                self.blow = Blow::new(0.0007, 1.3 * loud, sr);
                self.crack = Fade::new(0.6, 0.012, sr);
                // The other half of the lid.
                self.second = (0.055, Blow::new(0.0009, 0.6, sr));
                self.drop(0, 0.0, 0.6, (165.0 * v, 62.0), 0.03, 0.16, 0.2);
                // The air that was in there.
                self.rush(0, 0.9, 0.01, 0.2, (1500.0, 600.0), 0.12, 0.9, 0.4);
                goes_on = 0.8;
            }
            32 => {
                self.metal([
                    (142.0, 0.12, 0.7),
                    (337.0, 0.10, 0.6),
                    (760.0, 0.08, 0.5),
                    (1610.0, 0.06, 0.35),
                    (3150.0, 0.04, 0.25),
                ]);
                self.blow = Blow::new(0.0016, 1.0 * loud, sr);
                self.second = (self.rng.vary(0.07, 0.3), Blow::new(0.0010, 0.6, sr));
                self.drop(0, 0.0, 0.7 * loud, (120.0 * v, 52.0), 0.03, 0.18, 0.4);
                self.crunch(0.0, 0.45, 0.5);
                // Tin that bends.
                self.rush(0, 2.0, 0.03, 0.22, (760.0 * v, 430.0), 0.2, 4.0, 1.0);
                goes_on = 0.6;
            }
            33 => {
                self.crack = Fade::new(0.9, 0.025, sr);
                self.drop(0, 0.0, 0.95, (185.0 * v, 48.0), 0.035, 0.36, 0.3);
                self.drop(1, 0.0, 0.5, (95.0, 390.0), 0.07, 0.16, 0.2);
                self.rush(0, 2.6, 0.004, 0.34, (520.0, 2300.0), 0.12, 1.0, 0.25);
                self.rush(1, 0.6, 0.08, 0.8, (4200.0, 2400.0), 0.5, 0.8, 0.4);
                self.metal([
                    (190.0, 0.14, 0.7),
                    (415.0, 0.11, 0.6),
                    (890.0, 0.08, 0.4),
                    (1730.0, 0.05, 0.3),
                    (2900.0, 0.03, 0.15),
                ]);
                self.second = (0.19, Blow::new(0.0012, 0.9, sr));
                goes_on = 1.1;
            }
            35 => {
                let fast = power.clamp(0.2, 1.2);
                let level = 1.8 * loud * fast.powf(0.75);
                // The wave in front of it, and the hole behind it.
                self.drop(0, 0.0, 0.62 * level, (118.0 * v, 46.0), 0.045, 0.2, 0.1);
                self.rush(
                    0,
                    3.0 * level,
                    0.012,
                    0.36 - 0.1 * fast,
                    (lerp(900.0, 2100.0, fast) * v, 260.0),
                    0.22,
                    0.9,
                    0.45,
                );
                // What it tears loose behind it.
                let hz = lerp(1700.0, 3900.0, fast) * v;
                self.rush(
                    1,
                    0.8 * fast * level,
                    0.03,
                    0.3,
                    (hz, 0.45 * hz),
                    0.25,
                    0.8,
                    0.9,
                );
                if near > 0.5 {
                    // The gulp: the turbo is a little fuller. It sings, where neither the engines
                    // nor the guns do.
                    self.drop(1, 0.05, 0.40, (840.0, 2100.0), 0.09, 0.17, 0.3);
                    self.drop(2, 0.07, 0.20, (1260.0, 3150.0), 0.09, 0.17, 0.2);
                    self.rush(2, 1.1, 0.16, 0.14, (1300.0, 4200.0), 0.22, 2.6, 0.1);
                }
                goes_on = 0.7;
            }
            36 => {
                // Flat onto it: a slap that is dull from the start.
                self.drop(0, 0.0, 0.95, (190.0, 58.0), 0.07, 0.45, 0.3);
                self.rush(0, 1.1, 0.004, 0.34, (900.0, 260.0), 0.22, 0.7, 0.8);
                // It closes over the car.
                self.rush(1, 0.75, 0.42, 0.75, (170.0, 520.0), 1.1, 2.6, 1.0);
                // A bubble rises, and so does its note.
                let mut after = 0.62;
                for i in 1..6 {
                    let deep = self.rng.vary(128.0, 0.2);
                    let loud = 0.62 - 0.07 * i as f32;
                    self.drop(i, after, loud, (deep, 2.9 * deep), 0.09, 0.17, 0.35);
                    after += self.rng.range(0.13, 0.19) + 0.055 * i as f32;
                }
                goes_on = 2.6;
            }
            37 => {
                let snaps = power.clamp(0.1, 1.0);
                // Two notes so close that they beat: a throat as long as a car.
                self.drop(0, 0.0, 0.55, (76.0, 114.0), 0.3, 1.5 * snaps + 0.3, 0.9);
                self.drop(1, 0.03, 0.45, (90.0, 142.0), 0.3, 1.5 * snaps + 0.3, 0.9);
                self.rush(0, 0.8, snaps, 0.35, (240.0, 900.0), snaps, 1.1, 1.0);
                self.metal([
                    (410.0, 0.10, 0.9),
                    (735.0, 0.08, 1.0),
                    (1180.0, 0.06, 0.8),
                    (1960.0, 0.04, 0.6),
                    (2870.0, 0.03, 0.4),
                ]);
                self.second = (snaps, Blow::new(0.0009, 2.1, sr));
                self.drop(2, snaps, 0.9, (150.0, 60.0), 0.03, 0.16, 0.0);
                // And down again.
                self.drop(3, snaps + 0.45, 0.35, (70.0, 190.0), 0.09, 0.2, 0.3);
                goes_on = snaps + 1.0;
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

    /// A car's tin and glass give way for `seconds`.
    fn crunch(&mut self, after: f32, level: f32, seconds: f32) {
        self.links(after, level, seconds);
        self.dense = 9.0;
        for (i, (hz, t, g)) in [
            (460.0, 0.022, 5.0),
            (980.0, 0.014, 6.0),
            (2350.0, 0.011, 9.0),
            (5200.0, 0.007, 8.0),
        ]
        .into_iter()
        .enumerate()
        {
            let hz = self.rng.vary(hz, 0.12);
            self.rubble.set(i, hz, t, g, self.sr);
        }
    }

    /// Links of a chain fall on each other for `seconds`.
    fn links(&mut self, after: f32, level: f32, seconds: f32) {
        for (i, (hz, t, g)) in [
            (1130.0, 0.030, 2.0),
            (1870.0, 0.026, 2.0),
            (2950.0, 0.020, 1.6),
            (4400.0, 0.014, 1.0),
        ]
        .into_iter()
        .enumerate()
        {
            let hz = self.rng.vary(hz, 0.06);
            self.rubble.set(i, hz, t, g, self.sr);
        }
        self.debris = Fade::new(level, seconds, self.sr);
        self.debris_after = after;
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

#[cfg(test)]
mod tests {
    use super::*;

    fn play(weapon: &mut Weapon, trigger: f32, kind: Kind, seconds: f32) -> Vec<f32> {
        let values = [trigger, kind as u32 as f32, 2.0, 1.0, 0.0, 1.0];
        let mut out = Vec::new();
        while (out.len() as f32) < seconds * 48_000.0 {
            let [mut l, mut r] = [[0.0f32; 128]; 2];
            weapon.process(&[], &mut [&mut l, &mut r], &Params { values: &values });
            out.extend_from_slice(&l);
        }
        out
    }

    #[test]
    fn the_gulp_of_a_near_miss_stands_out() {
        // Between the slap and its end, at 20 m/s and at 50, with the turbo's part and without.
        let loud = |fast: f32, near: f32| {
            let values = [1.0, Kind::Close as u32 as f32, fast, near, 0.0, 1.0];
            let mut weapon = Weapon::new(48_000.0);
            let mut sum = 0.0;
            for block in 0..60 {
                let [mut l, mut r] = [[0.0f32; 128]; 2];
                weapon.process(&[], &mut [&mut l, &mut r], &Params { values: &values });
                if (30..56).contains(&block) {
                    sum += l.iter().map(|x| x * x).sum::<f32>();
                }
            }
            10.0 * sum.log10()
        };
        let over = |fast| loud(fast, 1.0) - loud(fast, 0.0);
        assert!(
            over(0.4) > 13.0 && over(1.0) > 8.0,
            "{} {}",
            over(0.4),
            over(1.0)
        );
    }

    #[test]
    fn a_sound_is_the_same_whatever_the_voice_has_played_before() {
        let before = [
            Kind::Shot,
            Kind::Pinball,
            Kind::Explosion,
            Kind::Parry,
            Kind::Chain,
            Kind::Clang,
        ];
        let kinds = [
            Kind::Shot,
            Kind::Jam,
            Kind::Rocket,
            Kind::Seeker,
            Kind::Pinball,
            Kind::Explosion,
            Kind::Splash,
            Kind::Flash,
            Kind::Parry,
            Kind::Saved,
            Kind::Pickup,
            Kind::Bounce,
            Kind::Gum,
            Kind::Splat,
            Kind::Snap,
            Kind::Zap,
            Kind::Toss,
            Kind::Clamp,
            Kind::Volley,
            Kind::Stars,
            Kind::Harpoon,
            Kind::Bite,
            Kind::Part,
            Kind::Pips,
            Kind::Chain,
            Kind::Clang,
            Kind::Ignite,
            Kind::Thrown,
            Kind::Burst,
            Kind::Roof,
            Kind::Jaws,
            Kind::Swallow,
            Kind::Chew,
            Kind::Spit,
            Kind::Shut,
            Kind::Close,
            Kind::Bog,
            Kind::Maw,
        ];
        for old in before {
            let mut used = Weapon::new(48_000.0);
            play(&mut used, 1.0, old, 4.0);
            assert!(used.left <= 0.0, "{old:?} is over");
            for kind in kinds {
                let mut used = used.clone();
                let mut fresh = Weapon::new(48_000.0);
                used.rng = Rng::new(5);
                fresh.rng = Rng::new(5);
                let one = play(&mut fresh, 2.0, kind, 0.2);
                let other = play(&mut used, 2.0, kind, 0.2);
                let power = |x: &mut dyn Iterator<Item = f32>| x.map(|x| x * x).sum::<f32>();
                let whole = power(&mut one.iter().copied());
                let apart = power(&mut one.iter().zip(&other).map(|(a, b)| a - b));
                assert!(whole > 0.0, "{kind:?} is silent");
                assert!(
                    apart < 1.0e-4 * whole,
                    "{kind:?} after {old:?}: {:.1} dB",
                    10.0 * (apart / whole).log10()
                );
            }
        }
    }
}
