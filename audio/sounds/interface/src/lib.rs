//! What the game itself says: a chime unit, the row of metal bars and little hammers in
//! an old pinball table, and its relay. All of it is made of the same bars, so that you
//! never take it for something in the world.
//!
//! One key, so that nothing it says fights with the rest: D major without its seventh.
//! Up is good, down is bad; the relay's click is a button.
//!
//! The slot machine is of the same metal: a lever, three reels that click past, and the
//! bars for each that stops. Every result is a gesture of its own: hardly any weight floats
//! up, weapons that change hands cross over, a turbo runs up, three weapons are three chords,
//! and a tilt is the one an old table makes, all the way down.
//!
//! Aims at a gain of 1: a move in a menu peaks at -26 dB, points at -14, the start at -9,
//! a warning at -15. Most of it 600 .. 4000 Hz, where engines have little. A move is gone
//! in 60 ms, a note in half a second.

use dsp::*;

#[derive(Clone, Copy, PartialEq, Debug)]
#[repr(u32)]
pub enum Kind {
    Count = 0,
    Go = 1,
    /// `power`: how many points.
    Points = 2,
    /// You wrecked somebody. `power`: the multiplier.
    Wrecked = 3,
    /// The gun is nearly too hot.
    Hot = 4,
    /// Little health left. `power`: how little, 0 .. 1.
    Low = 5,
    /// Something follows you.
    Threat = 6,
    Move = 7,
    Choose = 8,
    Back = 9,
    Won = 10,
    Lost = 11,
    /// The last seconds.
    Tick = 12,
    /// Somebody else has the lead now, or you do. `power`: 1 for you.
    Lead = 13,
    /// The slot machine. `power`: seconds until its last reel stops.
    Reels = 14,
    // What it says, in the order of sim_jackpot.
    Moon = 15,
    Swap = 16,
    Turbo = 17,
    Arsenal = 18,
    Tilt = 19,
}

#[repr(usize)]
enum P {
    Trigger,
    Kind,
    Power,
    Gain,
}

/// A bar that a hammer hits.
#[derive(Clone, Copy, Default)]
struct Note {
    wait: f32, // seconds
    hz: f32,
    level: f32,
    seconds: f32,
    /// 0: a soft hammer. 1: a hard one.
    hard: f32,
}

const VOICES: usize = 6;
const NOTES: usize = 12;
/// When each reel stops, as a part of the whole time. dom/hud.js draws the same.
const STOPS: [f32; 3] = [0.6, 0.8, 1.0];
/// How many pictures go past on each.
const PICTURES: f32 = 11.0;

pub struct Interface {
    sr: f32,
    rng: Rng,
    trigger: f32,
    notes: [Note; NOTES],
    bars: [Modes<4>; VOICES],
    hammers: [Blow; VOICES],
    next: usize,
    relay: Modes<4>,
    click: Blow,
    /// The reels: seconds since the lever, seconds until the last one stops, and the
    /// pictures that went past on each.
    turn: (f32, f32),
    past: [u32; 3],
    left: f32,
    out: Out,
}

/// Steps of a semitone from D5.
fn note(steps: f32) -> f32 {
    587.33 * 2f32.powf(steps / 12.0)
}

impl Processor for Interface {
    const PARAMS: &'static [ParamDesc] = &[
        ParamDesc::new("trigger", 0.0, 1.0e6, 0.0),
        ParamDesc::new("kind", 0.0, 19.0, 0.0),
        ParamDesc::new("power", 0.0, 10.0, 1.0),
        ParamDesc::new("gain", 0.0, 4.0, 1.0),
    ];

    fn new(sr: f32) -> Self {
        let mut relay = Modes::default();
        for (i, (hz, t, g)) in [
            (1150.0, 0.018, 0.5),
            (2280.0, 0.014, 0.5),
            (3900.0, 0.010, 0.35),
            (420.0, 0.03, 0.35),
        ]
        .into_iter()
        .enumerate()
        {
            relay.set(i, hz, t, g, sr);
        }
        Interface {
            sr,
            rng: Rng::new(0x41),
            trigger: 0.0,
            notes: Default::default(),
            bars: Default::default(),
            hammers: Default::default(),
            next: 0,
            relay,
            click: Blow::default(),
            turn: (0.0, 0.0),
            past: [0; 3],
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
                self.say(p(P::Kind).max(0.0) as u32, p(P::Power));
            }
        }
        if self.left <= 0.0 {
            silence(output);
            return;
        }
        self.left -= frames as f32 / sr;
        self.out.set(0.0, p(P::Gain) * LOUD, frames, sr);
        let [left, right] = output else { return };
        for (left, right) in left.chunks_mut(SLICE).zip(right.chunks_mut(SLICE)) {
            let dt = left.len() as f32 / sr;
            self.reels(dt);
            for i in 0..NOTES {
                if self.notes[i].level > 0.0 {
                    self.notes[i].wait -= dt;
                    if self.notes[i].wait <= 0.0 {
                        let n = self.notes[i];
                        self.notes[i].level = 0.0;
                        self.strike(n);
                    }
                }
            }
            for (l, r) in left.iter_mut().zip(right.iter_mut()) {
                let mut sides = [0.0; 2];
                for (i, (bar, hammer)) in self
                    .bars
                    .iter_mut()
                    .zip(self.hammers.iter_mut())
                    .enumerate()
                {
                    // The bars stand in a row.
                    let y = bar.push(hammer.step());
                    let aside = 0.12 * (i as f32 - 2.5) / 2.5;
                    sides[0] += y * (1.0 - aside);
                    sides[1] += y * (1.0 + aside);
                }
                let click = self.relay.push(self.click.step());
                let (a, b) = self.out.run(sides[0] + click, sides[1] + click);
                *l = a;
                *r = b;
            }
        }
    }
}

impl Interface {
    fn reels(&mut self, dt: f32) {
        let (age, whole) = &mut self.turn;
        if *whole <= 0.0 {
            return;
        }
        *age += dt;
        let (age, whole) = (*age, *whole);
        for (nth, stop) in STOPS.into_iter().enumerate() {
            let t = (age / (whole * stop)).min(1.0);
            // Quick at first, then slower and slower.
            let past = if t < 1.0 {
                // The last one only when it stops, whatever the rounding says.
                (PICTURES * (1.0 - (1.0 - t).powf(2.2))).min(PICTURES - 1.0) as u32
            } else {
                PICTURES as u32
            };
            if past == self.past[nth] {
                continue;
            }
            self.past[nth] = past;
            if t < 1.0 {
                self.click = Blow::new(0.0003, self.rng.range(0.10, 0.16), self.sr);
                continue;
            }
            self.click = Blow::new(0.0006, 0.75, self.sr);
            self.strike(Note {
                wait: 0.0,
                hz: note([0.0, 7.0, 12.0][nth]),
                level: 0.20,
                seconds: 0.35,
                hard: 0.7,
            });
        }
        if age >= whole {
            self.turn = (0.0, 0.0);
        }
    }

    fn strike(&mut self, n: Note) {
        let sr = self.sr;
        let i = self.next;
        self.next = (self.next + 1) % VOICES;
        let hz = self.rng.vary(n.hz, 0.0015);
        self.bars[i].set(0, hz, n.seconds, 0.85, sr);
        self.bars[i].set(1, hz * 2.756, n.seconds * 0.45, 0.14 + 0.24 * n.hard, sr);
        self.bars[i].set(2, hz * 5.404, n.seconds * 0.2, 0.04 + 0.14 * n.hard, sr);
        self.bars[i].set(3, hz * 0.5, 0.05, 0.12, sr);
        // Longer than half a turn would push the bar back again.
        let soft = glide(0.00075, 0.0003, n.hard).min(0.4 / hz);
        self.hammers[i] = Blow::new(soft, n.level, sr);
        self.left = self.left.max(n.seconds + 0.1);
    }

    fn say(&mut self, kind: u32, power: f32) {
        let sr = self.sr;
        if self.left <= 0.0 {
            self.out.jump();
        }
        self.left = self.left.max(0.2);
        let mut at = 0;
        let mut play = |notes: &mut [Note; NOTES],
                        wait: f32,
                        steps: f32,
                        level: f32,
                        seconds: f32,
                        hard: f32| {
            // One that hasn't come yet makes room for what is new.
            if at < NOTES {
                notes[at] = Note {
                    wait,
                    hz: note(steps),
                    level,
                    seconds,
                    hard,
                };
                at += 1;
            }
        };
        let n = &mut self.notes;
        let mut click = 0.0;
        match kind {
            0 => {
                play(n, 0.0, 0.0, 0.30, 0.35, 0.5);
                click = 0.25;
            }
            1 => {
                for (i, s) in [0.0, 7.0, 12.0, 16.0].into_iter().enumerate() {
                    play(n, 0.012 * i as f32, s, 0.26, 1.1, 0.9);
                }
                click = 0.5;
            }
            2 => {
                // More points, more bars.
                let many = (1.0 + power.max(0.0).sqrt()).min(5.0) as usize;
                for (i, s) in [7.0, 12.0, 16.0, 19.0, 24.0]
                    .into_iter()
                    .take(many)
                    .enumerate()
                {
                    play(n, 0.062 * i as f32, s, 0.20, 0.42, 0.5);
                }
            }
            3 => {
                for (i, s) in [0.0, 4.0, 7.0, 12.0].into_iter().enumerate() {
                    play(n, 0.055 * i as f32, s, 0.25, 0.6, 0.8);
                }
                for i in 1..(power.clamp(1.0, 4.0) as usize) {
                    play(
                        n,
                        0.22 + 0.075 * i as f32,
                        12.0 + 4.0 * i as f32,
                        0.27,
                        0.8,
                        0.9,
                    );
                }
                click = 0.6;
            }
            4 => {
                play(n, 0.0, 17.0, 0.12, 0.08, 1.0);
                play(n, 0.07, 17.0, 0.12, 0.08, 1.0);
            }
            5 => {
                play(n, 0.0, -2.0, 0.24, 0.22, 0.2);
                play(
                    n,
                    0.13,
                    -5.0,
                    0.20 + 0.05 * power.clamp(0.0, 1.0),
                    0.30,
                    0.2,
                );
            }
            6 => {
                for i in 0..3 {
                    play(n, 0.085 * i as f32, 15.0 + (i % 2) as f32, 0.20, 0.12, 1.0);
                }
            }
            7 => click = 0.16,
            8 => {
                play(n, 0.012, 12.0, 0.13, 0.28, 0.4);
                click = 0.34;
            }
            9 => {
                play(n, 0.012, 5.0, 0.10, 0.18, 0.2);
                click = 0.28;
            }
            10 => {
                for (i, s) in [0.0, 4.0, 7.0, 12.0, 7.0, 12.0, 16.0, 19.0]
                    .into_iter()
                    .enumerate()
                {
                    play(n, 0.10 * i as f32, s, 0.25, 0.5 + 0.12 * i as f32, 0.8);
                }
                click = 0.5;
            }
            11 => {
                for (i, s) in [7.0, 4.0, 2.0, -5.0].into_iter().enumerate() {
                    play(n, 0.16 * i as f32, s, 0.22, 0.6, 0.2);
                }
                click = 0.4;
            }
            12 => {
                play(n, 0.0, 12.0, 0.12, 0.09, 0.7);
                click = 0.2;
            }
            14 => {
                self.turn = (0.0, power.clamp(0.2, 6.0));
                self.past = [0; 3];
                self.left = self.left.max(self.turn.1 + 0.4);
                // The lever: down, and back.
                play(n, 0.0, -17.0, 0.34, 0.16, 0.6);
                play(n, 0.10, -12.0, 0.16, 0.12, 0.9);
                click = 0.8;
            }
            15 => {
                for (i, s) in [0.0, 7.0, 14.0, 16.0, 21.0, 24.0].into_iter().enumerate() {
                    play(n, 0.15 * i as f32, s, 0.20 - 0.012 * i as f32, 1.5, 0.1);
                }
            }
            16 => {
                // One goes up while the other comes down.
                for (i, (a, b)) in [
                    (0.0, 19.0),
                    (4.0, 16.0),
                    (7.0, 12.0),
                    (12.0, 7.0),
                    (16.0, 4.0),
                ]
                .into_iter()
                .enumerate()
                {
                    play(n, 0.11 * i as f32, a, 0.19, 0.35, 0.6);
                    play(n, 0.11 * i as f32 + 0.055, b, 0.15, 0.35, 0.9);
                }
            }
            17 => {
                for i in 0..12 {
                    let s = [0.0, 4.0, 7.0][i % 3] + 12.0 * (i / 3 % 4) as f32 * 0.5;
                    play(n, 0.055 * i as f32, s, 0.17 + 0.008 * i as f32, 0.28, 0.9);
                }
                click = 0.3;
            }
            18 => {
                for (i, chord) in [[0.0, 4.0, 7.0], [5.0, 9.0, 12.0], [7.0, 12.0, 16.0]]
                    .into_iter()
                    .enumerate()
                {
                    for s in chord {
                        play(n, 0.17 * i as f32, s, 0.19, 0.4 + 0.35 * i as f32, 0.9);
                    }
                }
                click = 0.6;
            }
            19 => {
                for (i, s) in [12.0, 11.0, 7.0, 6.0, 0.0, -1.0, -5.0, -12.0]
                    .into_iter()
                    .enumerate()
                {
                    let t = i as f32;
                    play(n, 0.075 * t + 0.004 * t * t, s, 0.24, 0.3 + 0.05 * t, 1.0);
                }
                click = 1.0;
            }
            _ => {
                let up = power > 0.5;
                play(n, 0.0, if up { 7.0 } else { 9.0 }, 0.18, 0.3, 0.5);
                play(n, 0.09, if up { 14.0 } else { 2.0 }, 0.18, 0.45, 0.5);
            }
        }
        if click > 0.0 {
            self.click = Blow::new(0.0004, click, sr);
        }
    }
}

const LOUD: f32 = 0.6;

dsp::worklet!(Interface);

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_reel_is_heard_when_it_stops_and_not_before() {
        let sr = 48_000.0;
        for seconds in [1.0f32, 110.0 / 60.0, 2.5] {
            let mut machine = Interface::new(sr);
            let values = [1.0, Kind::Reels as u32 as f32, seconds, 1.0];
            let mut out = Vec::new();
            while (out.len() as f32) < (seconds + 0.3) * sr {
                let [mut l, mut r] = [[0.0f32; 128]; 2];
                machine.process(&[], &mut [&mut l, &mut r], &Params { values: &values });
                out.extend_from_slice(&l);
            }
            // Between the two there is only a click now and then, no bar that rings.
            let ring = |from: f32| {
                let from = (from * sr) as usize;
                let part = &out[from..from + 960];
                part.iter().map(|x| x * x).sum::<f32>().sqrt()
            };
            for stop in STOPS {
                let (before, after) = (ring(seconds * stop - 0.05), ring(seconds * stop + 0.03));
                assert!(
                    after > 2.0 * before,
                    "{seconds} s, {stop}: {before} {after}"
                );
            }
        }
    }
}
