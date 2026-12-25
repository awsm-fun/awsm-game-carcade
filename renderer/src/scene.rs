//! Loading the scene bundle, and working out what the app can address in it.
//!
//! A scene is an editor export: `bundle/<name>.toml` plus what it uses of
//! `bundle/assets/…`, which all scenes share.
//! The renderer loads it and then tells the app two things about it, by name
//! hash (strings never cross the bridge):
//!
//! * its COLLIDERS, so the app can build its world from the authored scene;
//! * which nodes are DRIVABLE, i.e. can be the target of a `BIND` or the
//!   source of a `SPAWN`.
//!
//! What a collider or a node MEANS (floor, wall, player…) is not decided here.
//! The renderer reports names; the app gives them meaning.

use std::collections::HashMap;

use awsm_renderer::lights::{Light, LightKey};
use awsm_renderer::materials::Material;
use awsm_renderer::materials::MaterialKey;
use awsm_renderer::meshes::MeshKey;
use awsm_renderer::transforms::{Transform, TransformKey};
use awsm_renderer::AwsmRenderer;
use awsm_renderer_materials::dynamic_layout::UniformValue;
use awsm_renderer_scene::{ColliderShape, EditorNode, NodeId, NodeKind, Trs};
use awsm_renderer_scene_loader::{
    load_scene_for_player, set_node_visible, LoadedScene, NodeHandles, ParticleDriver,
};
use awsm_renderer_settings::scene_anti_aliasing;
use glam::{Mat4, Quat, Vec3};

use crate::bridge::{bridge_hash, Collider, Shape};
use crate::early::{self, EarlyAssets};
use crate::page;

/// Everything about the loaded scene that the bridge talks about. The default
/// is an empty scene: what the renderer holds between wiping the old scene
/// and loading it again.
#[derive(Default)]
pub struct SceneIndex {
    /// Every collider node of the scene, in world space.
    pub colliders: Vec<Collider>,
    nodes: Vec<DrivableNode>,
    /// Name hash → index into `nodes`. Several names can lead to the same
    /// entry: a group and the mesh inside it both resolve to that mesh.
    by_name: HashMap<u32, usize>,
    /// The scene's particle emitters. The loader builds them; they only move
    /// when ticked, once per frame.
    pub particles: ParticleDriver,
    /// Every scene node, by the hash of its name and of its path from the top
    /// level (`"car/body/wheel"`), for the commands that
    /// act on a whole subtree (SET_VISIBLE, SET_UNIFORM, SET_LIGHT). The first
    /// node in document order wins a name.
    by_any_name: HashMap<u32, NodeId>,
    /// Each node's renderer handles, authored visibility and children.
    tree: HashMap<NodeId, TreeNode>,
    /// Every light with the transform it hangs from: lights store a world
    /// position of their own, so they are moved after their node each frame
    /// (see [`SceneIndex::sync_lights`]).
    lights: Vec<(LightKey, TransformKey, Option<Vec3>)>,
    /// Depth of field of the gameplay camera (`cam_gameplay`, else the active
    /// camera): its f-stop. The app owns the view; the lens comes from here.
    pub aperture: Option<f32>,
}

pub struct TreeNode {
    pub handles: NodeHandles,
    pub visible: bool,
    pub children: Vec<NodeId>,
}

/// A scene node with renderable meshes, plus everything needed to put it back
/// the way it was authored after the app has driven it.
pub struct DrivableNode {
    /// The transform the node's meshes hang from.
    pub transform: TransformKey,
    /// That transform's authored parent.
    pub parent: Option<TransformKey>,
    /// Its authored transform relative to that parent.
    pub local: Transform,
    /// Its authored transform in world space.
    pub world: Transform,
    pub meshes: Vec<NodeMesh>,
    /// The node's material variants: (hash of the variant's name, material).
    variants: Vec<(u32, MaterialKey)>,
}

pub struct NodeMesh {
    pub key: MeshKey,
    /// The material the mesh was loaded with.
    pub material: MaterialKey,
    /// Where the mesh sits relative to the node, for meshes that hang from a
    /// transform of their own below it (the parts of an imported model).
    /// `None` when the mesh hangs directly from the node's transform.
    pub offset: Option<Transform>,
}

impl SceneIndex {
    /// The drivable node a name hash refers to: the first node with that name
    /// in document order whose subtree contains a mesh.
    pub fn find(&self, name_hash: u32) -> Option<usize> {
        self.by_name.get(&name_hash).copied()
    }

    pub fn node(&self, index: usize) -> &DrivableNode {
        &self.nodes[index]
    }

    /// Calls `f` on the node named (or pathed) `name_hash` and every node
    /// below it. With `skip_hidden`, descendants that were authored hidden
    /// (and everything under them) are left out: showing a prefab must not
    /// also show a hidden effect nested inside it.
    fn for_subtree(&self, name_hash: u32, skip_hidden: bool, mut f: impl FnMut(&TreeNode)) -> bool {
        let Some(&root) = self.by_any_name.get(&name_hash) else {
            return false;
        };
        let mut stack = vec![root];
        while let Some(id) = stack.pop() {
            let Some(node) = self.tree.get(&id) else {
                continue;
            };
            if skip_hidden && id != root && !node.visible {
                continue;
            }
            f(node);
            stack.extend(node.children.iter().copied());
        }
        true
    }

    /// `BRIDGE_CMD_SET_VISIBLE`: shows or hides a node's whole subtree
    /// (meshes, lights, particle emitters).
    pub fn set_visible(&self, renderer: &mut AwsmRenderer, name_hash: u32, visible: bool) {
        let found = self.for_subtree(name_hash, visible, |node| {
            set_node_visible(renderer, &node.handles, visible)
        });
        if !found {
            tracing::warn!("SET_VISIBLE: no scene node has the name hash {name_hash:#010x}");
        }
    }

    /// `BRIDGE_CMD_SET_UNIFORM`: sets the f32 uniform named `uniform_hash` on
    /// every custom-material mesh in a node's subtree that has one. Custom
    /// materials are per mesh in the player, so this touches only that node.
    pub fn set_uniform(
        &self,
        renderer: &mut AwsmRenderer,
        name_hash: u32,
        uniform_hash: u32,
        value: f32,
    ) {
        let mut meshes = Vec::new();
        let found = self.for_subtree(name_hash, false, |node| {
            meshes.extend(node.handles.meshes.iter().copied())
        });
        if !found {
            tracing::warn!("SET_UNIFORM: no scene node has the name hash {name_hash:#010x}");
            return;
        }
        for mesh in meshes {
            set_mesh_uniform(renderer, mesh, uniform_hash, value);
        }
    }

    /// `BRIDGE_CMD_SET_LIGHT`: sets the intensity of every light in a node's
    /// subtree.
    pub fn set_light(&self, renderer: &mut AwsmRenderer, name_hash: u32, intensity: f32) {
        let mut lights = Vec::new();
        let found = self.for_subtree(name_hash, false, |node| lights.extend(node.handles.light));
        if !found {
            tracing::warn!("SET_LIGHT: no scene node has the name hash {name_hash:#010x}");
        }
        for key in lights {
            let _ = renderer.update_light(key, |light| match light {
                Light::Directional { intensity: i, .. }
                | Light::Point { intensity: i, .. }
                | Light::Spot { intensity: i, .. } => *i = intensity,
            });
        }
    }

    /// Moves every point and spot light to where its node now is. Call after
    /// `update_transforms`. A light whose node has not moved costs a compare.
    pub fn sync_lights(&mut self, renderer: &mut AwsmRenderer) {
        for (light, transform, last) in &mut self.lights {
            let Ok(world) = renderer.transforms.get_world(*transform) else {
                continue;
            };
            let (_, rotation, position) = world.to_scale_rotation_translation();
            if last.is_some_and(|p| p.distance_squared(position) < 1e-10) {
                continue;
            }
            *last = Some(position);
            let direction = (rotation * Vec3::NEG_Z).to_array();
            let _ = renderer.update_light(*light, |l| match l {
                Light::Point { position: p, .. } => *p = position.to_array(),
                Light::Spot {
                    position: p,
                    direction: d,
                    ..
                } => {
                    *p = position.to_array();
                    *d = direction;
                }
                Light::Directional { .. } => {}
            });
        }
    }
}

impl DrivableNode {
    /// The material of the variant with this name hash, if the node has one.
    pub fn variant(&self, name_hash: u32) -> Option<MaterialKey> {
        self.variants
            .iter()
            .find(|(hash, _)| *hash == name_hash)
            .map(|(_, material)| *material)
    }
}

/// The scene the page starts with; `renderer/web/early.js` fetches it early.
pub const FIRST: &str = "scene";

/// Fetches the scene `name` from the bundle under `base_url` (the absolute URL of
/// the site root, ending in `/`), loads it into the renderer, and indexes it.
pub async fn load(
    renderer: &mut AwsmRenderer,
    base_url: &str,
    name: &str,
) -> Result<SceneIndex, String> {
    let bundle_url = format!("{base_url}bundle");
    let scene_url = format!("{bundle_url}/{name}.toml");

    // The renderer built no pipelines yet, it only reserved them. Compiling
    // them is GPU-driver work and fetching the scene is network work, so the
    // two run side by side instead of one after the other.
    page::post_progress(
        "compiling core render pipelines + fetching scene… \
         (first visit can take a while — cached after)",
    );
    let (compiled, scene) =
        futures::join!(renderer.ensure_config_pipelines(), fetch_scene(&scene_url));
    let compiled =
        compiled.map_err(|err| format!("could not compile the render pipelines: {err}"))?;
    let mut scene = scene?;
    page::post_progress(&format!(
        "core pipelines ready ({compiled}) · scene parsed ({} nodes)",
        scene.nodes.len()
    ));

    // The anti-aliasing is the page's choice (its Settings), and the renderer
    // already runs it. The loader applies the scene's authored anti-aliasing,
    // so the scene is given the renderer's: the loader then changes nothing,
    // and nothing is compiled for a mode this session does not use.
    scene.post_process.anti_aliasing = scene_anti_aliasing(&renderer.anti_aliasing);

    // The loader asks for bundle-relative paths (`assets/<id>.png`, …) and
    // this fetches them from next to the scene's file, or takes them from the
    // worker's script, which started downloading the packs at once (see
    // crate::early).
    let assets = EarlyAssets::new(bundle_url, name);
    // Several load phases report the same counts back to back; only pass on
    // lines that changed, and skip empty phases.
    let mut last_line = String::new();
    let loaded = load_scene_for_player(renderer, &scene, &assets, |phase| {
        let line = phase.label();
        if line != last_line && !line.contains("0/0") {
            page::post_progress(&line);
            last_line = line;
        }
    })
    .await
    .map_err(|err| format!("could not load the scene: {err:#}"))?;

    // The loader only stores each node's transform relative to its parent.
    // This resolves the hierarchy, so that world transforms can be read below.
    renderer.update_transforms();

    let mut colliders = Vec::new();
    for node in &scene.nodes {
        collect_colliders(
            node,
            Mat4::IDENTITY,
            bridge_hash(&node.name),
            &mut colliders,
        );
    }

    let mut index = SceneIndex {
        colliders,
        nodes: Vec::new(),
        by_name: HashMap::new(),
        particles: ParticleDriver::new(&loaded),
        by_any_name: HashMap::new(),
        tree: HashMap::new(),
        lights: Vec::new(),
        aperture: None,
    };
    index_nodes(&scene.nodes, "", renderer, &loaded, &mut index);
    index.aperture = find_aperture(&scene);
    tracing::info!(
        "scene loaded: {} colliders, {} drivable nodes, {} particle emitters",
        index.colliders.len(),
        index.nodes.len(),
        index.particles.len()
    );
    Ok(index)
}

async fn fetch_scene(url: &str) -> Result<awsm_renderer_scene::Scene, String> {
    // Started by the worker's script when the worker started (crate::early),
    // revalidated as below.
    if let Some(bytes) = early::take(url).await {
        let text =
            String::from_utf8(bytes).map_err(|err| format!("could not read {url}: {err}"))?;
        return awsm_renderer_scene::scene_from_toml(&text)
            .map_err(|err| format!("could not parse {url}: {err}"));
    }
    // `NoCache` still uses the HTTP cache but revalidates first, so a
    // re-exported scene is picked up by a plain page reload.
    let ask = |cache| gloo_net::http::Request::get(url).cache(cache).send();
    let response = match ask(web_sys::RequestCache::NoCache).await {
        Ok(response) => response,
        // Nobody answers. An older copy is better than no arena.
        Err(_) => ask(web_sys::RequestCache::ForceCache)
            .await
            .map_err(|err| format!("could not fetch {url}: {err}"))?,
    };
    if !response.ok() {
        return Err(format!("could not fetch {url}: HTTP {}", response.status()));
    }
    let text = response
        .text()
        .await
        .map_err(|err| format!("could not read {url}: {err}"))?;
    awsm_renderer_scene::scene_from_toml(&text)
        .map_err(|err| format!("could not parse {url}: {err}"))
}

/// Walks `node`'s subtree and records every collider in world space.
///
/// World transforms are composed here from the authored data (parent × local
/// down the tree) rather than read back from the renderer, so this depends on
/// nothing but the scene file.
fn collect_colliders(node: &EditorNode, parent_world: Mat4, root: u32, out: &mut Vec<Collider>) {
    // A prefab subtree is a template for instances, not part of the world.
    if node.prefab {
        return;
    }
    let world = parent_world * trs_matrix(&node.transform);

    if let NodeKind::Collider(collider) = &node.kind {
        let (scale, rotation, translation) = world.to_scale_rotation_translation();
        match scaled_shape(collider, scale) {
            Some(shape) => out.push(Collider {
                name: bridge_hash(&node.name),
                root,
                shape,
                translation: translation.to_array(),
                rotation: rotation.to_array(),
            }),
            None => tracing::warn!(
                "collider '{}' has a shape the bridge has no record for; it is not reported",
                node.name
            ),
        }
    }

    for child in &node.children {
        collect_colliders(child, world, root, out);
    }
}

/// A scene collider shape as the bridge describes shapes, or `None` for the
/// kinds the bridge does not carry.
///
/// A collider has no scale of its own on the other side of the bridge, so the
/// node's accumulated world scale is folded into the dimensions. That is exact
/// for uniform scale and for axis-aligned boxes; for a round shape under
/// non-uniform scale the largest affected axis is used, which errs on the side
/// of a collider that is too big rather than too small.
fn scaled_shape(collider: &ColliderShape, scale: Vec3) -> Option<Shape> {
    let scale = scale.abs();
    // Capsules, cylinders and cones stand along local Y.
    let radial = scale.x.max(scale.z);
    Some(match *collider {
        ColliderShape::Box { half_extents } => Shape::Box {
            half_extents: (Vec3::from_array(half_extents) * scale).to_array(),
        },
        ColliderShape::Sphere { radius } => Shape::Sphere {
            radius: radius * scale.max_element(),
        },
        ColliderShape::Capsule {
            half_height,
            radius,
        } => Shape::Capsule {
            half_height: half_height * scale.y,
            radius: radius * radial,
        },
        ColliderShape::Cylinder {
            half_height,
            radius,
        } => Shape::Cylinder {
            half_height: half_height * scale.y,
            radius: radius * radial,
        },
        ColliderShape::Cone {
            half_height,
            radius,
        } => Shape::Cone {
            half_height: half_height * scale.y,
            radius: radius * radial,
        },
        _ => return None,
    })
}

/// Registers every node in `nodes` (and below) by name and by path.
///
/// A name addresses the node ITSELF, group or mesh: binding a group drives the
/// group's transform, so everything under it (child meshes, effects, the
/// clips animating its children) comes along. The first node with a name, in
/// document order, wins; a path (`"car/body"`) is unique.
fn index_nodes(
    nodes: &[EditorNode],
    parent_path: &str,
    renderer: &AwsmRenderer,
    loaded: &LoadedScene,
    index: &mut SceneIndex,
) {
    for node in nodes {
        // The loader keeps prefab subtrees out of the live world.
        if node.prefab {
            continue;
        }
        let path = if parent_path.is_empty() {
            node.name.clone()
        } else {
            format!("{parent_path}/{}", node.name)
        };
        let Some(handles) = loaded.nodes.get(&node.id) else {
            continue;
        };
        index.tree.insert(
            node.id,
            TreeNode {
                handles: handles.clone(),
                visible: node.visible,
                children: node
                    .children
                    .iter()
                    .filter(|c| !c.prefab)
                    .map(|c| c.id)
                    .collect(),
            },
        );
        if let Some(light) = handles.light {
            index.lights.push((light, handles.transform, None));
        }

        let mut keys = vec![bridge_hash(&node.name)];
        if path != node.name {
            keys.push(bridge_hash(&path));
        }
        // 0 means "none" on the bridge.
        keys.retain(|&k| k != 0);
        for &key in &keys {
            index.by_any_name.entry(key).or_insert(node.id);
        }
        let wanted: Vec<u32> = keys
            .into_iter()
            .filter(|k| !index.by_name.contains_key(k))
            .collect();
        if !wanted.is_empty() {
            if let Some(drivable) = capture(node, renderer, loaded) {
                index.nodes.push(drivable);
                let slot = index.nodes.len() - 1;
                for key in wanted {
                    index.by_name.insert(key, slot);
                }
            }
        }
        index_nodes(&node.children, &path, renderer, loaded, index);
    }
}

/// Every plain mesh in `node`'s subtree (itself included).
///
/// Skinned and cluster-LOD meshes are left out on purpose: posing one takes
/// more than a transform (a skeleton, per-mesh paging state), which the bind /
/// spawn commands do not carry.
fn subtree_meshes<'a>(node: &'a EditorNode, out: &mut Vec<&'a EditorNode>) {
    if node.prefab {
        return;
    }
    if matches!(node.kind, NodeKind::Mesh { .. }) {
        out.push(node);
    }
    for child in &node.children {
        subtree_meshes(child, out);
    }
}

/// Records a node's renderer handles and its authored state. Must run while
/// the scene is still exactly as loaded.
fn capture(
    node: &EditorNode,
    renderer: &AwsmRenderer,
    loaded: &LoadedScene,
) -> Option<DrivableNode> {
    let handles = loaded.nodes.get(&node.id)?;
    let transforms = &renderer.transforms;
    let world = *transforms.get_world(handles.transform).ok()?;

    let mut mesh_nodes = Vec::new();
    subtree_meshes(node, &mut mesh_nodes);
    let mut meshes = Vec::new();
    let mut variants: Vec<(u32, MaterialKey)> = Vec::new();
    for mesh_node in mesh_nodes {
        let Some(mesh_handles) = loaded.nodes.get(&mesh_node.id) else {
            continue;
        };
        for &key in &mesh_handles.meshes {
            let Ok(mesh) = renderer.meshes.get(key) else {
                continue;
            };
            let offset = if mesh.transform_key == handles.transform {
                None
            } else {
                let Ok(mesh_world) = transforms.get_world(mesh.transform_key) else {
                    continue;
                };
                Some(Transform::from(world.inverse() * *mesh_world))
            };
            meshes.push(NodeMesh {
                key,
                material: mesh.material_key,
                offset,
            });
        }
        // Variants are a mesh node's; a group offers its first mesh's.
        if variants.is_empty() {
            if let Some(list) = loaded.node_material_variants.get(&mesh_node.id) {
                variants = list
                    .iter()
                    .map(|variant| (bridge_hash(&variant.name), variant.key))
                    .collect();
            }
        }
    }

    Some(DrivableNode {
        transform: handles.transform,
        parent: transforms.get_parent(handles.transform).ok(),
        local: transforms.get_local(handles.transform).ok()?.clone(),
        world: Transform::from(world),
        meshes,
        variants,
    })
}

/// The f-stop of the camera called `cam_gameplay`, else of the scene's
/// active camera.
fn find_aperture(scene: &awsm_renderer_scene::Scene) -> Option<f32> {
    fn find<'a>(
        nodes: &'a [EditorNode],
        f: &dyn Fn(&EditorNode) -> bool,
    ) -> Option<&'a EditorNode> {
        nodes
            .iter()
            .find_map(|n| if f(n) { Some(n) } else { find(&n.children, f) })
    }
    let camera = find(&scene.nodes, &|n| n.name == "cam_gameplay").or_else(|| {
        let active = scene.active_camera?;
        find(&scene.nodes, &|n| n.id == active)
    })?;
    match &camera.kind {
        NodeKind::Camera(config) => config.aperture,
        _ => None,
    }
}

fn trs_matrix(trs: &Trs) -> Mat4 {
    Mat4::from_scale_rotation_translation(
        Vec3::from_array(trs.scale),
        Quat::from_array(trs.rotation),
        Vec3::from_array(trs.translation),
    )
}

/// Sets the f32 uniform named `uniform_hash` on `mesh`'s material, if it is a
/// custom material with such a uniform (SET_UNIFORM, SET_SLOT_UNIFORM).
pub fn set_mesh_uniform(renderer: &mut AwsmRenderer, mesh: MeshKey, uniform_hash: u32, value: f32) {
    let Ok(material_key) = renderer.meshes.get(mesh).map(|m| m.material_key) else {
        return;
    };
    let Ok(Material::Custom(dm)) = renderer.materials.get(material_key) else {
        return;
    };
    let Some(index) = renderer
        .dynamic_material_registration(dm.shader_id)
        .and_then(|reg| {
            reg.layout
                .uniforms
                .iter()
                .position(|u| bridge_hash(&u.name) == uniform_hash)
        })
    else {
        return;
    };
    renderer.update_material(material_key, |m| {
        if let Material::Custom(dm) = m {
            if let Some(slot) = dm.values.get_mut(index) {
                *slot = UniformValue::F32(value);
            }
        }
    });
}
