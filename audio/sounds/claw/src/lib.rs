//! The claw of a prize machine, as big as a truck, that runs on rails over the pier.
//!
//! **What makes the energy:**
//! * **runs:** a cheap electric motor that takes a moment to get going, and steel wheels on
//!   rails. Every button that is pressed breaks something: it wobbles, and it sparks.
//! * **warn:** it stands still and beeps, higher and faster until it strikes.
//! * **lifts:** the winch. A ratchet clicks along, and with a car in the claw it labours.
//!   Coming down, nothing holds it: only the air is heard.
//! * **slam:** four steel fingers on hollow boards, not quite at once.
//! * **catch:** and what is between them is a car.
//! * **drop:** the magnet lets go, and what it held is gone.
//! * **press:** a button as big as a table, and the bell of a machine that somebody has won.
//! * **tilt:** a buzzer, and then the power goes, while the rails shake.
//!
//! Aims at a gain of 1: running at 18 m/s is at -24 dB rms, most of it under 400 Hz, for it
//! hangs over you for two minutes. The beeps are at least 8 dB over that between 400 and
//! 1600 Hz. A slam peaks at -2 dB, its loudest 50 ms at least 12 dB over the motor. The bell
//! is higher with each button. After a tilt it is silent within 4 s.

use dsp::*;

type Mode = (f32, f32, f32); // Hz, seconds, how loud

const FINGERS: [Mode; 8] = [
    (118.0, 0.42, 0.7),
    (247.0, 0.36, 0.7),
    (431.0, 0.30, 0.6),
    (702.0, 0.24, 0.5),
    (1130.0, 0.18, 0.4),
    (1840.0, 0.12, 0.3),
    (2900.0, 0.08, 0.2),
    (4300.0, 0.05, 0.12),
];
const DECK: [Mode; 5] = [
    (52.0, 0.34, 0.9),
    (83.0, 0.30, 0.9),
    (128.0, 0.22, 0.7),
    (205.0, 0.14, 0.4),
    (340.0, 0.08, 0.25),
];
const PAWL: [Mode; 4] = [
    (640.0, 0.018, 0.5),
    (1370.0, 0.014, 0.5),
    (2350.0, 0.010, 0.35),
    (3900.0, 0.006, 0.2),
];
const BELL: [Mode; 5] = [
    (1175.0, 0.36, 0.8),
    (1770.0, 0.26, 0.35),
    (2960.0, 0.18, 0.4),
    (4420.0, 0.10, 0.22),
    (6100.0, 0.06, 0.12),
];
/// The bell for the first, second and third button.
const WINS: [f32; 3] = [1.0, 1.189, 1.498];
/// Seconds after the first finger, and how hard.
const FOUR: [(f32, f32); 4] = [(0.0, 0.60), (0.016, 0.36), (0.029, 0.42), (0.052, 0.27)];
/// Metres from one joint of its rails to the next, and of rope from click to click.
const JOINT: f32 = 4.0;
const CLICK: f32 = 0.34;
/// Seconds from one stroke of the bell to the next.
const STROKE: f32 = 0.088;
/// Seconds until the power is gone.
const DIES: f32 = 2.2;

#[repr(usize)]
enum P {
    Runs,
    Lifts,
    Load,
    Worn,
    Warn,
    Slam,
    Catch,
    Drop,
    Press,
    Tilt,
    Still,
    Doppler,
    Air,
    Gain,
}

pub struct Claw {
    sr: f32,
    rng: Rng,
    counts: [f32; 5],
    stills: f32,
    left: f32, // seconds of what still sounds
    // Its motor and its rails.
    speed: f32,
    motor: [f32; 3],
    wobble: OnePole,
    cover: Svf,
    rails: [Svf; 2],
    way: f32,
    spark: Fade,
    spark_band: Svf,
    // Its winch.
    winch: f32,
    hoist: [f32; 2],
    rope: f32,
    pawl: Modes<4>,
    click: Blow,
    rush: Svf,
    // Beeps.
    beep: f32, // seconds since it began
    note: f32,
    reed: f32,
    beeping: f32,
    // Blows.
    fingers: Modes<8>,
    deck: Modes<5>,
    hits: [Blow; 4],
    after: [(f32, f32); 4], // seconds until it lands, how hard
    thud: Blow,
    boom: Fade,
    boom_at: (f32, f32), // phase, Hz
    smack: Fade,
    smack_band: Svf,
    crunch: Fade,
    hiss: Fade,
    hiss_band: Svf,
    // The bell.
    bell: Modes<5>,
    stroke: Blow,
    strokes: (u32, f32), // how many are left, seconds until the next
    // The end of it.
    dies: f32, // seconds since
    sinks: [f32; 2],
    throat: Svf,
    out: Out,
}

impl Processor for Claw {
    const PARAMS: &'static [ParamDesc] = &[
        ParamDesc::new("runs", 0.0, 40.0, 0.0), // m/s along its rails
        ParamDesc::new("lifts", -80.0, 40.0, 0.0), // m/s up
        ParamDesc::new("load", 0.0, 1.0, 0.0),  // 1: a car hangs in it
        ParamDesc::new("worn", 0.0, 3.0, 0.0),  // how many buttons are pressed
        ParamDesc::new("warn", 0.0, 1.0, 0.0),  // 0: no; 1: now it strikes
        ParamDesc::new("slam", 0.0, 1.0e6, 0.0),
        ParamDesc::new("catch", 0.0, 1.0e6, 0.0),
        ParamDesc::new("drop", 0.0, 1.0e6, 0.0),
        ParamDesc::new("press", 0.0, 1.0e6, 0.0),
        ParamDesc::new("tilt", 0.0, 1.0e6, 0.0),
        ParamDesc::new("still", 0.0, 1.0e6, 0.0), // what sounds is over: a pause, another match
        ParamDesc::new("doppler", 0.5, 2.0, 1.0),
        ParamDesc::new("air", 0.0, 1.0, 0.0),
        ParamDesc::new("gain", 0.0, 4.0, 1.0),
    ];

    fn new(sr: f32) -> Self {
        let mut claw = Claw {
            sr,
            rng: Rng::new(0xc1a3),
            counts: [0.0; 5],
            stills: 0.0,
            left: 0.0,
            speed: 0.0,
            motor: [0.0; 3],
            wobble: OnePole::default(),
            cover: Svf::default(),
            rails: Default::default(),
            way: 0.0,
            spark: Fade::default(),
            spark_band: Svf::default(),
            winch: 0.0,
            hoist: [0.0; 2],
            rope: 0.0,
            pawl: Modes::default(),
            click: Blow::default(),
            rush: Svf::default(),
            beep: 0.0,
            note: 0.0,
            reed: 0.0,
            beeping: 0.0,
            fingers: Modes::default(),
            deck: Modes::default(),
            hits: Default::default(),
            after: [(-1.0, 0.0); 4],
            thud: Blow::default(),
            boom: Fade::default(),
            boom_at: (0.0, 60.0),
            smack: Fade::default(),
            smack_band: Svf::default(),
            crunch: Fade::default(),
            hiss: Fade::default(),
            hiss_band: Svf::default(),
            bell: Modes::default(),
            stroke: Blow::default(),
            strokes: (0, 0.0),
            dies: 100.0,
            sinks: [0.0; 2],
            throat: Svf::default(),
            out: Out::default(),
        };
        for (i, (hz, t, g)) in FINGERS.into_iter().enumerate() {
            claw.fingers.set(i, hz, t, g, sr);
        }
        for (i, (hz, t, g)) in DECK.into_iter().enumerate() {
            claw.deck.set(i, hz, t, g, sr);
        }
        for (i, (hz, t, g)) in PAWL.into_iter().enumerate() {
            claw.pawl.set(i, hz, t, g, sr);
        }
        claw
    }

    fn process(&mut self, _input: &[&[f32]], output: &mut [&mut [f32]], params: &Params) {
        let p = |i: P| params.get(i as usize);
        let sr = self.sr;
        let frames = output.first().map_or(0, |c| c.len());
        let ends = p(P::Still) != self.stills;
        self.stills = p(P::Still);
        let (runs, lifts, warn) = (p(P::Runs), p(P::Lifts), p(P::Warn));
        let (load, worn) = (p(P::Load), p(P::Worn));
        let moves = runs > 0.05 || lifts.abs() > 0.05 || warn > 0.0;
        let was_silent = self.left <= 0.0;
        if moves {
            self.left = self.left.max(1.0);
        }
        self.listen(params);
        if self.left <= 0.0 {
            silence(output);
            return;
        }
        if was_silent {
            self.out.jump();
        }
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

            // It takes a moment to get going, and stops at once.
            let slow = if runs > self.speed { 0.16 } else { 0.05 };
            self.speed = settle(self.speed + toward(slow, n, sr) * (runs - self.speed));
            self.winch = settle(self.winch + toward(0.03, n, sr) * (lifts - self.winch));
            let fast = self.speed / 18.0;
            let uneven = self.wobble.low(self.rng.bi(), toward(0.06, n, sr)) * worn;
            let motor_hz = (54.0 + 8.6 * self.speed) * (1.0 + 0.16 * uneven) * (1.0 - 0.12 * load);
            let motor = [1.0, 2.02, 6.0].map(|part| motor_hz * part * doppler / sr);
            let cover_k = SvfK::new((330.0 + 22.0 * self.speed) * doppler, 0.9, sr);
            let motor_loud = fast.min(1.0).sqrt() * (0.074 + 0.018 * load);
            let rails_k = [
                SvfK::new(84.0, 0.8, sr),
                SvfK::new((380.0 + 14.0 * self.speed) * doppler, 0.7, sr),
            ];
            self.roll(dt, fast, worn);
            let spark_k = SvfK::new(3400.0, 0.8, sr);

            // Up, with a rope that is wound; down, it just falls.
            let up = self.winch.max(0.0);
            let down = (-self.winch / 56.0).clamp(0.0, 1.0);
            let hoist_hz = (120.0 + 13.0 * up) * (1.0 - 0.34 * load);
            let hoist = [hoist_hz / sr, 27.0 / sr];
            let hoist_loud = (up / 6.0).min(1.0) * (0.095 + 0.075 * load);
            self.wind(dt, up, load);
            let rush_k = SvfK::new(350.0 + 1300.0 * down, 0.8, sr);

            let beep = self.warn(warn, dt);
            let beep_step = self.note / sr;

            self.strike(dt);
            let smack_k = SvfK::new(880.0, 0.55, sr);
            let hiss_k = SvfK::new(3100.0, 0.6, sr);
            let sinking = if dying { self.dies / DIES } else { 1.0 };
            let sink = glide(310.0, 34.0, sinking.sqrt()) / sr;
            let sink_loud = 0.26 * smooth(sinking, 0.0, 0.02) * (1.0 - sinking);
            // Three times, and too loud: TILT.
            let buzz = if dying && self.dies < 0.84 && self.dies % 0.28 < 0.19 {
                0.5
            } else {
                0.0
            };
            let throat_k = SvfK::new(720.0, 1.4, sr);

            for (l, r) in left.iter_mut().zip(right.iter_mut()) {
                let (n1, n2) = (self.rng.bi(), self.rng.bi());
                let mut y = 0.0;
                let mut wide = 0.0;
                if motor_loud > 0.0 {
                    for (phase, step) in self.motor.iter_mut().zip(motor) {
                        turn(phase, step);
                    }
                    let [a, b, c] = self.motor.map(sin1);
                    let hums = soft(1.6 * (a + 0.5 * b));
                    y += motor_loud * (1.5 * self.cover.run(hums, &cover_k).low + 0.05 * c);
                    let deep = self.rails[0].run(n1, &rails_k[0]).low;
                    let steel = self.rails[1].run(n2, &rails_k[1]).band;
                    y += fast * (0.45 * deep + 0.05 * steel);
                    wide += fast * 0.05 * steel;
                }
                y += 0.6 * self.spark_band.run(n1 * self.spark.step(), &spark_k).band;
                if hoist_loud > 0.0 {
                    turn(&mut self.hoist[0], hoist[0]);
                    turn(&mut self.hoist[1], hoist[1]);
                    let labours = 1.0 - 0.5 * load * (0.5 + 0.5 * sin1(self.hoist[1]));
                    y += hoist_loud * labours * soft(2.2 * sin1(self.hoist[0]));
                }
                y += self.pawl.push(self.click.step());
                if down > 0.0 {
                    let air = self.rush.run(n1, &rush_k).band;
                    y += 0.5 * down * air;
                    wide += 0.2 * down * (n2 * 0.3 + air);
                }
                self.beeping = settle(self.beeping + 0.004 * (beep - self.beeping));
                if self.beeping > 1.0e-4 {
                    turn(&mut self.reed, beep_step);
                    y += 0.24 * self.beeping * soft(2.4 * sin1(self.reed));
                }

                let mut hit = 0.0;
                for blow in &mut self.hits {
                    hit += blow.step();
                }
                // Tin that gives way, piece by piece.
                let crunch = self.crunch.step();
                if crunch > 0.01 && self.rng.happens(20.0 + 70.0 * crunch, 1.0 / sr) {
                    let force = 1.5 * crunch * self.rng.range(0.4, 1.0);
                    self.click = Blow::new(self.rng.range(0.0003, 0.0009), force, sr);
                    self.hits[2] = Blow::new(0.0008, 0.16 * force, sr);
                }
                let steel = self.fingers.push(hit);
                y += steel + self.deck.push(self.thud.step());
                if self.boom.level > 0.0 {
                    turn(&mut self.boom_at.0, self.boom_at.1 / sr);
                    self.boom_at.1 += (44.0 - self.boom_at.1) * (9.0 / sr);
                    y += self.boom.step() * sin1(self.boom_at.0);
                }
                y += self
                    .smack_band
                    .run(n1 * (self.smack.step() + 0.5 * crunch), &smack_k)
                    .band;
                let hiss = self.hiss_band.run(n2 * self.hiss.step(), &hiss_k).band;
                y += 0.6 * hiss;
                wide += 0.25 * hiss;
                y += self.bell.push(self.stroke.step());
                if dying {
                    turn(&mut self.sinks[0], sink);
                    turn(&mut self.sinks[1], 97.0 / sr);
                    let groan = soft(2.6 * sin1(self.sinks[0]) + 0.5 * n1 * sinking);
                    let buzzer = if buzz > 0.0 {
                        self.throat
                            .run(soft(9.0 * (sin1(self.sinks[1]) - 0.3)), &throat_k)
                            .band
                    } else {
                        0.0
                    };
                    y += sink_loud * groan + buzz * buzzer;
                }
                let (a, b) = self.out.run(y + wide, y - wide);
                *l = a;
                *r = b;
            }
        }
        if ends {
            *self = Claw {
                rng: self.rng,
                counts: self.counts,
                stills: self.stills,
                ..Claw::new(sr)
            };
        }
    }
}

impl Claw {
    /// What happens to it now.
    fn listen(&mut self, params: &Params) {
        let p = |i: P| params.get(i as usize);
        let now = [P::Slam, P::Catch, P::Drop, P::Press, P::Tilt].map(p);
        let [slam, catch, drop, press, tilt] =
            core::array::from_fn(|i| now[i] != self.counts[i] && now[i] != 0.0);
        self.counts = now;
        let sr = self.sr;
        if slam {
            self.after = FOUR;
            self.thud = Blow::new(0.006, 0.80, sr);
            self.boom = Fade::new(0.75, 0.50, sr);
            self.boom_at = (0.0, 104.0);
            self.smack = Fade::new(0.9, 0.075, sr);
            self.left = self.left.max(2.5);
        }
        if catch {
            self.crunch = Fade::new(1.0, 0.75, sr);
            self.left = self.left.max(2.5);
        }
        if drop {
            self.after[0] = (0.0, 0.30);
            self.after[1] = (0.045, 0.16);
            self.hiss = Fade::new(0.55, 0.16, sr);
            self.left = self.left.max(1.5);
        }
        if press {
            let which = (p(P::Worn) as usize).clamp(1, WINS.len()) - 1;
            for (i, (hz, t, g)) in BELL.into_iter().enumerate() {
                self.bell.set(i, hz * WINS[which], t, g, sr);
            }
            // The clack is in the slam, so it comes after it.
            self.strokes = (9 + 4 * which as u32, 0.16);
            self.click = Blow::new(0.0009, 0.9, sr);
            self.left = self.left.max(3.5);
        }
        if tilt {
            self.dies = 0.0;
            self.sinks = [0.0; 2];
            self.left = self.left.max(DIES + 1.0);
        }
    }

    /// Joints in the rails, and what no longer makes good contact.
    fn roll(&mut self, dt: f32, fast: f32, worn: f32) {
        // While the power goes, the whole bridge still shakes in its rails.
        let shakes = if self.dies < DIES {
            1.0 - self.dies / DIES
        } else {
            0.0
        };
        self.way += self.speed * dt + shakes * 10.0 * JOINT * dt;
        if self.way >= JOINT {
            self.way %= JOINT;
            let force = (0.05 * fast + 0.16 * shakes) * self.rng.range(0.7, 1.1);
            self.thud = Blow::new(0.003, force, self.sr);
            self.after[3] = (0.012, 0.35 * force);
        }
        if fast > 0.05 && self.rng.happens(1.1 * worn + 9.0 * shakes, dt) {
            self.spark = Fade::new(self.rng.range(0.15, 0.4), 0.012, self.sr);
        }
    }

    fn wind(&mut self, dt: f32, up: f32, load: f32) {
        self.rope += up * dt;
        if self.rope >= CLICK {
            self.rope %= CLICK;
            let force = (0.10 + 0.05 * load) * self.rng.range(0.75, 1.1);
            self.click = Blow::new(0.0005, force, self.sr);
        }
    }

    /// How loud the beep is now.
    fn warn(&mut self, warn: f32, dt: f32) -> f32 {
        if warn <= 0.0 {
            self.beep = 1.0;
            return 0.0;
        }
        self.beep += dt;
        let every = lerp(0.150, 0.060, warn);
        if self.beep >= every {
            self.beep = 0.0;
            self.note = glide(784.0, 1397.0, warn);
        }
        f32::from(self.beep < 0.6 * every)
    }

    /// What lands a little later, and the bell.
    fn strike(&mut self, dt: f32) {
        for (blow, (after, force)) in self.hits.iter_mut().zip(&mut self.after) {
            if *after < 0.0 {
                continue;
            }
            *after -= dt;
            if *after < 0.0 {
                *blow = Blow::new(0.0009, *force, self.sr);
            }
        }
        if self.strokes.0 > 0 {
            self.strokes.1 -= dt;
            if self.strokes.1 <= 0.0 {
                self.strokes.0 -= 1;
                self.strokes.1 += STROKE;
                self.stroke = Blow::new(0.0003, self.rng.range(0.30, 0.36), self.sr);
            }
        }
    }
}

const LOUD: f32 = 0.9;

dsp::worklet!(Claw);

#[cfg(test)]
mod tests {
    use super::*;
    use dsp::measure::{param, report, run, Stereo, SR};

    fn at(name: &str) -> usize {
        param::<Claw>(name)
    }
    fn part(s: &Stereo, from: f32, to: f32) -> &[[f32; 2]] {
        &s[(from * SR) as usize..(to * SR) as usize]
    }
    /// How loud a band is, not only against the rest.
    fn band(s: &[[f32; 2]], i: usize) -> f32 {
        let r = report(s);
        r.rms + r.bands[i]
    }

    #[test]
    fn it_warns_louder_than_it_runs_and_strikes_louder_than_that() {
        let runs = run::<Claw>(2.0, |_, v| v[at("runs")] = 18.0);
        let warns = run::<Claw>(0.9, |t, v| v[at("warn")] = (t / 0.9).max(0.01));
        let slams = run::<Claw>(1.0, |t, v| v[at("slam")] = f32::from(t > 0.01));
        let runs = part(&runs, 1.0, 2.0);
        assert!(band(&warns, 2) > band(runs, 2) + 8.0);
        assert!(report(&slams).loud > report(runs).loud + 12.0);
        assert!(report(&slams).peak > -5.0 && report(&slams).peak < 0.5);
    }

    #[test]
    fn a_caught_car_crunches() {
        let falls = |catch: bool| {
            let s = run::<Claw>(1.0, |t, v| {
                v[at("slam")] = f32::from(t > 0.01);
                v[at("catch")] = f32::from(catch && t > 0.01);
            });
            band(part(&s, 0.1, 0.4), 2)
        };
        let [miss, hit] = [false, true].map(falls);
        assert!(hit > miss + 6.0, "{miss} {hit}");
    }

    #[test]
    fn a_car_in_it_makes_the_winch_labour() {
        let up = |load: f32| {
            let s = run::<Claw>(0.7, |_, v| {
                v[at("lifts")] = 11.0;
                v[at("load")] = load;
            });
            report(part(&s, 0.2, 0.69))
        };
        let [empty, full] = [0.0, 1.0].map(up);
        assert!(full.centre < 0.9 * empty.centre);
        assert!(full.rms > empty.rms - 1.0);
    }

    #[test]
    fn the_bell_is_higher_with_every_button() {
        let rings = |worn: f32| {
            let s = run::<Claw>(1.0, |t, v| {
                v[at("worn")] = worn;
                v[at("press")] = f32::from(t > 0.01);
            });
            report(part(&s, 0.2, 0.9)).centre
        };
        let [one, two, three] = [1.0, 2.0, 3.0].map(rings);
        assert!(two > 1.1 * one && three > 1.1 * two, "{one} {two} {three}");
    }

    #[test]
    fn after_a_tilt_it_dies_and_can_come_back() {
        let s = run::<Claw>(6.0, |t, v| {
            v[at("tilt")] = f32::from(t > 0.01);
            v[at("runs")] = if t > 5.0 { 18.0 } else { 0.0 };
        });
        assert!(report(part(&s, 0.1, 0.8)).rms > -25.0);
        assert!(part(&s, 4.0, 4.9).iter().all(|x| *x == [0.0; 2]));
        assert!(report(part(&s, 5.3, 5.9)).rms > -30.0);
    }

    /// What is left of a beep would go on for the rest of the fight, ever smaller.
    #[test]
    fn a_beep_ends() {
        let mut p = Claw::new(SR);
        let mut values: Vec<f32> = Claw::PARAMS.iter().map(|p| p.default).collect();
        values[at("runs")] = 8.0;
        let (mut l, mut r) = ([0.0; 128], [0.0; 128]);
        for block in 0..(3.0 * SR) as usize / 128 {
            values[at("warn")] = if block < 200 { 0.5 } else { 0.0 };
            p.process(&[], &mut [&mut l, &mut r], &Params { values: &values });
            assert!(block != 150 || p.beeping > 0.0);
        }
        assert_eq!(p.beeping, 0.0);
    }

    #[test]
    fn it_can_be_told_to_be_still() {
        let s = run::<Claw>(1.0, |t, v| {
            v[at("slam")] = f32::from(t > 0.1);
            v[at("still")] = f32::from(t >= 0.3);
        });
        assert!(report(part(&s, 0.1, 0.3)).peak > -10.0);
        assert!(part(&s, 0.31, 0.99).iter().all(|x| *x == [0.0; 2]));
    }
}
