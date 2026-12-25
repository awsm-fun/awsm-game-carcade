//! A container port in the morning, half of it still asleep.
//!
//! * **Generators** run somewhere, all night long: a low hum that is never quite even.
//! * **Wind** over steel: it moans in the gaps between the containers, a little higher when it
//!   blows harder, and then a rope slaps against its mast.
//! * **Far away** somebody sets down a container: a dull bang, and the walls of the dock give it
//!   back twice.
//! * **A ship** blows its horn, seldom, out in the haze.

use crate::ears;
use dsp::*;

type Mode = (f32, f32, f32); // Hz, seconds, how loud

/// Forty feet of corrugated steel, struck far away.
const BOX: [Mode; 5] = [
    (71.0, 0.50, 0.9),
    (118.0, 0.55, 1.0),
    (203.0, 0.42, 0.7),
    (347.0, 0.30, 0.45),
    (590.0, 0.20, 0.25),
];
/// Seconds from the bang to its echoes, and how much of it comes back.
const ECHOES: [(f32, f32); 3] = [(0.0, 1.0), (0.31, 0.42), (0.74, 0.22)];
const SHIP: [f32; 3] = [87.0, 130.6, 174.2];

#[derive(Clone)]
pub struct Dock {
    breath: [f32; 3],
    engine: [f32; 2],
    far: [[OnePole; 2]; 2],
    gaps: [[Svf; 2]; 2],
    /// Until the next container, or how far its echoes are.
    wait: f32,
    since: f32,
    bang: Modes<5>,
    push: Blow,
    bang_side: f32,
    slap: Fade,
    slap_at: (f32, f32), // phase, Hz
    ship: (f32, f32),    // seconds until it blows, then into it
    pipes: [f32; 3],
    pipe: OnePole,
}

impl Default for Dock {
    fn default() -> Self {
        Dock {
            breath: [0.2, 0.55, 0.7],
            engine: [0.0; 2],
            far: Default::default(),
            gaps: Default::default(),
            wait: 4.0,
            since: 9.0,
            bang: Modes::default(),
            push: Blow::default(),
            bang_side: 0.0,
            slap: Fade::default(),
            slap_at: (0.0, 2300.0),
            ship: (22.0, 9.0),
            pipes: [0.0; 3],
            pipe: OnePole::default(),
        }
    }
}

const BLOWS: f32 = 2.4;

impl Dock {
    pub fn run(
        &mut self,
        left: &mut [f32],
        right: &mut [f32],
        turned: f32,
        rng: &mut Rng,
        sr: f32,
    ) {
        let dt = left.len() as f32 / sr;
        let mut gust = 0.0;
        for (b, every) in self.breath.iter_mut().zip([6.1, 10.7, 17.9]) {
            turn(b, dt / every);
            gust += (0.5 + 0.5 * sin1(*b)) / 3.0;
        }
        let far_k = [OnePole::k(210.0, sr), OnePole::k(330.0, sr)];
        let gap_k = [
            SvfK::new(196.0 + 70.0 * gust, 11.0, sr),
            SvfK::new(431.0 + 190.0 * gust, 9.0, sr),
        ];
        let blows = 0.35 + 1.5 * gust * gust;
        let steps = [29.6, 41.3].map(|hz| hz * (1.0 + 0.004 * gust) / sr);

        self.wait -= dt;
        if self.wait <= 0.0 {
            self.wait = rng.range(6.0, 17.0);
            self.since = 0.0;
            self.bang_side = rng.uni();
            for (i, (hz, t, g)) in BOX.into_iter().enumerate() {
                let g = g * rng.range(0.6, 1.1);
                self.bang.set(i, rng.vary(hz, 0.06), t, g, sr);
            }
        }
        for (after, much) in ECHOES {
            if self.since <= after && self.since + dt > after {
                self.push = Blow::new(0.003, 0.30 * much, sr);
            }
        }
        self.since += dt;
        let bang_at = ears(self.bang_side, turned);

        if gust > 0.55 && rng.happens(3.2 * (gust - 0.45), dt) {
            self.slap = Fade::new(rng.range(0.006, 0.02), 0.06, sr);
            self.slap_at = (0.0, rng.vary(2350.0, 0.03));
        }
        let slap_at = ears(0.72, turned);

        self.ship.0 -= dt;
        if self.ship.0 <= 0.0 {
            self.ship = (rng.range(38.0, 80.0), 0.0);
        }
        self.ship.1 += dt;
        let ship =
            0.05 * smooth(self.ship.1, 0.0, 0.35) * (1.0 - smooth(self.ship.1, BLOWS - 0.6, BLOWS));
        let ship_at = ears(0.38, turned);
        let pipe_k = OnePole::k(420.0, sr);

        for (l, r) in left.iter_mut().zip(right.iter_mut()) {
            let mut out = [0.0; 2];
            for (e, out) in out.iter_mut().enumerate() {
                let noise = rng.bi();
                let [deep, wide] = &mut self.far[e];
                let [low, high] = &mut self.gaps[e];
                let far = wide.low(deep.low(noise, far_k[0]), far_k[1]);
                *out = 0.42 * far
                    + blows * 0.20 * low.run(noise, &gap_k[0]).band
                    + blows * 0.13 * high.run(noise, &gap_k[1]).band;
            }
            for (phase, step) in self.engine.iter_mut().zip(steps) {
                turn(phase, step);
                // Each cylinder pushes once: three tones over the note.
                let y = 0.017 * soft(3.0 * (sin1(*phase) + sin1((3.0 * *phase).fract())));
                out[0] += y;
                out[1] += y;
            }
            let y = self.bang.push(self.push.step());
            out[0] += bang_at.0 * y;
            out[1] += bang_at.1 * y;
            if self.slap.level > 0.0 {
                turn(&mut self.slap_at.0, self.slap_at.1 / sr);
                let y = self.slap.step() * sin1(self.slap_at.0);
                out[0] += slap_at.0 * y;
                out[1] += slap_at.1 * y;
            }
            if ship > 0.0 {
                let mut chord = 0.0;
                for (phase, hz) in self.pipes.iter_mut().zip(SHIP) {
                    turn(phase, hz / sr);
                    chord += soft(2.5 * (sin1(*phase) - 0.3));
                }
                let y = ship * self.pipe.low(chord, pipe_k);
                out[0] += ship_at.0 * y;
                out[1] += ship_at.1 * y;
            }
            (*l, *r) = (out[0], out[1]);
        }
    }
}
