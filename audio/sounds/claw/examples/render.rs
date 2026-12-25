//! `cargo run --release --example claw-render -- <folder>`: its parts, and then a round of it:
//! it comes, warns, strikes, carries a car away and drops it.

use claw::Claw;
use dsp::measure::*;

fn at(name: &str) -> usize {
    param::<Claw>(name)
}

fn main() {
    let folder = std::env::args().nth(1).unwrap_or_else(|| "renders".into());
    heading();
    let all = |name: &str, sound: Stereo| {
        save(&folder, &format!("claw-{name}"), &sound);
    };
    let runs = |worn: f32| {
        run::<Claw>(4.0, |t, v| {
            v[at("runs")] = if t < 3.0 { 18.0 + 3.0 * worn } else { 0.0 };
            v[at("worn")] = worn;
        })
    };
    all("runs", runs(0.0));
    all("runs-broken", runs(2.0));
    all(
        "warns",
        run::<Claw>(0.9, |t, v| v[at("warn")] = (t / 0.9).max(0.01)),
    );
    let hit = |name: &'static str, worn: f32| {
        run::<Claw>(3.5, |t, v| {
            v[at("worn")] = worn;
            v[at(name)] = f32::from(t > 0.01);
        })
    };
    all("slam", hit("slam", 0.0));
    all(
        "catch",
        run::<Claw>(3.0, |t, v| {
            v[at("slam")] = f32::from(t > 0.01);
            v[at("catch")] = f32::from(t > 0.01);
        }),
    );
    all("drop", hit("drop", 0.0));
    all("press-1", hit("press", 1.0));
    all("press-3", hit("press", 3.0));
    all("tilt", hit("tilt", 3.0));
    let lift = |load: f32| {
        run::<Claw>(1.0, |t, v| {
            v[at("lifts")] = if t < 0.8 { 9.0 } else { 0.0 };
            v[at("load")] = load;
        })
    };
    all("lifts", lift(0.0));
    all("lifts-a-car", lift(1.0));
    all(
        "round",
        run::<Claw>(7.0, |t, v| {
            v[at("runs")] = match t {
                t if t < 2.0 => 18.0,
                t if (3.7..5.4).contains(&t) => 24.0,
                t if t > 5.7 => 18.0,
                _ => 0.0,
            };
            v[at("warn")] = if (2.0..2.9).contains(&t) {
                ((t - 2.0) / 0.9).max(0.01)
            } else {
                0.0
            };
            v[at("lifts")] = match t {
                t if (2.77..2.9).contains(&t) => -56.0,
                t if (3.0..3.67).contains(&t) => 11.0,
                _ => 0.0,
            };
            v[at("load")] = f32::from((2.9..5.4).contains(&t));
            v[at("slam")] = f32::from(t > 2.9);
            v[at("catch")] = f32::from(t > 2.9);
            v[at("drop")] = f32::from(t > 5.4);
        }),
    );
    let one = cost::<Claw>(|_, v| {
        v[at("runs")] = 24.0;
        v[at("lifts")] = 9.0;
        v[at("load")] = 1.0;
    });
    println!(
        "all of it: {one:.2} ms for a second of sound here, {:.1}% of a core",
        one / 10.0
    );
}
