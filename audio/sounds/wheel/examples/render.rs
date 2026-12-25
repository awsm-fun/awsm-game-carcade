//! `cargo run --release --example wheel-render -- <folder>`: each thing the wheel does, and
//! then all of it as in a match.

use dsp::measure::*;
use wheel::Wheel;

fn at(name: &str) -> usize {
    param::<Wheel>(name)
}

/// One of the things that happen to it once.
fn once(seconds: f32, what: &str, number: &str, value: f32) -> Stereo {
    run::<Wheel>(seconds, |t, v| {
        v[at(number)] = value;
        v[at(what)] = if t > 0.02 { 1.0 } else { 0.0 };
    })
}

/// How fast it rolls at `t`: 5.5 m/s² up to 14.5, as in the game.
fn speed(t: f32, from: f32) -> f32 {
    if t < 0.0 {
        0.0
    } else {
        (from + 5.5 * t).min(14.5)
    }
}

fn main() {
    let folder = std::env::args().nth(1).unwrap_or_else(|| "renders".into());
    heading();
    let all = |name: &str, sound: Stereo| {
        save(&folder, &format!("wheel-{name}"), &sound);
    };
    for left in [1.0, 0.5, 0.05] {
        let name = format!("ping-{:03}", (left * 100.0) as u32);
        all(&name, once(1.0, "ping", "left", left));
    }
    // Three seconds of the gun, ten a second.
    all(
        "pings",
        run::<Wheel>(4.0, |t, v| {
            let shots = (t * 10.0).floor().min(30.0);
            v[at("left")] = 1.0 - shots / 31.0;
            v[at("ping")] = shots;
        }),
    );
    all("groan", once(3.5, "groan", "lasts", 1.33));
    for force in [4.5, 9.0, 15.0] {
        all(
            &format!("land-{force:04.1}"),
            once(3.5, "land", "force", force),
        );
    }
    all("crash", once(3.5, "crash", "force", 14.5));
    all("splash", once(5.0, "splash", "force", 9.0));
    for fast in [4.0, 8.0, 14.5] {
        all(
            &format!("rolls-{fast:04.1}"),
            run::<Wheel>(6.0, |_, v| v[at("rolls")] = fast),
        );
    }
    // Falls, lands, rolls out, hits the ramp, rolls back and off the pier.
    all(
        "all-of-it",
        run::<Wheel>(22.0, |t, v| {
            let since = |when: f32| if t > when { 1.0 } else { 0.0 };
            v[at("groan")] = since(0.1);
            v[at("land")] = since(2.3) + since(2.85);
            v[at("crash")] = since(7.6);
            v[at("splash")] = since(16.5);
            v[at("force")] = match t {
                t if t < 2.6 => 15.0,
                t if t < 4.0 => 4.5,
                t if t < 9.0 => 14.5,
                _ => 9.0,
            };
            v[at("rolls")] = match t {
                t if t < 2.85 || t > 16.5 => 0.0,
                t if t < 7.6 => speed(t - 2.85, 3.0),
                _ => speed(t - 8.0, 0.0),
            };
        }),
    );
    let one = cost::<Wheel>(|t, v| {
        v[at("rolls")] = 14.5;
        v[at("land")] = 1.0 + t.floor();
    });
    println!(
        "rolling and landing: {one:.2} ms for a second of sound here, {:.1}% of a core",
        one / 10.0
    );
}
