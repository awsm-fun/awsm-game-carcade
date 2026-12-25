//! `cargo run --release --example road-render -- <folder>`: rolling, sliding, landing and
//! scraping, and a skid as it happens in the game.

use dsp::measure::*;
use road::Road;

fn case(set: &[(&str, f32)]) -> impl Fn(&mut [f32]) {
    let set: Vec<(usize, f32)> = set.iter().map(|(n, x)| (param::<Road>(n), *x)).collect();
    move |v| set.iter().for_each(|(i, x)| v[*i] = *x)
}

fn main() {
    let folder = std::env::args().nth(1).unwrap_or_else(|| "renders".into());
    heading();
    let steady = |name: &str, set: &[(&str, f32)]| {
        let put = case(set);
        let s = run::<Road>(3.0, |_, v| put(v));
        save(&folder, name, &s[SR as usize..]);
    };
    let surfaces = ["wood", "concrete", "metal", "sand"];
    for (on, name) in surfaces.iter().enumerate() {
        for speed in [5.0, 20.0, 40.0] {
            steady(
                &format!("road-roll-{name}-{speed:02}"),
                &[("speed", speed), ("surface", on as f32), ("near", 0.0)],
            );
        }
    }
    for (on, name) in surfaces.iter().enumerate() {
        for slip in [1.5, 5.0, 12.0] {
            let set = [
                ("speed", 15.0),
                ("surface", on as f32),
                ("slip_back", slip),
                ("slip_front", 0.5 * slip),
            ];
            steady(&format!("road-slide-{name}-{slip:02}"), &set);
        }
    }
    steady(
        "road-burnout-concrete",
        &[("speed", 2.0), ("surface", 1.0), ("spinning", 8.0)],
    );
    for (on, name) in surfaces.iter().enumerate().take(3) {
        for speed in [2.0, 15.0] {
            steady(
                &format!("road-scrape-{name}-{speed:02}"),
                &[("ground", 0.0), ("scrape", speed), ("scrape_on", on as f32)],
            );
        }
    }
    for speed in [20.0, 44.0] {
        steady(
            &format!("road-wind-{speed:02}"),
            &[("speed", speed), ("ground", 0.0)],
        );
    }
    for (on, name) in [(0.0, "wood"), (1.0, "concrete")] {
        for down in [3.0, 7.0, 12.0] {
            let s = run::<Road>(1.6, |t, v| {
                v[param::<Road>("surface")] = on;
                v[param::<Road>("land_speed")] = down;
                v[param::<Road>("land")] = if t > 0.1 { 1.0 } else { 0.0 };
            });
            save(&folder, &format!("road-land-{name}-{down:02}"), &s);
        }
    }
    let s = run::<Road>(1.2, |t, v| {
        v[param::<Road>("hop")] = if t > 0.1 { 1.0 } else { 0.0 }
    });
    save(&folder, "road-hop", &s);

    for (car, name) in [
        "marlin", "zest", "repo", "comet", "kahuna", "riptide", "stretch", "mulch",
    ]
    .iter()
    .enumerate()
    {
        let s = run::<Road>(1.6, |t, v| {
            v[param::<Road>("car")] = car as f32;
            v[param::<Road>("surface")] = 1.0;
            v[param::<Road>("land_speed")] = 8.0;
            v[param::<Road>("land")] = if t > 0.1 { 1.0 } else { 0.0 };
        });
        save(&folder, &format!("road-land-{name}"), &s);
        steady(
            &format!("road-slide-{name}"),
            &[
                ("car", car as f32),
                ("speed", 15.0),
                ("surface", 1.0),
                ("slip_back", 8.0),
                ("slip_front", 3.0),
            ],
        );
    }

    // A corner taken sideways on concrete, onto the boards, a jump, and along a wall.
    let s = run::<Road>(12.0, |t, v| {
        let slip = 11.0 * dsp::smooth(t, 1.5, 2.1) * (1.0 - dsp::smooth(t, 3.4, 4.2));
        let again = 9.0 * dsp::smooth(t, 5.0, 5.5) * (1.0 - dsp::smooth(t, 6.4, 7.0));
        let air = t > 8.0 && t < 8.9;
        for (name, x) in [
            ("speed", 6.0 + 18.0 * dsp::ramp(t, 0.0, 1.5)),
            ("surface", if t < 4.6 { 1.0 } else { 0.0 }),
            ("slip_back", slip + again),
            ("slip_front", 0.4 * (slip + again)),
            ("ground", if air { 0.0 } else { 1.0 }),
            ("land", if t > 8.9 { 1.0 } else { 0.0 }),
            ("land_speed", 9.0),
            (
                "scrape",
                14.0 * dsp::smooth(t, 9.8, 10.0) * (1.0 - dsp::smooth(t, 11.0, 11.3)),
            ),
        ] {
            v[param::<Road>(name)] = x;
        }
    });
    save(&folder, "road-scene", &s);
    let put = case(&[
        ("speed", 30.0),
        ("slip_back", 9.0),
        ("slip_front", 5.0),
        ("scrape", 9.0),
    ]);
    let one = cost::<Road>(|_, v| put(v));
    println!(
        "one voice, everything at once: {one:.2} ms for a second of sound here, {:.1}% of a core",
        one / 10.0
    );
}
