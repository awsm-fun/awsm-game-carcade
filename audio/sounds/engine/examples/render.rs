//! `cargo run --release --example engine-render -- <folder>`: the engine at steady speeds and
//! on a drive, with what they measure.

use dsp::measure::*;
use dsp::Processor;
use engine::Engine;

#[derive(Clone, Copy)]
struct Case {
    car: f32,
    wheel: f32,
    throttle: f32,
    turbo: f32,
    ground: f32,
    alive: f32,
    health: f32,
    horn: f32,
}

const AT: Case = Case {
    car: 0.0,
    horn: 0.0,
    wheel: 0.0,
    throttle: 0.0,
    turbo: 0.0,
    ground: 1.0,
    alive: 1.0,
    health: 1.0,
};

fn put(v: &mut [f32], c: &Case) {
    for (name, x) in [
        ("car", c.car),
        ("horn", c.horn),
        ("wheel", c.wheel),
        ("throttle", c.throttle),
        ("turbo", c.turbo),
        ("ground", c.ground),
        ("alive", c.alive),
        ("health", c.health),
    ] {
        v[param::<Engine>(name)] = x;
    }
}

/// A row of cars.c.
struct Car {
    name: &'static str,
    speed: f32,
    turbo: f32,
    accel: f32,
    turbo_accel: f32,
    brake: f32,
    reverse: f32,
}

const fn car(name: &'static str, n: [f32; 6]) -> Car {
    Car {
        name,
        speed: n[0],
        turbo: n[1],
        accel: n[2],
        turbo_accel: n[3],
        brake: n[4],
        reverse: n[5],
    }
}

const CARS: [Car; 8] = [
    car("marlin", [31.0, 44.0, 19.0, 30.0, 38.0, 14.0]),
    car("zest", [31.0, 43.0, 23.0, 33.0, 44.0, 15.0]),
    car("repo", [26.0, 38.0, 14.5, 24.0, 21.0, 11.0]),
    car("comet", [36.0, 52.0, 22.0, 36.0, 42.0, 14.0]),
    car("kahuna", [27.0, 39.5, 16.5, 26.0, 27.0, 12.0]),
    car("riptide", [28.0, 40.5, 21.5, 30.0, 32.0, 14.0]),
    car("stretch", [28.5, 41.0, 16.0, 27.0, 28.0, 12.0]),
    car("mulch", [23.5, 35.0, 13.5, 23.0, 26.0, 11.0]),
];

/// A stretch of road as a player drives it: the car's speed follows its pedals.
fn lap(car: &Car, t: f32, v: &mut f32) -> Case {
    let (throttle, turbo, ground) = match t {
        t if t < 2.0 => (0.0, 0.0, 1.0), // standing
        t if t < 6.0 => (1.0, 0.0, 1.0), // pulling away
        t if t < 7.5 => (0.0, 0.0, 1.0), // off the throttle
        t if t < 9.0 => (1.0, 0.0, 1.0),
        t if t < 11.2 => (1.0, 1.0, 1.0), // turbo
        t if t < 12.5 => (0.0, 0.0, 1.0),
        t if t < 13.3 => (1.0, 0.0, 1.0),
        t if t < 14.2 => (1.0, 0.0, 0.0), // a jump
        t if t < 16.0 => (1.0, 0.0, 1.0),
        t if t < 17.5 => (-1.0, 0.0, 1.0), // braking
        t if t < 19.0 => (0.0, 0.0, 1.0),
        t if t < 21.0 => (-1.0, 0.0, 1.0), // backwards
        _ => (0.0, 0.0, 1.0),
    };
    // cars.c and drive.c, roughly.
    let (top, pull) = if turbo > 0.0 {
        (car.turbo, car.turbo_accel)
    } else {
        (car.speed, car.accel)
    };
    let a = if ground < 0.5 {
        0.0
    } else if throttle > 0.0 {
        (pull * (1.0 - (*v / top).max(0.0).powi(3))).max(-5.0)
    } else if throttle < 0.0 {
        if *v > 1.0 {
            -car.brake
        } else {
            -15.0 * (1.0 + *v / car.reverse)
        }
    } else {
        -2.2 * v.signum() * (v.abs() > 0.1) as i32 as f32
    };
    *v += a * 128.0 / SR;
    Case {
        wheel: *v + 6.8 * turbo,
        throttle,
        turbo,
        ground,
        ..AT
    }
}

fn main() {
    let folder = std::env::args().nth(1).unwrap_or_else(|| "renders".into());
    heading();
    for (index, car) in CARS.iter().enumerate() {
        let at = Case {
            car: index as f32,
            ..AT
        };
        let steady = |name: &str, c: Case| {
            let s = run::<Engine>(3.0, |_, v| put(v, &c));
            save(
                &folder,
                &format!("engine-{}-{name}", car.name),
                &s[SR as usize..],
            );
        };
        steady("idle", at);
        for v in [6.0, 14.0, 22.0, 30.0] {
            let pull = Case {
                wheel: v,
                throttle: 1.0,
                ..at
            };
            steady(&format!("pull-{v:02}"), pull);
            steady(&format!("coast-{v:02}"), Case { wheel: v, ..at });
        }
        let turbo = Case {
            wheel: 0.9 * car.turbo,
            throttle: 1.0,
            turbo: 1.0,
            ..at
        };
        steady("turbo", turbo);
        let hurt = Case {
            wheel: 14.0,
            throttle: 1.0,
            health: 0.1,
            ..at
        };
        steady("hurt-14", hurt);
        let air = Case {
            wheel: 20.0,
            throttle: 1.0,
            ground: 0.0,
            ..at
        };
        steady("air", air);

        let mut v = 0.0;
        let s = run::<Engine>(23.0, |t, p| {
            let now = lap(car, t, &mut v);
            put(p, &Case { car: at.car, ..now });
        });
        save(&folder, &format!("engine-{}-lap", car.name), &s);
        let s = run::<Engine>(5.0, |t, p| {
            let now = Case {
                alive: if t > 1.0 && t < 3.0 { 0.0 } else { 1.0 },
                wheel: if t < 1.0 { 15.0 } else { 0.0 },
                ..at
            };
            put(p, &now);
        });
        save(
            &folder,
            &format!("engine-{}-wrecked-and-back", car.name),
            &s,
        );
        let s = run::<Engine>(3.0, |t, p| {
            let honks = (0.3..0.45).contains(&t) || (0.7..2.0).contains(&t);
            let horn = if honks { 1.0 } else { 0.0 };
            put(p, &Case { horn, ..at });
        });
        save(&folder, &format!("engine-{}-horn", car.name), &s);

        let one = cost::<Engine>(|_, p| {
            let now = Case { horn: 1.0, ..turbo };
            put(p, &now);
        });
        println!(
            "one voice, with turbo and horn: {one:.2} ms for a second of sound here, {:.1}% of a core\n",
            one / 10.0
        );
    }
    assert!(Engine::PARAMS.len() <= 32);
}
