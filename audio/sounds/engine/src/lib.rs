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
//! Aims, Marlin, at a gain of 1:
//! * pulling: -20 dB rms, middle of the energy 250 .. 700 Hz, under -20 dB above 1600 Hz
//! * coasting at the same speed: 7 .. 12 dB quieter, and darker
//! * turbo: 3 .. 5 dB over pulling, brighter; standing: 10 .. 14 dB under pulling
//! * no steady tone above 1600 Hz louder than -45 dB: you hear this for five minutes

use dsp::*;

/// What makes one engine different from another. A new car is a new entry in
/// [`SPECS`], in the order of `CAR_*` in app/src/sim/cars.h.
struct Spec {
    /// Which pipe each firing goes to (0 or 1), in firing order. Two turns of the crank.
    order: &'static [u8],
    /// How strong each firing is: no two cylinders are the same.
    strength: &'static [f32],
    idle: f32, // rpm
    top: f32,
    /// How many rpm the converter lets it rev above the wheels, pulling away.
    slip: f32,
    /// rpm for each m/s of wheel, in each gear.
    gears: &'static [f32],
    /// Samples at 48 kHz: from the engine to the end of the pipe and back.
    pipe: [usize; 2],
    /// The muffler: where it stops letting through, coasting, pulling and with turbo.
    muffler: [f32; 3],
    /// What the body and the mufflers hum along with: Hz, how sharply, how loud.
    boom: [(f32, f32, f32); 3],
    intake: (f32, f32), // Hz, how loud
    /// How uneven it runs, standing.
    lope: f32,
    level: f32,
}

const SPECS: [Spec; 1] = [
    // Marlin: a big old V8 (1-8-4-3-6-5-7-2, odd numbers on the left), an automatic with
    // three long gears, and mufflers that have seen better days.
    Spec {
        order: &[0, 1, 1, 0, 1, 0, 0, 1],
        strength: &[1.0, 0.86, 1.12, 0.94, 1.18, 0.82, 1.04, 0.9],
        idle: 620.0,
        top: 5200.0,
        slip: 1500.0,
        gears: &[430.0, 250.0, 118.0],
        pipe: [588, 540],
        muffler: [560.0, 1250.0, 2600.0],
        boom: [(84.0, 2.0, 0.65), (172.0, 1.7, 0.5), (365.0, 1.6, 0.45)],
        intake: (215.0, 0.55),
        lope: 1.0,
        level: 1.0,
    },
];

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
                self.shift = lerp(0.24, 0.15, pull);
                self.since = 0.0;
            } else if turning < down && self.gear > 0 && self.since > 0.5 {
                self.gear -= 1;
                self.shift = 0.12;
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
        if !alive {
            want = 0.0;
        }
        let time = match (alive, self.shift > 0.0, ground < 0.4) {
            (false, _, _) => 0.35,
            (_, true, _) => 0.07,
            (_, _, true) => 0.22,
            _ => 0.06,
        };
        self.rpm += (want - self.rpm) * (1.0 - (-dt / time).exp());
        self.cut = if self.cut {
            self.rpm > 0.965 * s.top
        } else {
            self.rpm > s.top
        };
        self.rpm = settle(self.rpm.clamp(0.0, 1.06 * s.top));

        // Load: the gas that burns. Standing it needs a little; coasting it gets none.
        let standing = 0.24 * (1.0 - ramp(self.rpm, s.idle, 2.0 * s.idle));
        let mut load = standing.max(0.05).max(pull);
        if self.shift > 0.0 {
            load *= 0.55;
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
    out: Out,
    quiet: bool,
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
            rng: Rng::new(0x3a61),
            drive: Drive {
                rpm: SPECS[0].idle,
                gear: 0,
                shift: 0.0,
                since: 1.0,
                load: 0.2,
                hunt: 0.0,
                cut: false,
            },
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
            out: Out::default(),
            quiet: false,
        }
    }

    fn process(&mut self, _input: &[&[f32]], output: &mut [&mut [f32]], params: &Params) {
        let p = |i: P| params.get(i as usize);
        let spec = &SPECS[(p(P::Car).max(0.0) as usize).min(SPECS.len() - 1)];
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
            self.turbo(turbo, dt);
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
            );
        }
    }
}

impl Engine {
    fn turbo(&mut self, on: bool, dt: f32) {
        let sr = self.sr;
        if on && !self.was_turbo {
            self.kick = 0.0;
            self.kick_phase = 0.0;
        }
        if !on && self.was_turbo && self.spool > 0.25 {
            // The pressure has nowhere to go: it chatters out of the valve.
            self.vent = Fade::new(0.5 + 0.5 * self.spool, 0.75, sr);
            self.vent_time = 0.0;
            self.crackle = self.crackle.max(0.5 + 0.5 * self.spool);
        }
        self.was_turbo = on;
        let time = if on { 0.42 } else { 0.55 };
        self.spool = settle(self.spool + (f32::from(on) - self.spool) * (1.0 - (-dt / time).exp()));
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
            self.crackle = self.crackle.max(0.45 * revs);
        }
        self.was_load = load;
        self.crackle = settle(self.crackle * (1.0 - dt / 0.45));
        if load > 0.6 && !self.vent_alive() {
            self.crackle *= 0.9;
        }

        // How the gas leaves, now.
        let step = rpm / 120.0 / sr * doppler;
        let sigh = decay(lerp(0.024, 0.0085, revs.sqrt()), sr);
        let front = OnePole::k(
            (lerp(620.0, 2600.0, load * load) + 1800.0 * boost) * doppler,
            sr,
        );
        let hiss = 0.05 + 0.34 * load * (0.4 + 0.6 * revs) + 0.2 * boost;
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
        let tappet = SvfK::new(2900.0, 1.6, sr);
        let tick = decay(0.004, sr);
        let tapping = 0.035 * near * (1.0 - 0.75 * load) * (1.0 - 0.5 * revs);

        let whine = 700.0 + 2300.0 * self.spool * (0.85 + 0.15 * revs);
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
                let far = 2 + (k * 5) % 17;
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
            let mixed = [heard[0] + 0.32 * heard[1], heard[1] + 0.32 * heard[0]];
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

/// So that the Marlin, pulling, is at -20 dB.
const LOUD: f32 = 0.5;

dsp::worklet!(Engine);
