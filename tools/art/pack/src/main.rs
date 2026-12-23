//! pack <folder> [name...] — compresses every .glb in the folder, in place.
//!
//! The named ones keep their corners exactly as they are: a shader moves them
//! and would trip over positions that were scaled to save space.

use std::{collections::HashSet, env, fs, path::PathBuf};

use anyhow::{Context, Result};
use awsm_renderer_glb_export::{compress_glb_with, CompressOptions, Quantization};

fn main() -> Result<()> {
    let mut args = env::args().skip(1);
    let folder = PathBuf::from(args.next().context("usage: pack <folder> [name...]")?);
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
        let options = CompressOptions { meshopt: true, quantization };
        let small = compress_glb_with(&glb, &options).with_context(|| format!("{name}.glb"))?;
        before += glb.len();
        after += small.len().min(glb.len());
        if small.len() < glb.len() {
            fs::write(&path, small)?;
        }
    }
    println!("models: {:.1} MB, was {:.1} MB", after as f64 / 1e6, before as f64 / 1e6);
    Ok(())
}
