//! `cargo run --release --example interface-render -- <folder>`: all it can say.

use dsp::measure::*;
use interface::Interface;

fn main() {
    let folder = std::env::args().nth(1).unwrap_or_else(|| "renders".into());
    heading();
    let kinds = [
        "count", "go", "points", "wrecked", "hot", "low", "threat", "move", "choose", "back",
        "won", "lost", "tick", "lead",
    ];
    for (kind, name) in kinds.iter().enumerate() {
        save(
            &folder,
            &format!("interface-{name}"),
            &run::<Interface>(2.0, |t, v| {
                v[param::<Interface>("trigger")] = if t > 0.02 { 1.0 } else { 0.0 };
                v[param::<Interface>("kind")] = kind as f32;
                v[param::<Interface>("power")] = 3.0;
            }),
        );
    }
    let one = cost::<Interface>(|t, v| {
        v[param::<Interface>("trigger")] = 1.0 + t.floor();
        v[param::<Interface>("kind")] = 10.0;
    });
    println!(
        "one voice, winning: {one:.2} ms for a second of sound here, {:.1}% of a core",
        one / 10.0
    );
}
