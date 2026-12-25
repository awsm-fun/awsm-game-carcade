//! `cargo run --release --example crane-render -- <folder>`: its parts, and then one whole run
//! as somebody hears it who stands beside the mark.

use crane::Crane;
use dsp::measure::*;

fn at(name: &str) -> usize {
    param::<Crane>(name)
}

fn main() {
    let folder = std::env::args().nth(1).unwrap_or_else(|| "renders".into());
    heading();
    let all = |name: &str, sound: Stereo| {
        save(&folder, &format!("crane-{name}"), &sound);
    };
    all(
        "warns",
        run::<Crane>(4.5, |t, v| {
            v[at("warns")] = if t < 4.0 { (t / 4.0).max(0.01) } else { 0.0 }
        }),
    );
    all("live", run::<Crane>(3.0, |_, v| v[at("live")] = 1.0));
    all(
        "holds",
        run::<Crane>(4.0, |_, v| {
            v[at("live")] = 1.0;
            v[at("holds")] = 1.0;
        }),
    );
    all("runs", run::<Crane>(3.0, |_, v| v[at("runs")] = 25.0));
    all(
        "lifts",
        run::<Crane>(3.0, |t, v| v[at("lifts")] = 20.0 * (3.0 * t).sin()),
    );
    for (name, catch) in [("grab-car", 1.0), ("grab-none", 0.0)] {
        all(
            name,
            run::<Crane>(2.0, |t, v| {
                v[at("catch")] = catch;
                v[at("grab")] = f32::from(t > 0.02);
            }),
        );
    }
    all(
        "drop",
        run::<Crane>(2.0, |t, v| v[at("drop")] = f32::from(t > 0.02)),
    );
    all(
        "run",
        run::<Crane>(9.0, |t, v| {
            let bump = |from: f32, to: f32| {
                let x = ((t - from) / (to - from)).clamp(0.0, 1.0);
                (std::f32::consts::PI * x).sin()
            };
            v[at("runs")] = 25.0 * bump(0.0, 2.5) + 30.0 * bump(3.5, 5.9);
            v[at("lifts")] = -60.0 * bump(2.6, 3.0) + 20.0 * bump(3.0, 4.3) - 18.0 * bump(5.4, 6.5);
            v[at("live")] = f32::from(t > 1.0 && t < 6.5);
            v[at("holds")] = f32::from(t > 3.0 && t < 6.5);
            v[at("catch")] = 1.0;
            v[at("grab")] = f32::from(t > 3.0);
            v[at("drop")] = f32::from(t > 6.5);
        }),
    );
    let one = cost::<Crane>(|_, v| {
        v[at("runs")] = 20.0;
        v[at("lifts")] = 10.0;
        v[at("live")] = 1.0;
        v[at("holds")] = 1.0;
    });
    println!(
        "at work: {one:.2} ms for a second of sound here, {:.1}% of a core",
        one / 10.0
    );
}
