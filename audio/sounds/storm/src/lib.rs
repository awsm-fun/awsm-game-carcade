//! Gladeport's storm. One voice is the wind, the other the lightning.
//!
//! **What makes the energy:** air on its way somewhere, and a sky that wants to get rid of its
//! charge.
//! * **wind:** first it is far away: a dull roar behind the trees that comes closer, and a line
//!   that begins to slap against its pole, faster and faster. Then a gust arrives and it blows: the roar opens, and everything thin, the cables and the poles of the
//!   windsocks, begins to howl. Only then does it carry a car, so the howl is the sign to jump.
//!   Whoever is in the air has it all around him.
//! * **charge:** dry snaps, faster and faster, and the fizz between them. On your own car the air
//!   begins to sing as well: a thin note that climbs, and stays up there when it is too late.
//! * **strike:** the crack is the air next to you that is torn apart; the thunder is the same crack
//!   from further and further up, so it comes later, lower and in rolls. From far away there is
//!   only that. The tower is a steel mast, and rings.
//!
//! Aims at a gain of 1: announced -34 .. -25 dB rms, most of it under 400 Hz; blowing -17, with the
//! howl at 600 .. 1500 Hz 10 dB over what is beside it. The snaps -30 dB rms at first and 8 dB more
//! at the end, most of them over 1600 Hz; the singing over 800 Hz, and 5 dB louder than the snaps.
//! The strike peaks just under 0 within 5 ms and is 40 dB down after four seconds.

use dsp::*;

type Mode = (f32, f32, f32); // Hz, seconds, how loud

/// A steel mast of twenty metres.
const MAST: [Mode; 5] = [
    (97.0, 1.5, 0.8),
    (268.0, 1.3, 0.8),
    (525.0, 1.0, 0.6),
    (868.0, 0.7, 0.4),
    (1590.0, 0.4, 0.25),
];
/// A thin pole, hollow, with a wire on it.
const POLE: [Mode; 4] = [
    (1240.0, 0.11, 0.9),
    (2130.0, 0.08, 0.8),
    (3390.0, 0.05, 0.6),
    (5020.0, 0.03, 0.3),
];
/// What howls: cables and poles.
const THIN: [f32; 3] = [612.0, 905.0, 1330.0];

#[repr(usize)]
enum P {
    Wind,
    Howls,
    Carries,
    Charge,
    Mine,
    Hop,
    Strike,
    Mast,
    After,
    Still,
    Air,
    Gain,
}

pub struct Storm {
    sr: f32,
    rng: Rng,
    counts: [f32; 2],
    stills: f32,
    left: f32, // seconds of what still sounds
    // The wind.
    wind: f32,
    howl: f32,
    carry: f32,
    breath: [f32; 3],
    first: (f32, f32), // the first gust, and how much of it is here
    roar: [[Svf; 2]; 2],
    thin: [Svf; 3],
    drift: [f32; 3],
    hiss: [OnePole; 2],
    slaps: f32, // until the next, of one
    slap: Blow,
    pole: Modes<4>,
    // The lightning before it strikes.
    charge: f32,
    near: f32, // how close it was when it last crackled
    sings: f32,
    note: [f32; 2],
    buzz: f32,
    buzz_band: Svf,
    next: f32, // until the next snap, of one
    snap: Fade,
    snap_band: Svf,
    snap_hz: f32,
    fizz: Fade,
    // And then.
    wait: f32, // sound needs a third of a second for a hundred metres
    due: bool,
    mast: f32,
    crack: Fade,
    tear: Fade,
    tear_band: Svf,
    boom: Fade,
    boom_at: (f32, f32), // phase, Hz
    since: f32,
    rolls: (f32, Fade, f32), // until the next; and how much of it is here
    deep: [[OnePole; 2]; 2],
    rings: Modes<5>,
    push: Blow,
    out: Out,
}

/// Seconds from the crack to the end of the thunder.
const THUNDER: f32 = 6.0;

impl Processor for Storm {
    const PARAMS: &'static [ParamDesc] = &[
        ParamDesc::new("wind", 0.0, 1.0, 0.0), // 0 calm, up to a half announced, 1 it blows
        ParamDesc::new("howls", 0.0, 1.0, 0.0), // 1: it blows, and carries whoever jumps
        ParamDesc::new("carries", 0.0, 1.0, 0.0), // 1: you are in the air
        ParamDesc::new("charge", 0.0, 1.0, 0.0), // 0: none; up to 1: it strikes now
        ParamDesc::new("mine", 0.0, 1.0, 0.0), // 1: it is on you
        ParamDesc::new("hop", 0.0, 1.0e6, 0.0), // it went over to somebody else
        ParamDesc::new("strike", 0.0, 1.0e6, 0.0),
        ParamDesc::new("mast", 0.0, 1.0, 0.0), // 1: into the tower
        ParamDesc::new("after", 0.0, 1.0, 0.0), // seconds until one hears it
        ParamDesc::new("still", 0.0, 1.0e6, 0.0), // what sounds is over: a pause, another match
        ParamDesc::new("air", 0.0, 1.0, 0.0),
        ParamDesc::new("gain", 0.0, 4.0, 1.0),
    ];

    fn new(sr: f32) -> Self {
        Storm {
            sr,
            rng: Rng::new(0x5702),
            counts: [0.0; 2],
            stills: 0.0,
            left: 0.0,
            wind: 0.0,
            howl: 0.0,
            carry: 0.0,
            breath: [0.1, 0.4, 0.75],
            first: (0.0, 0.0),
            roar: Default::default(),
            thin: Default::default(),
            drift: [0.3, 0.6, 0.9],
            hiss: Default::default(),
            slaps: 0.3,
            slap: Blow::default(),
            pole: Modes::default(),
            charge: 0.0,
            near: 0.0,
            sings: 0.0,
            note: [0.0; 2],
            buzz: 0.0,
            buzz_band: Svf::default(),
            next: 0.0,
            snap: Fade::default(),
            snap_band: Svf::default(),
            snap_hz: 3000.0,
            fizz: Fade::default(),
            wait: 0.0,
            due: false,
            mast: 0.0,
            crack: Fade::default(),
            tear: Fade::default(),
            tear_band: Svf::default(),
            boom: Fade::default(),
            boom_at: (0.0, 60.0),
            since: THUNDER,
            rolls: (0.0, Fade::default(), 0.0),
            deep: Default::default(),
            rings: Modes::default(),
            push: Blow::default(),
            out: Out::default(),
        }
    }

    fn process(&mut self, _input: &[&[f32]], output: &mut [&mut [f32]], params: &Params) {
        let p = |i: P| params.get(i as usize);
        let sr = self.sr;
        let frames = output.first().map_or(0, |c| c.len());
        let begins = self.left <= 0.0;
        let ends = !begins && p(P::Still) != self.stills;
        self.stills = p(P::Still);
        if p(P::Wind) > 0.0 || p(P::Charge) > 0.0 {
            // As long as the wind takes to lie down.
            self.left = self.left.max(6.0);
        }
        // What strikes in the same moment as it ends is not over: the next block hears it.
        if !ends {
            self.listen(params);
        }
        if self.left <= 0.0 {
            silence(output);
            return;
        }
        if begins {
            self.out.jump();
        }
        self.left -= frames as f32 / sr;
        let gain = if ends { 0.0 } else { p(P::Gain) };
        self.out.set(p(P::Air), gain * LOUD, frames, sr);
        let [left, right] = output else { return };
        for (left, right) in left.chunks_mut(SLICE).zip(right.chunks_mut(SLICE)) {
            left.fill(0.0);
            right.fill(0.0);
            self.blow(left, right, [p(P::Wind), p(P::Howls), p(P::Carries)]);
            self.crackle(left, right, p(P::Charge), p(P::Mine));
            self.thunder(left, right);
            for (l, r) in left.iter_mut().zip(right.iter_mut()) {
                (*l, *r) = self.out.run(*l, *r);
            }
        }
        if ends {
            *self = Storm {
                rng: self.rng,
                counts: self.counts,
                stills: self.stills,
                ..Storm::new(sr)
            };
        }
    }
}

impl Storm {
    /// What happens to it now.
    fn listen(&mut self, params: &Params) {
        let p = |i: P| params.get(i as usize);
        let now = [P::Hop, P::Strike].map(p);
        let [hop, strike] = core::array::from_fn(|i| now[i] != self.counts[i] && now[i] != 0.0);
        self.counts = now;
        if hop {
            self.snap(1.6);
        }
        if strike {
            self.due = true;
            self.wait = p(P::After);
            self.mast = p(P::Mast);
            self.left = self.left.max(self.wait + THUNDER + 0.5);
        }
    }

    /// The air, from a dull roar to a howl.
    fn blow(&mut self, left: &mut [f32], right: &mut [f32], [wind, howls, carries]: [f32; 3]) {
        let (n, sr) = (left.len(), self.sr);
        let dt = n as f32 / sr;
        if howls > 0.5 && self.howl < 0.02 && self.wind > 0.05 {
            self.first.0 = 1.0; // the first gust is the strongest
        }
        self.first.0 = settle(self.first.0 * (1.0 - toward(0.7, n, sr)));
        self.first.1 = settle(self.first.1 + toward(0.16, n, sr) * (self.first.0 - self.first.1));
        let glides = |now: f32, to: f32, up: f32, down: f32| {
            let slow = if to > now { up } else { down };
            settle(now + toward(slow, n, sr) * (to - now))
        };
        self.wind = glides(self.wind, wind, 0.35, 0.8);
        self.howl = glides(self.howl, howls, 0.22, 0.45);
        self.carry = glides(self.carry, carries, 0.12, 0.3);
        if self.wind < 1.0e-4 && self.howl < 1.0e-4 {
            (self.wind, self.howl) = (0.0, 0.0);
            return;
        }
        let mut gust = 0.0;
        for (b, every) in self.breath.iter_mut().zip([1.7, 2.9, 4.7]) {
            turn(b, dt / every);
            gust += (0.5 + 0.5 * sin1(*b)) / 3.0;
        }
        let w = self.wind;
        let blows = 0.7 + 0.6 * gust;
        let roar_k = [
            SvfK::new(130.0 + 210.0 * w + 60.0 * gust, 0.6, sr),
            SvfK::new(230.0 + 330.0 * w * blows, 0.8, sr),
        ];
        let roars = w.powf(0.9) * blows * (1.0 + 0.5 * self.carry + 1.1 * self.first.1);
        let howl = self.howl * (0.55 + 0.9 * gust * gust + 0.5 * self.carry);
        let mut thin_k = [SvfK::default(); 3];
        for (i, (k, hz)) in thin_k.iter_mut().zip(THIN).enumerate() {
            // Each finds its own way up and down with the gusts.
            turn(&mut self.drift[i], dt / (1.3 + 0.8 * i as f32));
            let bend = 0.86 + 0.28 * gust + 0.05 * sin1(self.drift[i]) + 0.10 * self.carry;
            *k = SvfK::new(hz * bend, 40.0, sr);
        }
        let hiss_k = OnePole::k(3200.0, sr);
        let open = smooth(w, 0.1, 1.0);
        if wind > 0.0 && howls <= 0.0 {
            // The wind says how near it is: from two a second to nine.
            let near = smooth(wind, 0.1, 0.5);
            self.slaps -= dt * glide(2.0, 9.0, near);
            if self.slaps <= 0.0 {
                self.slaps = self.rng.range(0.55, 1.45);
                for (i, (hz, t, g)) in POLE.into_iter().enumerate() {
                    self.pole.set(i, self.rng.vary(hz, 0.015), t, g, sr);
                }
                let loud = lerp(0.35, 0.8, near) * self.rng.range(0.6, 1.0);
                self.slap = Blow::new(0.0005, loud, sr);
            }
        }
        for (l, r) in left.iter_mut().zip(right.iter_mut()) {
            let noise = [self.rng.bi(), self.rng.bi()];
            let mut ears = [0.0; 2];
            for (e, y) in ears.iter_mut().enumerate() {
                let [low, high] = &mut self.roar[e];
                *y = roars
                    * (0.80 * low.run(noise[e], &roar_k[0]).band
                        + 0.32 * open * high.run(noise[e], &roar_k[1]).band
                        + 0.012 * open * self.hiss[e].high(noise[e], hiss_k));
            }
            if howl > 0.0 {
                let x = noise[0];
                let [a, b, c] = &mut self.thin;
                let a = a.run(x, &thin_k[0]).band;
                let b = b.run(x, &thin_k[1]).band;
                let c = c.run(x, &thin_k[2]).band;
                ears[0] += howl * (0.33 * a + 0.24 * b + 0.10 * c);
                ears[1] += howl * (0.22 * a + 0.33 * b + 0.14 * c);
            }
            let slaps = self.pole.push(self.slap.step());
            *l += ears[0] + 0.7 * slaps;
            *r += ears[1] + slaps;
        }
    }

    fn snap(&mut self, loud: f32) {
        self.snap = Fade::new(
            loud * self.rng.range(0.5, 1.0),
            self.rng.range(0.006, 0.02),
            self.sr,
        );
        self.snap_hz = self.rng.range(2300.0, 5200.0);
        self.fizz = Fade::new(0.10 * loud, 0.12, self.sr);
    }

    /// The seconds before it strikes.
    fn crackle(&mut self, left: &mut [f32], right: &mut [f32], charge: f32, mine: f32) {
        let (n, sr) = (left.len(), self.sr);
        let dt = n as f32 / sr;
        let on = if charge > 0.0 { 1.0 } else { 0.0 };
        self.charge = settle(self.charge + toward(0.05, n, sr) * (on - self.charge));
        self.sings = settle(self.sings + toward(0.07, n, sr) * (on * mine - self.sings));
        if charge > 0.0 {
            self.near = charge;
            // From three a second to a tearing one can't count any more.
            self.next -= dt * glide(3.0, 26.0, charge);
            if self.next <= 0.0 {
                self.next = self.rng.range(0.6, 1.4);
                self.snap(lerp(0.55, 1.0, charge) * lerp(0.8, 1.1, mine));
            }
        }
        if self.charge == 0.0
            && self.sings == 0.0
            && self.snap.level == 0.0
            && self.fizz.level == 0.0
        {
            return;
        }
        let snap_k = SvfK::new(self.snap_hz, 0.9, sr);
        // It breaks off where it is.
        let near = self.near;
        let climbs = smooth(near, 0.0, 0.85);
        let buzz_k = SvfK::new(glide(700.0, 2800.0, climbs), 2.0, sr);
        let notes = [1.0, 1.5].map(|part| part * glide(620.0, 1860.0, climbs) / sr);
        let sings = self.sings * lerp(0.035, 0.11, climbs);
        let hums = self.charge * lerp(0.05, 0.13, near);
        for (l, r) in left.iter_mut().zip(right.iter_mut()) {
            let noise = self.rng.bi();
            // Twice in each wave of the mains, and never quite the same.
            turn(&mut self.buzz, 100.0 / sr);
            let edge = 1.0 - 2.0 * self.buzz;
            let mut y = hums
                * self
                    .buzz_band
                    .run(edge * edge * edge + 0.3 * noise, &buzz_k)
                    .band;
            let tears = 1.6 * self.snap.step() + self.fizz.step();
            y += self.snap_band.run(noise * tears, &snap_k).band;
            if sings > 0.0 {
                for (phase, step) in self.note.iter_mut().zip(notes) {
                    turn(phase, step);
                }
                // It trembles with the current.
                let trembles = 0.65 + 0.35 * edge;
                y += sings * trembles * (sin1(self.note[0]) + 0.6 * sin1(self.note[1]));
            }
            *l += y;
            *r += y;
        }
    }

    fn thunder(&mut self, left: &mut [f32], right: &mut [f32]) {
        let (n, sr) = (left.len(), self.sr);
        let dt = n as f32 / sr;
        if self.due {
            self.wait -= dt;
            if self.wait <= 0.0 {
                self.due = false;
                self.since = 0.0;
                self.crack = Fade::new(1.5, 0.03, sr);
                self.tear = Fade::new(1.5, 0.45, sr);
                self.boom = Fade::new(0.95, 0.9, sr);
                self.boom_at = (0.0, 118.0);
                self.rolls = (0.22, Fade::new(1.0, 1.2, sr), 0.0);
                if self.mast > 0.5 {
                    for (i, (hz, t, g)) in MAST.into_iter().enumerate() {
                        self.rings.set(i, self.rng.vary(hz, 0.02), t, g, sr);
                    }
                    self.push = Blow::new(0.0008, 0.9, sr);
                }
            }
        }
        if self.since >= THUNDER {
            return;
        }
        self.since += dt;
        self.rolls.2 = settle(self.rolls.2);
        // It rolls: the next piece of the bolt is further up, so later and duller.
        self.rolls.0 -= dt;
        if self.rolls.0 <= 0.0 && self.since < THUNDER - 2.6 {
            let gone = self.since / THUNDER;
            self.rolls.0 = self.rng.range(0.25, 0.8);
            let loud = self.rolls.1.level + self.rng.range(0.35, 1.0) * (1.0 - gone).powi(3);
            self.rolls.1 = Fade::new(loud.min(1.4), self.rng.range(2.0, 3.6), sr);
        }
        let ends = 1.0 - smooth(self.since, THUNDER - 1.2, THUNDER - 0.1);
        let gone = (self.since / 3.0).min(1.0);
        let deep_k = OnePole::k(glide(420.0, 95.0, gone), sr);
        let tear_k = SvfK::new(glide(3400.0, 500.0, (self.since / 0.5).min(1.0)), 0.6, sr);
        let swells = OnePole::k(2.2, sr);
        // The bolt flickers, two or three times.
        let flickers = if self.rng.uni() < 0.35 { 0.25 } else { 1.0 };
        for (l, r) in left.iter_mut().zip(right.iter_mut()) {
            let noise = [self.rng.bi(), self.rng.bi()];
            let mut y = self.crack.step() * noise[0];
            y += self
                .tear_band
                .run(flickers * self.tear.step() * noise[1], &tear_k)
                .band;
            if self.boom.level > 0.0 {
                turn(&mut self.boom_at.0, self.boom_at.1 / sr);
                self.boom_at.1 += (34.0 - self.boom_at.1) * (7.0 / sr);
                y += self.boom.step() * sin1(self.boom_at.0);
            }
            y += self.rings.push(self.push.step());
            // Each swells: it comes from a long piece of the sky.
            self.rolls.2 += swells * (self.rolls.1.step() - self.rolls.2);
            let rolls = 13.0 * ends * self.rolls.2;
            for (out, (deep, noise)) in [&mut *l, &mut *r]
                .into_iter()
                .zip(self.deep.iter_mut().zip(noise))
            {
                let low = deep[0].low(noise, deep_k);
                *out += y + rolls * deep[1].low(low, deep_k);
            }
        }
    }
}

const LOUD: f32 = 1.0;

dsp::worklet!(Storm);

#[cfg(test)]
mod tests {
    use super::*;
    use dsp::measure::{param, run, SR};

    fn rms(x: &[f32]) -> f32 {
        (x.iter().map(|x| x * x).sum::<f32>() / x.len().max(1) as f32).sqrt()
    }
    /// Of a tone, over 50 ms.
    fn tone(x: &[f32], hz: f32) -> f32 {
        let (mut a, mut b) = (0.0, 0.0);
        for (i, x) in x.iter().enumerate() {
            let turns = hz * i as f32 / SR;
            a += x * sin1(turns.fract());
            b += x * sin1((turns + 0.25).fract());
        }
        2.0 * (a * a + b * b).sqrt() / x.len() as f32
    }
    fn part(x: &[f32], from: f32, to: f32) -> &[f32] {
        &x[(from * SR) as usize..(to * SR) as usize]
    }
    fn left(seconds: f32, set: impl FnMut(f32, &mut [f32])) -> Vec<f32> {
        run::<Storm>(seconds, set).iter().map(|x| x[0]).collect()
    }
    fn at(name: &str) -> usize {
        param::<Storm>(name)
    }

    /// How much there is around `hz`.
    fn around(x: &[f32], hz: f32, narrow: f32) -> f32 {
        let (mut band, k) = (Svf::default(), SvfK::new(hz, narrow, SR));
        rms(&x.iter().map(|x| band.run(*x, &k).band).collect::<Vec<_>>())
    }

    #[test]
    fn the_wind_tells_when_it_carries_and_lies_down() {
        let x = left(16.0, |t, v| {
            v[at("wind")] = if t < 4.0 {
                0.15 + 0.35 * t / 4.0
            } else {
                f32::from(t < 9.0)
            };
            v[at("howls")] = f32::from((4.0..9.0).contains(&t));
        });
        // Something slaps against its pole, faster and faster; and no longer once it blows.
        let slaps = |from, to| around(part(&x, from, to), 1240.0, 30.0);
        assert!(slaps(2.5, 4.0) > 1.5 * slaps(0.0, 1.5));
        // Then it howls, and that is the sign to jump.
        let howls = |from, to| around(part(&x, from, to), 750.0, 3.0);
        assert!(
            howls(5.0, 9.0) > 3.0 * howls(1.0, 3.9),
            "{} {}",
            howls(5.0, 9.0),
            howls(1.0, 3.9)
        );
        assert!(rms(part(&x, 12.0, 13.0)) < 0.1 * rms(part(&x, 1.0, 4.0)));
        // And in the end it costs nothing.
        assert!(part(&x, 15.5, 16.0).iter().all(|x| *x == 0.0));
    }

    #[test]
    fn the_charge_on_me_sings() {
        let sings = [0.0, 1.0].map(|mine| {
            let x = left(3.0, |t, v| {
                v[at("charge")] = (t / 3.0).max(0.01);
                v[at("mine")] = mine;
            });
            // Up there it stays.
            assert!(rms(part(&x, 2.0, 3.0)) > 1.4 * rms(part(&x, 0.0, 1.0)));
            tone(part(&x, 2.75, 2.80), 1860.0)
        });
        assert!(sings[1] > 8.0 * sings[0], "{sings:?}");
    }

    #[test]
    fn a_pause_ends_the_thunder_but_not_what_strikes_after_it() {
        let x = left(5.0, |t, v| {
            v[at("strike")] = if t < 1.0 { 1.0 } else { 2.0 };
            v[at("still")] = f32::from(t >= 0.5);
        });
        assert!(rms(part(&x, 0.0, 0.4)) > 0.1);
        assert_eq!(rms(part(&x, 0.52, 0.98)), 0.0);
        assert!(rms(part(&x, 1.0, 1.4)) > 0.1);
        for before in [0.0, 1.0] {
            // Both in the same moment.
            let x = left(2.0, |t, v| {
                let now = f32::from(t >= 1.0);
                v[at("strike")] = before + now;
                v[at("still")] = now;
            });
            assert!(rms(part(&x, 1.0, 1.4)) > 0.1, "{before}");
        }
    }
}
