//! The last tram: the front half of it, off its rails, and after you.
//!
//! **What makes the energy:** twenty tons on steel wheels that now run over asphalt, and a
//! motor that turns with them. What you must hear with your back to it:
//! * **rolls:** it hunts. Steel grinds on stone, one wheel is no longer round and hits the
//!   road at every turn, and the bent motor whines unevenly. Where it is, and how fast.
//! * **looks:** it has seen you. The grinding stops, the brakes let off their air, the
//!   cracked bell strikes twice, and the motor winds itself up on the spot.
//! * **locks:** it aims no more. Its horn, the tram's three notes but bent, wide open from
//!   the first moment. This one has to get through everything.
//! * **charges:** it comes. The horn dies, the motor screams, and sparks fly.
//! * **slam:** into a wall. Then something ticks and drips.
//! * **hurt:** one of its targets: a sheet of tin, glass, and a motor that is worse after it.
//! * **falls:** it leans, creaks, lies down on its side, and the power goes.
//!
//! Aims at a gain of 1: hunting at 12 m/s is at -20 dB rms. Seen, it is 6 dB quieter within
//! 0.4 s, but for two strokes of the bell. The horn is there in 20 ms, at -9 dB rms, and at
//! least 12 dB over the hunt from 400 Hz up. A charge at 28 m/s is at -14 and at least 8 dB over
//! the hunt above 1600 Hz. A slam peaks at -2, its loudest 50 ms at least 5 dB over the charge. After the
//! fall it is silent within 6 s.

use dsp::*;

type Mode = (f32, f32, f32); // Hz, seconds, how loud

/// Cracked: its tones don't fit any more, and it doesn't ring for long.
const BELL: [Mode; 5] = [
    (683.0, 0.20, 0.8),
    (1043.0, 0.15, 0.6),
    (1174.0, 0.13, 0.45),
    (2260.0, 0.09, 0.4),
    (3790.0, 0.05, 0.2),
];
/// The whole of it, struck.
const BODY: [Mode; 8] = [
    (47.0, 0.36, 0.9),
    (79.0, 0.32, 0.9),
    (133.0, 0.26, 0.75),
    (221.0, 0.22, 0.55),
    (389.0, 0.20, 0.5),
    (671.0, 0.16, 0.4),
    (1240.0, 0.12, 0.3),
    (2310.0, 0.08, 0.2),
];
/// A sheet of tin on a wall.
const SIGN: [Mode; 5] = [
    (312.0, 0.50, 0.6),
    (497.0, 0.42, 0.55),
    (934.0, 0.30, 0.5),
    (1630.0, 0.22, 0.4),
    (2870.0, 0.14, 0.3),
];
/// The tram's chord, a semitone lower and no longer in tune.
const HORN: [f32; 3] = [259.0, 316.0, 379.0];
/// Round its wheels, m. The flat place hits the road once in each.
const ROUND: f32 = 2.1;
/// Seconds until the power is gone.
const DIES: f32 = 2.6;
/// And until its side hits the road.
const LIES_DOWN: f32 = 1.4;

#[repr(usize)]
enum P {
    Rolls,
    Looks,
    Locks,
    Charges,
    Worn,
    Slam,
    Hurt,
    Falls,
    Still,
    Doppler,
    Air,
    Gain,
}

pub struct Runaway {
    sr: f32,
    rng: Rng,
    counts: [f32; 3],
    stills: f32,
    left: f32, // seconds of what still sounds
    looked: bool,
    stood: bool, // a pause began while it had seen you
    rise: f32,   // 0 .. 1: after a pause what lasts comes back softly
    // What rolls and grinds.
    speed: f32,
    round: f32,
    grind: [[Svf; 2]; 2],
    torn: [OnePole; 2],
    floor: [Svf; 2],
    flat: Blow,
    // Its motor.
    motor: [f32; 3],
    revs: f32,
    wobble: OnePole,
    charge: f32,
    // Sparks.
    spark: Fade,
    spark_band: Svf,
    // The brakes, and what else lets off air.
    hiss: Fade,
    hiss_band: Svf,
    bell: Modes<5>,
    stroke: Blow,
    strokes: (u32, f32), // how many are left, seconds until the next
    horn: [f32; 3],
    blows: f32,
    throat: [Svf; 2],
    // Blows.
    body: Modes<8>,
    push: Blow,
    boom: Fade,
    boom_at: (f32, f32), // phase, Hz
    smack: Fade,
    smack_band: Svf,
    glass: Slow,
    glass_at: (f32, f32),
    glass_bit: Fade,
    sign: Modes<5>,
    tin: Blow,
    ticks: Slow,
    // The end of it.
    dies: f32,
    sinks: f32,
    creak: Svf,
    out: Out,
}

/// What dies away over many slices: how much is left, and in how many seconds it falls to a
/// third.
#[derive(Clone, Copy, Default)]
struct Slow(f32, f32);

impl Slow {
    fn step(&mut self, dt: f32) -> f32 {
        if self.0 > 0.0 {
            self.0 = settle(self.0 * (1.0 - dt / self.1));
        }
        self.0
    }
}

impl Processor for Runaway {
    const PARAMS: &'static [ParamDesc] = &[
        ParamDesc::new("rolls", 0.0, 60.0, 0.0), // m/s, whichever way
        ParamDesc::new("looks", 0.0, 1.0, 0.0),  // 1: it stands, has seen you, turns with you
        ParamDesc::new("locks", 0.0, 1.0, 0.0),  // 1: it aims no more
        ParamDesc::new("charges", 0.0, 1.0, 0.0), // 1: it comes
        ParamDesc::new("worn", 0.0, 3.0, 0.0),   // how often it was hurt
        ParamDesc::new("slam", 0.0, 1.0e6, 0.0),
        ParamDesc::new("hurt", 0.0, 1.0e6, 0.0),
        ParamDesc::new("falls", 0.0, 1.0e6, 0.0),
        ParamDesc::new("still", 0.0, 1.0e6, 0.0), // what sounds is over: a pause, another match
        ParamDesc::new("doppler", 0.5, 2.0, 1.0),
        ParamDesc::new("air", 0.0, 1.0, 0.0),
        ParamDesc::new("gain", 0.0, 4.0, 1.0),
    ];

    fn new(sr: f32) -> Self {
        let mut it = Runaway {
            sr,
            rng: Rng::new(0x1a57),
            counts: [0.0; 3],
            stills: 0.0,
            left: 0.0,
            looked: false,
            stood: false,
            rise: 0.0,
            speed: 0.0,
            round: 0.0,
            grind: Default::default(),
            torn: Default::default(),
            floor: Default::default(),
            flat: Blow::default(),
            motor: [0.0; 3],
            revs: 0.0,
            wobble: OnePole::default(),
            charge: 0.0,
            spark: Fade::default(),
            spark_band: Svf::default(),
            hiss: Fade::default(),
            hiss_band: Svf::default(),
            bell: Modes::default(),
            stroke: Blow::default(),
            strokes: (0, 0.0),
            horn: [0.0; 3],
            blows: 0.0,
            throat: Default::default(),
            body: Modes::default(),
            push: Blow::default(),
            boom: Fade::default(),
            boom_at: (0.0, 60.0),
            smack: Fade::default(),
            smack_band: Svf::default(),
            glass: Slow::default(),
            glass_at: (0.0, 5000.0),
            glass_bit: Fade::default(),
            sign: Modes::default(),
            tin: Blow::default(),
            ticks: Slow::default(),
            dies: 100.0,
            sinks: 0.0,
            creak: Svf::default(),
            out: Out::default(),
        };
        for (i, (hz, t, g)) in BELL.into_iter().enumerate() {
            it.bell.set(i, hz, t, g, sr);
        }
        for (i, (hz, t, g)) in BODY.into_iter().enumerate() {
            it.body.set(i, hz, t, g, sr);
        }
        for (i, (hz, t, g)) in SIGN.into_iter().enumerate() {
            it.sign.set(i, hz, t, g, sr);
        }
        it
    }

    fn process(&mut self, _input: &[&[f32]], output: &mut [&mut [f32]], params: &Params) {
        let p = |i: P| params.get(i as usize);
        let sr = self.sr;
        let frames = output.first().map_or(0, |c| c.len());
        let ends = p(P::Still) != self.stills;
        self.stills = p(P::Still);
        let (rolls, worn) = (p(P::Rolls), p(P::Worn));
        let on = |i: P| p(i) > 0.5;
        let (looks, locks, charges) = (on(P::Looks), on(P::Locks), on(P::Charges));
        let was_silent = self.left <= 0.0;
        if ends {
            self.stood = self.looked;
        }
        // Only if it stops for you: not when a pause ends while it stands there.
        let sees = looks && !self.looked && !self.stood;
        if rolls > 0.05 || looks || locks || charges {
            self.left = self.left.max(1.5);
            self.stood &= ends;
        }
        self.listen(params);
        if self.left <= 0.0 {
            silence(output);
            return;
        }
        if was_silent {
            self.out.jump();
            self.rise = 0.0;
        }
        if sees {
            self.hiss = Fade::new(0.5, 0.16, sr);
            self.strokes = (2, 0.10);
        }
        self.looked = looks;
        self.left -= frames as f32 / sr;
        let gain = if ends { 0.0 } else { p(P::Gain) };
        self.out.set(p(P::Air), gain * LOUD, frames, sr);
        let doppler = p(P::Doppler);
        let [left, right] = output else { return };
        for (left, right) in left.chunks_mut(SLICE).zip(right.chunks_mut(SLICE)) {
            let n = left.len();
            let dt = n as f32 / sr;
            let dying = self.dies < DIES;
            self.dies += dt;
            if dying && self.dies >= LIES_DOWN && self.dies - dt < LIES_DOWN {
                self.push = Blow::new(0.007, 0.8, sr);
                self.boom = Fade::new(0.5, 0.4, sr);
                self.boom_at = (0.0, 74.0);
                self.glass = Slow(0.7, 0.5);
            }

            let slow = if rolls > self.speed { 0.05 } else { 0.07 };
            self.speed = settle(self.speed + toward(slow, n, sr) * (rolls - self.speed));
            let speed = self.speed;
            self.rise = (self.rise + dt / 0.25).min(1.0);
            let fast = speed / 28.0;
            self.go_round(dt, fast);
            let charge = f32::from(charges);
            self.charge = settle(self.charge + toward(0.05, n, sr) * (charge - self.charge));

            // Steel on stone: rough where it grips, bright where it is fast.
            let hunts = 1.0 + 0.6 * (1.0 - self.charge);
            let grind_loud =
                0.55 * self.rise * hunts * (speed / 12.0).min(1.0).sqrt() * (0.5 + 1.2 * fast);
            let grind_k = [
                SvfK::new((330.0 + 16.0 * speed) * doppler, 0.8, sr),
                SvfK::new((1250.0 + 62.0 * speed) * doppler, 1.0, sr),
            ];
            let bright = 0.22 + 0.52 * self.charge;
            let torn_k = OnePole::k(26.0 + 4.0 * speed, sr);
            let floor_k = SvfK::new(58.0 + 0.6 * speed, 0.9, sr);

            // It turns with the wheels. When it aims, it winds itself up against the brakes.
            let revs = if locks {
                21.0
            } else if looks {
                9.0
            } else {
                speed
            };
            self.revs = settle(self.revs + toward(0.13, n, sr) * (revs - self.revs));
            let uneven = self.wobble.low(self.rng.bi(), toward(0.05, n, sr));
            let bent = 1.0 + (0.05 + 0.06 * worn) * uneven * 3.0;
            let motor = [22.0, 55.7, 111.0].map(|per| per * self.revs * bent * doppler / sr);
            let motor_loud = self.rise * (0.075 + 0.03 * self.charge) * (self.revs / 12.0).min(1.6);

            let spark_k = SvfK::new(4300.0, 0.7, sr);
            let sparks = self.charge * 34.0 + worn * 2.0 * (speed / 12.0).min(1.0);
            if self.rng.happens(sparks, dt) {
                self.spark = Fade::new(self.rng.range(0.15, 0.6), self.rng.range(0.004, 0.03), sr);
            }

            self.strikes(dt);
            let blows = if locks { 1.0 } else { 0.0 };
            let quick = if locks { 0.006 } else { 0.07 };
            self.blows = settle(self.blows + toward(quick, n, sr) * (blows - self.blows));
            // A reed that is bent beats with itself.
            let throat_k = SvfK::new(2700.0, 1.1, sr);
            let hiss_k = SvfK::new(2500.0, 0.6, sr);
            let smack_k = SvfK::new(760.0, 0.55, sr);
            if self.glass.step(dt) > 0.02 && self.rng.happens(150.0 * self.glass.0, dt) {
                self.glass_at.1 = self.rng.range(2900.0, 7200.0);
                let level = 0.26 * self.glass.0.sqrt() * self.rng.range(0.4, 1.0);
                self.glass_bit = Fade::new(level, self.rng.range(0.008, 0.03), sr);
            }
            if self.ticks.step(dt) > 0.01 && self.rng.happens(9.0 * self.ticks.0, dt) {
                self.push = Blow::new(0.0004, 0.10 * self.rng.range(0.3, 1.0), sr);
            }
            let sinking = if dying { self.dies / DIES } else { 1.0 };
            let sink = glide(430.0, 30.0, sinking.sqrt()) / sr;
            let sink_loud = 0.24 * smooth(sinking, 0.0, 0.03) * (1.0 - sinking);
            let creak_k = SvfK::new(glide(620.0, 170.0, sinking), 9.0, sr);

            for (l, r) in left.iter_mut().zip(right.iter_mut()) {
                let (n1, n2) = (self.rng.bi(), self.rng.bi());
                let mut y = 0.0;
                let mut ears = [0.0f32; 2];
                if speed > 0.0 {
                    for (e, noise) in [n1, n2].into_iter().enumerate() {
                        let gust = (self.torn[e].low(noise, torn_k) * 14.0).abs().min(1.7);
                        let rough = noise * (0.25 + gust);
                        let low = self.grind[e][0].run(rough, &grind_k[0]).band;
                        let high = self.grind[e][1].run(rough, &grind_k[1]).band;
                        ears[e] += grind_loud * (0.42 * low + bright * high);
                    }
                    let deep = self.floor[0].run(n1, &floor_k).low;
                    y += 3.2 * self.rise * fast.min(1.2) * self.floor[1].run(deep, &floor_k).low;
                }
                if self.revs > 0.0 {
                    for (phase, step) in self.motor.iter_mut().zip(motor) {
                        turn(phase, step);
                    }
                    let [a, b, c] = self.motor.map(sin1);
                    y += motor_loud * soft(1.8 * (a + 0.6 * b + 0.35 * c));
                }
                if self.spark.level > 0.0 {
                    y += 0.5 * self.spark_band.run(n2 * self.spark.step(), &spark_k).band;
                }
                if self.hiss.level > 0.0 {
                    y += 0.7 * self.hiss_band.run(n1 * self.hiss.step(), &hiss_k).band;
                }
                y += self.bell.push(self.stroke.step());
                if self.blows > 0.0 {
                    let mut chord = 0.0;
                    for (phase, hz) in self.horn.iter_mut().zip(HORN) {
                        turn(phase, hz * doppler / sr);
                        // A reed that opens for a third of the time, and hard.
                        chord += soft(5.0 * (sin1(*phase) - 0.45));
                    }
                    let first = self.throat[0].run(chord, &throat_k);
                    y += self.blows * (0.14 * first.low + 0.92 * first.band);
                }

                y += self.body.push(self.push.step() + self.flat.step());
                if self.boom.level > 0.0 {
                    turn(&mut self.boom_at.0, self.boom_at.1 / sr);
                    self.boom_at.1 += (41.0 - self.boom_at.1) * (8.0 / sr);
                    y += self.boom.step() * sin1(self.boom_at.0);
                }
                if self.smack.level > 0.0 {
                    y += self.smack_band.run(n1 * self.smack.step(), &smack_k).band;
                }
                if self.glass_bit.level > 0.0 {
                    turn(&mut self.glass_at.0, self.glass_at.1 / sr);
                    y += self.glass_bit.step() * sin1(self.glass_at.0);
                }
                y += self.sign.push(self.tin.step());
                if dying {
                    turn(&mut self.sinks, sink);
                    y += sink_loud * soft(2.2 * sin1(self.sinks));
                    y += 0.3
                        * sink_loud
                        * self
                            .creak
                            .run(n2 * sin1((8.0 * self.sinks).fract()), &creak_k)
                            .band;
                }
                let (a, b) = self.out.run(y + ears[0], y + ears[1]);
                *l = a;
                *r = b;
            }
        }
        if ends {
            *self = Runaway {
                rng: self.rng,
                counts: self.counts,
                stills: self.stills,
                stood: self.stood,
                ..Runaway::new(sr)
            };
        }
    }
}

impl Runaway {
    /// What happens to it now.
    fn listen(&mut self, params: &Params) {
        let p = |i: P| params.get(i as usize);
        let now = [P::Slam, P::Hurt, P::Falls].map(p);
        let [slam, hurt, falls] =
            core::array::from_fn(|i| now[i] != self.counts[i] && now[i] != 0.0);
        self.counts = now;
        let sr = self.sr;
        if slam {
            self.push = Blow::new(0.0030, 1.0, sr);
            self.boom = Fade::new(0.75, 0.42, sr);
            self.boom_at = (0.0, 96.0);
            self.smack = Fade::new(1.5, 0.09, sr);
            self.glass = Slow(1.0, 0.5);
            self.stroke = Blow::new(0.0005, 0.3, sr); // the bell gets some of it too
            self.ticks = Slow(1.0, 1.4);
            self.left = self.left.max(3.5);
        }
        if hurt {
            self.tin = Blow::new(0.0007, 0.85, sr);
            self.glass = Slow(1.6, 0.7);
            self.left = self.left.max(3.5);
        }
        if falls {
            self.dies = 0.0;
            self.sinks = 0.0;
            self.strokes = (3, 1.1);
            self.left = self.left.max(DIES + 2.5);
        }
    }

    fn go_round(&mut self, dt: f32, fast: f32) {
        if self.speed < 0.5 {
            return;
        }
        self.round += self.speed * dt / ROUND;
        if self.round >= 1.0 {
            self.round = self.round.fract();
            let force = (0.15 + 0.17 * fast.min(1.2)) * self.rng.range(0.7, 1.1);
            self.flat = Blow::new(0.0022, force, self.sr);
        }
    }

    fn strikes(&mut self, dt: f32) {
        let (left, wait) = &mut self.strokes;
        if *left == 0 {
            return;
        }
        *wait -= dt;
        if *wait <= 0.0 {
            *left -= 1;
            // Twice when it sees you. When it falls, slower and slower.
            *wait = if self.dies < 90.0 { 0.55 } else { 0.17 };
            let force = if self.dies < 90.0 { 0.22 } else { 0.5 };
            self.stroke = Blow::new(0.0004, force * self.rng.range(0.9, 1.1), self.sr);
        }
    }
}

const LOUD: f32 = 1.0;

dsp::worklet!(Runaway);

#[cfg(test)]
mod tests {
    use super::*;
    use dsp::measure::{param, report, run, Stereo, SR};

    fn at(name: &str) -> usize {
        param::<Runaway>(name)
    }
    fn part(s: &Stereo, from: f32, to: f32) -> &[[f32; 2]] {
        &s[(from * SR) as usize..(to * SR) as usize]
    }
    /// It hunts for a second, sees you, locks at 1.6 s, comes at 2.2 s and hits a wall at 3.4.
    fn attack() -> Stereo {
        run::<Runaway>(6.0, |t, v| {
            v[at("rolls")] = match t {
                t if t < 1.0 => 12.0,
                t if (2.2..3.4).contains(&t) => ((t - 2.2) * 70.0).min(28.0),
                _ => 0.0,
            };
            v[at("looks")] = f32::from((1.0..1.6).contains(&t));
            v[at("locks")] = f32::from((1.6..2.2).contains(&t));
            v[at("charges")] = f32::from((2.2..3.4).contains(&t));
            v[at("slam")] = f32::from(t >= 3.4);
        })
    }

    #[test]
    fn each_part_of_an_attack_is_told_from_the_one_before() {
        let s = attack();
        let [hunts, stands, locks, comes, hits] = [
            (0.4, 1.0),
            (1.42, 1.6),
            (1.62, 2.2),
            (2.7, 3.4),
            (3.4, 3.45),
        ]
        .map(|(a, b)| report(part(&s, a, b)));
        println!(
            "{:.1} {:.1} {:.1} {:.1} {:.1}",
            hunts.rms, stands.rms, locks.rms, comes.rms, hits.rms
        );
        assert!((-23.0..-17.0).contains(&hunts.rms), "{}", hunts.rms);
        assert!(stands.rms < hunts.rms - 6.0, "{} {}", stands.rms, hunts.rms);
        let [bright, dull] = [&comes, &hunts].map(|r| r.rms + r.bands[3]);
        assert!(
            comes.rms > hunts.rms + 4.0 && bright > dull + 8.0,
            "{bright} {dull}"
        );
        assert!(hits.rms > comes.rms + 5.0, "{} {}", hits.rms, comes.rms);
        // The horn, where nothing else of it is.
        for band in [2, 3] {
            let [a, b, h] = [&locks, &comes, &hunts].map(|r| r.rms + r.bands[band]);
            println!("{band}: {a:.1} {b:.1} {h:.1}");
            assert!(a > h + 10.0, "{band}: {a} {h}");
        }
    }

    #[test]
    fn the_horn_is_there_at_once() {
        let s = attack();
        let [first, whole] = [(1.6, 1.62), (1.7, 2.1)].map(|(a, b)| report(part(&s, a, b)).rms);
        assert!(first > whole - 5.0, "{first} {whole}");
    }

    #[test]
    fn when_it_has_fallen_it_is_silent() {
        let s = run::<Runaway>(7.0, |t, v| {
            v[at("rolls")] = if t < 0.5 { 20.0 } else { 0.0 };
            v[at("falls")] = f32::from(t >= 0.5);
        });
        let [leans, lies] = [(0.6, 1.8), (1.9, 2.1)].map(|(a, b)| report(part(&s, a, b)));
        assert!(leans.peak > -14.0 && lies.loud > leans.loud + 2.0);
        assert!(part(&s, 6.5, 7.0).iter().all(|x| *x == [0.0; 2]));
    }

    /// It hasn't moved for so long that nothing of it sounds any more, a pause in between or not.
    #[test]
    fn it_also_rings_when_it_stood_quietly_before() {
        for paused in [false, true] {
            let s = run::<Runaway>(5.0, |t, v| {
                v[at("rolls")] = if t < 1.0 { 12.0 } else { 0.0 };
                v[at("still")] = f32::from(paused && t >= 3.0);
                v[at("looks")] = f32::from(t >= 4.0);
            });
            assert!(part(&s, 3.5, 3.9).iter().all(|x| *x == [0.0; 2]));
            let [rings, usual] = [part(&s, 4.0, 4.4), part(&attack(), 1.0, 1.4)].map(report);
            assert!(rings.rms > usual.rms - 6.0, "{} {}", rings.rms, usual.rms);
        }
    }

    #[test]
    fn after_a_pause_it_goes_on_and_nothing_starts_again() {
        // It stands and has seen you; still for a second.
        let s = run::<Runaway>(3.0, |t, v| {
            v[at("still")] = f32::from(t >= 1.0);
            v[at("looks")] = f32::from(!(1.0..2.0).contains(&t));
            v[at("rolls")] = 0.0;
        });
        assert!(part(&s, 1.01, 2.0).iter().all(|x| *x == [0.0; 2]));
        assert!(report(part(&s, 2.0, 3.0)).peak < -20.0);
    }
}
