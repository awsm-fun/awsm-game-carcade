//! Blows: two things meet, once.
//!
//! **Energy:** one push. It lasts from ten milliseconds, a nudge, to under one, a crash:
//! the shorter, the more of what it hits gets to sound.
//! **What rings:** on a car the thin panels (short, uneven, no clear note) and under
//! them the frame (low, longer). On the other side whatever it was: hollow boards, dead
//! concrete, an iron post, a crate, a barrel, a beach ball, a bin. What came off a car lands
//! by itself: tin that flaps, a chrome bar that rings, a wheel that only thuds.
//! **Harder** is not only louder: the panels fold, which is a rattle of small blows that
//! gets slower, then glass falls, then bolts.
//!
//! Aims at a gain of 1: a nudge of 2 m/s peaks at -26 dB and is gone in 0.2 s, a knock
//! of 6 m/s at -14, a crash of 16 m/s at -3 with 0.7 .. 1.4 s until -40 dB. The middle
//! of the energy goes up with the force, and so does the part under 100 Hz.

use dsp::*;

#[derive(Clone, Copy, PartialEq, Debug)]
#[repr(u32)]
pub enum Kind {
    /// What a car hits, or what a loose thing is: the game's own numbers (GAME_SOUND_OF_*).
    Wood = 0,
    Concrete = 1,
    Metal = 2,
    Sand = 3,
    Car = 4,
    Crate = 5,
    Barrel = 6,
    Ball = 7,
    Bin = 8,
    /// What came off a car: a sheet of tin, a chrome bar, a wheel.
    Panel = 9,
    Bumper = 10,
    Tyre = 11,
    /// A bullet, in a car or in anything else.
    Bullet = 12,
    Chip = 13,
}
pub const KINDS: u32 = 14;

type Mode = (f32, f32, f32); // Hz, seconds, how loud

const FRAME: [Mode; 6] = [
    (61.0, 0.42, 0.55),
    (103.0, 0.34, 0.60),
    (164.0, 0.26, 0.55),
    (251.0, 0.20, 0.42),
    (372.0, 0.15, 0.32),
    (540.0, 0.11, 0.24),
];
const PANELS: [Mode; 12] = [
    (212.0, 0.12, 0.55),
    (331.0, 0.13, 0.62),
    (487.0, 0.11, 0.66),
    (702.0, 0.12, 0.58),
    (968.0, 0.09, 0.56),
    (1310.0, 0.10, 0.46),
    (1742.0, 0.075, 0.42),
    (2280.0, 0.07, 0.33),
    (2960.0, 0.055, 0.27),
    (3790.0, 0.045, 0.2),
    (4900.0, 0.035, 0.14),
    (6350.0, 0.03, 0.09),
];
const GLASS: [Mode; 6] = [
    (2730.0, 0.10, 0.5),
    (3610.0, 0.12, 0.6),
    (4470.0, 0.10, 0.6),
    (5690.0, 0.09, 0.5),
    (7120.0, 0.07, 0.35),
    (8840.0, 0.05, 0.25),
];
const BOARDS: [Mode; 6] = [
    (96.0, 0.24, 0.8),
    (151.0, 0.20, 0.9),
    (243.0, 0.14, 0.7),
    (405.0, 0.09, 0.45),
    (690.0, 0.05, 0.3),
    (1220.0, 0.03, 0.15),
];
const STONE: [Mode; 6] = [
    (72.0, 0.10, 0.8),
    (131.0, 0.07, 0.6),
    (298.0, 0.04, 0.35),
    (860.0, 0.018, 0.3),
    (1900.0, 0.012, 0.25),
    (3600.0, 0.008, 0.2),
];
const IRON: [Mode; 6] = [
    (143.0, 0.7, 0.4),
    (389.0, 0.9, 0.42),
    (757.0, 0.7, 0.34),
    (1246.0, 0.5, 0.24),
    (1863.0, 0.35, 0.16),
    (3010.0, 0.2, 0.08),
];
const DUNE: [Mode; 6] = [
    (58.0, 0.08, 0.9),
    (95.0, 0.06, 0.5),
    (180.0, 0.03, 0.2),
    (300.0, 0.02, 0.1),
    (500.0, 0.01, 0.05),
    (900.0, 0.01, 0.03),
];
const CRATE: [Mode; 6] = [
    (172.0, 0.10, 0.8),
    (268.0, 0.08, 0.8),
    (431.0, 0.06, 0.6),
    (705.0, 0.045, 0.45),
    (1130.0, 0.03, 0.3),
    (1900.0, 0.02, 0.18),
];
const BARREL: [Mode; 6] = [
    (118.0, 0.5, 0.7),
    (227.0, 0.55, 0.6),
    (391.0, 0.42, 0.45),
    (664.0, 0.3, 0.32),
    (1120.0, 0.2, 0.22),
    (1890.0, 0.12, 0.13),
];
const BALL: [Mode; 6] = [
    (124.0, 0.16, 1.0),
    (251.0, 0.10, 0.5),
    (402.0, 0.06, 0.25),
    (640.0, 0.04, 0.1),
    (900.0, 0.03, 0.05),
    (1500.0, 0.02, 0.03),
];
const BIN: [Mode; 6] = [
    (231.0, 0.22, 0.5),
    (412.0, 0.24, 0.6),
    (688.0, 0.2, 0.5),
    (1053.0, 0.16, 0.42),
    (1640.0, 0.12, 0.3),
    (2710.0, 0.08, 0.18),
];

/// Thin and as big as a door: it bends as it lands, so it is never one clear note.
const TIN: [Mode; 6] = [
    (93.0, 0.10, 0.35),
    (187.0, 0.16, 0.6),
    (341.0, 0.20, 0.7),
    (612.0, 0.18, 0.6),
    (1190.0, 0.13, 0.45),
    (2450.0, 0.09, 0.32),
];
/// A bar that is free at both ends: 1, 2.76, 5.40, 8.93.
const CHROME: [Mode; 6] = [
    (284.0, 0.55, 0.45),
    (291.0, 0.45, 0.25),
    (784.0, 0.6, 0.5),
    (1535.0, 0.45, 0.36),
    (2536.0, 0.3, 0.24),
    (3790.0, 0.2, 0.14),
];
/// Rubber, and the air in it, which has a note of its own.
const RUBBER: [Mode; 6] = [
    (67.0, 0.12, 1.0),
    (118.0, 0.09, 0.7),
    (223.0, 0.13, 0.4),
    (356.0, 0.05, 0.2),
    (610.0, 0.03, 0.1),
    (1150.0, 0.02, 0.05),
];

struct Recipe {
    other: &'static [Mode; 6],
    /// How much of the car is in it, and how much of the other thing.
    car: f32,
    thing: f32,
    /// How long the push is, against a car on a car.
    soft: f32,
    /// How bright the smack is, Hz.
    smack: f32,
    loose: f32,
}

fn recipe(kind: u32) -> Recipe {
    let r = |other, car, thing, soft, smack, loose| Recipe {
        other,
        car,
        thing,
        soft,
        smack,
        loose,
    };
    match kind {
        4 => r(&IRON, 1.0, 0.10, 1.0, 1500.0, 0.0),
        0 => r(&BOARDS, 0.62, 0.85, 1.35, 900.0, 0.35),
        1 => r(&STONE, 0.95, 0.75, 0.75, 1900.0, 0.2),
        2 => r(&IRON, 0.75, 0.55, 0.8, 1800.0, 0.0),
        3 => r(&DUNE, 0.25, 0.9, 3.0, 420.0, 0.0),
        5 => r(&CRATE, 0.12, 0.95, 1.1, 1300.0, 0.6),
        6 => r(&BARREL, 0.05, 0.85, 0.9, 1100.0, 0.0),
        7 => r(&BALL, 0.0, 0.95, 3.2, 500.0, 0.0),
        8 => r(&BIN, 0.05, 0.85, 0.8, 1700.0, 0.5),
        9 => r(&TIN, 0.0, 1.0, 0.8, 2100.0, 0.9),
        10 => r(&CHROME, 0.0, 0.95, 0.55, 2400.0, 0.3),
        11 => r(&RUBBER, 0.0, 1.0, 2.4, 420.0, 0.0),
        12 => r(&BIN, 0.10, 0.22, 0.22, 3600.0, 0.0),
        _ => r(&CRATE, 0.0, 0.22, 0.3, 2600.0, 0.4),
    }
}

#[repr(usize)]
enum P {
    Trigger,
    Kind,
    Speed,
    Air,
    Gain,
}

pub struct Impact {
    sr: f32,
    rng: Rng,
    trigger: f32,
    frame: Modes<6>,
    panels: Modes<12>,
    glass: Modes<6>,
    thing: Modes<6>,
    how: (f32, f32),
    blow: Blow,
    tap: Blow,
    smack: Fade,
    smack_band: Svf,
    smack_k: SvfK,
    whine: (f32, f32),
    ping: Fade,
    /// The folding of metal: how strong, how many blows a second.
    fold: Fade,
    fold_rate: f32,
    shards: Fade,
    late: f32, // seconds until the glass falls
    bits: Fade,
    bits_blow: Blow,
    fold_blow: Blow,
    level: f32,
    left: f32,  // seconds it may go on
    faint: f32, // seconds since anybody could hear it
    out: Out,
    side: OnePole,
}

impl Processor for Impact {
    const PARAMS: &'static [ParamDesc] = &[
        ParamDesc::new("trigger", 0.0, 1.0e6, 0.0),
        ParamDesc::new("kind", 0.0, 13.0, 0.0),
        ParamDesc::new("speed", 0.0, 40.0, 6.0), // m/s at which they met
        ParamDesc::new("air", 0.0, 1.0, 0.0),
        ParamDesc::new("gain", 0.0, 4.0, 1.0),
    ];

    fn new(sr: f32) -> Self {
        Impact {
            sr,
            rng: Rng::new(0x1235),
            trigger: 0.0,
            frame: Modes::default(),
            panels: Modes::default(),
            glass: Modes::default(),
            thing: Modes::default(),
            how: (0.0, 0.0),
            blow: Blow::default(),
            tap: Blow::default(),
            smack: Fade::default(),
            smack_band: Svf::default(),
            smack_k: SvfK::default(),
            whine: (0.0, 0.0),
            ping: Fade::default(),
            fold: Fade::default(),
            fold_rate: 0.0,
            shards: Fade::default(),
            late: 0.0,
            bits: Fade::default(),
            bits_blow: Blow::default(),
            fold_blow: Blow::default(),
            level: 0.0,
            left: 0.0,
            faint: 0.0,
            out: Out::default(),
            side: OnePole::default(),
        }
    }

    fn process(&mut self, _input: &[&[f32]], output: &mut [&mut [f32]], params: &Params) {
        let p = |i: P| params.get(i as usize);
        let sr = self.sr;
        let frames = output.first().map_or(0, |c| c.len());
        if p(P::Trigger) != self.trigger {
            self.trigger = p(P::Trigger);
            if self.trigger != 0.0 {
                self.strike(p(P::Kind).max(0.0) as u32, p(P::Speed));
            }
        }
        if self.left <= 0.0 {
            silence(output);
            return;
        }
        self.left -= frames as f32 / sr;
        self.out.set(p(P::Air), p(P::Gain) * LOUD, frames, sr);
        let [left, right] = output else { return };
        let side_k = OnePole::k(500.0, sr);
        let mut loudest = 0.0f32;
        for (l, r) in left.iter_mut().zip(right.iter_mut()) {
            let noise = self.rng.bi();
            let push = self.blow.step();
            let tap = self.tap.step();
            // The metal folds: fewer and fewer blows, each a little weaker.
            let fold = self.fold.step();
            if fold > 0.004 && self.rng.happens(self.fold_rate * (0.15 + fold), 1.0 / sr) {
                self.fold_blow = Blow::new(
                    self.rng.range(0.0003, 0.0016),
                    0.34 * fold * self.rng.range(0.3, 1.0),
                    sr,
                );
            }
            let folding = self.fold_blow.step();
            let mut shard = 0.0;
            if self.shards.level > 0.002 {
                self.late -= 1.0 / sr;
                if self.late <= 0.0 {
                    let s = self.shards.step();
                    if self.rng.happens(20.0 + 190.0 * s, 1.0 / sr) {
                        shard = 0.36 * s.sqrt() * self.rng.range(0.15, 1.0);
                    }
                }
            }
            let bits = self.bits.step();
            if bits > 0.004 && self.rng.happens(9.0 + 60.0 * bits, 1.0 / sr) {
                self.bits_blow =
                    Blow::new(0.0012, 0.4 * bits.sqrt() * self.rng.range(0.2, 1.0), sr);
            }
            let bit = self.bits_blow.step();

            let car = self.frame.push(push + 0.22 * folding)
                + 0.95 * self.panels.push(0.25 * push + tap + folding);
            let thing = self
                .thing
                .push(0.7 * push + 0.5 * tap + 0.6 * bit + 0.1 * folding);
            let smack = self
                .smack_band
                .run(noise * self.smack.step(), &self.smack_k);
            let mut y =
                car * self.how.0 + thing * self.how.1 + 0.9 * (smack.band + 0.4 * smack.low);
            if self.ping.level > 0.001 {
                turn(&mut self.whine.0, self.whine.1 / sr);
                self.whine.1 *= 1.0 - 1.4 / sr;
                y += self.ping.step() * sin1(self.whine.0);
            }
            let fall = self.glass.push(shard);
            // The panels are left and right of you, the frame is in the middle.
            let wide = 0.35
                * self.side.high(
                    folding * 3.0 * self.how.0 + fall * self.rng.bi().signum() * 0.2,
                    side_k,
                );
            let y = (y + fall) * self.level;
            let (a, b) = self.out.run(y + wide * self.level, y - wide * self.level);
            *l = a;
            *r = b;
            loudest = loudest.max(a.abs()).max(b.abs());
        }
        // Nobody hears it any more, and no shard falls any more either.
        self.faint = if loudest < FAINT {
            self.faint + frames as f32 / sr
        } else {
            0.0
        };
        if self.faint > 0.15 {
            self.left = 0.0;
        }
    }
}

impl Impact {
    fn strike(&mut self, kind: u32, speed: f32) {
        let sr = self.sr;
        let what = recipe(kind);
        let bullet = kind >= Kind::Bullet as u32;
        let s = if bullet {
            0.45
        } else {
            ramp(speed, 0.5, 18.0).powf(0.8)
        };
        let rng = &mut self.rng;
        // No two blows are the same: another spot, another pitch.
        let spot = rng.vary(1.0, 0.07);
        for (i, (hz, t, g)) in FRAME.into_iter().enumerate() {
            self.frame.set(
                i,
                rng.vary(hz, 0.03),
                t * (0.6 + 0.6 * s),
                g * rng.range(0.7, 1.1),
                sr,
            );
        }
        for (i, (hz, t, g)) in PANELS.into_iter().enumerate() {
            self.panels.set(
                i,
                hz * spot * rng.vary(1.0, 0.04),
                t * (0.7 + 0.7 * s),
                g * rng.range(0.45, 1.1),
                sr,
            );
        }
        let pane = rng.vary(1.0, 0.15);
        for (i, (hz, t, g)) in GLASS.into_iter().enumerate() {
            self.glass
                .set(i, pane * rng.vary(hz, 0.12), t, g * rng.range(0.5, 1.0), sr);
        }
        for (i, (hz, t, g)) in what.other.iter().enumerate() {
            self.thing
                .set(i, hz * rng.vary(1.0, 0.05), *t, g * rng.range(0.6, 1.1), sr);
        }
        self.out.jump();
        self.how = (what.car, what.thing);
        self.level = if bullet {
            rng.range(0.6, 1.0)
        } else {
            lerp(0.075, 1.0, s.powf(1.35))
        };
        self.blow = Blow::new(what.soft * glide(0.010, 0.0008, s), 0.62, sr);
        // The skin is hit by an edge, the frame by the whole weight.
        self.tap = Blow::new(what.soft * glide(0.0021, 0.0005, s), 0.5, sr);
        self.smack = Fade::new(0.20 + 0.75 * s, (0.018 + 0.09 * s) * what.soft.min(1.2), sr);
        self.smack_k = SvfK::new(what.smack * (0.55 + 0.75 * s), 0.6, sr);
        let crash = ramp(speed, 5.0, 17.0) * what.car * if bullet { 0.0 } else { 1.0 };
        self.fold = Fade::new(crash, 0.25 + 0.75 * crash, sr);
        self.fold_rate = 420.0;
        let glass = ramp(speed, 10.5, 19.0) * f32::from(what.car > 0.5 && !bullet);
        self.shards = Fade::new(glass, 0.6 + 0.7 * glass, sr);
        self.late = self.rng.range(0.03, 0.09);
        self.bits = Fade::new(what.loose * s, 0.35 + 0.5 * s, sr);
        // Some bullets fly on.
        let whines = bullet && self.rng.uni() < 0.22;
        self.ping = Fade::new(if whines { 0.05 } else { 0.0 }, 0.4, sr);
        self.whine = (0.0, self.rng.range(1700.0, 3100.0));
        self.faint = 0.0;
        self.left = if bullet { 0.5 } else { 0.5 + 1.7 * s };
    }
}

const LOUD: f32 = 0.7;
/// -90 dB.
const FAINT: f32 = 3.0e-5;

dsp::worklet!(Impact);

#[cfg(test)]
mod tests {
    use super::*;

    /// It stops working as soon as nobody hears it, and not in the middle of a sound.
    #[test]
    fn a_blow_is_over_when_nobody_hears_it() {
        let sr = 48_000.0;
        let (mut works, mut could) = (0.0, 0.0);
        for kind in 0..KINDS {
            for speed in [2.0, 8.0, 18.0] {
                let mut impact = Impact::new(sr);
                let mut values: Vec<f32> = Impact::PARAMS.iter().map(|p| p.default).collect();
                values[P::Kind as usize] = kind as f32;
                values[P::Speed as usize] = speed;
                values[P::Gain as usize] = 1.0;
                values[P::Trigger as usize] = 1.0;
                let mut loudest = [0.0f32; 20]; // of the last blocks, 50 ms
                let mut blocks = 0;
                while blocks == 0 || impact.left > 0.0 {
                    let [mut l, mut r] = [[0.0; 128]; 2];
                    let params = Params { values: &values };
                    impact.process(&[], &mut [&mut l, &mut r], &params);
                    if blocks == 0 {
                        could += impact.left;
                    }
                    let loud = l.iter().chain(&r).fold(0.0f32, |m, x| m.max(x.abs()));
                    loudest[blocks % 20] = loud;
                    blocks += 1;
                }
                let left = loudest.into_iter().fold(0.0, f32::max);
                assert!(left < 1.0e-3, "{kind} at {speed} breaks off at {left}");
                works += (blocks * 128) as f32 / sr;
            }
        }
        assert!(works < 0.7 * could, "{works} of {could} s");
    }
}
