//! Everything a car touches: the road under its tyres, the ground it lands on, the wall
//! it scrapes along, and the wind.
//!
//! **Rolling.** Energy: the tread striking the ground. On the pier that is board after
//! board, each a short knock on hollow wood, first under the front wheels and then
//! under the back ones. Slowly you hear the boards one by one; fast they run together
//! into a rumble that rises with the speed. Concrete hisses, with a double thump at
//! each joint. Metal sings. Sand only rustles.
//! **Sliding.** Rubber that sticks and lets go some hundred times a second. A little
//! slip scrubs, more of it squeals, a lot of it tears. Wood holds rubber badly: there it
//! mostly scrubs and groans.
//! **Landing.** A heavy body on soft springs: a thud, then what is loose in the car, and
//! when the springs reach their end, a bang of metal.
//! **Scraping.** Sheet metal dragged over something: many tiny blows, faster and
//! brighter with the speed, for as long as they touch.
//! **Wind.** Air tumbling over an open car: heard from 14 m/s, felt at 40.
//!
//! Aims at a gain of 1, next to a pulling engine at -20 dB rms: rolling at 20 m/s
//! -34 .. -30, most of it 80 .. 700 Hz; a full slide on concrete -24 .. -20, a tone of
//! 500 .. 900 Hz; on wood 3 .. 6 dB less, and lower; a landing from high up peaks at -6,
//! under 200 Hz, gone in 0.5 s, a small one 14 dB less; scraping at 15 m/s -24.

use dsp::*;

#[repr(usize)]
enum P {
    Speed,
    Spinning,
    SlipFront,
    SlipBack,
    Ground,
    Surface,
    Scrape,
    ScrapeOn,
    Land,
    LandSpeed,
    Hop,
    Near,
    Doppler,
    Air,
    Gain,
    Car,
    Tyres,
}

/// What a car weighs on the road. A new car is a new row in [`BODIES`], in the order of
/// `CAR_*` in app/src/sim/cars.h.
struct Body {
    /// Metres from the front wheels to the back ones.
    wheelbase: f32,
    /// The pitch of its tyres when they slide: small, narrow ones sing higher.
    tyres: f32,
    /// The pitch of the body when it lands, and how hard it comes down.
    pitch: f32,
    weight: f32,
    /// What is loose in it, and how much of that is metal on metal.
    loose: f32,
    clank: f32,
}

pub const CARS: usize = 8;
const BODIES: [Body; CARS] = [
    // Marlin
    Body {
        wheelbase: WHEELBASE,
        tyres: 1.0,
        pitch: 1.0,
        weight: 1.0,
        loose: 1.0,
        clank: 1.0,
    },
    // Zest: a biscuit tin.
    Body {
        wheelbase: 2.02,
        tyres: 1.24,
        pitch: 1.42,
        weight: 0.72,
        loose: 1.1,
        clank: 0.7,
    },
    // Repo: a crane, a chain and a hook, and none of it tied down.
    Body {
        wheelbase: 3.27,
        tyres: 0.78,
        pitch: 0.74,
        weight: 1.25,
        loose: 2.4,
        clank: 1.5,
    },
    // Comet: hard springs and little room: what isn't thud is floor on road.
    Body {
        wheelbase: 2.78,
        tyres: 0.93,
        pitch: 1.12,
        weight: 0.9,
        loose: 0.4,
        clank: 1.4,
    },
    // Big Kahuna: soft and tall, with boards on the roof and pans in the cupboards.
    Body {
        wheelbase: 2.76,
        tyres: 0.9,
        pitch: 0.88,
        weight: 1.1,
        loose: 1.8,
        clank: 0.8,
    },
    // Riptide: hardly any body at all: a frame, four fat tyres and long springs.
    Body {
        wheelbase: 2.2,
        tyres: 1.1,
        pitch: 1.18,
        weight: 0.8,
        loose: 0.7,
        clank: 1.1,
    },
    // Stretch: long, heavy and well upholstered. Little of it rattles.
    Body {
        wheelbase: 4.44,
        tyres: 0.84,
        pitch: 0.82,
        weight: 1.3,
        loose: 0.3,
        clank: 0.6,
    },
    // Mulch: a steel tank, and what is in it.
    Body {
        wheelbase: 3.26,
        tyres: 0.7,
        pitch: 0.62,
        weight: 1.4,
        loose: 2.0,
        clank: 1.7,
    },
];

/// ARENA_SURFACE_* in app/src/sim/arena.h.
pub const WOOD: usize = 0;
pub const CONCRETE: usize = 1;
pub const METAL: usize = 2;
pub const SAND: usize = 3;

/// Metres from one board to the next, and from the front wheels to the back ones.
const BOARD: f32 = 0.23;
const WHEELBASE: f32 = 2.85;
/// How rubber behaves on each surface: how much it squeals, how much it scrubs, how
/// high the squeal is.
const RUBBER: [(f32, f32, f32); 4] = [
    (0.30, 1.0, 0.82),
    (1.0, 0.7, 1.0),
    (0.6, 0.6, 1.16),
    (0.0, 1.1, 1.0),
];

/// One tyre that slides.
#[derive(Clone, Copy)]
struct Tyre {
    phase: f32,
    pitch: f32,
    slow: OnePole,
    quick: OnePole,
    shiver: OnePole,
}

pub struct Road {
    sr: f32,
    car: usize,
    rng: Rng,
    // Rolling.
    way: f32,
    gap: f32,
    coming: Delay<1024>,
    boards: [Modes<4>; 3],
    under: usize,
    knock: Blow,
    lift: OnePole,
    joint: f32,
    joint_back: f32,
    thump: Modes<3>,
    roll: [Svf; 2],
    sing: Modes<4>,
    grain: OnePole,
    // Sliding.
    tyres: [Tyre; 4],
    tone: [Svf; 2],
    scrub: [Svf; 2],
    tramp: f32,
    slide: [f32; 2],
    // Landing.
    landed: f32,
    hopped: f32,
    body: Modes<4>,
    clank: Modes<5>,
    blows: [Blow; 2],
    slap: Fade,
    slap_band: Svf,
    rattle: f32,
    spring: f32, // seconds since a hop
    spring_phase: f32,
    // Scraping.
    panel: Modes<8>,
    drag: f32,
    bite: Fade,
    grit: Svf,
    // Wind.
    wind: [[OnePole; 2]; 2],
    gust: [OnePole; 2],
    surface: usize,
    out: Out,
    rest: f32,
}

impl Processor for Road {
    const PARAMS: &'static [ParamDesc] = &[
        ParamDesc::new("speed", 0.0, 80.0, 0.0), // m/s over the ground
        // m/s the driven wheels turn faster than that
        ParamDesc::new("spinning", 0.0, 40.0, 0.0),
        ParamDesc::new("slip_front", 0.0, 40.0, 0.0), // m/s sideways
        ParamDesc::new("slip_back", 0.0, 40.0, 0.0),
        ParamDesc::new("ground", 0.0, 1.0, 1.0),
        ParamDesc::new("surface", 0.0, 3.0, 0.0),
        ParamDesc::new("scrape", 0.0, 60.0, 0.0), // m/s along what it touches
        ParamDesc::new("scrape_on", 0.0, 3.0, 0.0),
        ParamDesc::new("land", 0.0, 1.0e6, 0.0), // counts up with each landing
        ParamDesc::new("land_speed", 0.0, 30.0, 0.0), // m/s downwards
        ParamDesc::new("hop", 0.0, 1.0e6, 0.0),
        ParamDesc::new("near", 0.0, 1.0, 1.0),
        ParamDesc::new("doppler", 0.5, 2.0, 1.0),
        ParamDesc::new("air", 0.0, 1.0, 0.0),
        ParamDesc::new("gain", 0.0, 4.0, 1.0),
        ParamDesc::new("car", 0.0, 7.0, 0.0),
        // Of all that lasts. 0: too far away for tyres and scraping, and only blows are left
        ParamDesc::new("tyres", 0.0, 1.0, 1.0),
    ];

    fn new(sr: f32) -> Self {
        let mut rng = Rng::new(0x77);
        let mut boards = [Modes::default(); 3];
        for (b, bank) in boards.iter_mut().enumerate() {
            let size = [0.86, 1.0, 1.17][b];
            for (i, (hz, t, g)) in [
                (118.0, 0.075, 1.0),
                (207.0, 0.055, 0.8),
                (346.0, 0.04, 0.5),
                (640.0, 0.022, 0.25),
            ]
            .into_iter()
            .enumerate()
            {
                bank.set(i, rng.vary(hz * size, 0.05), t, g, sr);
            }
        }
        let mut thump = Modes::default();
        for (i, (hz, t, g)) in [(62.0, 0.09, 1.0), (128.0, 0.06, 0.7), (290.0, 0.03, 0.3)]
            .into_iter()
            .enumerate()
        {
            thump.set(i, hz, t, g, sr);
        }
        let mut sing = Modes::default();
        for (i, (hz, t, g)) in [
            (392.0, 0.10, 1.0),
            (931.0, 0.08, 0.6),
            (1510.0, 0.06, 0.35),
            (2280.0, 0.04, 0.15),
        ]
        .into_iter()
        .enumerate()
        {
            sing.set(i, hz, t, g, sr);
        }
        let mut panel = Modes::default();
        for (i, (hz, t, g)) in [
            (268.0, 0.016, 0.9),
            (455.0, 0.018, 1.0),
            (731.0, 0.016, 0.9),
            (1180.0, 0.014, 0.8),
            (1725.0, 0.012, 0.6),
            (2490.0, 0.010, 0.42),
            (3380.0, 0.008, 0.28),
            (4720.0, 0.006, 0.16),
        ]
        .into_iter()
        .enumerate()
        {
            panel.set(i, hz, t, g, sr);
        }
        let tyre = |pitch| Tyre {
            phase: 0.0,
            pitch,
            slow: OnePole::default(),
            quick: OnePole::default(),
            shiver: OnePole::default(),
        };
        let mut road = Road {
            sr,
            car: 0,
            rng,
            way: 0.0,
            gap: BOARD,
            coming: Delay::default(),
            boards,
            under: 0,
            knock: Blow::default(),
            lift: OnePole::default(),
            joint: 3.0,
            joint_back: -1.0,
            thump,
            roll: Default::default(),
            sing,
            grain: OnePole::default(),
            tyres: [tyre(708.0), tyre(746.0), tyre(566.0), tyre(601.0)],
            tone: Default::default(),
            scrub: Default::default(),
            tramp: 0.0,
            slide: [0.0; 2],
            landed: 0.0,
            hopped: 0.0,
            body: Modes::default(),
            clank: Modes::default(),
            blows: Default::default(),
            slap: Fade::default(),
            slap_band: Svf::default(),
            rattle: 0.0,
            spring: 9.0,
            spring_phase: 0.0,
            panel,
            drag: 0.0,
            bite: Fade::default(),
            grit: Svf::default(),
            wind: Default::default(),
            gust: Default::default(),
            surface: WOOD,
            out: Out::default(),
            rest: 0.0,
        };
        road.build(0);
        road
    }

    fn process(&mut self, _input: &[&[f32]], output: &mut [&mut [f32]], params: &Params) {
        let p = |i: P| params.get(i as usize);
        let sr = self.sr;
        // A car without a row yet comes down like the first.
        let car = p(P::Car).max(0.0) as usize;
        let car = if car < BODIES.len() { car } else { 0 };
        if car != self.car {
            self.build(car);
        }
        let lands = p(P::Land) != self.landed;
        let hops = p(P::Hop) != self.hopped;
        self.landed = p(P::Land);
        self.hopped = p(P::Hop);
        if p(P::Gain) < 0.001 {
            // Nobody hears it, now or later.
            self.quieten();
            silence(output);
            return;
        }
        if lands {
            self.land(p(P::LandSpeed));
        }
        if hops {
            self.spring = 0.0;
            self.spring_phase = 0.0;
            self.slap = Fade::new(0.5, 0.16, sr);
            self.rattle = self.rattle.max(0.35 * BODIES[self.car].loose);
        }
        let ground = p(P::Ground);
        let speed = p(P::Speed) * smooth(ground, 0.1, 0.6);
        let near = p(P::Near).clamp(0.0, 1.0);
        let tyres = p(P::Tyres).clamp(0.0, 1.0);
        let moves = p(P::Speed) > 0.3 || p(P::Scrape) > 0.3 || p(P::Spinning) > 0.5;
        let active = moves && tyres > 0.0;
        // A second for what still rings, then nothing at all.
        self.rest = if active || self.spring < 0.5 || !self.blows[0].done() {
            1.0
        } else {
            self.rest - 128.0 / sr
        };
        if self.rest <= 0.0 {
            self.out.jump();
            silence(output);
            return;
        }
        if ground > 0.1 {
            self.surface = (p(P::Surface).max(0.0) as usize).min(SAND);
        }
        let frames = output.first().map_or(0, |c| c.len());
        self.out.set(p(P::Air), p(P::Gain) * LOUD, frames, sr);
        let doppler = p(P::Doppler).clamp(0.5, 2.0);
        // At speed the driven wheels always slip a little: that isn't a burnout.
        let burn = p(P::Spinning) * (1.0 - smooth(p(P::Speed), 8.0, 24.0));
        let grip = smooth(ground, 0.1, 0.6);
        let slip = [
            p(P::SlipFront).abs() * grip,
            (p(P::SlipBack).powi(2) + burn * burn).sqrt() * grip,
        ];
        let scrape = p(P::Scrape);
        let scrape_on = (p(P::ScrapeOn).max(0.0) as usize).min(SAND);
        let [left, right] = output else { return };
        for (left, right) in left.chunks_mut(SLICE).zip(right.chunks_mut(SLICE)) {
            self.slice(
                left,
                right,
                speed,
                p(P::Speed),
                slip,
                scrape,
                scrape_on,
                near,
                doppler,
                tyres,
            );
        }
    }
}

impl Road {
    /// What rings when this car lands.
    fn build(&mut self, car: usize) {
        self.car = car;
        let pitch = BODIES[car].pitch;
        for (i, (hz, t, g)) in [
            (52.0, 0.28, 0.8),
            (88.0, 0.24, 0.85),
            (147.0, 0.18, 0.7),
            (238.0, 0.12, 0.5),
        ]
        .into_iter()
        .enumerate()
        {
            self.body.set(i, hz * pitch, t / pitch, g, self.sr);
        }
        for (i, (hz, t, g)) in [
            (347.0, 0.07, 1.0),
            (612.0, 0.06, 0.8),
            (1043.0, 0.045, 0.6),
            (1790.0, 0.035, 0.4),
            (2870.0, 0.025, 0.25),
        ]
        .into_iter()
        .enumerate()
        {
            self.clank.set(i, hz * pitch, t / pitch, g, self.sr);
        }
    }

    /// It forgets what still rings.
    fn quieten(&mut self) {
        // It comes back as loud as it then is, and not as it was.
        self.out.jump();
        self.rest = 0.0;
        self.spring = 9.0;
        self.blows = Default::default();
        self.slap = Fade::default();
        self.rattle = 0.0;
        self.body.still();
        self.clank.still();
        for bank in &mut self.boards {
            bank.still();
        }
    }

    fn land(&mut self, speed: f32) {
        let sr = self.sr;
        let hard = ramp(speed, 1.0, 13.0);
        let body = &BODIES[self.car];
        self.blows[0] = Blow::new(
            lerp(0.014, 0.005, hard),
            body.weight * (0.95 * hard.powf(1.1) + 0.04),
            sr,
        );
        // The springs reach their end.
        let through = ramp(speed, 5.0, 12.0);
        self.blows[1] = Blow::new(
            lerp(0.004, 0.0012, through),
            body.clank * (0.34 * through + 0.04 * hard),
            sr,
        );
        self.slap = Fade::new(0.25 + 0.9 * hard, 0.07 + 0.05 * hard, sr);
        self.rattle = body.loose * (0.25 + 0.75 * hard);
        if self.surface == WOOD {
            for bank in self.boards.iter_mut() {
                bank.push(0.30 * hard);
            }
        }
    }

    fn slice(
        &mut self,
        left: &mut [f32],
        right: &mut [f32],
        speed: f32,
        air_speed: f32,
        slip: [f32; 2],
        scrape: f32,
        scrape_on: usize,
        near: f32,
        doppler: f32,
        tyres: f32,
    ) {
        let sr = self.sr;
        let n = left.len();
        let dt = n as f32 / sr;
        let on = self.surface;
        let body = &BODIES[self.car];
        let fast = ramp(speed, 0.0, 30.0);

        // ── What changes slowly ──
        let step = speed / sr;
        let behind = ((body.wheelbase / speed.max(3.0) * sr) as usize).min(1023);
        let (roar_hz, roar) = match on {
            WOOD => (260.0 + 260.0 * fast, 0.13),
            CONCRETE => (620.0 + 520.0 * fast, 0.13),
            METAL => (540.0 + 300.0 * fast, 0.08),
            _ => (900.0, 0.36),
        };
        let roar_k = SvfK::new(roar_hz * doppler, 0.7, sr);
        let low_k = SvfK::new((70.0 + 60.0 * fast) * doppler, 0.9, sr);
        let roar = roar * fast.powf(1.25);
        let grain_k = OnePole::k(60.0, sr);
        let lift_k = OnePole::k(160.0, sr);

        let quick = toward(0.035, n, sr);
        for (now, want) in self.slide.iter_mut().zip(slip) {
            *now = settle(*now + (want - *now) * quick);
        }
        let (squeals, scrubs, high) = RUBBER[on];
        let slides = self.slide;
        let tone_k = [
            SvfK::new(1050.0 * high * body.tyres * doppler, 0.75, sr),
            SvfK::new(820.0 * high * body.tyres * doppler, 0.75, sr),
        ];
        let scrub_k = [
            SvfK::new((420.0 + 32.0 * slides[0]) * doppler, 0.8, sr),
            SvfK::new((330.0 + 30.0 * slides[1]) * doppler, 0.8, sr),
        ];
        let mut tones = [0.0f32; 4];
        let mut steps = [0.0f32; 4];
        for (i, tyre) in self.tyres.iter_mut().enumerate() {
            let s = slides[i / 2];
            let slow = tyre.slow.low(self.rng.bi(), toward(0.05, n, sr)) * 3.6;
            let shiver = tyre.shiver.low(self.rng.bi(), toward(0.016, n, sr)) * 2.2;
            let pitch =
                tyre.pitch * body.tyres * high * (1.0 + 0.16 * (s / 9.0).min(1.4) + 0.075 * slow);
            steps[i] = pitch * doppler / sr;
            let amount = smooth(s, 2.0, 6.0) * (1.0 - 0.45 * smooth(s, 10.0, 18.0));
            tones[i] = squeals * amount * (0.72 + 0.55 * shiver).max(0.05);
        }
        let scrub = [
            scrubs * smooth(slides[0], 0.7, 7.0),
            scrubs * smooth(slides[1], 0.7, 7.0),
        ];
        let quick_k = OnePole::k(95.0, sr);

        self.rattle = settle(self.rattle * (1.0 - dt / 0.11));
        let slap_k = SvfK::new(310.0, 0.7, sr);
        self.spring += dt;

        let dragging = ramp(scrape, 0.4, 16.0).sqrt();
        let hard = [0.55, 1.0, 0.85, 0.3][scrape_on];
        let grit_k = SvfK::new(
            (900.0 + 110.0 * scrape.min(25.0)) * (0.6 + 0.5 * hard),
            0.7,
            sr,
        );

        let gale = ramp(air_speed, 13.0, 46.0).powf(1.3) * near;
        let wind_k = OnePole::k(170.0 + 9.0 * air_speed, sr);
        let gusts = [
            (0.75 + 2.4 * self.gust[0].low(self.rng.bi(), toward(0.10, n, sr))).clamp(0.2, 1.7),
            (0.75 + 2.4 * self.gust[1].low(self.rng.bi(), toward(0.10, n, sr))).clamp(0.2, 1.7),
        ];

        for i in 0..n {
            let noise = self.rng.bi();

            // ── Rolling ──
            let mut hit = 0.0;
            self.way += step;
            if on == WOOD {
                if self.way >= self.gap {
                    self.way -= self.gap;
                    self.gap = self.rng.vary(BOARD, 0.09);
                    // Now and then one is loose.
                    let loose = if self.rng.uni() < 0.07 { 2.3 } else { 1.0 };
                    hit = loose * self.rng.range(0.45, 1.0);
                }
            } else if on == CONCRETE && self.way >= self.joint {
                self.way = 0.0;
                self.joint = self.rng.vary(6.0, 0.02);
                self.joint_back = body.wheelbase;
                self.knock = Blow::new(0.004, 0.045 * fast.sqrt(), sr);
            }
            if self.joint_back > 0.0 {
                self.joint_back -= step;
                if self.joint_back <= 0.0 {
                    self.knock = Blow::new(0.004, 0.035 * fast.sqrt(), sr);
                }
            }
            self.coming.write(hit);
            let both = hit + 0.85 * self.coming.read(behind);
            if both > 0.0 {
                self.under = (self.under + 1) % 3;
                let far = lerp(0.005, 0.0022, fast);
                self.knock = Blow::new(far, both * (0.040 + 0.075 * fast), sr);
            }
            let push = self.knock.step();
            let push = self.lift.high(push, lift_k);
            let mut road = 0.0;
            // A landing rings in them too, and that is heard from afar: what rolls fades
            // before the boards, not after them.
            let mut boards = 0.0;
            for (b, bank) in self.boards.iter_mut().enumerate() {
                boards += bank.push(if b == self.under && on == WOOD {
                    tyres * push
                } else {
                    0.0
                });
            }
            road += self.thump.push(if on == WOOD { 0.05 * push } else { push });
            let crumbs = self.grain.low(noise.abs(), grain_k);
            let rough = if on == SAND {
                noise * (0.3 + 2.2 * (noise.abs() - crumbs).max(0.0))
            } else {
                noise
            };
            road += roar
                * (self.roll[0].run(rough, &roar_k).band
                    + 0.6 * self.roll[1].run(noise, &low_k).band);
            if on == METAL {
                road += 0.5 * self.sing.push(noise * 0.007 * fast);
            }

            // ── Sliding ──
            let mut sides = [0.0f32; 2];
            if slides[0] + slides[1] > 0.4 {
                turn(&mut self.tramp, 23.0 / sr);
                let mut axle = [0.0f32; 2];
                for (t, tyre) in self.tyres.iter_mut().enumerate() {
                    let quick = tyre.quick.low(self.rng.bi(), quick_k) * 7.0;
                    turn(
                        &mut tyre.phase,
                        (steps[t] * (1.0 + 0.05 * quick)).clamp(0.0, 0.4),
                    );
                    // It sticks slowly and lets go at once.
                    let x = sin1(tyre.phase);
                    let wave = soft(1.9 * x + 0.8 * x * x - 0.4);
                    axle[t / 2] += tones[t] * wave;
                    sides[t % 2] += 0.07 * tones[t] * wave;
                }
                let hop = 1.0 - 0.35 * smooth(slides[1], 4.0, 9.0) * (0.5 + 0.5 * sin1(self.tramp));
                for a in 0..2 {
                    let torn = self.rng.bi() * (0.75 + 0.5 * noise.abs());
                    road += 0.17
                        * self.tone[a]
                            .run(axle[a] * (0.82 + 0.4 * torn), &tone_k[a])
                            .band;
                    road += 0.60 * scrub[a] * hop * self.scrub[a].run(torn, &scrub_k[a]).band;
                }
            }

            // ── Landing, hopping ──
            let mut blows = boards;
            let force = self.blows[0].step();
            let bang = self.blows[1].step();
            blows += self.body.push(force)
                + 0.12 * self.slap_band.run(noise * self.slap.step(), &slap_k).band * 9.0;
            let mut loose = bang;
            if self.rattle > 0.02 && self.rng.happens(130.0 * self.rattle, 1.0 / sr) {
                loose += 0.05 * self.rattle * self.rng.range(0.2, 1.0);
            }
            blows += 0.8 * self.clank.push(loose);
            if self.spring < 0.25 {
                let t = self.spring + i as f32 / sr;
                turn(&mut self.spring_phase, (58.0 + 420.0 * t) / sr);
                blows += 0.62 * sin1(self.spring_phase) * (t / 0.008).min(1.0) * (-t / 0.045).exp();
            }

            // ── Scraping ──
            if dragging > 0.0 {
                self.drag += (45.0 + 34.0 * scrape.min(20.0)) / sr;
                if self.drag >= 1.0 {
                    self.drag -= self.rng.range(0.6, 1.4);
                    self.bite =
                        Fade::new(self.rng.range(0.25, 1.0), self.rng.range(0.004, 0.014), sr);
                }
            }
            let bites = self.bite.step() * dragging * noise;
            road += 0.075 * self.panel.push(bites * (0.35 + 0.65 * hard));
            road += 0.9 * hard * self.grit.run(bites, &grit_k).band;

            // ── Wind ──
            let mut wind = [0.0f32; 2];
            if gale > 0.0 {
                for (w, out) in wind.iter_mut().enumerate() {
                    let a = self.wind[w][0].low(self.rng.bi(), wind_k);
                    *out = 1.5 * gale * gusts[w] * self.wind[w][1].low(a, wind_k);
                }
            }
            let road = tyres * road + blows;
            let near = tyres * near;
            let (l, r) = self.out.run(
                road + near * sides[0] + tyres * wind[0],
                road + near * sides[1] + tyres * wind[1],
            );
            left[i] = l;
            right[i] = r;
        }
    }
}

const LOUD: f32 = 0.6;

dsp::worklet!(Road);

#[cfg(test)]
mod tests {
    use super::*;
    use dsp::measure::{param, report, run, Report};

    fn of(car: usize, set: &[(&str, f32)]) -> Report {
        let s = run::<Road>(1.0, |t, v| {
            v[param::<Road>("car")] = car as f32;
            v[param::<Road>("surface")] = CONCRETE as f32;
            for (name, x) in set {
                // It has to know which car it is before it lands.
                v[param::<Road>(name)] = if t > 0.05 { *x } else { 0.0 };
            }
        });
        report(&s)
    }

    #[test]
    fn it_comes_back_from_silence_without_a_thump() {
        let s = run::<Road>(1.5, |t, v| {
            v[param::<Road>("speed")] = 20.0;
            v[param::<Road>("slip_back")] = 8.0;
            v[param::<Road>("gain")] = match t {
                t if t < 0.5 => 1.0,
                t if t < 1.0 => 0.0,
                _ => 0.02,
            };
        });
        let (before, after) = (report(&s[..20_000]).peak, report(&s[47_000..49_000]).peak);
        assert!(after < before - 25.0, "{after} {before}");
    }

    /// In the order of `CAR_*`: Marlin, Zest, Repo.
    #[test]
    fn the_heavier_the_car_the_longer_it_lands_and_the_lower_it_slides() {
        let [m, z, r] = [0, 1, 2].map(|car| of(car, &[("land", 1.0), ("land_speed", 8.0)]));
        assert!(r.loud > m.loud + 1.0 && m.loud > z.loud + 1.0);
        assert!(r.fall40 > m.fall40 + 0.02 && m.fall40 > z.fall40 + 0.02);
        let [m, z, r] = [0, 1, 2].map(|car| of(car, &[("speed", 15.0), ("slip_back", 8.0)]));
        assert!(z.centre > 1.1 * m.centre && m.centre > 1.1 * r.centre);
    }

    /// Gone while nobody can hear the car, a landing is gone for good.
    #[test]
    fn a_landing_that_nobody_hears_is_not_heard_later() {
        for event in ["land", "hop"] {
            let s = run::<Road>(1.0, |t, v| {
                v[param::<Road>("land_speed")] = 9.0;
                v[param::<Road>(event)] = f32::from(t > 0.2);
                v[param::<Road>("gain")] = f32::from(t > 0.4);
            });
            assert!(s.iter().all(|x| *x == [0.0; 2]), "{event}, asleep");
            // And what rang when it fell asleep doesn't ring on.
            let s = run::<Road>(1.0, |t, v| {
                v[param::<Road>("land_speed")] = 9.0;
                v[param::<Road>(event)] = f32::from(t > 0.2);
                v[param::<Road>("gain")] = f32::from(!(0.22..0.4).contains(&t));
            });
            let late = &s[(0.41 * 48_000.0) as usize..];
            assert!(s.iter().any(|x| x[0].abs() > 0.01), "{event}");
            assert!(late.iter().all(|x| *x == [0.0; 2]), "{event}, awake");
        }
    }

    #[test]
    fn far_away_only_blows_are_left() {
        let far = |set: &[(&str, f32)]| of(0, &[&[("tyres", 0.0)], set].concat());
        for on in [WOOD, CONCRETE] {
            let on = ("surface", on as f32);
            let rolls = far(&[on, ("speed", 20.0), ("slip_back", 8.0), ("scrape", 9.0)]);
            assert!(rolls.peak < -100.0, "{}", rolls.peak);
            let lands = [on, ("speed", 12.0), ("land", 1.0), ("land_speed", 12.0)];
            let [near, far] = [of(0, &lands), far(&lands)];
            assert!(far.loud > near.loud - 3.0, "{} {}", near.loud, far.loud);
            // The knock of the boards is short: only the peak shows it.
            assert!(far.peak > near.peak - 2.0, "{} {}", near.peak, far.peak);
        }
    }
}
