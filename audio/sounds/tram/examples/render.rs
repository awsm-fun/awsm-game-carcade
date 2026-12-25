//! `cargo run --release --example tram-render -- <folder>`: its parts, and then the tram as it
//! passes 5 m from somebody who stands there.

use dsp::measure::*;
use tram::Tram;

fn at(name: &str) -> usize {
    param::<Tram>(name)
}

const SPEED: f32 = 24.0;

fn main() {
    let folder = std::env::args().nth(1).unwrap_or_else(|| "renders".into());
    heading();
    let all = |name: &str, sound: Stereo| {
        save(&folder, &format!("tram-{name}"), &sound);
    };
    all(
        "bell",
        run::<Tram>(4.0, |t, v| {
            v[at("bell")] = 1.0;
            v[at("into")] = t - 4.0;
        }),
    );
    all("rails", run::<Tram>(4.0, |t, v| v[at("comes")] = 0.25 * t));
    all(
        "rolls",
        run::<Tram>(6.0, |t, v| {
            v[at("rolls")] = SPEED;
            v[at("into")] = t;
        }),
    );
    // Four seconds of warning, then it comes in 60 m away, is 24 m long, and goes.
    all(
        "passes",
        run::<Tram>(13.0, |t, v| {
            let nose = SPEED * (t - 4.5) - 60.0;
            let x = if nose < 0.0 {
                nose.max(-60.0)
            } else {
                (nose - 24.0).max(0.0)
            };
            let far = (x * x + 25.0).sqrt();
            let away = SPEED * x / far;
            v[at("bell")] = f32::from(t > 0.5 && t < 4.5);
            v[at("into")] = t - 4.5;
            v[at("comes")] = ((t - 0.5) / 4.0).clamp(0.0, 1.0);
            v[at("rolls")] = if t > 4.5 && x < 90.0 { SPEED } else { 0.0 };
            v[at("doppler")] = 343.0 / (343.0 + away);
            v[at("air")] = far / 160.0;
            v[at("gain")] = 24.0 / (24.0 + far);
        }),
    );
    let one = cost::<Tram>(|_, v| {
        v[at("rolls")] = SPEED;
        v[at("comes")] = 1.0;
    });
    println!(
        "rolling: {one:.2} ms for a second of sound here, {:.1}% of a core",
        one / 10.0
    );
}
