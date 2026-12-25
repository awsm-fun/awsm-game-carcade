//! `cargo run --release --example place-render -- <folder>`: a minute on the pier, one in the
//! street at night, one in the dock and two in the swamp, and what people think.

use dsp::measure::*;
use place::Place;

fn main() {
    let folder = std::env::args().nth(1).unwrap_or_else(|| "renders".into());
    heading();
    save(
        &folder,
        "place-sea",
        &run::<Place>(30.0, |_, v| v[param::<Place>("gulls")] = 0.0),
    );
    save(
        &folder,
        "place-pier",
        &run::<Place>(60.0, |t, v| {
            v[param::<Place>("sea")] = 0.5 + 0.5 * (t * 0.2).sin();
            v[param::<Place>("turn")] = (t * 0.1).sin();
        }),
    );
    save(
        &folder,
        "place-street",
        &run::<Place>(60.0, |t, v| {
            v[param::<Place>("where")] = 1.0;
            v[param::<Place>("turn")] = (t * 0.1).sin();
        }),
    );
    save(
        &folder,
        "place-dock",
        &run::<Place>(60.0, |t, v| {
            v[param::<Place>("where")] = 2.0;
            v[param::<Place>("turn")] = (t * 0.1).sin();
        }),
    );
    // On its own, without the sea, and for a second of silence before it.
    for (name, joy, much) in [
        ("cheer", 1.0, 0.6),
        ("cheer-most", 1.0, 1.0),
        ("sigh", 0.0, 0.7),
    ] {
        save(
            &folder,
            &format!("place-{name}"),
            &run::<Place>(6.0, |t, v| {
                v[param::<Place>("where")] = 1.0;
                v[param::<Place>("joy")] = joy;
                v[param::<Place>("much")] = much;
                v[param::<Place>("trigger")] = if t > 1.0 { 1.0 } else { 0.0 };
            }),
        );
    }
    for (name, under) in [("swamp", 0.0), ("hull", 1.0)] {
        save(
            &folder,
            &format!("place-{name}"),
            &run::<Place>(60.0, |t, v| {
                v[param::<Place>("where")] = 3.0;
                v[param::<Place>("under")] = under;
                // Announced after half a minute.
                let wind = if (30.0..45.0).contains(&t) { 0.6 } else { 0.0 };
                v[param::<Place>("wind")] = wind;
                v[param::<Place>("rain")] = 0.35 + wind;
            }),
        );
    }
    let one = cost::<Place>(|_, _| {});
    let cheers = cost::<Place>(|t, v| v[param::<Place>("trigger")] = 1.0 + t.floor());
    println!("with everybody cheering: {cheers:.2} ms");
    println!(
        "the swamp: {:.2} ms",
        cost::<Place>(|_, v| v[param::<Place>("where")] = 3.0)
    );
    println!(
        "one voice: {one:.2} ms for a second of sound here, {:.1}% of a core",
        one / 10.0
    );
}
