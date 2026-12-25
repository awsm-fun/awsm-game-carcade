//! `cargo run --release --example place-render -- <folder>`: a minute on the pier, one in the
//! street at night and one in the dock.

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
    let one = cost::<Place>(|_, _| {});
    println!(
        "one voice: {one:.2} ms for a second of sound here, {:.1}% of a core",
        one / 10.0
    );
}
