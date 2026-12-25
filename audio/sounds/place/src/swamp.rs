//! A swamp in the evening, before a storm.
//!
//! * **Rain** never quite stops. In the open it is a thin hiss; on tin every drop is a small
//!   drum, and inside the freighter's hull, where none of it falls, all of them are, far above
//!   you, and the hull hums with it.
//! * **Insects** sing in the reeds, each on its own note and never together.
//! * **Frogs:** a big one that says one word, and two small ones that rattle an answer.
//! * **They know before you do:** when the wind comes they fall silent, and it takes them a while
//!   until they dare again.
//! * **Far away** it rumbles now and then.

use crate::ears;
use dsp::*;

type Mode = (f32, f32, f32); // Hz, seconds, how loud

const TIN: [Mode; 4] = [
    (640.0, 0.05, 0.8),
    (1130.0, 0.04, 0.7),
    (1870.0, 0.03, 0.5),
    (2950.0, 0.02, 0.35),
];
/// A ship's hold, forty metres of it.
const HULL: [f32; 3] = [64.0, 101.0, 187.0];
/// Hz, how often it trills in a second, seconds a song lasts, where it sits (in turns).
const INSECTS: [(f32, f32, f32, f32); 3] = [
    (3350.0, 31.0, 2.9, 0.12),
    (4120.0, 23.0, 4.3, 0.47),
    (4870.0, 41.0, 1.9, 0.80),
];
/// Hz of the throat, croaks in a second, how many, how loud, where it sits.
const FROGS: [(f32, f32, f32, f32, f32); 3] = [
    (235.0, 88.0, 1.0, 1.0, 0.30),
    (1080.0, 34.0, 2.0, 0.34, 0.66),
    (1390.0, 43.0, 3.0, 0.28, 0.93),
];

#[derive(Clone, Copy, Default)]
struct Frog {
    /// Seconds into a word; below 0 until the next one.
    at: f32,
    words: f32,
    pulse: f32,
    throat: Svf,
}

#[derive(Clone)]
pub struct Swamp {
    /// How much the animals dare, 0 .. 1.
    calm: f32,
    breath: [f32; 2],
    under: f32,
    rain: [[OnePole; 2]; 2],
    tin: Modes<4>,
    drop: Blow,
    drop_side: (f32, f32),
    hull: [Svf; 3],
    songs: [(f32, f32, f32); 3], // where in the song, in a trill, in a wave
    frogs: [Frog; 3],
    rumble: (f32, f32), // seconds until it, then into it
    rumble_side: f32,
    far: [OnePole; 2],
}

impl Default for Swamp {
    fn default() -> Self {
        let frog = |at| Frog {
            at,
            ..Frog::default()
        };
        Swamp {
            calm: 1.0,
            breath: [0.3, 0.7],
            under: 0.0,
            rain: Default::default(),
            tin: Modes::default(),
            drop: Blow::default(),
            drop_side: (0.7, 0.7),
            hull: Default::default(),
            songs: [(0.0, 0.0, 0.0), (0.4, 0.0, 0.0), (0.7, 0.0, 0.0)],
            frogs: [frog(-2.0), frog(-3.1), frog(-5.0)],
            rumble: (9.0, RUMBLES),
            rumble_side: 0.4,
            far: Default::default(),
        }
    }
}

const LOUD: f32 = 1.3;
/// Seconds.
const RUMBLES: f32 = 5.0;

/// What the game knows of the weather.
#[derive(Clone, Copy)]
pub struct Weather {
    pub wind: f32,
    pub rain: f32,
    pub under: f32,
}

impl Swamp {
    pub fn run(
        &mut self,
        left: &mut [f32],
        right: &mut [f32],
        turned: f32,
        weather: Weather,
        rng: &mut Rng,
        sr: f32,
    ) {
        let n = left.len();
        let dt = n as f32 / sr;
        let dares = 1.0 - smooth(weather.wind, 0.02, 0.2);
        let slow = if dares < self.calm { 0.45 } else { 4.0 };
        self.calm = settle(self.calm + toward(slow, n, sr) * (dares - self.calm));
        self.under = settle(self.under + toward(0.15, n, sr) * (weather.under - self.under));
        let under = self.under;
        let mut comes = 0.0;
        for (b, every) in self.breath.iter_mut().zip([5.3, 8.9]) {
            turn(b, dt / every);
            comes += 0.25 + 0.25 * sin1(*b);
        }

        // Rain: wide in the open, and far above you in the hull.
        let rain = weather.rain * (0.7 + 0.5 * comes);
        let hiss = 0.10 * rain * (1.0 - 0.75 * under);
        let rain_k = [
            OnePole::k(1500.0, sr),
            OnePole::k(lerp(6500.0, 1200.0, under), sr),
        ];
        if rng.happens(lerp(7.0, 26.0, under) * (0.3 + rain), dt) {
            for (i, (hz, t, g)) in TIN.into_iter().enumerate() {
                let deep = lerp(1.0, 0.42, under);
                let hz = rng.vary(hz * deep, 0.18);
                self.tin.set(i, hz, t * lerp(1.0, 2.2, under), g, sr);
            }
            let loud = rng.uni();
            self.drop = Blow::new(0.0007, lerp(0.12, 0.26, under) * (0.15 + loud * loud), sr);
            self.drop_side = ears(rng.uni(), turned);
        }
        let hull_k = HULL.map(|hz| SvfK::new(hz, 14.0, sr));
        let hums = 0.30 * under * (0.6 + 0.5 * comes);

        // The animals.
        let calm = self.calm * (1.0 - 0.6 * under);
        let mut sings = [0.0; 3];
        let mut insect_at = [(0.0, 0.0); 3];
        for (i, (_, _, long, side)) in INSECTS.into_iter().enumerate() {
            let song = &mut self.songs[i].0;
            turn(song, dt / long);
            let on = smooth(*song, 0.0, 0.12) * (1.0 - smooth(*song, 0.62, 0.80));
            sings[i] = 0.028 * calm * on;
            insect_at[i] = ears(side, turned);
        }
        let mut croaks = [0.0; 3];
        let mut frog_k = [SvfK::default(); 3];
        let mut frog_at = [(0.0, 0.0); 3];
        for (i, (hz, _, words, loud, side)) in FROGS.into_iter().enumerate() {
            let long = if i == 0 { 0.42 } else { 0.17 };
            let f = &mut self.frogs[i];
            let was = f.at;
            f.at += dt;
            if was < 0.0 && f.at >= 0.0 && self.calm < 0.6 {
                f.at = -rng.range(1.0, 3.0); // not now
            }
            if f.at > long {
                f.words += 1.0;
                f.at = if f.words < words {
                    -0.10
                } else {
                    f.words = 0.0;
                    -rng.range(2.4, 8.5)
                };
            }
            let t = (f.at / long).clamp(0.0, 1.0);
            let says = smooth(t, 0.0, 0.25) * (1.0 - smooth(t, 0.55, 1.0));
            croaks[i] = 1.5 * loud * calm * says;
            // The mouth opens in the middle of it.
            frog_k[i] = SvfK::new(hz * (0.85 + 0.45 * says), 5.0, sr);
            frog_at[i] = ears(side, turned);
        }

        self.rumble.0 -= dt;
        if self.rumble.0 <= 0.0 {
            self.rumble = (rng.range(17.0, 42.0), 0.0);
            self.rumble_side = rng.uni();
        }
        self.rumble.1 += dt;
        let t = self.rumble.1;
        let rolls = 0.65 + 0.35 * sin1((1.3 * t).fract());
        let rumbles = 3.4 * rolls * smooth(t, 0.0, 0.7) * (1.0 - smooth(t, 1.2, RUMBLES)).powi(2);
        let far_k = OnePole::k(85.0, sr);
        let rumble_at = ears(self.rumble_side, turned);

        for (l, r) in left.iter_mut().zip(right.iter_mut()) {
            let noise = [rng.bi(), rng.bi()];
            let mut out = [0.0; 2];
            for (e, out) in out.iter_mut().enumerate() {
                let [high, low] = &mut self.rain[e];
                *out = hiss * low.low(high.high(noise[e], rain_k[0]), rain_k[1]);
            }
            let drop = self.tin.push(self.drop.step());
            out[0] += self.drop_side.0 * drop;
            out[1] += self.drop_side.1 * drop;
            if hums > 1.0e-4 {
                let mut y = 0.0;
                for (band, k) in self.hull.iter_mut().zip(&hull_k) {
                    y += hums * band.run(noise[0], k).band;
                }
                out[0] += y;
                out[1] += y;
            }
            for (i, (hz, trills, ..)) in INSECTS.into_iter().enumerate() {
                if sings[i] > 0.0 {
                    let (_, trill, wave) = &mut self.songs[i];
                    turn(trill, trills / sr);
                    turn(wave, hz * (1.0 + 0.006 * comes) / sr);
                    let beats = (0.5 - 0.5 * sin1(*trill)).powi(2);
                    let y = sings[i] * beats * sin1(*wave);
                    out[0] += insect_at[i].0 * y;
                    out[1] += insect_at[i].1 * y;
                }
            }
            for (i, (_, rattles, ..)) in FROGS.into_iter().enumerate() {
                if croaks[i] > 0.0 {
                    let f = &mut self.frogs[i];
                    turn(&mut f.pulse, rattles / sr);
                    let puff = (1.0 - f.pulse).powi(6) - 0.143;
                    let y = croaks[i] * f.throat.run(puff, &frog_k[i]).band;
                    out[0] += frog_at[i].0 * y;
                    out[1] += frog_at[i].1 * y;
                }
            }
            if rumbles > 0.0 {
                let [a, b] = &mut self.far;
                let y = rumbles * b.low(a.low(noise[1], far_k), far_k);
                out[0] += rumble_at.0 * y;
                out[1] += rumble_at.1 * y;
            }
            (*l, *r) = (LOUD * out[0], LOUD * out[1]);
        }
    }
}
