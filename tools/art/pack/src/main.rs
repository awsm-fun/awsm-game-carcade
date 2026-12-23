//! pack <folder> [name...] — compresses every .glb in the folder, in place, after
//! checking the scene.toml beside the folder.
//!
//! The named ones keep their corners exactly as they are: a shader moves them
//! and would trip over positions that were scaled to save space.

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
    let kept = awsm_renderer_scene::scene_from_toml(scene).context("scene.toml")?;
    let mut found = BTreeSet::new();
    unknown(
        "",
        &toml::from_str(scene)?,
        Some(&Value::try_from(&kept)?),
        &mut found,
    );
    ensure!(
        found.is_empty(),
        "the renderer doesn't know these keys of scene.toml: {found:?}"
    );
    Ok(())
}

fn main() -> Result<()> {
    let mut args = env::args().skip(1);
    let folder = PathBuf::from(args.next().context("usage: pack <folder> [name...]")?);
    check(&fs::read_to_string(folder.with_file_name("scene.toml"))?)?;
    let exact: HashSet<String> = args.collect();
    let (mut before, mut after) = (0, 0);
    for entry in fs::read_dir(&folder)? {
        let path = entry?.path();
        if path.extension().is_none_or(|e| e != "glb") {
            continue;
        }
        let name = path.file_stem().unwrap_or_default().to_string_lossy();
        let quantization = if exact.contains(name.as_ref()) {
            Quantization::Off
        } else {
            // The pier is 250 m wide, and nobody sees 4 mm on it.
            Quantization::Smart { threshold_mm: 4.0 }
        };
        let glb = fs::read(&path)?;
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
