//! What is in the air. You should know which one it is, and whether it is coming.
//!
//! * **Rocket:** a small motor that burns too hot: a torn roar with a hiss on top. It comes
//!   and is past; the shift in pitch says which.
//! * **Seeker:** a little propeller that hums around 200 Hz, and a ping that comes faster
//!   the closer it is to who it follows.
//! * **Pinball:** a steel ball, spinning: a hum that wobbles.
//! * **Remote:** a cheap little buzzer. It beeps, on the ground and on a car, faster and
//!   higher the sooner it goes off by itself.
//! * **Skyrocket:** a whistle, high as it climbs, and falling when it does.
//! * **Pip:** an angry little insect. Six of them never agree on a note.
//! * **Hook:** iron that sings in the wind, and rope that slaps behind it.
//! * **Burning road:** low flutter, and wood that cracks.
//!
//! Aims at a gain of 1: rocket -17 dB rms, most of it 250 .. 1600 Hz; seeker -18, its
//! ping 8 dB over the hum in its own band (1.4 kHz); pinball -22; a remote's
//! beep peaks at -14 and has nothing under 1.5 kHz; one of five whistles -28, one of six pips
//! too; burning road -26 at most. The hook is there for half a second, at -20. They start and stop in
//! 30 ms, without a click.

use dsp::*;

#[derive(Clone, Copy, PartialEq, Debug)]
#[repr(u32)]
pub enum Kind {
    Rocket = 0,
    Seeker = 1,
    Pinball = 2,
    Remote = 3,
    Skyrocket = 4,
    Pip = 5,
    /// The harpoon's hook, and the rope behind it.
    Hook = 6,
    /// Burning road. `close`: how much of it. It stays where it is.
    Fire = 7,
}

#[repr(usize)]
enum P {
    Kind,
    Live,
    Close,
    Doppler,
    Air,
    Gain,
}

pub struct Flight {
    sr: f32,
    rng: Rng,
    live: f32,
    doppler: f32,
    age: f32,
    roar: [Svf; 2],
    hiss: Svf,
    torn: OnePole,
    phase: [f32; 4],
    ping: f32, // seconds until the next
    ping_level: Fade,
    ping_phase: f32,
    /// No two whistles are cut the same.
    cut: f32,
    out: Out,
}

impl Processor for Flight {
    const PARAMS: &'static [ParamDesc] = &[
        ParamDesc::new("kind", 0.0, 7.0, 0.0),
        ParamDesc::new("live", 0.0, 1.0, 0.0),
        ParamDesc::new("close", 0.0, 1.0, 0.0), // 1: about to hit you, or to go off
        ParamDesc::new("doppler", 0.5, 2.0, 1.0),
        ParamDesc::new("air", 0.0, 1.0, 0.0),
        ParamDesc::new("gain", 0.0, 4.0, 1.0),
    ];

    fn new(sr: f32) -> Self {
        Flight {
            sr,
            rng: Rng::new(0x77),
            live: 0.0,
            doppler: 1.0,
            age: 0.0,
            roar: Default::default(),
            hiss: Svf::default(),
            torn: OnePole::default(),
            phase: [0.0; 4],
            ping: 0.0,
            ping_level: Fade::default(),
            ping_phase: 0.0,
            cut: 1.0,
            out: Out::default(),
        }
    }

    fn process(&mut self, _input: &[&[f32]], output: &mut [&mut [f32]], params: &Params) {
        let p = |i: P| params.get(i as usize);
        let sr = self.sr;
        let frames = output.first().map_or(0, |c| c.len());
        let on = if p(P::Live) > 0.5 { 1.0 } else { 0.0 };
        if on == 0.0 && self.live < 0.001 {
            self.live = 0.0;
            self.age = 0.0;
            silence(output);
            return;
        }
        if self.live == 0.0 {
            self.out.jump();
            self.doppler = p(P::Doppler);
            self.ping = 0.12;
            self.ping_level = Fade::default();
            self.cut = self.rng.vary(1.0, 0.09);
        }
        self.out.set(p(P::Air), p(P::Gain) * LOUD, frames, sr);
        let kind = p(P::Kind) as u32;
        let close = p(P::Close).clamp(0.0, 1.0);
        let [left, right] = output else { return };
        for (left, right) in left.chunks_mut(SLICE).zip(right.chunks_mut(SLICE)) {
            let n = left.len();
            self.age += n as f32 / sr;
            let from = self.live;
            self.live += toward(0.012, n, sr) * (on - self.live);
            self.doppler += toward(0.03, n, sr) * (p(P::Doppler).clamp(0.5, 2.0) - self.doppler);
            let (to, d) = (self.live, self.doppler);
            let step = (to - from) / n as f32;
            let mut level = from;
            match kind {
                0 => {
                    let low = SvfK::new(430.0 * d, 0.8, sr);
                    let mid = SvfK::new(1050.0 * d, 1.1, sr);
                    let top = SvfK::new(3900.0 * d, 0.7, sr);
                    let torn_k = OnePole::k(95.0 * d, sr);
                    let note = 118.0 * d / sr;
                    for (l, r) in left.iter_mut().zip(right.iter_mut()) {
                        level += step;
                        let noise = self.rng.bi();
                        let gust =
                            0.45 + (self.torn.low(self.rng.bi(), torn_k) * 11.0).abs().min(1.1);
                        turn(&mut self.phase[0], note);
                        // The flame flutters at the pitch of its own nozzle.
                        let flutter = 1.0 + 0.5 * sin1(self.phase[0]);
                        let y = 1.75 * self.roar[0].run(noise * gust * flutter, &low).band
                            + 1.0 * self.roar[1].run(noise * lerp(0.6, gust, 0.5), &mid).band;
                        let hiss = 0.24 * self.hiss.run(self.rng.bi(), &top).band;
                        let (a, b) = self.out.run((y + hiss) * level, (y - 0.4 * hiss) * level);
                        *l = a;
                        *r = b;
                    }
                }
                1 => {
                    let hum = 196.0 * d * (1.0 + 0.012 * (self.age * 31.0).sin() + 0.10 * close);
                    let body = SvfK::new(620.0 * d, 1.3, sr);
                    self.ping -= n as f32 / sr;
                    if self.ping <= 0.0 && on > 0.0 {
                        self.ping = glide(0.42, 0.075, close);
                        self.ping_level = Fade::new(0.26, 0.10, sr);
                        self.ping_phase = 0.0;
                    }
                    let ping_step = glide(1320.0, 1760.0, close) * d / sr;
                    for (l, r) in left.iter_mut().zip(right.iter_mut()) {
                        level += step;
                        turn(&mut self.phase[0], hum / sr);
                        turn(&mut self.phase[1], hum * 1.007 / sr);
                        turn(&mut self.ping_phase, ping_step);
                        // Two blades, each a narrow push of air.
                        let blade = |p: f32| {
                            let x = sin1(p).max(0.0);
                            x * x * x
                        };
                        let push = blade(self.phase[0]) + 0.7 * blade(self.phase[1]) - 0.36;
                        let b = self.roar[0].run(push + 0.10 * self.rng.bi(), &body);
                        let y = 0.20 * push + 0.42 * b.band;
                        let e = self.ping_level.step();
                        let ping = e
                            * (sin1(self.ping_phase)
                                + 0.25 * sin1((3.0 * self.ping_phase).fract()));
                        let (a, b) = self.out.run((y + ping) * level, (y + ping) * level);
                        *l = a;
                        *r = b;
                    }
                }
                3 => {
                    self.ping -= n as f32 / sr;
                    if self.ping <= 0.0 && on > 0.0 {
                        // The last second is nearly one tone.
                        self.ping = glide(0.85, 0.07, close * close);
                        let long = glide(0.16, 0.05, close * close);
                        self.ping_level = Fade::new(0.34, long, sr);
                        self.ping_phase = 0.0;
                    }
                    let tone = glide(2150.0, 2950.0, close * close) * d / sr;
                    for (l, r) in left.iter_mut().zip(right.iter_mut()) {
                        level += step;
                        turn(&mut self.ping_phase, tone);
                        let e = self.ping_level.step();
                        // Driven too hard, as such buzzers are.
                        let y = 0.6 * e * soft(2.6 * sin1(self.ping_phase));
                        let (a, b) = self.out.run(y * level, y * level);
                        *l = a;
                        *r = b;
                    }
                }
                5 => {
                    let hum = 415.0 * self.cut * self.cut * d * (1.0 + 0.10 * close);
                    let hum = hum * (1.0 + 0.045 * (self.age * 23.0 * self.cut).sin());
                    let body = SvfK::new(1500.0 * d, 1.8, sr);
                    for (l, r) in left.iter_mut().zip(right.iter_mut()) {
                        level += step;
                        turn(&mut self.phase[0], hum / sr);
                        turn(&mut self.phase[1], 0.503 * hum / sr);
                        let wing =
                            soft(3.0 * sin1(self.phase[0])) * (0.7 + 0.3 * sin1(self.phase[1]));
                        let b = self.roar[0].run(wing + 0.25 * self.rng.bi(), &body);
                        let y = 0.05 * wing + 0.2 * b.band;
                        let (a, b) = self.out.run(y * level, y * level);
                        *l = a;
                        *r = b;
                    }
                }
                6 => {
                    let sing = SvfK::new(1650.0 * d, 7.0, sr);
                    let slap = SvfK::new(620.0 * d, 1.2, sr);
                    let steps = [29.0 / sr, 940.0 * d / sr];
                    for (l, r) in left.iter_mut().zip(right.iter_mut()) {
                        level += step;
                        turn(&mut self.phase[0], steps[0]);
                        turn(&mut self.phase[1], steps[1]);
                        let noise = self.rng.bi();
                        let beat = sin1(self.phase[0]).max(0.0);
                        let y = 0.65 * self.roar[0].run(noise, &sing).band
                            + 0.7 * beat * beat * self.roar[1].run(noise, &slap).band
                            + 0.03 * sin1(self.phase[1]);
                        let (a, b) = self.out.run(y * level, y * level);
                        *l = a;
                        *r = b;
                    }
                }
                7 => {
                    let low = SvfK::new(150.0, 0.7, sr);
                    let high = SvfK::new(2300.0, 0.9, sr);
                    let torn_k = OnePole::k(11.0, sr);
                    let much = 0.35 + 0.65 * close;
                    if on > 0.0 && self.rng.happens(9.0 + 22.0 * close, n as f32 / sr) {
                        self.ping_level =
                            Fade::new(self.rng.range(0.1, 0.45), self.rng.range(0.006, 0.02), sr);
                    }
                    for (l, r) in left.iter_mut().zip(right.iter_mut()) {
                        level += step;
                        let noise = self.rng.bi();
                        let gust = (self.torn.low(self.rng.bi(), torn_k) * 26.0).abs().min(1.8);
                        let y = 1.7 * gust * self.roar[0].run(noise, &low).band
                            + 0.12 * gust * self.roar[1].run(noise, &high).band
                            + 0.6 * self.ping_level.step() * noise;
                        let (a, b) = self.out.run(much * y * level, much * y * level);
                        *l = a;
                        *r = b;
                    }
                }
                4 => {
                    // `close`: 0 climbs as fast as it can, 1 comes down.
                    let hz = glide(3100.0, 1250.0, close) * self.cut * d;
                    let hz = hz * (1.0 + 0.010 * (self.age * 57.0).sin());
                    let air = SvfK::new(hz, 9.0, sr);
                    let fizz = SvfK::new(4600.0 * d, 0.8, sr);
                    let torn_k = OnePole::k(60.0, sr);
                    for (l, r) in left.iter_mut().zip(right.iter_mut()) {
                        level += step;
                        turn(&mut self.phase[0], hz / sr);
                        let noise = self.rng.bi();
                        let gust = (self.torn.low(self.rng.bi(), torn_k) * 14.0).abs().min(1.6);
                        let y = 0.060 * sin1(self.phase[0])
                            + 0.39 * self.roar[0].run(noise, &air).band
                            + 0.07 * gust * self.hiss.run(noise, &fizz).band;
                        let (a, b) = self.out.run(y * level, y * level);
                        *l = a;
                        *r = b;
                    }
                }
                _ => {
                    let hum = 311.0 * d;
                    let steps = [hum / sr, 2.03 * hum / sr, 4.37 * hum / sr, 8.6 * d / sr];
                    let air = SvfK::new(1900.0 * d, 1.5, sr);
                    for (l, r) in left.iter_mut().zip(right.iter_mut()) {
                        level += step;
                        for (phase, step) in self.phase.iter_mut().zip(steps) {
                            turn(phase, step);
                        }
                        let wobble = 0.65 + 0.35 * sin1(self.phase[3]);
                        let y = wobble * (0.13 * sin1(self.phase[0]) + 0.07 * sin1(self.phase[1]))
                            + (1.3 - wobble) * 0.05 * sin1(self.phase[2])
                            + 0.10 * wobble * self.roar[0].run(self.rng.bi(), &air).band;
                        let (a, b) = self.out.run(y * level, y * level);
                        *l = a;
                        *r = b;
                    }
                }
            }
        }
    }
}

const LOUD: f32 = 0.8;

dsp::worklet!(Flight);
