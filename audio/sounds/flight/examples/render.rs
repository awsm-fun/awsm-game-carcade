//! `cargo run --release --example flight-render -- <folder>`: each of them close by, and flying
//! past.

use dsp::measure::*;
use flight::Flight;

fn main() {
    let folder = std::env::args().nth(1).unwrap_or_else(|| "renders".into());
    heading();
    for (kind, name, speed) in [
        (0, "rocket", 55.0f32),
        (1, "seeker", 34.0),
        (2, "pinball", 38.0),
        (3, "remote", 40.0),
        (4, "skyrocket", 40.0),
        (5, "pip", 25.0),
        (6, "hook", 80.0),
        (7, "fire", 0.0),
    ] {
        save(
            &folder,
            &format!("flight-{name}"),
            &run::<Flight>(2.0, |t, v| {
                v[param::<Flight>("kind")] = kind as f32;
                v[param::<Flight>("live")] = if t < 1.8 { 1.0 } else { 0.0 };
                v[param::<Flight>("close")] = t / 1.8;
            }),
        );
        save(
            &folder,
            &format!("flight-{name}-past"),
            &run::<Flight>(3.0, |t, v| {
                let along = speed * (t - 1.5);
                let far = along.hypot(4.0);
                v[param::<Flight>("kind")] = kind as f32;
                v[param::<Flight>("live")] = 1.0;
                v[param::<Flight>("doppler")] = 343.0 / (343.0 + speed * along / far);
                v[param::<Flight>("air")] = far / 120.0;
                v[param::<Flight>("gain")] = 6.0 / (6.0 + far);
            }),
        );
    }
    let one = cost::<Flight>(|_, v| v[param::<Flight>("live")] = 1.0);
    println!(
        "one rocket: {one:.2} ms for a second of sound here, {:.1}% of a core",
        one / 10.0
    );
}
