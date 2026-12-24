//! `cargo run --release --example water-render -- <folder>`: a wave as long as the game's, a
//! whirlpool until it bursts, and a wave that runs over somebody who stands 15 m away.

use dsp::measure::*;
use water::Water;

fn at(name: &str) -> usize {
    param::<Water>(name)
}

fn main() {
    let folder = std::env::args().nth(1).unwrap_or_else(|| "renders".into());
    heading();
    let all = |name: &str, sound: Stereo| {
        save(&folder, &format!("water-{name}"), &sound);
    };
    all(
        "wave",
        run::<Water>(3.0, |t, v| v[at("wave")] = f32::from(t < 1.3)),
    );
    all(
        "pool",
        run::<Water>(2.5, |t, v| {
            v[at("pool")] = if t < 1.9 { 0.01 + t / 1.95 } else { 0.0 };
        }),
    );
    all(
        "wave-passes",
        run::<Water>(3.0, |t, v| {
            let far = (15.0 - 25.0 * t).abs();
            v[at("wave")] = f32::from(t < 1.3);
            v[at("air")] = far / 160.0;
            v[at("gain")] = 12.0 / (12.0 + far);
        }),
    );
    let one = cost::<Water>(|_, v| {
        v[at("wave")] = 1.0;
        v[at("pool")] = 0.8;
    });
    println!(
        "both at once: {one:.2} ms for a second of sound here, {:.1}% of a core",
        one / 10.0
    );
}
