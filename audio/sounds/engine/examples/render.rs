//! `cargo run --release --example engine-render -- <folder>`: the engine at steady speeds and
//! on a drive, with what they measure.

use dsp::measure::*;
use dsp::Processor;
use engine::Engine;

struct Case {
    wheel: f32,
    throttle: f32,
    turbo: f32,
    ground: f32,
    alive: f32,
    health: f32,
}

const AT: Case = Case {
    wheel: 0.0,
    throttle: 0.0,
    turbo: 0.0,
    ground: 1.0,
    alive: 1.0,
    health: 1.0,
};

fn put(v: &mut [f32], c: &Case) {
    for (name, x) in [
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

/// A stretch of road as a player drives it: the car's speed follows its pedals.
fn lap(t: f32, v: &mut f32) -> Case {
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
        (44.0, 30.0)
    } else {
        (31.0, 19.0)
    };
    let a = if ground < 0.5 {
        0.0
    } else if throttle > 0.0 {
        (pull * (1.0 - (*v / top).max(0.0).powi(3))).max(-5.0)
    } else if throttle < 0.0 {
        if *v > 1.0 {
            -38.0
        } else {
            -15.0 * (1.0 + *v / 14.0)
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
    let steady = |name: &str, c: Case| {
        let s = run::<Engine>(3.0, |_, v| put(v, &c));
        save(&folder, name, &s[SR as usize..]);
    };
    steady("engine-idle", AT);
    for v in [6.0, 14.0, 22.0, 30.0] {
        steady(
            &format!("engine-pull-{v:02}"),
            Case {
                wheel: v,
                throttle: 1.0,
                ..AT
            },
        );
        steady(&format!("engine-coast-{v:02}"), Case { wheel: v, ..AT });
    }
    steady(
        "engine-turbo-40",
        Case {
            wheel: 46.0,
            throttle: 1.0,
            turbo: 1.0,
            ..AT
        },
    );
    steady(
        "engine-hurt-14",
        Case {
            wheel: 14.0,
            throttle: 1.0,
            health: 0.1,
            ..AT
        },
    );
    steady(
        "engine-air",
        Case {
            wheel: 20.0,
            throttle: 1.0,
            ground: 0.0,
            ..AT
        },
    );

    let mut v = 0.0;
    let s = run::<Engine>(23.0, |t, p| put(p, &lap(t, &mut v)));
    save(&folder, "engine-lap", &s);
    let s = run::<Engine>(5.0, |t, p| {
        put(
            p,
            &Case {
                alive: if t > 1.0 && t < 3.0 { 0.0 } else { 1.0 },
                wheel: if t < 1.0 { 15.0 } else { 0.0 },
                ..AT
            },
        )
    });
    save(&folder, "engine-wrecked-and-back", &s);

    let one = cost::<Engine>(|_, p| {
        put(
            p,
            &Case {
                wheel: 46.0,
                throttle: 1.0,
                turbo: 1.0,
                ..AT
            },
        )
    });
    println!(
        "one voice: {one:.2} ms for a second of sound here, {:.1}% of a core",
        one / 10.0
    );
    assert!(Engine::PARAMS.len() <= 32);
}
