"""Writes a scene bundle for the renderer: meshes as .glb files and a scene.toml.

Plain Python, no packages, so that it also runs inside Blender. Metres, +Y up,
faces wound counter-clockwise seen from outside.
"""

import json
import math
import pathlib
import shutil
import struct
import subprocess
import sys
import uuid

from layout import quat, rotate

NAMESPACE = uuid.UUID("5d0c1b0e-6f0e-4c39-9c0a-ca4cade00001")


def make_id(name):
    """The same name gives the same id every time, so a rebuild changes little."""
    return str(uuid.uuid5(NAMESPACE, name))


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def unit(v):
    length = math.sqrt(sum(x * x for x in v)) or 1.0
    return tuple(x / length for x in v)


class Mesh:
    def __init__(self):
        self.positions, self.normals, self.uvs, self.colors, self.indices = [], [], [], [], []

    def face(self, corners, color=(1, 1, 1), normals=None, uvs=None):
        """A flat polygon, its corners counter-clockwise."""
        base = len(self.positions)
        flat = unit(cross(sub(corners[1], corners[0]), sub(corners[2], corners[0])))
        for i, corner in enumerate(corners):
            self.positions.append(tuple(corner))
            self.normals.append(normals[i] if normals else flat)
            # By default a metre of surface is a metre of texture.
            self.uvs.append(uvs[i] if uvs else self._project(corner, flat))
            self.colors.append(color)
        for i in range(1, len(corners) - 1):
            self.indices += [base, base + i, base + i + 1]

    @staticmethod
    def _project(p, n):
        a = [abs(x) for x in n]
        if a[1] >= a[0] and a[1] >= a[2]:
            return (p[0], p[2])
        return (p[2], p[1]) if a[0] > a[2] else (p[0], p[1])

    def add(self, other, position=(0, 0, 0), rotation=(0, 0, 0, 1)):
        base = len(self.positions)
        for p in other.positions:
            r = rotate(rotation, p)
            self.positions.append(tuple(r[i] + position[i] for i in range(3)))
        self.normals += [rotate(rotation, n) for n in other.normals]
        self.uvs += other.uvs
        self.colors += other.colors
        self.indices += [base + i for i in other.indices]
        return self


def box(half, color=(1, 1, 1), tile=0.0, other=None):
    """A box. `tile`: its top is a chessboard of tiles this big, in two colours."""
    x, y, z = half
    mesh = Mesh()
    mesh.face([(-x, -y, z), (x, -y, z), (x, y, z), (-x, y, z)], color)
    mesh.face([(x, -y, -z), (-x, -y, -z), (-x, y, -z), (x, y, -z)], color)
    mesh.face([(x, -y, z), (x, -y, -z), (x, y, -z), (x, y, z)], color)
    mesh.face([(-x, -y, -z), (-x, -y, z), (-x, y, z), (-x, y, -z)], color)
    mesh.face([(-x, -y, -z), (x, -y, -z), (x, -y, z), (-x, -y, z)], color)
    nx = max(1, round(2 * x / tile)) if tile else 1
    nz = max(1, round(2 * z / tile)) if tile else 1
    for i in range(nx):
        for j in range(nz):
            x0, x1 = -x + 2 * x * i / nx, -x + 2 * x * (i + 1) / nx
            z0, z1 = -z + 2 * z * j / nz, -z + 2 * z * (j + 1) / nz
            shade = other if other and (i + j) % 2 else color
            mesh.face([(x0, y, z1), (x1, y, z1), (x1, y, z0), (x0, y, z0)], shade)
    return mesh


def wedge(half, color=(1, 1, 1), other=None):
    x, y, z = half
    mesh = Mesh()
    mesh.face([(-x, -y, z), (x, -y, z), (x, y, z), (-x, y, z)], color)
    mesh.face([(-x, -y, -z), (x, -y, -z), (x, -y, z), (-x, -y, z)], color)
    mesh.face([(x, -y, z), (x, -y, -z), (x, y, z)], color)
    mesh.face([(-x, -y, -z), (-x, -y, z), (-x, y, z)], color)
    n = max(2, round(2 * z / 1.0))
    for i in range(n):
        a, b = i / n, (i + 1) / n
        z0, z1, y0, y1 = -z + 2 * z * a, -z + 2 * z * b, -y + 2 * y * a, -y + 2 * y * b
        shade = other if other and i % 2 else color
        mesh.face([(-x, y1, z1), (x, y1, z1), (x, y0, z0), (-x, y0, z0)], shade)
    return mesh


def cylinder(radius, half, color=(1, 1, 1), sides=20, other=None):
    """Upright. `other`: every second side has this colour."""
    mesh = Mesh()
    ring = [(math.sin(2 * math.pi * i / sides), math.cos(2 * math.pi * i / sides)) for i in range(sides + 1)]
    for i in range(sides):
        (ax, az), (bx, bz) = ring[i], ring[i + 1]
        shade = other if other and i % 2 else color
        mesh.face(
            [(ax * radius, -half, az * radius), (bx * radius, -half, bz * radius),
             (bx * radius, half, bz * radius), (ax * radius, half, az * radius)],
            shade, [(ax, 0, az), (bx, 0, bz), (bx, 0, bz), (ax, 0, az)])
    mesh.face([(x * radius, half, z * radius) for x, z in ring[:-1]], color)
    mesh.face([(x * radius, -half, z * radius) for x, z in reversed(ring[:-1])], color)
    return mesh


def ball(radius, color=(1, 1, 1), other=None, sides=20):
    mesh = Mesh()
    rows = sides // 2

    def point(i, j):
        a, b = 2 * math.pi * i / sides, math.pi * j / rows
        return (math.sin(b) * math.sin(a), math.cos(b), math.sin(b) * math.cos(a))

    for j in range(rows):
        for i in range(sides):
            corners = [point(i, j + 1), point(i + 1, j + 1), point(i + 1, j), point(i, j)]
            if j == 0:
                corners = corners[:3]
            elif j == rows - 1:
                corners = [corners[0], corners[2], corners[3]]
            shade = other if other and (i * 6 // sides) % 2 else color
            mesh.face([tuple(c * radius for c in p) for p in corners], shade, corners)
    return mesh


def hull(rings, color=(1, 1, 1)):
    """Skins closed outlines of equal length, from front (+Z) to back, each
    counter-clockwise seen from the front."""
    mesh = Mesh()
    n = len(rings[0])
    for a, b in zip(rings, rings[1:]):
        for i in range(n):
            j = (i + 1) % n
            mesh.face([a[i], b[i], b[j], a[j]], color)
    mesh.face(rings[0], color)
    mesh.face(list(reversed(rings[-1])), color)
    return mesh


def write_glb(path, mesh):
    """Rounded to a millimetre, which packs much better."""
    count = len(mesh.positions)
    wide = count > 65535
    chunks = [
        b"".join(struct.pack("<3f", *(round(c * 1024) / 1024 for c in p)) for p in mesh.positions),
        b"".join(struct.pack("<3f", *n) for n in mesh.normals),
        b"".join(struct.pack("<2f", *(round(c * 4096) / 4096 for c in t)) for t in mesh.uvs),
        b"".join(struct.pack("<4B", *(round(max(0, min(1, c)) * 255) for c in (*k, 1))) for k in mesh.colors),
        struct.pack(f"<{len(mesh.indices)}{'I' if wide else 'H'}", *mesh.indices),
    ]
    views, data = [], b""
    for i, chunk in enumerate(chunks):
        views.append({"buffer": 0, "byteOffset": len(data), "byteLength": len(chunk), "target": 34963 if i == 4 else 34962})
        data += chunk + b"\0" * (-len(chunk) % 4)
    low = [min(p[i] for p in mesh.positions) for i in range(3)]
    high = [max(p[i] for p in mesh.positions) for i in range(3)]
    document = {
        "asset": {"version": "2.0"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": path.stem, "mesh": 0}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2, "COLOR_0": 3}, "indices": 4}]}],
        "buffers": [{"byteLength": len(data)}],
        "bufferViews": views,
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": count, "type": "VEC3", "min": low, "max": high},
            {"bufferView": 1, "componentType": 5126, "count": count, "type": "VEC3"},
            {"bufferView": 2, "componentType": 5126, "count": count, "type": "VEC2"},
            {"bufferView": 3, "componentType": 5121, "normalized": True, "count": count, "type": "VEC4"},
            {"bufferView": 4, "componentType": 5125 if wide else 5123, "count": len(mesh.indices), "type": "SCALAR"},
        ],
    }
    text = json.dumps(document, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    total = 12 + 8 + len(text) + 8 + len(data)
    path.write_bytes(
        struct.pack("<4sII", b"glTF", 2, total) + struct.pack("<II", len(text), 0x4E4F534A) + text
        + struct.pack("<II", len(data), 0x004E4942) + data)


def value(v):
    if isinstance(v, bool):
        return "true" if v else "false"
    if isinstance(v, str):
        return json.dumps(v)
    if isinstance(v, (tuple, list)):
        return "[" + ", ".join(value(x) for x in v) + "]"
    if isinstance(v, dict):
        return "{ " + ", ".join(f"{k} = {value(x)}" for k, x in v.items()) + " }"
    return repr(float(v)) if isinstance(v, float) else str(v)


def toml(table, path=()):
    """Nested dicts and lists of dicts, as TOML."""
    is_tables = lambda v: isinstance(v, list) and v and isinstance(v[0], dict)
    lines = [f"{k} = {value(v)}" for k, v in table.items() if not isinstance(v, dict) and not is_tables(v)]
    for key, v in table.items():
        name = ".".join((*path, key))
        if isinstance(v, dict):
            lines += ["", f"[{name}]", toml(v, (*path, key))]
        elif is_tables(v):
            for one in v:
                lines += ["", f"[[{name}]]", toml(one, (*path, key))]
    return "\n".join(lines)


def floats(values):
    return [float(v) for v in values]


# How a scene made here starts, so that it can be told from one that wasn't.
MADE_BY = "# Made by tools/art, which may replace it.\n"

GROUP = "group"


class Scene:
    """`settings` goes into scene.toml as it is: environment, shadows, post_process."""

    def __init__(self, name, settings=None):
        self.name, self.settings = name, settings or {}
        self.meshes, self.files, self.textures, self.shaders = {}, {}, {}, []
        self.nodes, self.groups = [], {}
        self.moving = set()  # meshes that a shader moves

    # ── Files ──

    def file(self, name, path):
        """A file the environment refers to: a .ktx2 of the sky. Returns its id."""
        asset = make_id("file " + name)
        self.files[asset] = pathlib.Path(path)
        return asset

    def texture(self, path, kind):
        """`kind`: albedo, normal, metallic_roughness, occlusion, emissive, ..."""
        path = pathlib.Path(path)
        asset = make_id("texture " + path.stem)
        self.files[asset] = path
        self.textures[asset] = {"display_name": path.name, "color_kind": kind}
        return asset

    def shader(self, name, source, uniforms=(), includes=(), inputs=(), alpha="opaque", double_sided=False, vertex=None):
        """A material written in WGSL. `uniforms`: (name, type, default)."""
        asset = make_id("shader " + name)
        self.shaders.append((asset, name, source, vertex, {
            "name": name, "version": 1, "alpha_mode": alpha, "double_sided": double_sided,
            "uniforms": [{"name": n, "ty": t, "default": {"kind": t, "value": v}} for n, t, v in uniforms],
            "shader_includes": list(includes), "fragment_inputs": list(inputs), "has_vertex_wgsl": vertex is not None,
        }))
        return asset

    # ── Nodes ──

    def _node(self, name, kind, position=(0, 0, 0), rotation=quat(), visible=True, group=None):
        node = {
            "id": make_id("node " + (f"{group}/" if group else "") + name), "name": name, "visible": visible,
            "transform": {"translation": floats(position), "rotation": floats(rotation), "scale": [1.0, 1.0, 1.0]},
            "kind": kind,
        }
        if group is None:
            self.nodes.append(node)
        else:
            self.groups[group].setdefault("children", []).append(node)
        return node

    def group(self, name, template=False):
        """A node to put others into; the game moves and copies them together."""
        self.groups[name] = self._node(name, GROUP, visible=not template)

    def mesh(self, name, mesh, base=(1, 1, 1), metallic=0.0, roughness=0.8, emissive=(0, 0, 0), template=False,
             group=None, shader=None, uniforms=None, shadow=True, position=(0, 0, 0), rotation=quat(), **more):
        """A node with a mesh. `template`: only copies of it are seen. `more`: whatever else
        the renderer's material has, or for a `shader` the (type, value) of its `uniforms`."""
        label = f"{group}/{name}" if group else name
        # The same mesh twice is one file.
        asset = next((a for a, m in self.meshes.items() if m is mesh), make_id("mesh " + label))
        variant = make_id("variant " + label)
        self.meshes[asset] = mesh
        if shader is None:
            instance = {"asset": make_id("material " + label), "inline": {
                "base_color": floats((*base, 1.0)), "metallic": float(metallic), "roughness": float(roughness),
                "emissive": floats(emissive), "double_sided": False, "vertex_colors_enabled": True, "shading": "pbr", **more,
            }}
        else:
            if any(s[0] == shader and s[3] is not None for s in self.shaders):
                self.moving.add(asset)
            instance = {"asset": shader, "uniform_overrides": {k: {"kind": t, "value": v} for k, (t, v) in (uniforms or {}).items()}}
        self._node(name, {"mesh": {
            "mesh": asset, "selected_variant": variant, "shadow": {"cast": shadow, "receive": True},
            "material_variants": [{"id": variant, "name": "main", "instance": instance}],
        }}, position, rotation, not template, group)

    def sun(self, yaw, up, color, intensity, **shadow):
        """Stands at `yaw`, `up` degrees above the horizon."""
        self._node("sun", {"light": {"directional": {
            "color": floats(color), "intensity": float(intensity), "shadow": {"cast": True, **shadow},
        }}}, rotation=quat(yaw, up))

    def camera(self, position, yaw, pitch):
        self._node("camera", {"camera": {
            "projection": {"perspective": {"fov_y_rad": 1.0}}, "near": 0.15, "far": 1500.0,
        }}, position, quat(yaw + 180, -pitch))

    def write(self, folder):
        folder = pathlib.Path(folder)
        assets, scene = folder / "assets", folder / "scene.toml"
        # Replaces only what it wrote before: git can't bring back a real scene.
        ours = scene.is_file() and scene.read_text().startswith(MADE_BY)
        if not ours and folder.exists() and any(folder.iterdir()):
            sys.exit(f"{folder} holds a scene that this script didn't make. Move it away first.")
        if assets.exists():
            shutil.rmtree(assets)
        assets.mkdir(parents=True)
        table = {}
        for asset, mesh in self.meshes.items():
            write_glb(assets / f"{asset}.glb", mesh)
            table[asset] = {"source": {"mesh": "glb"}}
        for asset, path in self.files.items():
            shutil.copyfile(path, assets / f"{asset}{path.suffix}")
            if asset in self.textures:
                table[asset] = {"source": {"texture": {"raster": self.textures[asset]}}, "texture_encoding": path.suffix[1:]}
        custom = []
        for asset, name, source, vertex, definition in self.shaders:
            place = assets / "materials" / name
            place.mkdir(parents=True)
            (place / "material.json").write_text(json.dumps(definition, indent=1))
            (place / "material.wgsl").write_text(source)
            if vertex is not None:
                (place / "material.vertex.wgsl").write_text(vertex)
            custom.append({"id": asset, "name": name, "folder": f"assets/materials/{name}"})
        text = toml({
            "name": self.name, "active_camera": make_id("node camera"), **self.settings,
            "assets": table, "custom_materials": custom, "nodes": self.nodes,
        })
        scene.write_text(MADE_BY + text + "\n")
        pack = pathlib.Path(__file__).parent / "pack/Cargo.toml"
        subprocess.run(["cargo", "run", "--release", "--quiet", "--manifest-path", pack, "--", assets, *sorted(self.moving)], check=True)
        size = sum(f.stat().st_size for f in folder.rglob("*") if f.is_file())
        print(f"{self.name}: {len(self.meshes)} meshes, {len(self.textures)} textures, {size / 1e6:.2f} MB")
