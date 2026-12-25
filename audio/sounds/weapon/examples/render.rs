//! `cargo run --release --example weapon-render -- <folder>`: every weapon's sound, and a burst.

use dsp::measure::*;
use weapon::Weapon;

fn fire(kind: usize, power: f32, near: f32, seconds: f32) -> Stereo {
    run::<Weapon>(seconds, |t, v| {
        v[param::<Weapon>("trigger")] = if t > 0.02 { 1.0 } else { 0.0 };
        v[param::<Weapon>("kind")] = kind as f32;
        v[param::<Weapon>("power")] = power;
        v[param::<Weapon>("near")] = near;
    })
}

fn main() {
    let folder = std::env::args().nth(1).unwrap_or_else(|| "renders".into());
    heading();
    let kinds = [
        "shot",
        "jam",
        "rocket",
        "seeker",
        "pinball",
        "explosion",
        "splash",
        "flash",
        "parry",
        "saved",
        "pickup",
        "bounce",
        "gum",
        "splat",
        "snap",
        "zap",
        "toss",
        "clamp",
        "volley",
        "stars",
        "harpoon",
        "bite",
        "part",
        "pips",
        "chain",
        "clang",
        "ignite",
        "thrown",
        "geyser",
        "roof",
        "jaws",
        "swallow",
        "chew",
        "spit",
        "shut",
        "close",
        "bog",
        "maw",
    ];
    for (kind, name) in kinds.iter().enumerate() {
        match *name {
            "explosion" => {
                for wide in [2.5, 3.5, 5.0, 7.0] {
                    save(
                        &folder,
                        &format!("weapon-explosion-{wide}"),
                        &fire(kind, wide, 1.0, 4.0),
                    );
                }
            }
            "close" => {
                for speed in [20, 35, 50] {
                    let name = format!("weapon-close-{speed}");
                    save(&folder, &name, &fire(kind, speed as f32 / 50.0, 1.0, 1.2));
                }
            }
            "bounce" => {
                for n in [1.0, 6.0] {
                    save(
                        &folder,
                        &format!("weapon-bounce-{n}"),
                        &fire(kind, n, 1.0, 1.5),
                    );
                }
            }
            "maw" => {
                save(&folder, "weapon-maw", &fire(kind, 0.43, 1.0, 2.0));
            }
            "stars" => {
                save(&folder, "weapon-stars", &fire(kind, 4.0, 1.0, 3.0));
            }
            "clang" => {
                for speed in [6, 15, 25] {
                    let name = format!("weapon-clang-{speed:02}");
                    save(&folder, &name, &fire(kind, speed as f32 / 25.0, 1.0, 2.0));
                }
            }
            "splat" | "clamp" | "zap" | "bite" | "part" => {
                for n in 0..2 {
                    let name = format!("weapon-{name}-{n}");
                    save(&folder, &name, &fire(kind, n as f32, 1.0, 2.0));
                }
            }
            "shot" => {
                save(&folder, "weapon-shot-mine", &fire(kind, 1.0, 1.0, 1.0));
                save(&folder, "weapon-shot-rival", &fire(kind, 1.0, 0.0, 1.0));
            }
            _ => {
                save(
                    &folder,
                    &format!("weapon-{name}"),
                    &fire(kind, 1.0, 1.0, 3.0),
                );
            }
        }
    }
    let burst = run::<Weapon>(2.5, |t, v| {
        v[param::<Weapon>("trigger")] = (t * 10.0).floor().min(20.0);
        v[param::<Weapon>("kind")] = 0.0;
    });
    save(&folder, "weapon-burst", &burst);
    let one = cost::<Weapon>(|t, v| {
        v[param::<Weapon>("trigger")] = 1.0 + t.floor();
        v[param::<Weapon>("kind")] = 5.0;
        v[param::<Weapon>("power")] = 7.0;
    });
    println!(
        "one voice, exploding: {one:.2} ms for a second of sound here, {:.1}% of a core",
        one / 10.0
    );
}
