//! The Ferris wheel that breaks loose: twenty tons of steel, 22 m high.
//!
//! **What rings** is the same all the time: a big lattice of girders, deep, uneven and long,
//! and its hub, a thick lump of steel with a clear note. The pier under it is hollow wood.
//! **What makes the energy** changes:
//! * **ping:** a bullet on the hub. The less the hub still holds, the higher and rougher
//!   it answers, and towards the end the girders creak with every hit.
//! * **groan:** steel that gives way sticks and slips, and one bolt after the other shears,
//!   faster and faster. The last one is when it falls.
//! * **land, crash:** all of it at once, on wood, or against the ramp. Then the parts that
//!   came off rain down.
//! * **rolls:** where a gondola hung the rim is heavy, twelve times in a turn, so that you
//!   hear how fast it comes. Between them the boards rumble and loose steel clatters.
//! * **splash:** the slap, the sheet of water that goes up and comes down again, and air
//!   that bubbles up.
//!
//! Aims at a gain of 1: pings peak between -11 and -5 dB and are 20 dB down in 0.15 to
//! 0.6 s. The groan's loudest 50 ms are at -10. Landing at 15 m/s, the crash and the splash
//! peak over -3; the splash lasts 3 s. Rolling at full speed is at -23 dB rms, nearly all of
//! it under 120 Hz and a little over 1.6 kHz: between them is where the engines are.

use dsp::*;

type Mode = (f32, f32, f32); // Hz, seconds, how loud

const GIRDERS: [Mode; 12] = [
    (64.0, 1.4, 0.34),
    (107.0, 1.5, 0.36),
    (171.0, 1.3, 0.28),
    (259.0, 1.2, 0.27),
    (398.0, 1.2, 0.30),
    (571.0, 1.1, 0.34),
    (842.0, 1.0, 0.36),
    (1190.0, 0.8, 0.36),
    (1730.0, 0.6, 0.32),
    (2480.0, 0.42, 0.26),
    (3420.0, 0.3, 0.2),
    (4700.0, 0.2, 0.13),
];
/// Against its lowest note.
const HUB: [Mode; 5] = [
    (1.0, 0.24, 0.8),
    (1.48, 0.19, 0.5),
    (2.76, 0.13, 0.42),
    (3.91, 0.08, 0.28),
    (5.40, 0.05, 0.2),
];
const DECK: [Mode; 6] = [
    (49.0, 0.42, 0.8),
    (78.0, 0.38, 0.9),
    (121.0, 0.28, 0.7),
    (196.0, 0.18, 0.4),
    (318.0, 0.10, 0.25),
    (520.0, 0.06, 0.15),
];
/// When the bolts shear, as parts of the time it takes.
const BOLTS: [f32; 7] = [0.0, 0.33, 0.57, 0.74, 0.86, 0.94, 1.0];
/// How heavy the rim is where each gondola hung: every turn sounds like the last.
const HEAVY: [f32; 12] = [
    1.0, 0.62, 0.8, 0.7, 0.92, 0.58, 0.85, 0.66, 0.97, 0.6, 0.75, 0.88,
];
/// Metres of ground from one of them to the next: 2π · 11 m / 12.
const APART: f32 = 5.76;
/// Samples until its other side is heard, too: some 4 m.
const FAR_SIDE: usize = 560;
/// As fast as it gets, m/s.
const MOST: f32 = 14.5;

#[repr(usize)]
enum P {
    Ping,
    Left,
    Groan,
    Lasts,
    Land,
    Crash,
    Splash,
    Force,
    Rolls,
    Still,
    Air,
    Gain,
}

/// What still goes on. Without any of it the voice is silent.
#[derive(Clone, Copy, Default)]
struct Busy {
    left: f32, // seconds
    faint: f32,
}

pub struct Wheel {
    sr: f32,
    rng: Rng,
    counts: [f32; 5],
    stills: f32,
    busy: Busy,
    girders: Modes<12>,
    hub: Modes<5>,
    deck: Modes<6>,
    tap: Blow,  // into the hub
    push: Blow, // into the girders
    drop: Blow, // into the deck
    // Steel that sticks and slips.
    groan: Groan,
    // The boom of the pier under a blow.
    boom: Fade,
    boom_at: (f32, f32), // phase, Hz
    smack: Fade,
    smack_band: Svf,
    smack_k: SvfK,
    // What came off rains down.
    debris: Fade,
    // Rolling.
    speed: f32,
    round: f32, // to the next heavy place, 0 .. 1
    nth: usize,
    clatter: Fade,
    rumble: [Svf; 2],
    boards: Svf,
    // Water.
    slap: Fade,
    slap_low: [OnePole; 2],
    sheet: f32, // seconds since it went up
    sheet_loud: f32,
    spray: [Svf; 2],
    bubble: Fade,
    bubble_at: (f32, f32),
    drowned: f32, // 1: only the water is heard
    out: Out,
    side: OnePole,
    far_side: Delay<FAR_SIDE>,
}

#[derive(Clone, Copy, Default)]
struct Groan {
    at: f32, // seconds
    lasts: f32,
    loud: f32,
    bolts: usize,
    phase: f32,
    pull: Blow,
    uneven: OnePole,
    throat: Svf,
}

impl Processor for Wheel {
    const PARAMS: &'static [ParamDesc] = &[
        ParamDesc::new("ping", 0.0, 1.0e6, 0.0),
        ParamDesc::new("left", 0.0, 1.0, 1.0), // what the hub still holds
        ParamDesc::new("groan", 0.0, 1.0e6, 0.0),
        ParamDesc::new("lasts", 0.1, 5.0, 1.33), // seconds of it
        ParamDesc::new("land", 0.0, 1.0e6, 0.0),
        ParamDesc::new("crash", 0.0, 1.0e6, 0.0),
        ParamDesc::new("splash", 0.0, 1.0e6, 0.0),
        ParamDesc::new("force", 0.0, 40.0, 15.0), // m/s of the last three
        ParamDesc::new("rolls", 0.0, 40.0, 0.0),  // m/s over the ground
        ParamDesc::new("still", 0.0, 1.0e6, 0.0), // what rings is over: a pause, another match
        ParamDesc::new("air", 0.0, 1.0, 0.0),
        ParamDesc::new("gain", 0.0, 4.0, 1.0),
    ];

    fn new(sr: f32) -> Self {
        let mut wheel = Wheel {
            sr,
            rng: Rng::new(0xfe11),
            counts: [0.0; 5],
            stills: 0.0,
            busy: Busy::default(),
            girders: Modes::default(),
            hub: Modes::default(),
            deck: Modes::default(),
            tap: Blow::default(),
            push: Blow::default(),
            drop: Blow::default(),
            groan: Groan::default(),
            boom: Fade::default(),
            boom_at: (0.0, 60.0),
            smack: Fade::default(),
            smack_band: Svf::default(),
            smack_k: SvfK::new(900.0, 0.6, sr),
            debris: Fade::default(),
            speed: 0.0,
            round: 0.0,
            nth: 0,
            clatter: Fade::default(),
            rumble: Default::default(),
            boards: Svf::default(),
            slap: Fade::default(),
            slap_low: Default::default(),
            sheet: 0.0,
            sheet_loud: 0.0,
            spray: Default::default(),
            bubble: Fade::default(),
            bubble_at: (0.0, 200.0),
            drowned: 0.0,
            out: Out::default(),
            side: OnePole::default(),
            far_side: Delay::default(),
        };
        wheel.tune();
        wheel
    }

    fn process(&mut self, _input: &[&[f32]], output: &mut [&mut [f32]], params: &Params) {
        let p = |i: P| params.get(i as usize);
        let sr = self.sr;
        let frames = output.first().map_or(0, |c| c.len());
        self.listen(params);
        let ends = p(P::Still) != self.stills;
        self.stills = p(P::Still);
        let rolls = p(P::Rolls);
        if rolls > 0.0 {
            self.busy.left = self.busy.left.max(0.5);
        }
        if self.busy.left <= 0.0 {
            silence(output);
            return;
        }
        self.busy.left -= frames as f32 / sr;
        let gain = if ends { 0.0 } else { p(P::Gain) };
        self.out.set(p(P::Air), gain * LOUD, frames, sr);
        let [left, right] = output else { return };
        let side_k = OnePole::k(420.0, sr);
        let mut loudest = 0.0f32;
        for (left, right) in left.chunks_mut(SLICE).zip(right.chunks_mut(SLICE)) {
            let slice = left.len();
            let dt = slice as f32 / sr;
            self.speed += toward(0.06, slice, sr) * (rolls - self.speed);
            if rolls == 0.0 && self.speed < 0.02 {
                self.speed = 0.0;
            }
            let fast = (self.speed / MOST).min(1.3);
            self.go_round(dt, fast);
            self.fall_apart(dt, fast);
            let throat = self.give_way(dt);
            // A board every 30 cm.
            let boards_k = SvfK::new((self.speed / 0.30).max(24.0), 2.5, sr);
            let deep_k = SvfK::new(62.0 + 30.0 * fast, 0.8, sr);
            let rumbling = fast * fast.sqrt();
            let water = self.pour(dt);
            for (l, r) in left.iter_mut().zip(right.iter_mut()) {
                let (n1, n2) = (self.rng.bi(), self.rng.bi());
                let pull = self.groan.pull.step();
                let push = self.push.step();
                let drop = self.drop.step();
                let steel = self.girders.push(push + 0.35 * pull)
                    + 0.8 * self.hub.push(self.tap.step() + 0.12 * push);
                let howl = if self.groan.loud > 0.0 {
                    1.7 * self.groan.throat.run(pull, &throat).band
                } else {
                    0.0
                };
                let mut under = self.deck.push(drop);
                if self.boom.level > 0.0 {
                    turn(&mut self.boom_at.0, self.boom_at.1 / sr);
                    under += self.boom.step() * sin1(self.boom_at.0);
                }
                let smack = self.smack_band.run(n1 * self.smack.step(), &self.smack_k);
                let mut wide = 0.0;
                if rumbling > 0.0 {
                    // Twice, so that nothing hisses.
                    let a = self.rumble[0].run(n1, &deep_k).low;
                    let b = self.rumble[1].run(a, &deep_k).low;
                    let boards = self.boards.run(b + 0.02 * n2, &boards_k).band;
                    under += rumbling * (2.6 * b + 3.2 * boards);
                    wide = 0.3 * rumbling * (a - b);
                }
                let dry = 1.0 - self.drowned;
                let mut y = dry * (steel + howl) + under + smack.band + 0.4 * smack.low;
                if self.drowned > 0.0 {
                    let slap = self.slap.step();
                    let a = self.slap_low[0].low(n1 * slap, water.slap);
                    let a = self.slap_low[1].low(a, water.slap);
                    let up = self.spray[0].run(n1, &water.spray).band * water.loud;
                    let down = self.spray[1].run(n2, &water.spray).band * water.loud;
                    turn(&mut self.bubble_at.0, self.bubble_at.1 / sr);
                    self.bubble_at.1 *= 1.0 + 1.9 / sr;
                    y += 9.5 * a
                        + 0.5 * (up + down)
                        + 0.16 * self.bubble.step() * sin1(self.bubble_at.0);
                    wide += 0.6 * (up - down);
                }
                // The lattice is all around where it stands.
                wide += 0.4 * dry * self.side.high(self.far_side.read(FAR_SIDE), side_k);
                self.far_side.write(steel);
                let (a, b) = self.out.run(y + wide, y - wide);
                *l = a;
                *r = b;
                loudest = loudest.max(a.abs()).max(b.abs());
            }
        }
        self.busy.faint = if loudest < FAINT {
            self.busy.faint + frames as f32 / sr
        } else {
            0.0
        };
        if ends || (self.busy.faint > 0.3 && rolls == 0.0) {
            self.still();
        }
    }
}

struct Water {
    slap: f32,
    spray: SvfK,
    loud: f32,
}

impl Wheel {
    fn still(&mut self) {
        *self = Wheel {
            rng: self.rng,
            counts: self.counts,
            stills: self.stills,
            ..Wheel::new(self.sr)
        };
    }

    /// What happens to it now.
    fn listen(&mut self, params: &Params) {
        let p = |i: P| params.get(i as usize);
        let now = [
            p(P::Ping),
            p(P::Groan),
            p(P::Land),
            p(P::Crash),
            p(P::Splash),
        ];
        let news: [bool; 5] = core::array::from_fn(|i| now[i] != self.counts[i] && now[i] != 0.0);
        self.counts = now;
        if !news.contains(&true) {
            return;
        }
        if self.busy.left <= 0.0 {
            self.out.jump();
        }
        self.busy.faint = 0.0;
        let [ping, groan, land, crash, splash] = news;
        let force = p(P::Force);
        if ping {
            self.ping(1.0 - p(P::Left));
        }
        if groan {
            self.start_groan(p(P::Lasts), 1.0);
            self.busy.left = self.busy.left.max(p(P::Lasts) + 3.0);
        }
        if land {
            let s = ramp(force, 1.0, 15.0).powf(0.9);
            self.slam(s, 1.0, 1.0);
        }
        if crash {
            let s = ramp(force, 1.0, 14.0).powf(0.9);
            self.slam(s, 0.55, 1.5);
            // The whole rim is bent, and springs back.
            self.start_groan(0.5, 0.7);
        }
        if splash {
            self.splash(ramp(force, 1.0, 12.0));
        }
    }

    fn tune(&mut self) {
        for (i, (hz, t, g)) in GIRDERS.into_iter().enumerate() {
            self.girders.set(i, hz, t, g, self.sr);
        }
        for (i, (hz, t, g)) in DECK.into_iter().enumerate() {
            self.deck.set(i, hz, t, g, self.sr);
        }
    }

    /// A blow on something solid: the hub, or a piece that comes off.
    fn clang(&mut self, hz: f32, long: f32, force: f32) {
        for (i, (part, t, g)) in HUB.into_iter().enumerate() {
            let hz = hz * part * self.rng.vary(1.0, 0.012);
            let g = g * self.rng.range(0.6, 1.1);
            self.hub.set(i, hz, t * long, g, self.sr);
        }
        self.tap = Blow::new(0.00022, force, self.sr);
    }

    /// `hurt`: 0 it holds, 1 nearly gone.
    fn ping(&mut self, hurt: f32) {
        let hurt = hurt.clamp(0.0, 1.0);
        let hz = glide(560.0, 1500.0, hurt.powf(1.15)) * self.rng.vary(1.0, 0.012);
        self.clang(hz, 1.0 + 0.7 * hurt, lerp(0.30, 0.62, hurt));
        self.push = Blow::new(0.0005, 0.04 + 0.12 * hurt, self.sr);
        self.smack = Fade::new(0.28 + 0.2 * hurt, 0.012, self.sr);
        self.smack_k = SvfK::new(4300.0, 0.7, self.sr);
        if hurt > 0.45 {
            self.start_groan(0.14 + 0.16 * hurt, 0.5 * ramp(hurt, 0.35, 1.0));
            self.groan.bolts = BOLTS.len();
        }
        self.busy.left = self.busy.left.max(2.5);
    }

    fn start_groan(&mut self, lasts: f32, loud: f32) {
        self.groan = Groan {
            lasts,
            loud,
            phase: 1.0,
            ..self.groan
        };
        self.groan.at = 0.0;
        self.groan.bolts = 0;
    }

    /// `s`: how hard, 0 .. 1.
    fn slam(&mut self, s: f32, wood: f32, steel: f32) {
        let sr = self.sr;
        self.push = Blow::new(glide(0.004, 0.0006, s), steel * (0.10 + 0.6 * s), sr);
        let hz = self.rng.range(300.0, 380.0);
        self.clang(hz, 2.6, steel * (0.1 + 0.5 * s * s));
        self.drop = Blow::new(glide(0.012, 0.005, s), wood * (0.2 + 0.65 * s), sr);
        self.boom = Fade::new(wood * 0.55 * s, 0.5 + 0.5 * s, sr);
        self.boom_at = (0.0, 88.0);
        self.smack = Fade::new(0.12 + 0.6 * s, 0.05 + 0.13 * s, sr);
        self.smack_k = SvfK::new(glide(450.0, 1300.0, s) * steel.sqrt(), 0.55, sr);
        self.debris = Fade::new(s * s, 1.9, sr);
        self.busy.left = self.busy.left.max(3.5);
    }

    fn splash(&mut self, s: f32) {
        let sr = self.sr;
        self.drowned = self.drowned.max(1.0e-3);
        self.slap = Fade::new(0.4 + 0.8 * s, 0.35 + 0.3 * s, sr);
        self.boom = Fade::new(0.7 * s, 0.7, sr);
        self.boom_at = (0.0, 72.0);
        self.sheet = 0.0;
        self.sheet_loud = 0.35 + 0.65 * s;
        self.busy.left = self.busy.left.max(5.0);
    }

    /// The heavy places of the rim come down one after the other.
    fn go_round(&mut self, dt: f32, fast: f32) {
        self.boom_at.1 += toward(0.12, SLICE, self.sr) * (43.0 - self.boom_at.1);
        self.round += self.speed / APART * dt;
        if self.round < 1.0 {
            return;
        }
        self.round = self.round.fract();
        self.nth = (self.nth + 1) % HEAVY.len();
        let heavy = HEAVY[self.nth] * (0.25 + 0.75 * fast);
        self.drop = Blow::new(glide(0.014, 0.007, fast.min(1.0)), 0.62 * heavy, self.sr);
        if self.boom.level < 0.25 * heavy {
            self.boom = Fade::new(0.25 * heavy, 0.3, self.sr);
            self.boom_at.1 = 62.0;
        }
        self.clatter = Fade::new(heavy, 0.55, self.sr);
    }

    /// Loose steel: after a blow, and while it rolls.
    fn fall_apart(&mut self, dt: f32, fast: f32) {
        let mut falls = self.debris.level;
        for _ in 0..SLICE {
            self.debris.step();
            self.clatter.step();
        }
        if falls < 0.002 {
            falls = 0.0;
        }
        let shaken = fast * (0.25 + self.clatter.level);
        if self.rng.happens(26.0 * falls.sqrt() + 30.0 * shaken, dt) {
            let force = 0.40 * falls.sqrt().max(1.3 * shaken) * self.rng.range(0.25, 1.0);
            let hz = glide(900.0, 2900.0, self.rng.uni());
            let long = self.rng.range(0.5, 1.1);
            self.clang(hz, long, force);
            if self.rng.uni() < 0.3 {
                self.push = Blow::new(0.0004, 0.3 * force, self.sr);
            }
        }
    }

    /// Steel under load: it holds, slips, holds. What it says goes up while it stretches,
    /// and down when it lets go.
    fn give_way(&mut self, dt: f32) -> SvfK {
        let sr = self.sr;
        let g = &mut self.groan;
        if g.loud <= 0.0 {
            return SvfK::default();
        }
        g.at += dt;
        let t = g.at / g.lasts;
        if g.bolts < BOLTS.len() && t >= BOLTS[g.bolts] {
            g.bolts += 1;
            let last = g.bolts == BOLTS.len();
            let force = g.loud * (0.3 + 0.35 * t.min(1.0)) * if last { 1.5 } else { 1.0 };
            self.push = Blow::new(0.0005, 0.7 * force, sr);
            self.smack = Fade::new(0.4 * force, 0.03, sr);
            self.smack_k = SvfK::new(3100.0, 0.6, sr);
            let hz = self.rng.range(420.0, 640.0) * (1.0 + 0.35 * t);
            self.clang(hz, 1.6, 0.8 * force);
        }
        let g = &mut self.groan;
        if t >= 1.0 {
            g.loud = 0.0;
            return SvfK::default();
        }
        let wander = 6.0
            * g.uneven
                .low(self.rng.bi(), OnePole::k(2.2, sr / SLICE as f32));
        // Three pulls, each longer and stronger than the last.
        let pull = (t * (1.0 + t) * 1.5).fract();
        let bend = smooth(pull, 0.0, 0.7) - 0.7 * smooth(pull, 0.75, 1.0);
        let hz = (52.0 + 46.0 * t + 38.0 * bend) * (1.0 + 0.25 * wander).clamp(0.6, 1.5);
        g.phase += hz * dt;
        if g.phase >= 1.0 {
            g.phase = g.phase.fract();
            let swell = smooth(pull, 0.0, 0.25) * (1.0 - 0.8 * smooth(pull, 0.85, 1.0));
            let force = g.loud * (0.35 + 0.65 * t) * swell * self.rng.range(0.55, 1.0);
            g.pull = Blow::new(0.0005, 0.5 * force, sr);
        }
        SvfK::new(330.0 + 380.0 * t + 760.0 * bend, 3.5, sr)
    }

    fn pour(&mut self, dt: f32) -> Water {
        if self.drowned <= 0.0 {
            return Water {
                slap: 0.0,
                spray: SvfK::default(),
                loud: 0.0,
            };
        }
        let sr = self.sr;
        self.drowned += toward(0.09, SLICE, sr) * (1.0 - self.drowned);
        self.sheet += dt;
        let t = self.sheet;
        // Up, and then the rain of it: that is over when all has fallen.
        let up = smooth(t, 0.0, 0.16) * (1.0 - 0.55 * smooth(t, 0.2, 0.9));
        let rain = 1.0 - smooth(t, 0.7, 3.6);
        let air = smooth(t, 0.4, 0.9) * (1.0 - smooth(t, 1.8, 4.2));
        if self.rng.happens(17.0 * air, dt) {
            self.bubble = Fade::new(self.rng.range(0.3, 1.0) * air, 0.16, sr);
            self.bubble_at.0 = 0.0;
            self.bubble_at.1 = glide(95.0, 420.0, self.rng.uni());
        }
        Water {
            slap: OnePole::k(420.0, sr),
            spray: SvfK::new(
                glide(700.0, 2300.0, smooth(t, 0.0, 0.3)) * (1.0 - 0.35 * smooth(t, 0.9, 3.0)),
                0.5,
                sr,
            ),
            loud: 0.55 * self.sheet_loud * up * rain * rain,
        }
    }
}

const LOUD: f32 = 0.8;
/// -90 dB.
const FAINT: f32 = 3.0e-5;

dsp::worklet!(Wheel);

#[cfg(test)]
mod tests {
    use super::*;
    use dsp::measure::{param, report, run, Stereo};

    fn at(name: &str) -> usize {
        param::<Wheel>(name)
    }
    fn once(what: &str, number: &str, value: f32) -> Stereo {
        run::<Wheel>(4.0, |t, v| {
            v[at(number)] = value;
            v[at(what)] = if t > 0.02 { 1.0 } else { 0.0 };
        })
    }

    #[test]
    fn the_less_it_holds_the_higher_and_louder_it_pings() {
        let [new, half, last] = [1.0, 0.5, 0.05].map(|left| report(&once("ping", "left", left)));
        // Where it is brightest: over the girders, which creak in the last one.
        assert!(
            half.centre > 1.2 * new.centre,
            "{} {}",
            half.centre,
            new.centre
        );
        assert!(last.loud > half.loud + 1.0 && half.loud > new.loud + 1.0);
        assert!(last.fall20 > new.fall20 + 0.1);
    }

    #[test]
    fn it_gives_way_when_it_falls_and_not_before() {
        for lasts in [0.8, 1.33] {
            let r = report(&once("groan", "lasts", lasts));
            let end = lasts * 1000.0;
            assert!((end - 60.0..end + 90.0).contains(&r.attack), "{}", r.attack);
        }
    }

    #[test]
    fn a_harder_landing_is_brighter_and_everything_ends_at_nothing() {
        let [soft, hard] = [4.5, 15.0].map(|force| once("land", "force", force));
        let (a, b) = (report(&soft), report(&hard));
        assert!(b.peak > a.peak + 8.0 && b.centre > 1.4 * a.centre);
        for (what, number, value) in [
            ("ping", "left", 0.1),
            ("groan", "lasts", 0.5),
            ("crash", "force", 14.5),
            ("splash", "force", 14.0),
        ] {
            let long = run::<Wheel>(9.0, |t, v| {
                v[at(number)] = value;
                v[at(what)] = if t > 0.02 { 1.0 } else { 0.0 };
            });
            assert!(report(&long).peak > -12.0, "{what}");
            assert_eq!(long[long.len() - 1], [0.0; 2], "{what}");
        }
    }

    #[test]
    fn it_rolls_faster_and_leaves_room_for_the_engines() {
        let rolls = |speed: f32| run::<Wheel>(8.0, |_, v| v[at("rolls")] = speed);
        let [slow, fast] = [5.0, 14.5].map(|speed| report(&rolls(speed)));
        assert!(fast.rms > slow.rms + 8.0, "{} {}", fast.rms, slow.rms);
        assert!(fast.bands[1] < fast.bands[0] - 8.0, "{:?}", fast.bands);
        assert!(fast.bands[2] < fast.bands[0] - 6.0, "{:?}", fast.bands);
    }

    #[test]
    fn a_pause_while_it_rolls_costs_it_nothing() {
        // It lands and rolls, is stopped at 1 s or not, and then crashes every second: no
        // two crashes are the same.
        let crashes = |pause: bool| {
            let sound = run::<Wheel>(12.0, |t, v| {
                v[at("land")] = 1.0;
                v[at("rolls")] = 9.0;
                v[at("still")] = f32::from(pause && t >= 1.0);
                v[at("crash")] = (t - 3.0).max(0.0).floor();
            });
            report(&sound[(4.0 * dsp::measure::SR) as usize..]).bands
        };
        let [on, paused] = [false, true].map(crashes);
        for (a, b) in on.iter().zip(paused) {
            assert!((a - b).abs() < 1.5, "{on:?} {paused:?}");
        }
    }

    /// A pause: at once, and nothing of it is left afterwards.
    #[test]
    fn it_can_be_told_to_be_still() {
        let sound = run::<Wheel>(1.0, |t, v| {
            v[at("land")] = 1.0;
            v[at("still")] = if t > 0.3 { 1.0 } else { 0.0 };
        });
        let end = (0.31 * dsp::measure::SR) as usize;
        assert!(report(&sound[..end]).peak > -6.0);
        assert!(sound[end..].iter().all(|x| *x == [0.0; 2]));
    }
}
