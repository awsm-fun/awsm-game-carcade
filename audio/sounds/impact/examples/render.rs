//! `cargo run --release --example impact-render -- <folder>`: every blow, three times harder
//! each time.

use dsp::measure::*;
use impact::Impact;

fn hit(kind: usize, speed: f32) -> Stereo {
    run::<Impact>(2.4, |t, v| {
        v[param::<Impact>("trigger")] = if t > 0.02 { 1.0 } else { 0.0 };
        v[param::<Impact>("kind")] = kind as f32;
        v[param::<Impact>("speed")] = speed;
    })
}

fn main() {
    let folder = std::env::args().nth(1).unwrap_or_else(|| "renders".into());
    heading();
    let kinds = [
        "wood", "concrete", "metal", "sand", "car", "crate", "barrel", "ball", "bin", "panel",
        "bumper", "tyre", "bullet", "chip",
    ];
    for (kind, name) in kinds.iter().enumerate() {
        for speed in [2.0, 6.0, 16.0] {
            if kind >= 12 && speed != 6.0 {
                continue;
            }
            save(
                &folder,
                &format!("impact-{name}-{speed:02}"),
                &hit(kind, speed),
            );
        }
    }
    let one = cost::<Impact>(|t, v| {
        v[param::<Impact>("trigger")] = 1.0 + t.floor();
        v[param::<Impact>("speed")] = 18.0;
    });
    println!(
        "one voice, crashing: {one:.2} ms for a second of sound here, {:.1}% of a core",
        one / 10.0
    );
}
