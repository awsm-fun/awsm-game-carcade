//! The music: a small band that plays by itself, from the title to the last chord.
//!
//! **Where it is.** A hot evening in a seaside arcade that has gone bankrupt: the band still
//! turns up. A warm bass, dry drums, an electric piano, strings from a machine whose tape
//! has seen better days, and a tune now and then, from the far end of the pier.
//! **Why it is made here** and not a recording: it knows how much of the match is left, it
//! never plays the same match twice, and all of it is a few kilobytes. `score.rs` says what
//! is played, this file with what.
//! **What the game knows:** whether this is the title, the countdown, a match, its last
//! minute or its end, how long until then, and when something more important sounds.
//!
//! Four minutes at 108 beats a minute are 108 bars. So the last minute, at 120, begins on
//! a bar line, and its last ten seconds tick on the beat. Clocks drift, and a hit stops the
//! game for a moment: the band hurries or waits a little, never more than 1.5%.
//!
//! Aims at a gain of 1:
//! * the match -23 LUFS, the last minute 1 .. 3 dB more, the title 0 .. 2 dB less
//! * most of it under 1600 Hz, 12 .. 20 dB less above: that is where weapons and warnings are
//! * peaks under -6 dB; a beat that can be measured; no two matches alike

use dsp::*;

mod score;
#[cfg(test)]
use score::Part;
pub use score::Scene;
use score::{Chord, Score, Step};

#[repr(usize)]
enum P {
    Scene,
    Seed,
    Clock,
    Play,
    Duck,
    Gain,
}

/// MIDI to Hz.
fn hz(note: u8) -> f32 {
    440.0 * 2f32.powf((note as f32 - 69.0) / 12.0)
}

/// A saw without the harmonics that don't fit under half the sample rate.
#[inline]
fn saw(phase: f32, step: f32) -> f32 {
    let mut y = 2.0 * phase - 1.0;
    if phase < step {
        let t = phase / step;
        y -= t + t - t * t - 1.0;
    } else if phase > 1.0 - step {
        let t = (phase - 1.0) / step;
        y -= t * t + t + t + 1.0;
    }
    y
}

/// A level that goes where it should, at two speeds.
#[derive(Clone, Copy, Default)]
struct Env {
    level: f32,
    to: f32,
    left: f32, // seconds until it lets go
}
impl Env {
    /// Once a slice; gives the level at its start and at its end.
    fn step(&mut self, attack: f32, release: f32, n: usize, sr: f32) -> (f32, f32) {
        let from = self.level;
        self.left -= n as f32 / sr;
        if self.left <= 0.0 {
            self.to = 0.0;
        }
        let time = if self.to > self.level {
            attack
        } else {
            release
        };
        self.level = settle(self.level + (self.to - self.level) * toward(time, n, sr));
        if self.to == 0.0 && self.level < 1.0e-4 {
            self.level = 0.0;
        }
        (from, self.level)
    }
}

/// A key of the electric piano: a tine that is struck, and the bar beside it.
#[derive(Clone, Copy, Default)]
struct Key {
    step: f32,
    phase: f32,
    tine: f32,
    level: f32,
    bright: f32,
    left: f32,
    side: f32,
}

#[derive(Clone, Copy, Default)]
struct Bowed {
    step: f32,
    phase: [f32; 2],
    env: Env,
}

pub struct Music {
    sr: f32,
    rng: Rng,
    score: Score,
    seed: f32,
    /// How far into this sixteenth, 0 .. 1.
    way: f32,
    fresh: bool,
    /// It comes in softly, and stops softly for a pause.
    enter: f32,
    /// It fades, and then something else begins.
    leaves: bool,
    awake: f32,
    duck: f32,
    // Drums.
    kick: (f32, f32, f32), // seconds since, phase, level
    pump: f32,
    snare: Fade,
    snare_body: (f32, f32), // phase, seconds since
    snare_level: f32,
    snare_band: Svf,
    clap: (Fade, f32),
    clap_band: Svf,
    hat: Fade,
    open: Fade,
    shaker: Fade,
    crash: Fade,
    metal: OnePole,
    metal2: OnePole,
    tom: (f32, f32, f32, f32),
    rise: f32,
    rise_band: Svf,
    // Bass.
    bass_step: f32,
    bass_to: f32,
    bass_phase: f32,
    bass_env: Env,
    bass_open: f32,
    bass_low: Svf,
    // Keys, strings, tune, sparks.
    keys: [Key; 8],
    next_key: usize,
    strings: [Bowed; 8],
    next_string: usize,
    strings_low: [Svf; 2],
    strings_floor: [OnePole; 2],
    wander: [f32; 2],
    chorus: [Delay<1200>; 2],
    voice_step: f32,
    voice_to: f32,
    voice_phase: [f32; 2],
    voice_env: Env,
    voice_age: f32,
    voice_low: Svf,
    spark: (f32, f32, Fade),
    spark_low: Svf,
    spark_side: f32,
    // The far end of the pier.
    echo: [Delay<26000>; 2],
    echo_low: [OnePole; 2],
    echo_high: [OnePole; 2],
    echo_time: f32,
    out: Out,
    quiet: bool,
}

impl Processor for Music {
    const PARAMS: &'static [ParamDesc] = &[
        // score::Scene
        ParamDesc::new("scene", 0.0, 5.0, 0.0),
        // another one, another match
        ParamDesc::new("seed", 0.0, 1.0e6, 0.0),
        // seconds until this scene is over; below 0: nobody knows
        ParamDesc::new("clock", -1.0, 1.0e5, -1.0),
        // 0: it stands still, and goes on from there
        ParamDesc::new("play", 0.0, 1.0, 1.0),
        // how much something else has to be heard
        ParamDesc::new("duck", 0.0, 1.0, 0.0),
        ParamDesc::new("gain", 0.0, 4.0, 1.0),
    ];

    fn new(sr: f32) -> Self {
        Music {
            sr,
            rng: Rng::new(0x5ea),
            score: Score::default(),
            seed: 0.0,
            way: 0.0,
            fresh: true,
            enter: 0.0,
            leaves: false,
            awake: 0.0,
            duck: 0.0,
            kick: (9.0, 0.0, 0.0),
            pump: 0.0,
            snare: Fade::default(),
            snare_body: (0.0, 9.0),
            snare_level: 0.0,
            snare_band: Svf::default(),
            clap: (Fade::default(), 9.0),
            clap_band: Svf::default(),
            hat: Fade::default(),
            open: Fade::default(),
            shaker: Fade::default(),
            crash: Fade::default(),
            metal: OnePole::default(),
            metal2: OnePole::default(),
            tom: (9.0, 0.0, 0.0, 0.0),
            rise: 0.0,
            rise_band: Svf::default(),
            bass_step: hz(38) / sr,
            bass_to: hz(38) / sr,
            bass_phase: 0.0,
            bass_env: Env::default(),
            bass_open: 0.0,
            bass_low: Svf::default(),
            keys: Default::default(),
            next_key: 0,
            strings: Default::default(),
            next_string: 0,
            strings_low: Default::default(),
            strings_floor: Default::default(),
            wander: [0.0, 0.31],
            chorus: Default::default(),
            voice_step: hz(74) / sr,
            voice_to: hz(74) / sr,
            voice_phase: [0.0; 2],
            voice_env: Env::default(),
            voice_age: 0.0,
            voice_low: Svf::default(),
            spark: (0.0, 0.0, Fade::default()),
            spark_low: Svf::default(),
            spark_side: 0.0,
            echo: Default::default(),
            echo_low: Default::default(),
            echo_high: Default::default(),
            echo_time: 0.0,
            out: Out::default(),
            quiet: true,
        }
    }

    fn process(&mut self, _input: &[&[f32]], output: &mut [&mut [f32]], params: &Params) {
        let p = |i: P| params.get(i as usize);
        let sr = self.sr;
        let scene = Scene::of(p(P::Scene).max(0.0));
        let gain = p(P::Gain);
        let plays = p(P::Play) > 0.5 && gain > 0.001 && scene != Scene::None;
        if !plays && self.awake <= 0.0 {
            // It stands where it is. After a silence it comes in softly again, after a
            // pause it is simply there.
            if gain <= 0.001 || scene == Scene::None {
                self.enter = 0.0;
            }
            self.quiet = true;
            silence(output);
            return;
        }
        let another = scene != self.score.scene() || p(P::Seed) != self.seed;
        // Back to the title the band breaks off, but not from one sample to the next. In a
        // match every scene follows from the one before.
        let was = self.score.scene();
        let heard = was != Scene::None && self.awake > 0.0 && self.enter > 0.0;
        self.leaves = another && scene == Scene::Title && heard;
        if scene != Scene::None && another && !self.leaves {
            self.change(scene, p(P::Seed));
        }
        let frames = output.first().map_or(0, |c| c.len());
        if self.quiet {
            self.quiet = false;
            self.out.jump();
        }
        self.out.set(0.0, gain * LOUD, frames, sr);
        let clock = p(P::Clock);
        let duck = p(P::Duck).clamp(0.0, 1.0);
        let [left, right] = output else { return };
        for (left, right) in left.chunks_mut(SLICE).zip(right.chunks_mut(SLICE)) {
            let n = left.len();
            self.beat(n, clock);
            self.slice(left, right, plays, duck);
        }
    }
}

impl Music {
    fn change(&mut self, scene: Scene, seed: f32) {
        self.score = Score::new(scene, seed as u32);
        self.seed = seed;
        self.way = 0.0;
        self.fresh = true;
        self.rise = 0.0;
    }

    /// Time goes on, and at each sixteenth something may start.
    fn beat(&mut self, n: usize, clock: f32) {
        let scene = self.score.scene();
        let sixteenth = 15.0 / scene.bpm(); // seconds
        let bar = 16.0 * sixteenth;
        let mut hurry = 1.0;
        let mut left = None;
        if clock >= 0.0 {
            // Where the bar line would fall if it just went on, in bars: it should be there
            // when the clock runs out.
            let i = self.score.step_of_bar();
            let done = if self.fresh {
                0.0
            } else {
                ((i + 15) % 16) as f32 / 16.0 + self.way / 16.0
            };
            let ends = done + clock / bar;
            let late = ends - ends.round();
            hurry = 1.0 - (0.6 * late).clamp(-0.015, 0.015);
            left = Some((clock / bar).round() as u32);
        }
        // Swing: the second of two sixteenths comes a little late.
        let odd = self.score.step_of_bar() % 2 == 1; // the one we wait for
        let long = if odd { 1.12 } else { 0.88 };
        self.way += hurry * n as f32 / self.sr / sixteenth / long;
        if self.fresh || self.way >= 1.0 {
            self.way = if self.fresh { 0.0 } else { self.way - 1.0 };
            self.fresh = false;
            // At a bar line, what is left counts from there.
            let step = self.score.next(left);
            self.start(&step, sixteenth);
        }
        let echo = (3.0 * sixteenth * self.sr).min(25_990.0);
        if self.echo_time == 0.0 {
            self.echo_time = echo;
        }
        // The tape takes a moment to change its speed.
        self.echo_time += (echo - self.echo_time) * toward(0.35, n, self.sr);
    }

    fn start(&mut self, s: &Step, sixteenth: f32) {
        let sr = self.sr;
        if s.kick > 0.0 {
            self.kick = (0.0, 0.0, s.kick);
            self.pump = self.pump.max(s.kick);
        }
        if s.snare > 0.0 {
            self.snare = Fade::new(s.snare, 0.10 + 0.13 * s.snare, sr);
            self.snare_body = (0.0, 0.0);
            self.snare_level = s.snare;
        }
        if s.clap > 0.0 {
            self.clap = (Fade::new(s.clap, 0.2, sr), 0.0);
        }
        let human = self.rng.range(0.85, 1.1);
        if s.hat > 0.0 {
            self.hat = Fade::new(s.hat * human, 0.05 + 0.03 * s.hat, sr);
            self.open = Fade::new(self.open.level * 0.3, 0.05, sr); // it closes
        }
        if s.open > 0.0 {
            self.open = Fade::new(s.open * human, 0.32, sr);
        }
        if s.shaker > 0.0 {
            self.shaker = Fade::new(s.shaker * human, 0.07, sr);
        }
        if s.crash > 0.0 {
            self.crash = Fade::new(s.crash, 2.6, sr);
        }
        if s.tom.0 > 0.0 {
            self.tom = (0.0, 0.0, s.tom.0, s.tom.1);
        }
        self.rise = s.rise;
        if let Some((note, level, long)) = s.bass {
            self.bass_to = hz(note) / sr;
            if self.bass_env.level < 0.02 {
                self.bass_step = self.bass_to;
            }
            self.bass_env.to = level;
            self.bass_env.left = long * sixteenth;
            self.bass_open = level;
        }
        if let Some((chord, level, long)) = s.keys {
            self.strike(&chord, level, long * sixteenth);
        }
        if s.silence_strings || s.strings.is_some() {
            for voice in self.strings.iter_mut() {
                voice.env.left = 0.0;
            }
        }
        if let Some((chord, level)) = s.strings {
            for note in chord.notes {
                let nth = self.next_string;
                self.next_string = (nth + 1) % self.strings.len();
                let voice = &mut self.strings[nth];
                voice.step = hz(note) / sr;
                voice.phase = [self.rng.uni(), self.rng.uni()];
                voice.env = Env {
                    level: 0.0,
                    to: level,
                    left: 60.0,
                };
            }
        }
        if let Some((note, level, long)) = s.tune {
            self.voice_to = hz(note) / sr;
            if self.voice_env.level < 0.05 {
                self.voice_step = self.voice_to;
            }
            self.voice_env.to = level;
            self.voice_env.left = long * sixteenth;
            self.voice_age = 0.0;
        }
        if let Some((note, level)) = s.arp {
            self.spark = (hz(note) / sr, self.spark.1, Fade::new(level, 0.26, sr));
            self.spark_side = self.rng.range(0.25, 0.75);
        }
    }

    fn strike(&mut self, chord: &Chord, level: f32, seconds: f32) {
        for (i, note) in chord.notes.into_iter().enumerate() {
            let nth = self.next_key;
            self.next_key = (nth + 1) % self.keys.len();
            self.keys[nth] = Key {
                step: hz(note) / self.sr,
                phase: 0.0,
                tine: 0.0,
                level: level * self.rng.range(0.85, 1.05),
                bright: level,
                left: seconds,
                side: 0.32 + 0.12 * i as f32,
            };
        }
    }

    fn slice(&mut self, left: &mut [f32], right: &mut [f32], plays: bool, duck: f32) {
        let sr = self.sr;
        let n = left.len();
        let dt = n as f32 / sr;
        let ramp_n = 1.0 / n as f32;

        // ── How loud all of it is ──
        let before = self.enter.powi(2) * self.awake * (1.0 - 0.68 * self.duck);
        let enters = if self.leaves { -dt / 0.4 } else { dt / 3.0 };
        self.enter = (self.enter + enters).clamp(0.0, 1.0);
        self.awake = (self.awake + if plays { dt / 0.03 } else { -dt / 0.004 }).clamp(0.0, 1.0);
        let quick = if duck > self.duck { 0.03 } else { 0.5 };
        self.duck = settle(self.duck + (duck - self.duck) * toward(quick, n, sr));
        let now = self.enter.powi(2) * self.awake * (1.0 - 0.68 * self.duck);

        // ── What changes slowly ──
        for (phase, rate) in self.wander.iter_mut().zip([0.61, 0.083]) {
            turn(phase, rate * dt);
        }
        self.pump = settle(self.pump * (1.0 - toward(0.09, n, sr)));
        let breathe = 1.0 - 0.38 * self.pump;

        let kick_k = decay(0.24, sr);
        let snare_k = SvfK::new(2100.0, 0.6, sr);
        let clap_k = SvfK::new(1250.0, 1.6, sr);
        let metal_k = OnePole::k(7200.0, sr);
        let rise_k = SvfK::new(glide(420.0, 4200.0, self.rise), 1.3, sr);
        let rise = 0.16 * self.rise * self.rise;

        let glide_k = toward(0.018, n, sr);
        self.bass_step += (self.bass_to - self.bass_step) * glide_k;
        let bass = self.bass_env.step(0.004, 0.045, n, sr);
        self.bass_open = settle(self.bass_open * (1.0 - toward(0.11, n, sr)));
        let bass_k = SvfK::new(240.0 + 1100.0 * self.bass_open, 1.1, sr);

        let slow = sin1(self.wander[1]);
        let strings_k = SvfK::new(1700.0 + 600.0 * slow, 0.7, sr);
        let mut strings = [(0.0f32, 0.0f32); 8];
        for (voice, level) in self.strings.iter_mut().zip(strings.iter_mut()) {
            *level = voice.env.step(0.16, 0.22, n, sr);
        }
        let floor_k = OnePole::k(330.0, sr);
        let sway = 150.0 + 60.0 * sin1(self.wander[0]);
        let sway = [sway, 330.0 - sway];

        self.voice_age += dt;
        self.voice_step += (self.voice_to - self.voice_step) * toward(0.022, n, sr);
        let voice = self.voice_env.step(0.018, 0.09, n, sr);
        let shiver = 0.006 * smooth(self.voice_age, 0.2, 0.6);
        let shiver = 1.0 + shiver * sin1((self.voice_age * 5.4).fract());
        let voice_k = SvfK::new(2200.0 + 1400.0 * voice.1, 0.8, sr);
        let spark_k = SvfK::new(900.0 + 3000.0 * self.spark.2.level, 1.2, sr);

        let held = decay(1.9, sr);
        let let_go = decay(0.16, sr);
        let dulls = decay(0.55, sr);
        for key in self.keys.iter_mut() {
            key.left -= dt;
            if key.level < 1.0e-4 {
                key.level = 0.0;
            }
        }
        let echo_low = OnePole::k(2100.0, sr);
        let echo_high = OnePole::k(260.0, sr);

        for i in 0..n {
            let t = i as f32 * ramp_n;
            let noise = self.rng.bi();
            let mut middle = 0.0;
            let mut sides = [0.0f32; 2];
            let mut far = [0.0f32; 2];

            // ── Drums ──
            if self.kick.2 > 0.0 {
                let age = self.kick.0;
                turn(&mut self.kick.1, (47.0 + 135.0 * (-age / 0.022).exp()) / sr);
                let click = 0.18 * noise * (-age / 0.003).exp();
                middle += 0.56 * self.kick.2 * (sin1(self.kick.1) * (age / 0.001).min(1.0) + click);
                self.kick.0 += 1.0 / sr;
                self.kick.2 *= kick_k;
                if self.kick.2 < 1.0e-4 {
                    self.kick.2 = 0.0;
                }
            }
            if self.snare.level > 1.0e-4 {
                let wires = self.snare_band.run(noise * self.snare.step(), &snare_k);
                middle += 0.42 * (wires.band + 0.4 * wires.high);
            }
            if self.snare_body.1 < 0.3 {
                let age = self.snare_body.1;
                turn(
                    &mut self.snare_body.0,
                    (178.0 + 90.0 * (-age / 0.012).exp()) / sr,
                );
                middle += 0.26 * self.snare_level * sin1(self.snare_body.0) * (-age / 0.035).exp();
                self.snare_body.1 += 1.0 / sr;
            }
            if self.clap.0.level > 1.0e-4 {
                // Four hands, not quite together.
                let age = self.clap.1;
                let hands = if age < 0.03 {
                    1.0 - (age / 0.0105).fract()
                } else {
                    1.0
                };
                let x = self
                    .clap_band
                    .run(noise * hands * self.clap.0.step(), &clap_k);
                sides[0] += 0.40 * x.band;
                sides[1] += 0.34 * x.band;
                self.clap.1 += 1.0 / sr;
            }
            let ringing = self.hat.step() + 0.8 * self.open.step();
            let shaken = self.shaker.step();
            let crashes = self.crash.step();
            if ringing + shaken + crashes > 1.0e-4 {
                let x = self.metal.high(noise, metal_k);
                let x = self.metal2.high(x, metal_k);
                sides[0] += x * (0.17 * ringing + 0.15 * shaken + 0.17 * crashes);
                sides[1] += x * (0.25 * ringing + 0.07 * shaken + 0.15 * crashes);
            }
            if self.tom.2 > 0.0 {
                let age = self.tom.0;
                let pitch = 82.0 + 88.0 * self.tom.3;
                turn(
                    &mut self.tom.1,
                    pitch * (1.0 + 0.7 * (-age / 0.03).exp()) / sr,
                );
                let y = 0.40 * self.tom.2 * sin1(self.tom.1) * (-age / 0.09).exp();
                sides[0] += y * (0.35 + 0.65 * self.tom.3);
                sides[1] += y * (1.0 - 0.65 * self.tom.3);
                self.tom.0 += 1.0 / sr;
                if age > 0.7 {
                    self.tom.2 = 0.0;
                }
            }
            if rise > 0.0 {
                let x = rise * self.rise_band.run(noise, &rise_k).band;
                sides[0] += x;
                sides[1] -= 0.6 * x;
            }

            // ── Bass ──
            if bass.0 + bass.1 > 0.0 {
                turn(&mut self.bass_phase, self.bass_step);
                let raw = saw(self.bass_phase, self.bass_step);
                let y = 0.75 * self.bass_low.run(raw, &bass_k).low + 0.55 * sin1(self.bass_phase);
                middle += 0.25 * soft(1.7 * y) * lerp(bass.0, bass.1, t);
            }

            // ── Keys ──
            for key in self.keys.iter_mut() {
                if key.level > 0.0 {
                    turn(&mut key.phase, key.step);
                    turn(&mut key.tine, key.step * 7.0);
                    let push = 0.30 * key.bright * sin1(key.phase)
                        + 0.055 * key.bright.powi(2) * sin1(key.tine);
                    let mut at = key.phase + push + 1.0;
                    at -= at.floor();
                    let y = 0.125 * key.level * sin1(at);
                    sides[0] += y * (1.0 - key.side);
                    sides[1] += y * key.side;
                    key.level *= if key.left > 0.0 { held } else { let_go };
                    key.bright *= dulls;
                }
            }
            far[0] += 0.22 * sides[0].clamp(-0.3, 0.3);

            // ── Strings ──
            let mut bowed = [0.0f32; 2];
            for (v, (voice, level)) in self.strings.iter_mut().zip(strings).enumerate() {
                if level.0 + level.1 > 0.0 {
                    let steps = [voice.step * 1.0028, voice.step * 0.9973];
                    turn(&mut voice.phase[0], steps[0]);
                    turn(&mut voice.phase[1], steps[1]);
                    let level = lerp(level.0, level.1, t);
                    bowed[v % 2] += level * saw(voice.phase[0], steps[0]);
                    bowed[1 - v % 2] += level * saw(voice.phase[1], steps[1]);
                }
            }
            for side in 0..2 {
                let y = self.strings_low[side]
                    .run(0.046 * bowed[side], &strings_k)
                    .low;
                // The bass has the floor to itself.
                let y = self.strings_floor[side].high(y, floor_k);
                self.chorus[side].write(y);
                let whole = sway[side] as usize;
                let part = sway[side] - whole as f32;
                let old = lerp(
                    self.chorus[side].read(whole + 1),
                    self.chorus[side].read(whole + 2),
                    part,
                );
                sides[side] += breathe * (0.75 * y + 0.6 * old);
            }

            // ── The tune, and sparks ──
            if voice.0 + voice.1 > 0.0 {
                let steps = [self.voice_step * shiver, self.voice_step * 1.004 * shiver];
                turn(&mut self.voice_phase[0], steps[0]);
                turn(&mut self.voice_phase[1], steps[1]);
                // Two saws half a turn apart are a square: a reed, with a little of the saw.
                let half = (self.voice_phase[1] + 0.5).fract();
                let raw = saw(self.voice_phase[0], steps[0]) - 0.7 * saw(half, steps[1]);
                let y = self.voice_low.run(raw, &voice_k).low * lerp(voice.0, voice.1, t);
                middle += 0.105 * y;
                far[0] += 0.075 * y;
            }
            if self.spark.2.level > 1.0e-4 {
                turn(&mut self.spark.1, self.spark.0);
                let raw = saw(self.spark.1, self.spark.0) * self.spark.2.step();
                let y = 0.085 * self.spark_low.run(raw, &spark_k).low;
                sides[0] += y * (1.0 - self.spark_side);
                sides[1] += y * self.spark_side;
                far[1] += 0.5 * y;
            }

            // ── The echo: left, right, left, and darker each time ──
            let whole = self.echo_time as usize;
            let part = self.echo_time - whole as f32;
            let back = [0, 1]
                .map(|s: usize| lerp(self.echo[s].read(whole), self.echo[s].read(whole + 1), part));
            for side in 0..2 {
                let x = far[side] + 0.42 * back[1 - side];
                let x = self.echo_low[side].low(x, echo_low);
                let x = self.echo_high[side].high(x, echo_high);
                self.echo[side].write(x);
                sides[side] += 0.8 * back[side];
            }

            let level = lerp(before, now, t);
            let (l, r) = self.out.run(
                soft(middle + sides[0]) * level,
                soft(middle + sides[1]) * level,
            );
            left[i] = l;
            right[i] = r;
        }
    }
}

const LOUD: f32 = 0.66;

dsp::worklet!(Music);

#[cfg(test)]
mod tests {
    use super::*;
    use dsp::measure::{param, report, run, Stereo, SR};

    fn play(seconds: f32, set: impl Fn(f32) -> Vec<(&'static str, f32)>) -> Stereo {
        run::<Music>(seconds, |t, v| {
            for (name, x) in set(t) {
                v[param::<Music>(name)] = x;
            }
        })
    }
    fn part(s: &Stereo, from: f32, to: f32) -> &[[f32; 2]] {
        &s[(from * SR) as usize..(to * SR) as usize]
    }
    fn level(s: &Stereo, from: f32, to: f32) -> f32 {
        report(part(s, from, to)).rms
    }

    /// The first beat of the last minute is when the clock says so, also if the clock has
    /// stopped for a moment again and again.
    #[test]
    fn the_last_minute_begins_on_a_bar_line() {
        for (away, late) in [(20.0, 0.0), (47.3, 0.0), (90.0, 0.4), (239.0, 1.1)] {
            let mut music = Music::new(SR);
            music.change(Scene::Match, 5.0);
            let n = SLICE;
            let mut clock = away;
            while clock > 0.0 {
                music.beat(n, clock);
                clock -= n as f32 / SR * (1.0 - late / away);
            }
            // Where it is in the bar, in bars.
            let i = (music.score.step_of_bar() + 15) % 16;
            let at = (i as f32 + music.way) / 16.0;
            let off = (at - at.round()).abs();
            assert!(off < 0.03, "{away} s: {off} of a bar");
        }
    }

    /// The way the game runs it, by its clock: 108 bars, and the last four build up.
    #[test]
    fn the_build_up_is_four_bars_and_ends_in_a_breath() {
        for (seed, late) in [(1.0, 0.0), (2.0, 0.6), (3.0, 1.0)] {
            let mut music = Music::new(SR);
            music.change(Scene::Match, seed);
            let mut bars: Vec<(Part, [bool; 16])> = Vec::new();
            let mut clock = 240.0f32;
            while clock > 0.02 {
                let before = music.score.step_of_bar();
                music.snare_body.1 = 9.0;
                music.beat(SLICE, clock);
                clock -= SLICE as f32 / SR * (1.0 - late / 240.0);
                if music.score.step_of_bar() == before {
                    continue;
                }
                if before == 0 {
                    bars.push((music.score.part, [false; 16]));
                }
                bars.last_mut().unwrap().1[before] = music.snare_body.1 == 0.0;
            }
            // The band may be a moment early: then it waits for the last minute in silence.
            if let Some((Part::Still, _)) = bars.last() {
                assert!(clock < 0.05 && bars.last().unwrap().1 == [false; 16]);
                bars.pop();
            }
            assert_eq!(bars.len(), 108, "{seed}");
            for (bar, (part, _)) in bars.iter().enumerate() {
                assert_eq!(*part == Part::Build, bar >= 104, "{seed}: bar {bar}");
            }
            // The snare gets denser, and the last eighth is silent.
            let snares = |bar: usize| bars[bar].1.iter().filter(|x| **x).count();
            assert_eq!([104, 105, 106, 107].map(snares), [4, 4, 8, 14], "{seed}");
            assert_eq!(bars[107].1[14..], [false; 2], "{seed}");
        }
    }

    /// The biggest step from one sample to the next.
    fn jump(s: &[[f32; 2]]) -> f32 {
        let steps = s.windows(2).map(|w| (w[1][0] - w[0][0]).abs());
        steps.fold(0.0, f32::max)
    }

    #[test]
    fn it_never_breaks_off_from_one_sample_to_the_next() {
        // From the results, out of a match, and from one title to another.
        for (from, seed) in [(5.0, 4.0), (3.0, 4.0), (1.0, 5.0)] {
            let of = |changes: bool| {
                play(12.0, move |t| {
                    if changes && t >= 6.13 {
                        vec![("scene", 1.0), ("seed", 4.0)]
                    } else {
                        vec![("scene", from), ("seed", seed)]
                    }
                })
            };
            let (plain, s) = (of(false), of(true));
            let usual = jump(part(&plain, 4.0, 8.0));
            let there = jump(part(&s, 6.0, 7.0));
            assert!(there <= 1.05 * usual, "{from}: {there}, usually {usual}");
            // It is soon gone, and the new one comes in softly.
            assert!(
                level(&s, 6.5, 6.8) < level(&plain, 5.0, 6.0) - 15.0,
                "{from}"
            );
            assert!(level(&s, 9.5, 12.0) > level(&s, 6.5, 7.0) + 12.0, "{from}");
        }
    }

    #[test]
    fn it_comes_in_softly_stands_still_in_a_pause_and_goes_on_from_there() {
        let of = |pause: f32| {
            play(12.0 + pause, move |t| {
                let stops = t >= 8.0 && t < 8.0 + pause;
                let play = if stops { 0.0 } else { 1.0 };
                vec![("scene", 1.0), ("seed", 4.0), ("play", play)]
            })
        };
        let (whole, stopped) = (of(0.0), of(2.0));
        assert!(level(&whole, 0.0, 0.5) < level(&whole, 4.0, 8.0) - 12.0);
        // Silence, and not nearly silence.
        assert!(part(&stopped, 8.1, 9.9).iter().flatten().all(|x| *x == 0.0));
        let (a, b) = (level(&whole, 8.2, 12.0), level(&stopped, 10.2, 14.0));
        assert!((a - b).abs() < 0.3, "{a} {b}");
    }

    #[test]
    fn it_stops_when_the_match_is_left_and_comes_in_softly_after() {
        let s = play(12.0, |t| {
            let gain = if (6.0..7.0).contains(&t) { 0.0 } else { 1.0 };
            vec![("scene", 3.0), ("seed", 9.0), ("gain", gain)]
        });
        assert!(part(&s, 6.02, 6.98).iter().flatten().all(|x| *x == 0.0));
        assert!(level(&s, 7.0, 7.4) < level(&s, 10.0, 12.0) - 12.0);
    }

    #[test]
    fn it_steps_back_and_comes_again() {
        let of = |duck: f32| {
            play(16.0, move |t| {
                let duck = if (8.0..10.0).contains(&t) { duck } else { 0.0 };
                vec![("scene", 3.0), ("seed", 9.0), ("duck", duck)]
            })
        };
        let (plain, bows) = (of(0.0), of(1.0));
        let less = |from, to| level(&plain, from, to) - level(&bows, from, to);
        assert!(less(8.2, 10.0) > 8.0, "{}", less(8.2, 10.0));
        assert!(less(13.0, 16.0) < 0.3, "{}", less(13.0, 16.0));
    }

    /// Loudness that comes back with every beat, against loudness in between.
    #[test]
    fn it_has_a_beat() {
        for (scene, bpm) in [(3.0, 108.0), (4.0, 120.0)] {
            let s = play(20.0, |_| vec![("scene", scene), ("seed", 2.0)]);
            let short: Vec<f32> = s
                .chunks(480)
                .map(|c| c.iter().flatten().map(|x| x * x).sum::<f32>().sqrt())
                .collect();
            let rises: Vec<f32> = short.windows(2).map(|w| (w[1] - w[0]).max(0.0)).collect();
            let mean = rises.iter().sum::<f32>() / rises.len() as f32;
            let alike = |seconds: f32| {
                let by = (seconds * 100.0).round() as usize;
                let pairs = rises.iter().zip(&rises[by..]);
                pairs.map(|(a, b)| (a - mean) * (b - mean)).sum::<f32>()
            };
            let beat = 60.0 / bpm;
            let (on, off) = (alike(4.0 * beat), alike(3.62 * beat));
            assert!(on > 4.0 * off.abs(), "{bpm}: {on} {off}");
        }
    }

    #[test]
    fn it_leaves_room_and_never_shouts() {
        for (scene, seed) in [(1.0, 3.0), (3.0, 11.0), (4.0, 12.0)] {
            let s = play(30.0, |_| vec![("scene", scene), ("seed", seed)]);
            let r = report(part(&s, 4.0, 30.0));
            assert!(r.peak < -3.0, "{scene}: {}", r.peak);
            assert!((-30.0..-20.0).contains(&r.rms), "{scene}: {}", r.rms);
            assert!(r.bands[3] < -12.0 && r.bands[4] < -16.0, "{:?}", r.bands);
        }
    }
}
