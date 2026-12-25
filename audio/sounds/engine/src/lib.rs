//! A car's engine, from the gas that leaves its cylinders to the end of its pipes.
//!
//! **Energy:** each cylinder that opens its exhaust valve lets out a push of hot gas: a
//! steep front, then a sigh of a few milliseconds. The front is steeper and the gas
//! louder the harder the engine pulls.
//! **What rings:** the two pipes, one for each bank of cylinders, open at the far end,
//! and the mufflers. In a V8 with a crossed crank the cylinders fire evenly, but not
//! left, right, left, right: each pipe hears an uneven beat. That is its burble.
//! **What the game knows:** how fast the wheels turn, the throttle, the turbo, whether
//! the wheels touch the ground, and the car's health. Gears and revs don't exist in the
//! match, so they are worked out here ([`Drive`]): it only has to sound as if.
//!
//! **What makes them different:** how often they fire (Comet three times as often as the
//! Marlin, Repo a third as often), whether they burble, what rings in the pipe, and how
//! quickly they take up revs. Pulling, all of them are as loud as the Marlin to the ear.
//! Middle of the energy, pulling: Repo 130 .. 220 Hz, Marlin 290 .. 390, Zest and Comet
//! 600 .. 1000. Those two differ in how it is spread: Zest rasps in a band around 1000 Hz
//! that stays where it is, Comet sings a few clean lines that climb with the revs.
//! Big Kahuna is as far down as the Marlin, but fires half as often and beats on tin around
//! 640 Hz; Riptide barks around 1600 Hz, with its middle at 950 .. 1050.
//! Stretch and Mulch are both near the Marlin, at 300 .. 420: Stretch fires so often that it
//! hums, Mulch so seldom that you can count along.
//!
//! Aims, Marlin, at a gain of 1:
//! * pulling: -20 dB rms, middle of the energy 250 .. 700 Hz, under -20 dB above 1600 Hz
//! * coasting at the same speed: 7 .. 12 dB quieter, and darker
//! * turbo: 3 .. 5 dB over pulling, brighter; standing: 10 .. 14 dB under pulling
//! * no steady tone above 1600 Hz louder than -45 dB: you hear this for five minutes

use dsp::*;

/// What makes one engine different from another. A new car is a new row in [`SPECS`], in
/// the order of `CAR_*` in app/src/sim/cars.h: nothing else here knows which car it is.
struct Spec {
    /// Which pipe each firing goes to (0 or 1), in firing order. Two turns of the crank.
    order: &'static [u8],
    /// How strong each firing is: no two cylinders are the same.
    strength: &'static [f32],
    idle: f32, // rpm
    top: f32,
    /// How many rpm the converter lets it rev above the wheels, pulling away.
    slip: f32,
    /// rpm for each m/s of wheel, in each gear. The last times the car's `turbo_speed` is
    /// about `top`.
    gears: &'static [f32],
    /// How slowly it takes up revs, and how long a gear change lasts: 1 is the Marlin.
    flywheel: f32,
    shift: f32,
    /// Seconds the gas takes to leave a cylinder, standing and at full revs. Small
    /// cylinders are empty sooner.
    sigh: [f32; 2],
    /// How steep its front is: Hz, coasting and pulling.
    front: [f32; 2],
    /// How much the headers differ in length, samples at 48 kHz. The more, the rougher.
    headers: usize,
    /// How much later than its turn a cylinder may fire, samples: a tone that repeats
    /// exactly is a buzzer.
    loose: f32,
    /// Samples at 48 kHz: from the engine to the end of the pipe and back.
    pipe: [usize; 2],
    /// How much each pipe hears of the other. 1: there is only one.
    joined: f32,
    /// The muffler: where it stops letting through, coasting, pulling and with turbo.
    muffler: [f32; 3],
    /// How much the gas tears on its way out.
    rasp: f32,
    /// What the body and the mufflers hum along with: Hz, how sharply, how loud.
    boom: [(f32, f32, f32); 3],
    intake: (f32, f32), // Hz, how loud
    clatter: Clatter,
    /// The pitch of its turbo, times the Marlin's, and how far it turns without the button.
    whine: f32,
    whistle: f32,
    /// How much burns in the pipes when you lift off.
    crackle: f32,
    /// How uneven it runs, standing.
    lope: f32,
    horn: Horn,
    /// So that each of them is as loud as the others over a whole match.
    level: f32,
}

/// Valves, chains and, in a diesel, the fuel that goes off all at once: a knock on the
/// block for each firing.
struct Clatter {
    hz: f32,
    loud: f32,
    /// How much of it is left under full load, and how much others hear.
    pulling: f32,
    far: f32,
}

/// A steel membrane that beats against its seat, at the end of a small trumpet.
struct Horn {
    /// Hz. 0: one trumpet less.
    notes: [f32; 3],
    /// Seconds each of the first two sounds, one after the other. 0: all at once.
    swap: f32,
    /// Seconds until it is at full pressure.
    swell: f32,
    /// The trumpet: Hz.
    bell: f32,
    loud: f32,
}

pub const CARS: usize = 8;
const SPECS: [Spec; CARS] = [
    // Marlin: a big old V8 (1-8-4-3-6-5-7-2, odd numbers on the left), an automatic with
    // three long gears, and mufflers that have seen better days.
    Spec {
        order: &[0, 1, 1, 0, 1, 0, 0, 1],
        strength: &[1.0, 0.86, 1.12, 0.94, 1.18, 0.82, 1.04, 0.9],
        idle: 620.0,
        top: 5200.0,
        slip: 1500.0,
        gears: &[430.0, 250.0, 118.0],
        flywheel: 1.0,
        shift: 1.0,
        sigh: [0.024, 0.0085],
        front: [620.0, 2600.0],
        headers: 17,
        loose: 0.0,
        pipe: [588, 540],
        joined: 0.32,
        muffler: [560.0, 1250.0, 2600.0],
        rasp: 1.0,
        boom: [(84.0, 2.0, 0.65), (172.0, 1.7, 0.5), (365.0, 1.6, 0.45)],
        intake: (215.0, 0.55),
        clatter: Clatter {
            hz: 2900.0,
            loud: 0.035,
            pulling: 0.25,
            far: 0.0,
        },
        whine: 1.0,
        whistle: 0.0,
        crackle: 1.0,
        lope: 1.0,
        // Two long trumpets, a third apart.
        horn: Horn {
            notes: [349.0, 440.0, 0.0],
            swap: 0.0,
            swell: 0.03,
            bell: 1150.0,
            loud: 1.0,
        },
        level: 0.87,
    },
    // Zest: two tiny two-stroke cylinders that fire at every turn, one tin pipe as thick as
    // a thumb that rings at its own pitch whatever the revs, and five short gears to be
    // angry in.
    Spec {
        order: &[0, 1, 0, 1],
        strength: &[1.0, 0.70, 1.14, 0.78],
        idle: 1400.0,
        top: 14_400.0,
        slip: 4600.0,
        // A little longer than they were, or Stretch would fire too nearly as often.
        gears: &[1426.0, 931.0, 646.0, 456.0, 319.0],
        flywheel: 0.55,
        shift: 0.5,
        sigh: [0.0055, 0.0016],
        front: [1300.0, 4200.0],
        headers: 9,
        loose: 7.0,
        pipe: [120, 120],
        joined: 1.0,
        muffler: [420.0, 800.0, 2000.0],
        rasp: 1.9,
        boom: [(230.0, 1.6, 0.2), (940.0, 2.6, 4.0), (1780.0, 2.6, 1.4)],
        intake: (430.0, 0.5),
        clatter: Clatter {
            hz: 3600.0,
            loud: 0.03,
            pulling: 0.2,
            far: 0.0,
        },
        whine: 1.45,
        whistle: 0.0,
        crackle: 0.8,
        lope: 1.7,
        // Meep.
        horn: Horn {
            notes: [622.0, 0.0, 0.0],
            swap: 0.0,
            swell: 0.008,
            bell: 2300.0,
            loud: 2.6,
        },
        level: 0.57,
    },
    // Repo: four big diesel cylinders, one of them tired, a flywheel like a millstone and a
    // turbo that whistles whenever it has to work. You can count it at the lights.
    Spec {
        order: &[0, 1, 0, 1],
        strength: &[1.12, 0.96, 1.05, 0.62],
        idle: 520.0,
        top: 2900.0,
        slip: 620.0,
        gears: &[325.0, 190.0, 118.0, 76.0],
        flywheel: 2.4,
        shift: 1.9,
        sigh: [0.030, 0.014],
        front: [480.0, 1500.0],
        headers: 23,
        loose: 26.0,
        pipe: [636, 636],
        joined: 1.0,
        muffler: [420.0, 800.0, 1500.0],
        rasp: 0.8,
        boom: [(58.0, 2.2, 0.8), (118.0, 1.8, 0.6), (240.0, 1.5, 0.4)],
        intake: (140.0, 0.5),
        clatter: Clatter {
            hz: 1350.0,
            loud: 0.32,
            pulling: 0.7,
            far: 0.6,
        },
        whine: 0.8,
        whistle: 0.55,
        crackle: 0.0,
        lope: 2.2,
        // Compressed air, and lots of it.
        horn: Horn {
            notes: [147.0, 185.0, 220.0],
            swap: 0.0,
            swell: 0.11,
            bell: 720.0,
            loud: 1.3,
        },
        level: 0.88,
    },
    // Comet: twelve small cylinders that fire evenly, so that nothing burbles: it screams.
    // One bank breathes through a longer pipe, which puts a voice an octave lower under it.
    // It changes gear with a crack.
    Spec {
        order: &[0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1],
        strength: &[
            1.06, 0.92, 1.02, 0.95, 1.08, 0.90, 1.04, 0.96, 1.01, 0.91, 1.07, 0.94,
        ],
        idle: 950.0,
        top: 10_400.0,
        slip: 2600.0,
        gears: &[960.0, 520.0, 310.0, 200.0],
        flywheel: 0.5,
        shift: 0.35,
        sigh: [0.010, 0.0018],
        front: [1500.0, 5200.0],
        headers: 4,
        loose: 2.5,
        pipe: [244, 236],
        joined: 0.80,
        muffler: [900.0, 1750.0, 3200.0],
        rasp: 0.7,
        boom: [(130.0, 1.6, 0.2), (310.0, 1.2, 0.25), (840.0, 1.2, 0.5)],
        intake: (520.0, 0.8),
        clatter: Clatter {
            hz: 3300.0,
            loud: 0.02,
            pulling: 0.2,
            far: 0.0,
        },
        whine: 1.2,
        whistle: 0.0,
        crackle: 1.5,
        lope: 0.6,
        // High, low, high, low: make way.
        horn: Horn {
            notes: [587.0, 440.0, 0.0],
            swap: 0.22,
            swell: 0.012,
            bell: 1700.0,
            loud: 2.2,
        },
        level: 0.66,
    },
    // Big Kahuna: a flat four with a fan instead of water, asthmatic and never in a hurry. It
    // putters through two thin tailpipes, and its valves tick like a sewing machine.
    Spec {
        order: &[0, 1, 0, 1],
        strength: &[1.0, 0.84, 1.1, 0.76],
        idle: 800.0,
        top: 4300.0,
        slip: 1200.0,
        gears: &[400.0, 225.0, 148.0, 105.0],
        flywheel: 1.2,
        shift: 1.5,
        sigh: [0.020, 0.0075],
        front: [700.0, 2300.0],
        headers: 19,
        loose: 14.0,
        pipe: [216, 228],
        joined: 0.8,
        muffler: [600.0, 1100.0, 2200.0],
        rasp: 1.1,
        boom: [(330.0, 1.6, 0.4), (640.0, 2.4, 5.0), (980.0, 2.2, 2.5)],
        intake: (260.0, 0.5),
        clatter: Clatter {
            hz: 2300.0,
            loud: 0.16,
            pulling: 0.5,
            far: 0.3,
        },
        whine: 0.9,
        whistle: 0.0,
        crackle: 0.5,
        lope: 1.4,
        // Two that don't quite agree: hey there.
        horn: Horn {
            notes: [311.0, 392.0, 0.0],
            swap: 0.34,
            swell: 0.05,
            bell: 900.0,
            loud: 2.2,
        },
        level: 0.60,
    },
    // Riptide: three cylinders of a snowmobile, and nothing between them and the beach: short
    // open pipes that bark, revs that fall as fast as they come, and pops whenever it lifts.
    Spec {
        order: &[0, 1, 0],
        strength: &[1.0, 0.86, 1.08],
        idle: 1000.0,
        top: 8200.0,
        slip: 2300.0,
        gears: &[815.0, 454.0, 289.0, 197.0],
        flywheel: 0.6,
        shift: 0.6,
        sigh: [0.012, 0.0035],
        front: [1500.0, 5200.0],
        headers: 15,
        loose: 8.0,
        pipe: [150, 140],
        joined: 0.3,
        muffler: [1500.0, 2800.0, 4600.0],
        rasp: 2.2,
        boom: [(750.0, 2.0, 0.5), (1600.0, 2.0, 5.0), (2900.0, 1.8, 3.4)],
        intake: (340.0, 0.9),
        clatter: Clatter {
            hz: 3000.0,
            loud: 0.05,
            pulling: 0.3,
            far: 0.0,
        },
        whine: 1.1,
        whistle: 0.0,
        crackle: 1.8,
        lope: 1.2,
        // A quick trill.
        horn: Horn {
            notes: [784.0, 988.0, 0.0],
            swap: 0.09,
            swell: 0.008,
            bell: 2000.0,
            loud: 1.7,
        },
        level: 0.72,
    },
    // Stretch: sixteen small cylinders, so evenly that nothing beats any more. It hums, far
    // away under a long bonnet, and changes gear when nobody is looking.
    Spec {
        order: &[0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1],
        strength: &[
            1.0, 0.98, 1.02, 0.99, 1.01, 0.98, 1.0, 1.02, 0.99, 1.01, 0.98, 1.02, 1.0, 0.99, 1.01,
            0.98,
        ],
        idle: 480.0,
        top: 5500.0,
        slip: 1400.0,
        gears: &[505.0, 274.0, 181.0, 130.0],
        flywheel: 1.6,
        shift: 1.6,
        sigh: [0.012, 0.004],
        front: [500.0, 1400.0],
        headers: 3,
        loose: 1.5,
        pipe: [500, 470],
        joined: 0.9,
        muffler: [380.0, 640.0, 1200.0],
        rasp: 0.25,
        boom: [(72.0, 1.8, 0.7), (150.0, 1.5, 0.5), (300.0, 1.2, 0.2)],
        intake: (180.0, 0.35),
        clatter: Clatter {
            hz: 2600.0,
            loud: 0.01,
            pulling: 0.2,
            far: 0.0,
        },
        whine: 0.7,
        whistle: 0.0,
        crackle: 0.0,
        lope: 0.2,
        // A whole chord, as if somebody important were inside.
        horn: Horn {
            notes: [262.0, 330.0, 392.0],
            swap: 0.0,
            swell: 0.06,
            bell: 900.0,
            loud: 1.3,
        },
        level: 0.67,
    },
    // Mulch: four cylinders like buckets, so slow that each stroke is a thump, and a pump
    // for its teeth that moans along.
    Spec {
        order: &[0, 1, 0, 1],
        strength: &[1.1, 1.0, 0.72, 1.06],
        idle: 380.0,
        top: 2000.0,
        slip: 420.0,
        gears: &[172.0, 103.0, 72.0, 56.0],
        flywheel: 3.0,
        shift: 2.4,
        sigh: [0.040, 0.018],
        front: [420.0, 1500.0],
        headers: 28,
        loose: 30.0,
        pipe: [640, 640],
        joined: 1.0,
        muffler: [500.0, 1000.0, 1900.0],
        rasp: 1.2,
        boom: [(46.0, 2.4, 0.3), (92.0, 2.0, 0.5), (560.0, 2.6, 5.0)],
        intake: (115.0, 0.5),
        clatter: Clatter {
            hz: 1700.0,
            loud: 1.4,
            pulling: 0.9,
            far: 0.7,
        },
        whine: 0.45,
        whistle: 0.9,
        crackle: 0.0,
        lope: 2.6,
        // A ship that wants to leave.
        horn: Horn {
            notes: [110.0, 139.0, 165.0],
            swap: 0.0,
            swell: 0.16,
            bell: 560.0,
            loud: 1.6,
        },
        level: 0.85,
    },
];

#[derive(Clone, Copy)]
#[repr(usize)]
enum P {
    Car,
    Wheel,
    Throttle,
    Turbo,
    Ground,
    Alive,
    Health,
    Near,
    Doppler,
    Air,
    Gain,
    Horn,
}

/// Revs, gear and load: what the driver's foot and the road make of the engine.
#[derive(Clone, Copy)]
struct Drive {
    rpm: f32,
    gear: usize,
    shift: f32, // seconds left of a gear change
    since: f32, // seconds in this gear
    load: f32,  // 0 closed .. 1 wide open
    hunt: f32,
    cut: bool, // the rev limiter
}

impl Drive {
    fn standing(s: &Spec) -> Self {
        Drive {
            rpm: s.idle,
            gear: 0,
            shift: 0.0,
            since: 1.0,
            load: 0.2,
            hunt: 0.0,
            cut: false,
        }
    }

    fn step(
        &mut self,
        s: &Spec,
        dt: f32,
        wheel: f32,
        throttle: f32,
        turbo: bool,
        ground: f32,
        alive: bool,
        rng: &mut Rng,
    ) {
        let v = wheel.abs();
        let pull = if turbo {
            1.0
        } else if wheel < -0.5 {
            -throttle // backwards, the brake is the throttle
        } else if wheel < 1.0 {
            throttle.abs()
        } else {
            throttle
        }
        .clamp(0.0, 1.0);
        self.since += dt;
        self.shift = (self.shift - dt).max(0.0);

        // Gears: late when it is pulled hard, early when it isn't.
        let last = s.gears.len() - 1;
        let turning = v * s.gears[self.gear];
        if self.shift == 0.0 && ground > 0.4 && wheel > -0.5 {
            let up = lerp(0.42, 0.91, pull) * s.top;
            let down = lerp(0.20, 0.34, pull) * s.top;
            if turning > up && self.gear < last && self.since > 0.35 {
                self.gear += 1;
                self.shift = s.shift * lerp(0.24, 0.15, pull);
                self.since = 0.0;
            } else if turning < down && self.gear > 0 && self.since > 0.5 {
                self.gear -= 1;
                self.shift = s.shift * 0.12;
                self.since = 0.0;
            }
        }
        if wheel < -0.5 {
            self.gear = 0;
        }

        // Revs: the wheels, or more while the converter slips, or free in the air.
        self.hunt += dt * 1.3;
        if self.hunt > 1.0 {
            self.hunt -= 1.0;
        }
        let idle = s.idle * (1.0 + 0.035 * s.lope * sin1(self.hunt) + 0.012 * s.lope * rng.bi());
        let on_road = {
            let turning = v * s.gears[self.gear];
            let stall = idle + s.slip * pull * if turbo { 1.35 } else { 1.0 };
            let slips = stall * (1.0 - ramp(turning, 0.0, 1.9 * stall));
            (turning * turning + slips * slips).sqrt().max(idle)
        };
        let free = idle + pull * (s.top * 1.02 - idle);
        let mut want = lerp(free, on_road, smooth(ground, 0.2, 0.6));
        // Off the ground nothing holds it back but the limiter: it bounces off that.
        let flies = ground < 0.4;
        self.cut = flies && self.rpm > if self.cut { 0.965 } else { 1.0 } * s.top;
        if flies {
            want *= if self.cut { 0.8 } else { 1.0 + 0.08 * pull };
        }
        if !alive {
            want = 0.0;
        }
        let time = match (alive, self.shift > 0.0, flies) {
            (false, _, _) => 0.35,
            _ if self.cut => 0.12,
            (_, true, _) => 0.07,
            (_, _, true) => 0.22,
            _ => 0.06,
        };
        self.rpm += (want - self.rpm) * (1.0 - (-dt / (time * s.flywheel)).exp());
        self.rpm = settle(self.rpm.clamp(0.0, 1.06 * s.top));

        // Load: the gas that burns. Standing it needs a little; coasting it gets none.
        let standing = 0.24 * (1.0 - ramp(self.rpm, s.idle, 2.0 * s.idle));
        let mut load = standing.max(0.05).max(pull);
        if self.shift > 0.0 {
            load *= 0.55;
        }
        if flies {
            load *= 0.75; // it only turns itself
        }
        if self.cut || !alive {
            load = 0.03;
        }
        let quick = if load > self.load { 0.045 } else { 0.07 };
        self.load += (load - self.load) * (1.0 - (-dt / quick).exp());
    }
}

const AHEAD: usize = 64;
const PIPE: usize = 640;

#[derive(Clone)]
struct Pipe {
    /// Gas on its way through the header, a few samples ahead.
    coming: [f32; AHEAD],
    gas: f32,
    front: OnePole,
    delay: Delay<PIPE>,
    back: OnePole,
    muffler: [Svf; 2],
    boom: [Svf; 3],
    floor: [OnePole; 2],
}

pub struct Engine {
    sr: f32,
    car: usize,
    rng: Rng,
    drive: Drive,
    at: usize,
    cycle: f32,
    next: usize,
    pipes: [Pipe; 2],
    suck: f32,
    intake: [Svf; 3],
    ticks: f32,
    valves: Svf,
    // The turbo.
    spool: f32,
    was_turbo: bool,
    whine: [f32; 2],
    rush: [Svf; 2],
    vent: Fade,
    vent_time: f32,
    vent_band: Svf,
    kick: f32, // seconds since it came on
    kick_phase: f32,
    roar: Svf,
    /// How ready the pipes are to crackle: hot and full of gas that didn't burn.
    crackle: f32,
    was_load: f32,
    was_alive: bool,
    clunk: Modes<3>,
    pushed: f32,
    honk: Honk,
    out: Out,
    quiet: bool,
}

/// The horn while it sounds.
#[derive(Default)]
struct Honk {
    phase: [f32; 3],
    pressure: f32,
    time: f32,
    bell: Svf,
    floor: OnePole,
}

impl Processor for Engine {
    const PARAMS: &'static [ParamDesc] = &[
        ParamDesc::new("car", 0.0, 7.0, 0.0),
        // m/s at the tread of the driven wheels, backwards below 0
        ParamDesc::new("wheel", -20.0, 60.0, 0.0),
        ParamDesc::new("throttle", -1.0, 1.0, 0.0),
        ParamDesc::new("turbo", 0.0, 1.0, 0.0),
        // the part of its wheels that touch the ground
        ParamDesc::new("ground", 0.0, 1.0, 1.0),
        ParamDesc::new("alive", 0.0, 1.0, 1.0),
        ParamDesc::new("health", 0.0, 1.0, 1.0),
        // 1: the car you sit behind, with everything in it. 0: another one
        ParamDesc::new("near", 0.0, 1.0, 1.0),
        ParamDesc::new("doppler", 0.5, 2.0, 1.0),
        ParamDesc::new("air", 0.0, 1.0, 0.0),
        ParamDesc::new("gain", 0.0, 4.0, 1.0),
        ParamDesc::new("horn", 0.0, 1.0, 0.0),
    ];

    fn new(sr: f32) -> Self {
        let pipe = Pipe {
            coming: [0.0; AHEAD],
            gas: 0.0,
            front: OnePole(0.0),
            delay: Delay::default(),
            back: OnePole(0.0),
            muffler: Default::default(),
            boom: Default::default(),
            floor: Default::default(),
        };
        let mut clunk = Modes::default();
        for (i, (hz, t, g)) in [(74.0, 0.16, 1.0), (163.0, 0.09, 0.5), (410.0, 0.04, 0.12)]
            .into_iter()
            .enumerate()
        {
            clunk.set(i, hz, t, g, sr);
        }
        Engine {
            sr,
            car: 0,
            rng: Rng::new(0x3a61),
            drive: Drive::standing(&SPECS[0]),
            at: 0,
            cycle: 0.0,
            next: 0,
            pipes: [pipe.clone(), pipe],
            suck: 0.0,
            intake: Default::default(),
            ticks: 0.0,
            valves: Svf::default(),
            spool: 0.0,
            was_turbo: false,
            whine: [0.0; 2],
            rush: Default::default(),
            vent: Fade::default(),
            vent_time: 0.0,
            vent_band: Svf::default(),
            kick: 9.0,
            kick_phase: 0.0,
            roar: Svf::default(),
            crackle: 0.0,
            was_load: 0.0,
            was_alive: true,
            clunk,
            pushed: 0.0,
            honk: Honk::default(),
            out: Out::default(),
            quiet: false,
        }
    }

    fn process(&mut self, _input: &[&[f32]], output: &mut [&mut [f32]], params: &Params) {
        let p = |i: P| params.get(i as usize);
        // A car without a row yet sounds like the first.
        let car = p(P::Car).max(0.0) as usize;
        let car = if car < SPECS.len() { car } else { 0 };
        let spec = &SPECS[car];
        if car != self.car {
            self.car = car;
            self.drive = Drive::standing(spec);
            self.next = 0;
            self.cycle = 0.0;
        }
        let gain = p(P::Gain);
        let alive = p(P::Alive) > 0.5;
        // Nobody hears it: only the revs go on.
        let quiet = gain < 0.001 || (!alive && self.drive.rpm < 60.0);
        let sr = self.sr;
        let frames = output.first().map_or(0, |c| c.len());
        let near = p(P::Near).clamp(0.0, 1.0);
        let turbo = p(P::Turbo) > 0.5 && alive;
        let health = p(P::Health).clamp(0.0, 1.0);
        self.out.set(p(P::Air), gain * spec.level, frames, sr);
        let [left, right] = output else { return };

        for (from, (left, right)) in left
            .chunks_mut(SLICE)
            .zip(right.chunks_mut(SLICE))
            .enumerate()
        {
            let n = left.len();
            let dt = n as f32 / sr;
            if alive && !self.was_alive {
                // A new car: it catches, and flares up.
                self.drive.rpm = 0.45 * spec.top;
                self.drive.gear = 0;
            }
            self.was_alive = alive;
            let shifting = self.drive.shift > 0.0;
            self.drive.step(
                spec,
                dt,
                p(P::Wheel),
                p(P::Throttle),
                turbo,
                p(P::Ground),
                alive,
                &mut self.rng,
            );
            if self.drive.shift > 0.0 && !shifting {
                self.pushed += 0.9 * (0.3 + 0.7 * self.was_load);
            }
            self.turbo(spec, turbo, dt);
            if quiet {
                left.fill(0.0);
                right.fill(0.0);
                self.quiet = true;
                continue;
            }
            if self.quiet {
                self.quiet = false;
                self.out.jump();
                self.out
                    .set(p(P::Air), gain * spec.level, frames - from * SLICE, sr);
            }
            self.slice(
                spec,
                left,
                right,
                near,
                turbo,
                health,
                p(P::Doppler).clamp(0.5, 2.0),
                p(P::Horn) > 0.5 && alive,
            );
        }
    }
}

impl Engine {
    fn turbo(&mut self, s: &Spec, on: bool, dt: f32) {
        let sr = self.sr;
        if on && !self.was_turbo {
            self.kick = 0.0;
            self.kick_phase = 0.0;
        }
        if !on && self.was_turbo && self.spool > 0.25 {
            // The pressure has nowhere to go: it chatters out of the valve.
            self.vent = Fade::new(0.5 + 0.5 * self.spool, 0.75, sr);
            self.vent_time = 0.0;
            self.crackle = self.crackle.max(s.crackle * (0.5 + 0.5 * self.spool));
        }
        self.was_turbo = on;
        let time = if on { 0.42 } else { 0.55 };
        let works = s.whistle * self.drive.load * ramp(self.drive.rpm, s.idle, 0.7 * s.top);
        let want = f32::from(on).max(works);
        self.spool = settle(self.spool + (want - self.spool) * (1.0 - (-dt / time).exp()));
        self.kick += dt;
        self.vent_time += dt;
    }

    fn slice(
        &mut self,
        s: &Spec,
        left: &mut [f32],
        right: &mut [f32],
        near: f32,
        turbo: bool,
        health: f32,
        doppler: f32,
        horn: bool,
    ) {
        let sr = self.sr;
        let n = left.len();
        let dt = n as f32 / sr;
        let load = self.drive.load;
        let rpm = self.drive.rpm;
        let revs = ramp(rpm, s.idle, s.top);
        let boost = self.spool * f32::from(turbo);

        // Lifting off with hot pipes: some of the gas burns there.
        if self.was_load > 0.55 && load < 0.5 && revs > 0.35 && self.drive.shift == 0.0 {
            self.crackle = self.crackle.max(0.45 * s.crackle * revs);
        }
        self.was_load = load;
        self.crackle = settle(self.crackle * (1.0 - dt / 0.45));
        if load > 0.6 && !self.vent_alive() {
            self.crackle *= 0.9;
        }

        // How the gas leaves, now.
        let step = rpm / 120.0 / sr * doppler;
        let sigh = decay(lerp(s.sigh[0], s.sigh[1], revs.sqrt()), sr);
        let front = OnePole::k(
            (lerp(s.front[0], s.front[1], load * load) + 1800.0 * boost) * doppler,
            sr,
        );
        let hiss = s.rasp * (0.05 + 0.34 * load * (0.4 + 0.6 * revs) + 0.2 * boost);
        let push = lerp(0.5, 1.15, load) * lerp(1.0, 0.78, revs) + 0.6 * boost;
        let bite = 0.6 + 1.5 * load + 1.4 * boost;
        let uneven = lerp(0.2 * s.lope, 0.05, ramp(load + revs, 0.2, 0.9));
        let stop =
            glide(s.muffler[0], s.muffler[1], load) * (s.muffler[2] / s.muffler[1]).powf(boost);
        let muffler = SvfK::new(stop * (0.8 + 0.5 * revs), 0.75, sr);
        let boom: [SvfK; 3] = core::array::from_fn(|i| SvfK::new(s.boom[i].0, s.boom[i].1, sr));
        let back = OnePole::k(lerp(700.0, 1700.0, load), sr);
        let floor = OnePole::k(27.0, sr);
        let steady = (rpm / s.idle).min(1.0);

        let breath = [
            SvfK::new(s.intake.0 * (1.0 + 0.25 * revs), 1.7, sr),
            SvfK::new(s.intake.0 * 3.1 * (1.0 + 0.2 * revs), 1.4, sr),
            SvfK::new(1500.0 + 900.0 * revs, 0.9, sr),
        ];
        let open = load * load * s.intake.1 * near;
        let gulp = decay(0.012, sr);
        let tappet = SvfK::new(s.clatter.hz, 1.6, sr);
        let tick = decay(0.004, sr);
        let tapping = s.clatter.loud
            * lerp(s.clatter.far, 1.0, near)
            * lerp(1.0, s.clatter.pulling, load)
            * (1.0 - 0.5 * revs);

        let whine = s.whine * (700.0 + 2300.0 * self.spool * (0.85 + 0.15 * revs));
        let rush = [
            SvfK::new(whine * 0.9, 1.1, sr),
            SvfK::new(lerp(240.0, 520.0, boost), 0.8, sr),
        ];
        let whines = self.spool * self.spool * (0.35 + 0.65 * near);
        let vent_band = SvfK::new(
            glide(3000.0, 1100.0, (self.vent_time / 0.45).min(1.0)),
            0.9,
            sr,
        );
        let chatter = lerp(31.0, 17.0, (self.vent_time / 0.4).min(1.0));

        self.honk.blow(horn, &s.horn, dt);
        let bell = SvfK::new(s.horn.bell, 0.8, sr);

        for i in 0..n {
            // ── The cylinders ──
            self.cycle += step;
            let count = s.order.len();
            let due = (self.next + 1) as f32 / count as f32;
            if self.cycle >= due {
                let late = (self.cycle - due) / step.max(1.0e-9); // samples, a part
                let k = self.next;
                self.next += 1;
                if self.next == count {
                    self.next = 0;
                    self.cycle -= 1.0;
                }
                // A tired engine misses one now and then.
                let misses = health < 0.4 && self.rng.uni() < 0.3 * (0.4 - health) / 0.4;
                let mut gas = push * s.strength[k] * (1.0 + uneven * self.rng.bi()) * steady;
                if misses {
                    gas *= 0.12;
                }
                if self.crackle > 0.04 && self.rng.uni() < 0.42 * self.crackle {
                    gas += (1.4 + 1.8 * self.rng.uni()) * self.crackle.sqrt();
                }
                // Each header has its own length.
                let mut far = 2 + (k * 5) % s.headers;
                if s.loose > 0.0 {
                    far += (s.loose * self.rng.uni()) as usize;
                }
                let pipe = &mut self.pipes[s.order[k] as usize];
                let slot = (self.at + far) % AHEAD;
                pipe.coming[slot] += gas * (1.0 - late.clamp(0.0, 1.0));
                pipe.coming[(slot + AHEAD - 1) % AHEAD] += gas * late.clamp(0.0, 1.0);
                self.suck += 1.0;
                self.ticks += 1.0;
            }

            // ── The pipes ──
            let mut heard = [0.0f32; 2];
            for (b, pipe) in self.pipes.iter_mut().enumerate() {
                let slot = &mut pipe.coming[self.at];
                pipe.gas = settle(pipe.gas * sigh + *slot);
                *slot = 0.0;
                let gas = pipe.gas * (1.0 + hiss * self.rng.bi());
                let x = pipe.front.low(gas, front) * bite;
                // A steep front gets steeper on its way down the pipe.
                let x = (x + 0.35 * x * x) / (1.0 + x.abs() + 0.35 * x * x);
                let round = s.pipe[b];
                let returned = pipe.back.low(pipe.delay.read(round), back);
                pipe.delay.write(x - 0.52 * returned);
                heard[b] = pipe.delay.read(round / 2);
            }
            // The two pipes are joined halfway: each hears some of the other.
            let mixed = [
                heard[0] + s.joined * heard[1],
                heard[1] + s.joined * heard[0],
            ];
            let mut sides = [0.0f32; 2];
            for (b, pipe) in self.pipes.iter_mut().enumerate() {
                let x = pipe.floor[0].high(mixed[b], floor);
                let x = pipe.floor[1].high(x, floor);
                let first = pipe.muffler[0].run(x, &muffler).low;
                let mut y = pipe.muffler[1].run(first, &muffler).low;
                for (j, k) in boom.iter().enumerate() {
                    y += s.boom[j].2 * pipe.boom[j].run(x, k).band;
                }
                sides[b] = y;
            }
            self.at = (self.at + 1) % AHEAD;

            // ── The rest of it ──
            let noise = self.rng.bi();
            self.suck = settle(self.suck * gulp);
            let gulped = self.suck * open;
            let air = self.intake[0].run(gulped, &breath[0]).band * 0.9
                + self.intake[1]
                    .run(gulped * (1.0 + 0.5 * noise), &breath[1])
                    .band
                    * 0.45
                + self.intake[2].run(gulped * noise, &breath[2]).band * 0.22;
            self.ticks = settle(self.ticks * tick);
            let taps = self.valves.run(noise * self.ticks, &tappet).band * tapping;
            let knock = self.clunk.push(self.pushed) * 1.3;
            self.pushed = 0.0;
            let mut middle = air + taps + knock;

            if self.spool > 0.01 {
                turn(&mut self.whine[0], whine * doppler / sr);
                turn(&mut self.whine[1], whine * 1.498 * doppler / sr);
                let tone = sin1(self.whine[0]) + 0.35 * sin1(self.whine[1]);
                middle += whines * (0.012 * tone + 0.05 * self.rush[0].run(noise, &rush[0]).band);
                let beat = 0.6 + 0.4 * (self.pipes[0].gas + self.pipes[1].gas).min(1.5);
                middle += boost * 0.5 * beat * self.roar.run(noise, &rush[1]).band;
            }
            if self.kick < 0.4 {
                // The turbo comes on: a shove in the back.
                let t = self.kick + i as f32 / sr;
                turn(&mut self.kick_phase, (44.0 + 70.0 * (-t / 0.06).exp()) / sr);
                middle += 0.55 * sin1(self.kick_phase) * (t / 0.006).min(1.0) * (-t / 0.1).exp();
            }
            if self.vent.level > 0.0005 {
                let t = self.vent_time + i as f32 / sr;
                let flutter = 0.55 + 0.45 * sin1((t * chatter).fract());
                let open = (t / 0.008).min(1.0);
                middle += 0.42
                    * self.vent.step()
                    * flutter
                    * open
                    * self.vent_band.run(noise, &vent_band).band;
            }

            if self.honk.pressure > 0.0 {
                middle += 2.3 * self.honk.step(&s.horn, &bell, doppler, sr);
            }

            let wide = 0.45 * near;
            let both = 0.5 * (sides[0] + sides[1]);
            let l = lerp(both, sides[0], wide) + middle * 0.55;
            let r = lerp(both, sides[1], wide) + middle * 0.55;
            let (l, r) = self.out.run(l * LOUD, r * LOUD);
            left[i] = l;
            right[i] = r;
        }
    }

    fn vent_alive(&self) -> bool {
        self.vent.level > 0.01
    }
}

impl Honk {
    /// The air comes and goes, once a slice.
    fn blow(&mut self, on: bool, horn: &Horn, dt: f32) {
        if on && self.pressure < 0.01 {
            self.time = 0.0;
        }
        self.time += dt;
        let time = if on { horn.swell } else { 0.03 };
        self.pressure += (f32::from(on) - self.pressure) * (1.0 - (-dt / time).exp());
        if !on && self.pressure < 0.001 {
            self.pressure = 0.0;
        }
    }

    fn step(&mut self, horn: &Horn, bell: &SvfK, doppler: f32, sr: f32) -> f32 {
        let second = horn.swap > 0.0 && (self.time / horn.swap) as u32 % 2 == 1;
        let mut air = 0.0;
        for (i, (phase, hz)) in self.phase.iter_mut().zip(horn.notes).enumerate() {
            if hz <= 0.0 || (horn.swap > 0.0 && (i == 1) != second) {
                continue;
            }
            // With little air it sags; with enough the membrane slams shut each time.
            turn(phase, hz * (0.94 + 0.06 * self.pressure) * doppler / sr);
            let x = sin1(*phase);
            air += soft((0.6 + 2.2 * self.pressure) * x + 0.9 * x * x - 0.45);
        }
        let x = 0.35 * air + 1.1 * self.bell.run(air, bell).band;
        self.floor.high(x, OnePole::k(120.0, sr)) * self.pressure * 0.3 * horn.loud
    }
}

/// So that the Marlin, pulling, is at -20 dB.
const LOUD: f32 = 0.5;

dsp::worklet!(Engine);

#[cfg(test)]
mod tests {
    use super::*;
    use dsp::measure::{db, report, Report, SR};

    /// `turbo_speed` in app/src/sim/cars.c, m/s.
    const TURBO_SPEED: [f32; CARS] = [44.0, 43.0, 38.0, 52.0, 39.5, 40.5, 41.0, 35.0];

    /// Two seconds of a car at one speed, and how often it fires.
    fn at(car: usize, set: &[(P, f32)]) -> (Report, f32) {
        let mut engine = Engine::new(SR);
        let mut values: Vec<f32> = Engine::PARAMS.iter().map(|p| p.default).collect();
        values[P::Car as usize] = car as f32;
        for (p, x) in set {
            values[*p as usize] = *x;
        }
        let mut out = Vec::new();
        for _ in 0..3 * SR as usize / 128 {
            let [mut l, mut r] = [[0.0f32; 128]; 2];
            engine.process(&[], &mut [&mut l, &mut r], &Params { values: &values });
            out.extend(l.iter().zip(&r).map(|(l, r)| [*l, *r]));
        }
        let fires = engine.drive.rpm / 120.0 * SPECS[car].order.len() as f32;
        (report(&out[SR as usize..]), fires)
    }

    fn pulling(car: usize, wheel: f32) -> (Report, f32) {
        at(car, &[(P::Wheel, wheel), (P::Throttle, 1.0)])
    }

    /// How differently two sounds spread their energy, in dB from 100 to 6000 Hz.
    fn apart(a: &Report, b: &Report) -> f32 {
        let far = |i: usize| (a.bands[i] - b.bands[i]).abs();
        (far(1) + far(2) + far(3)) / 3.0
    }

    #[test]
    fn any_two_cars_can_be_told_apart_at_the_same_speed() {
        for wheel in [6.0, 14.0, 22.0] {
            let cars: Vec<_> = (0..CARS).map(|c| pulling(c, wheel)).collect();
            for (a, b) in (0..CARS).flat_map(|a| (0..a).map(move |b| (a, b))) {
                let beat = (cars[a].1 / cars[b].1).max(cars[b].1 / cars[a].1);
                let colour = apart(&cars[a].0, &cars[b].0);
                println!("{wheel} m/s, {a} and {b}: beat x{beat:.2}, colour {colour:.1} dB");
                assert!(beat > 1.12, "{wheel} m/s, {a} and {b}: beat x{beat:.2}");
                assert!(
                    beat > 1.8 || colour > 5.0,
                    "{wheel} m/s, {a} and {b}: beat x{beat:.2}, colour {colour:.1} dB"
                );
            }
        }
    }

    /// How often each car fires, pulling away through all of its gears.
    #[test]
    fn no_car_fires_as_often_as_another_at_any_speed() {
        let mut rates = [[0.0f32; 24]; CARS];
        for (s, rates) in SPECS.iter().zip(&mut rates) {
            let mut engine = Engine::new(SR);
            engine.drive = Drive::standing(s);
            for i in 0..4000 {
                let wheel = 3.0 + i as f32 * 0.006; // 3 .. 27 m/s in four seconds
                let rng = &mut engine.rng;
                let drive = &mut engine.drive;
                drive.step(s, 0.001, wheel, 1.0, false, 1.0, true, rng);
                rates[i / 167] += drive.rpm / 120.0 * s.order.len() as f32 / 167.0;
            }
        }
        for (a, b) in (0..CARS).flat_map(|a| (0..a).map(move |b| (a, b))) {
            let beats = rates[a].iter().zip(&rates[b]).map(|(x, y)| (x / y).ln());
            let mean = (beats.sum::<f32>() / 24.0).abs().exp();
            println!("{a} and {b}, all speeds: beat x{mean:.2}");
            assert!(mean > 1.4, "{a} and {b}: x{mean:.2}");
        }
    }

    #[test]
    fn every_car_pulls_coasts_and_idles() {
        for car in 0..CARS {
            let pull = pulling(car, 14.0).0;
            let coast = at(car, &[(P::Wheel, 14.0)]).0;
            let idle = at(car, &[]).0;
            assert!((-23.0..-14.0).contains(&pull.rms), "{car}: {}", pull.rms);
            assert!(pull.rms - coast.rms > 6.0, "{car}: coasting {}", coast.rms);
            assert!(pull.rms - idle.rms > 6.0, "{car}: standing {}", idle.rms);
            assert!(pull.peak < 0.0, "{car}: {}", pull.peak);
        }
    }

    #[test]
    fn the_gears_reach_as_far_as_the_car_does() {
        for (car, (s, fast)) in SPECS.iter().zip(TURBO_SPEED).enumerate() {
            let turning = fast * s.gears.last().unwrap();
            let part = turning / s.top;
            assert!((0.9..1.06).contains(&part), "{car}: {part}");
            assert!(s.gears.is_sorted_by(|a, b| a > b), "{car}");
            assert_eq!(s.order.len(), s.strength.len(), "{car}");
            assert!(s.pipe.iter().all(|p| *p <= PIPE), "{car}");
            assert!(2 + s.headers + (s.loose as usize) < AHEAD, "{car}");
        }
    }

    #[test]
    fn a_car_in_the_air_bounces_off_its_limiter_and_stays_loud() {
        for (car, s) in SPECS.iter().enumerate() {
            let mut engine = Engine::new(SR);
            engine.car = car;
            let (mut cuts, mut cut, mut open) = (0, false, 0);
            for i in 0..3000 {
                engine
                    .drive
                    .step(s, 0.001, 20.0, 1.0, false, 0.0, true, &mut engine.rng);
                if i >= 1000 {
                    cuts += i32::from(engine.drive.cut && !cut);
                    open += i32::from(!engine.drive.cut);
                }
                cut = engine.drive.cut;
            }
            assert!(cuts >= 4 && open > 600, "{car}: {cuts} times, {open} ms");
        }
    }

    #[test]
    fn a_horn_is_over_the_engine_and_ends() {
        for (car, s) in SPECS.iter().enumerate() {
            let idle = at(car, &[]).0.rms;
            let honk = at(car, &[(P::Horn, 1.0)]).0.rms;
            assert!(honk > idle + 9.0, "{car}: {idle} {honk}");
            let mut horn = Honk::default();
            horn.blow(true, &s.horn, 1.0);
            for _ in 0..600 {
                horn.blow(false, &s.horn, 0.001);
            }
            assert_eq!(horn.pressure, 0.0, "{}", db(horn.pressure));
        }
    }
}
