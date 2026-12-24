//! `cargo run --release --example music-render -- <folder>`: the title, a match with its last
//! minute, and what happens to it in a pause and under a blow.

use dsp::measure::*;
use music::Music;

fn put(v: &mut [f32], set: &[(&str, f32)]) {
    for (name, x) in set {
        v[param::<Music>(name)] = *x;
    }
}

/// `at`: seconds since the countdown began. A match of five minutes.
fn a_match(at: f32, v: &mut [f32]) {
    let clock = 303.0 - at;
    let (scene, clock) = match clock {
        c if c > 300.0 => (2.0, c - 300.0),
        c if c > 60.0 => (3.0, c - 60.0),
        c if c > 0.0 => (4.0, c),
        _ => (5.0, -1.0),
    };
    put(v, &[("scene", scene), ("clock", clock)]);
}

fn main() {
    let folder = std::env::args().nth(1).unwrap_or_else(|| "renders".into());
    heading();
    let s = run::<Music>(60.0, |_, v| put(v, &[("scene", 1.0), ("seed", 3.0)]));
    save(&folder, "music-title", &s);
    for seed in [11.0, 12.0] {
        let s = run::<Music>(318.0, |t, v| {
            put(v, &[("seed", seed)]);
            a_match(t, v);
        });
        let part = |from: f32, to: f32| &s[(from * SR) as usize..(to * SR) as usize];
        let name = |what: &str| format!("music-match-{seed}{what}");
        save(&folder, &name(""), &s);
        save(&folder, &name("-start"), part(0.0, 40.0));
        save(&folder, &name("-last-minute"), part(230.0, 318.0));
    }
    let s = run::<Music>(16.0, |t, v| {
        a_match(t + 30.0, v);
        let play = if (6.0..8.0).contains(&t) { 0.0 } else { 1.0 };
        let duck = if (11.0..11.3).contains(&t) { 1.0 } else { 0.0 };
        put(v, &[("seed", 11.0), ("play", play), ("duck", duck)]);
    });
    save(&folder, "music-pause-and-blow", &s);
    let one = cost::<Music>(|t, v| {
        put(v, &[("seed", 11.0)]);
        a_match(250.0 + t, v);
    });
    println!(
        "{one:.2} ms for a second of sound here, {:.1}% of a core",
        one / 10.0
    );
}
