//! The renderer needs to know which way a normal map lies on a surface. It can work that out
//! itself, but it takes two of the three seconds that the game needs to start. So the
//! models bring it along, worked out by the same code.

use anyhow::{ensure, Context, Result};
use awsm_renderer_tangents::generate_tangents;
use serde_json::{json, Value as Json};
use std::collections::HashSet;
use toml::Value;

/// The meshes that wear a normal map somewhere in the scene.
pub fn wanted(scene: &Value) -> HashSet<String> {
    fn has_normal_map(material: &Value) -> bool {
        material.as_table().is_some_and(|table| {
            table
                .iter()
                .any(|(key, value)| key.ends_with("normal_texture") || has_normal_map(value))
        })
    }
    fn walk(nodes: Option<&Value>, found: &mut HashSet<String>) {
        for node in nodes.and_then(Value::as_array).into_iter().flatten() {
            if let Some(mesh) = node.get("kind").and_then(|kind| kind.get("mesh")) {
                let variants = mesh.get("material_variants").and_then(Value::as_array);
                if variants.into_iter().flatten().any(has_normal_map) {
                    found.extend(mesh.get("mesh").and_then(Value::as_str).map(str::to_owned));
                }
            }
            walk(node.get("children"), found);
        }
    }
    let mut found = HashSet::new();
    walk(scene.get("nodes"), &mut found);
    found
}

fn word(bytes: &[u8], at: usize) -> Result<usize> {
    let four = bytes.get(at..at + 4).context("the file is too short")?;
    Ok(u32::from_le_bytes(four.try_into()?) as usize)
}

/// The same model with its tangents. It has to be as bundle.py writes it: one mesh, floats,
/// nothing compressed yet.
pub fn add(glb: &[u8]) -> Result<Vec<u8>> {
    let text_size = word(glb, 12)?;
    let mut model: Json = serde_json::from_slice(&glb[20..20 + text_size])?;
    let mut data = glb[28 + text_size..].to_vec();
    let part = model["meshes"][0]["primitives"][0].clone();

    let place = |which: &Json| -> Result<(usize, usize, u64)> {
        let accessor = &model["accessors"][which.as_u64().context("a part is missing")? as usize];
        let view =
            &model["bufferViews"][accessor["bufferView"].as_u64().context("no data")? as usize];
        Ok((
            view["byteOffset"].as_u64().unwrap_or(0) as usize,
            accessor["count"].as_u64().context("no count")? as usize,
            accessor["componentType"].as_u64().context("no type")?,
        ))
    };
    fn floats<const N: usize>(
        data: &[u8],
        (at, count, kind): (usize, usize, u64),
    ) -> Result<Vec<[f32; N]>> {
        ensure!(kind == 5126, "these aren't floats");
        let bytes = &data[at..at + count * N * 4];
        Ok(bytes
            .chunks_exact(N * 4)
            .map(|c| {
                std::array::from_fn(|i| f32::from_le_bytes(c[i * 4..i * 4 + 4].try_into().unwrap()))
            })
            .collect())
    }
    let positions = floats::<3>(&data, place(&part["attributes"]["POSITION"])?)?;
    let normals = floats::<3>(&data, place(&part["attributes"]["NORMAL"])?)?;
    let uvs = floats::<2>(&data, place(&part["attributes"]["TEXCOORD_0"])?)?;
    let (at, count, kind) = place(&part["indices"])?;
    let indices: Vec<u32> = if kind == 5125 {
        (0..count)
            .map(|i| word(&data, at + i * 4).map(|w| w as u32))
            .collect::<Result<_>>()?
    } else {
        data[at..at + count * 2]
            .as_chunks::<2>()
            .0
            .iter()
            .map(|c| u16::from_le_bytes([c[0], c[1]]) as u32)
            .collect()
    };

    let tangents =
        generate_tangents(&positions, &normals, &uvs, &indices).context("no tangents")?;
    let view = json!({"buffer": 0, "byteOffset": data.len(), "byteLength": tangents.len() * 16, "target": 34962});
    data.extend(tangents.iter().flatten().flat_map(|v| v.to_le_bytes()));
    let views = model["bufferViews"].as_array_mut().context("no views")?;
    views.push(view);
    let accessor = json!({"bufferView": views.len() - 1, "componentType": 5126, "count": tangents.len(), "type": "VEC4"});
    let accessors = model["accessors"].as_array_mut().context("no accessors")?;
    accessors.push(accessor);
    let name = accessors.len() - 1;
    model["meshes"][0]["primitives"][0]["attributes"]["TANGENT"] = json!(name);
    model["buffers"][0]["byteLength"] = json!(data.len());

    let mut text = serde_json::to_vec(&model)?;
    text.resize(text.len().next_multiple_of(4), b' ');
    let mut out = b"glTF".to_vec();
    for number in [2, 28 + text.len() + data.len(), text.len()] {
        out.extend((number as u32).to_le_bytes());
    }
    out.extend(b"JSON");
    out.extend(text);
    out.extend((data.len() as u32).to_le_bytes());
    out.extend(b"BIN\0");
    out.extend(data);
    Ok(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn finds_meshes_with_a_normal_map() {
        let scene = r#"
            [[nodes]]
            [nodes.kind.mesh]
            mesh = "plain"
            [[nodes.kind.mesh.material_variants]]
            instance = { inline = { normal_scale = 1.0 } }
            [[nodes]]
            kind = "group"
            [[nodes.children]]
            [nodes.children.kind.mesh]
            mesh = "bumpy"
            [[nodes.children.kind.mesh.material_variants]]
            instance = { inline = { normal_texture = { asset = "x" } } }
        "#;
        let found = wanted(&toml::from_str(scene).unwrap());
        assert_eq!(found, HashSet::from(["bumpy".to_owned()]));
    }

    #[test]
    fn a_floor_gets_tangents_along_its_texture() {
        // Three corners of a floor whose texture runs along x.
        let mut data = Vec::new();
        let positions = [0f32, 0., 0., 0., 0., 1., 1., 0., 0.];
        let normals = [0f32, 1., 0., 0., 1., 0., 0., 1., 0.];
        let uvs = [0f32, 0., 0., 1., 1., 0.];
        for v in positions.iter().chain(&normals).chain(&uvs) {
            data.extend(v.to_le_bytes());
        }
        data.extend([0u8, 0, 1, 0, 2, 0, 0, 0]);
        let model = json!({
            "asset": {"version": "2.0"},
            "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3}]}],
            "buffers": [{"byteLength": data.len()}],
            "bufferViews": [{"buffer": 0, "byteOffset": 0}, {"buffer": 0, "byteOffset": 36}, {"buffer": 0, "byteOffset": 72}, {"buffer": 0, "byteOffset": 96}],
            "accessors": [
                {"bufferView": 0, "componentType": 5126, "count": 3}, {"bufferView": 1, "componentType": 5126, "count": 3},
                {"bufferView": 2, "componentType": 5126, "count": 3}, {"bufferView": 3, "componentType": 5123, "count": 3},
            ],
        });
        let mut text = serde_json::to_vec(&model).unwrap();
        text.resize(text.len().next_multiple_of(4), b' ');
        let mut glb = b"glTF\x02\0\0\0\0\0\0\0".to_vec();
        glb.extend((text.len() as u32).to_le_bytes());
        glb.extend(b"JSON");
        glb.extend(&text);
        glb.extend((data.len() as u32).to_le_bytes());
        glb.extend(b"BIN\0");
        glb.extend(&data);

        let out = add(&glb).unwrap();
        assert_eq!(word(&out, 8).unwrap(), out.len());
        let size = word(&out, 12).unwrap();
        let model: Json = serde_json::from_slice(&out[20..20 + size]).unwrap();
        let name = model["meshes"][0]["primitives"][0]["attributes"]["TANGENT"]
            .as_u64()
            .unwrap() as usize;
        let view = &model["bufferViews"]
            [model["accessors"][name]["bufferView"].as_u64().unwrap() as usize];
        let at = 28 + size + view["byteOffset"].as_u64().unwrap() as usize;
        for corner in out[at..].chunks_exact(16) {
            let x = f32::from_le_bytes(corner[..4].try_into().unwrap());
            assert!((x - 1.0).abs() < 1e-4, "{x}");
        }
        assert_eq!(out.len() - at, 3 * 16);
    }
}
