//! pack <scene.toml> [name...] — compresses every .glb the scene uses in assets/
//! beside it, in place, after checking the scene itself. What wears a normal map gets its
//! tangents.
//!
//! The named ones keep their corners exactly as they are: a shader moves them
//! and would trip over positions that were scaled to save space.

mod tangents;

use std::{
    collections::{BTreeSet, HashSet},
    env, fs,
    path::PathBuf,
};

use anyhow::{ensure, Context, Result};
use awsm_renderer_glb_export::{compress_glb_with, CompressOptions, Quantization};
use toml::Value;

/// What was written and the renderer doesn't know. It skips such keys without a word,
/// so a wrong name, or one that a new version changed, would only be missing on screen.
fn unknown(path: &str, written: &Value, kept: Option<&Value>, found: &mut BTreeSet<String>) {
    match written {
        Value::Table(table) => {
            for (key, value) in table {
                let here = format!("{path}.{key}");
                match kept.and_then(|k| k.get(key)) {
                    Some(other) => unknown(&here, value, Some(other), found),
                    None => drop(found.insert(here)),
                }
            }
        }
        Value::Array(list) => {
            for (i, value) in list.iter().enumerate() {
                unknown(
                    &format!("{path}[]"),
                    value,
                    kept.and_then(|k| k.get(i)),
                    found,
                );
            }
        }
        _ => {}
    }
}

fn check(scene: &str) -> Result<()> {
    let kept = awsm_renderer_scene::scene_from_toml(scene).context("the scene")?;
    let mut found = BTreeSet::new();
    unknown(
        "",
        &toml::from_str(scene)?,
        Some(&Value::try_from(&kept)?),
        &mut found,
    );
    ensure!(
        found.is_empty(),
        "the renderer doesn't know these keys of the scene: {found:?}"
    );
    Ok(())
}

fn main() -> Result<()> {
    let mut args = env::args().skip(1);
    let scene = PathBuf::from(args.next().context("usage: pack <scene.toml> [name...]")?);
    let folder = scene.with_file_name("assets");
    let text = fs::read_to_string(&scene)?;
    check(&text)?;
    let scene: Value = toml::from_str(&text)?;
    let used = scene
        .get("assets")
        .and_then(Value::as_table)
        .context("no assets")?;
    let exact: HashSet<String> = args.collect();
    let bumpy = tangents::wanted(&scene);
    let (mut before, mut after) = (0, 0);
    for name in used.keys() {
        let path = folder.join(format!("{name}.glb"));
        if !path.exists() {
            continue; // a texture
        }
        let quantization = if exact.contains(name) {
            Quantization::Off
        } else {
            // The pier is 250 m wide, and nobody sees 4 mm on it.
            Quantization::Smart { threshold_mm: 4.0 }
        };
        let mut glb = fs::read(&path)?;
        if bumpy.contains(name) {
            glb = tangents::add(&glb).with_context(|| format!("{name}.glb"))?;
            fs::write(&path, &glb)?;
        }
        let options = CompressOptions {
            meshopt: true,
            quantization,
        };
        let small = compress_glb_with(&glb, &options).with_context(|| format!("{name}.glb"))?;
        before += glb.len();
        after += small.len().min(glb.len());
        if small.len() < glb.len() {
            fs::write(&path, small)?;
        }
    }
    println!(
        "models: {:.1} MB, was {:.1} MB",
        after as f64 / 1e6,
        before as f64 / 1e6
    );
    Ok(())
}
