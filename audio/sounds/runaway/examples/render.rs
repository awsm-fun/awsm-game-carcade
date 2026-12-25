//! `cargo run --release --example runaway-render -- <folder>`: its parts, and then a whole
//! attack, as somebody hears it who stands in the way and jumps aside.

use dsp::measure::*;
use runaway::Runaway;

fn at(name: &str) -> usize {
    param::<Runaway>(name)
}

fn main() {
    let folder = std::env::args().nth(1).unwrap_or_else(|| "renders".into());
    heading();
    let all = |name: &str, sound: Stereo| {
        save(&folder, &format!("runaway-{name}"), &sound);
    };
    for (name, speed, worn) in [
        ("hunts", 12.0, 0.0),
        ("hurries", 20.0, 0.0),
        ("worn", 12.0, 2.0),
    ] {
        all(
            name,
            run::<Runaway>(4.0, |_, v| {
                v[at("rolls")] = speed;
                v[at("worn")] = worn;
            }),
        );
    }
    all(
        "horn",
        run::<Runaway>(2.0, |t, v| v[at("locks")] = f32::from(t < 0.6)),
    );
    all(
        "charge",
        run::<Runaway>(2.0, |_, v| {
            v[at("rolls")] = 28.0;
            v[at("charges")] = 1.0;
        }),
    );
    all("slam", run::<Runaway>(4.0, |_, v| v[at("slam")] = 1.0));
    all(
        "sign",
        run::<Runaway>(4.0, |_, v| {
            v[at("slam")] = 1.0;
            v[at("hurt")] = 1.0;
        }),
    );
    all("falls", run::<Runaway>(6.0, |_, v| v[at("falls")] = 1.0));
    // It hunts from 40 m, sees you 20 m away, locks, and comes past you into a sign.
    all(
        "attack",
        run::<Runaway>(11.0, |t, v| {
            let charge = (t - 4.7).clamp(0.0, 1.1);
            let along = match t {
                t if t < 3.5 => -44.0 + 7.0 * t,
                _ => (-19.5 + 28.0 * (charge - 0.2).max(0.0) + 14.0 * charge.min(0.2)).min(9.0),
            };
            let comes = (4.7..5.85).contains(&t);
            let far = (along * along + 9.0).sqrt();
            let speed = match t {
                t if t < 3.5 => 12.0,
                _ if comes => (70.0 * charge).min(28.0),
                t if (7.5..8.5).contains(&t) => 6.0,
                _ => 0.0,
            };
            v[at("rolls")] = speed;
            v[at("looks")] = f32::from((3.5..4.1).contains(&t));
            v[at("locks")] = f32::from((4.1..4.7).contains(&t));
            v[at("charges")] = f32::from(comes);
            v[at("slam")] = f32::from(t >= 5.85);
            v[at("hurt")] = f32::from(t >= 5.85);
            v[at("worn")] = f32::from(t >= 5.85);
            let away = if t < 6.0 { speed * along / far } else { 0.0 };
            v[at("doppler")] = 343.0 / (343.0 + away);
            v[at("air")] = far / 160.0;
            v[at("gain")] = 24.0 / (24.0 + far);
        }),
    );
    let one = cost::<Runaway>(|_, v| {
        v[at("rolls")] = 28.0;
        v[at("charges")] = 1.0;
    });
    println!(
        "charging: {one:.2} ms for a second of sound here, {:.1}% of a core",
        0.1 * one
    );
}
