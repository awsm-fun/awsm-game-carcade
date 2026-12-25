//! `cargo run --release --example storm-render -- <folder>`: a whole storm, the lightning on you and
//! on somebody else, and where it strikes.

use dsp::measure::*;
use storm::Storm;

fn at(name: &str) -> usize {
    param::<Storm>(name)
}

/// As the match tells it: four seconds announced, eleven of wind.
fn wind(t: f32, v: &mut [f32]) {
    v[at("wind")] = match t {
        t if t < 1.0 => 0.0,
        t if t < 5.0 => 0.15 + 0.35 * (t - 1.0) / 4.0,
        t if t < 16.0 => 1.0,
        _ => 0.0,
    };
    v[at("howls")] = f32::from((5.0..16.0).contains(&t));
}

fn main() {
    let folder = std::env::args().nth(1).unwrap_or_else(|| "renders".into());
    heading();
    let blows = run::<Storm>(22.0, wind);
    save(&folder, "storm-wind", &blows);
    let part = |from: f32, to: f32| &blows[(from * SR) as usize..(to * SR) as usize];
    save(&folder, "storm-wind-announced", part(1.0, 5.0));
    save(&folder, "storm-wind-blowing", part(7.0, 16.0));
    save(
        &folder,
        "storm-wind-jumps",
        &run::<Storm>(12.0, |_, v| {
            v[at("wind")] = 1.0;
            v[at("howls")] = 1.0;
            v[at("carries")] = 1.0;
        }),
    );
    for (name, mine) in [("mine", 1.0), ("theirs", 0.0)] {
        save(
            &folder,
            &format!("storm-charge-{name}"),
            &run::<Storm>(3.5, |t, v| {
                v[at("charge")] = if t < 3.0 { (t / 3.0).max(0.01) } else { 0.0 };
                v[at("mine")] = mine;
            }),
        );
    }
    for (name, mast, air) in [("near", 0.0, 0.0), ("far", 0.0, 0.6), ("tower", 1.0, 0.4)] {
        save(
            &folder,
            &format!("storm-strike-{name}"),
            &run::<Storm>(7.0, |t, v| {
                v[at("strike")] = f32::from(t > 0.2);
                v[at("mast")] = mast;
                v[at("air")] = air;
            }),
        );
    }
    println!(
        "a second of wind: {:.2} ms, of all of it: {:.2} ms",
        cost::<Storm>(wind),
        cost::<Storm>(|t, v| {
            wind(6.0, v);
            v[at("charge")] = 0.5;
            v[at("mine")] = 1.0;
            v[at("strike")] = 1.0 + t.floor();
        })
    );
}
