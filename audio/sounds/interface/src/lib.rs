//! What the game itself says: a chime unit, the row of metal bars and little hammers in
//! an old pinball table, and its relay. All of it is made of the same bars, so that you
//! never take it for something in the world.
//!
//! One key, so that nothing it says fights with the rest: D major without its seventh.
//! Up is good, down is bad; the relay's click is a button.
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
const NOTES: usize = 10;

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
        ParamDesc::new("kind", 0.0, 13.0, 0.0),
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
