"""What the cars have in common: smooth bodies from a few stations, the livery laid
over them, shade in the corners, tyres, and what is left after a fire.

Metres, +Y up, nose towards +Z, wheels standing on Y = 0. A car is an Art with these
surfaces: paint, glass, trim, metal, lamp, tail, and perhaps rust and badge.
"""

import math

import bpy
import numpy as np

import livery
from bundle import Mesh, unit
from kit import Art, from_blender, grid, lathe, occlude, shade, tube, two_sided
from layout import quat

RUBBER, BLACK, GUNMETAL, CHROME = (0.028, 0.027, 0.028), (0.02, 0.02, 0.022), (0.20, 0.21, 0.23), (0.62, 0.62, 0.64)
RED, AMBER, LAMP = (1.0, 0.012, 0.006), (1.0, 0.38, 0.04), (1.0, 0.86, 0.62)
PAINT, GLASS = 0, 1


def smooth_mesh(name, points, faces, creases, levels, materials=None):
    data = bpy.data.meshes.new(name)
    data.from_pydata(points, [], [f for f, _ in faces])
    data.update()
    for polygon, (_, material) in zip(data.polygons, faces):
        polygon.material_index = material
        polygon.use_smooth = True
    crease = data.attributes.new("crease_edge", "FLOAT", "EDGE")
    for edge in data.edges:
        crease.data[edge.index].value = creases(tuple(edge.vertices))
    for i in range(materials or 1):
        data.materials.append(bpy.data.materials.new(f"{name}{i}"))
    thing = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(thing)
    modifier = thing.modifiers.new("round", "SUBSURF")
    modifier.levels = modifier.render_levels = levels
    return thing


def body_shape(stations, axles, radius, corner=0.82, shoulder=0.62, sill=0.5, gap=0.085, bevel=0.012, inner=0.0):
    """The body as one smooth shell, with wheel arches cut out at `axles`.

    `stations`: z: the belly's height, then the side from the sill up over the shoulder
    to the middle, five (x, y), and the crown's height. From the nose to the tail.
    `corner`, `shoulder` and `sill`: how sharp these edges are, 0 .. 1.
    `inner`: how far from the middle the arches begin, for a bonnet lower than its wheels."""
    points, faces = [], []
    stations = list(stations.items())
    for z, (belly, *side, crown) in stations:
        half = [(0.0, belly), *side, (0.0, crown)]
        for x, y in half:
            points.append((x, y, z))
        for x, y in reversed(half[1:-1]):
            points.append((-x, y, z))
    n = 12  # belly, 5 of the side, crown, 5 of the other side
    for s in range(len(stations) - 1):
        for i in range(n):
            a, b = s * n + i, s * n + (i + 1) % n
            faces.append(((a, a + n, b + n, b), 0))
    ends = []
    for s in (0, len(stations) - 1):
        ring = [s * n + i for i in range(n)]
        cap = [(ring[0], ring[1], ring[11]), *((ring[i], ring[i + 1], ring[11 - i], ring[12 - i]) for i in range(1, 5)), (ring[5], ring[6], ring[7])]
        faces += [(tuple(reversed(f)) if s else f, 0) for f in cap]
        ends += ring
    ends = set(ends)

    def creases(edge):
        a, b = edge
        if a in ends and b in ends and a // n == b // n:
            return corner
        if a % n == b % n and a % n in (4, 8):  # the shoulder line
            return shoulder
        if a % n == b % n and a % n in (1, 2, 10, 11):
            return sill
        return 0.0

    thing = smooth_mesh("body", points, faces, creases, 2)
    for z, x in [(z, x) for z in axles for x in ((-inner - 1.5, inner + 1.5) if inner else (0,))]:
        bpy.ops.mesh.primitive_cylinder_add(vertices=40, radius=radius + gap, depth=3, location=(x, radius + 0.03, z), rotation=(0, math.pi / 2, 0))
        cutter = bpy.context.object
        # Keep the middle: only the arches are open.
        cut = thing.modifiers.new("arch", "BOOLEAN")
        cut.object, cut.operation, cut.solver = cutter, "DIFFERENCE", "EXACT"
        cutter.hide_render = True
    edge = thing.modifiers.new("edges", "BEVEL")
    edge.width, edge.segments, edge.limit_method, edge.angle_limit = bevel, 2, "ANGLE", math.radians(50)
    normals = thing.modifiers.new("normals", "WEIGHTED_NORMAL")
    normals.keep_sharp = False
    return thing


def cabin_shape(rows, glass, creases, levels=2):
    """Roof, pillars and windows, from the windscreen's foot to the tail. `rows`: z, then
    the waist, the roof's edge and the roof as (x, y), and the crown's height. `glass`:
    the (row, strip) that are windows; strips 0 and 5 are the sides, 2 and 3 the middle."""
    points, faces = [], []
    for z, waist, edge, roof, crown in rows:
        half = [waist, edge, roof, (0.0, crown)]
        points += [(x, y, z) for x, y in half] + [(-x, y, z) for x, y in reversed(half[:-1])]
    n = 7
    for s in range(len(rows) - 1):
        for i in range(n - 1):
            a = s * n + i
            faces.append(((a, a + n, a + n + 1, a + 1), GLASS if (s, i) in glass else PAINT))
    return smooth_mesh("cabin", points, faces, lambda e: creases(e[0] // n, e[0] % n, e[1] // n, e[1] % n), levels, 2)


def painted(mesh, lay=None):
    """Gives a mesh the livery's coordinates. Corners on a border are doubled, so that no
    triangle stretches from one view to another. `lay`: where a point of this car is on
    the Marlin, which the livery is drawn for."""
    out = Mesh()
    known = {}
    for t in range(0, len(mesh.indices), 3):
        corners = mesh.indices[t:t + 3]
        n = unit(tuple(sum(mesh.normals[i][k] for i in corners) for k in range(3)))
        view = 0 if n[1] > 0.62 else (1 if abs(n[2]) > 0.75 else (2 if n[0] > 0 else 3))
        for i in corners:
            if (i, view) not in known:
                known[i, view] = len(out.positions)
                out.positions.append(mesh.positions[i]), out.normals.append(mesh.normals[i])
                out.uvs.append(livery.car_uv(lay(mesh.positions[i], n) if lay else mesh.positions[i], n)), out.colors.append(mesh.colors[i])
            out.indices.append(known[i, view])
    return out


def split(thing, wanted):
    """One material's part of a Blender mesh, painted white."""
    mesh = from_blender(thing, lambda m: (float(m), 1.0, 1.0))
    keep = Mesh()
    keep.positions, keep.normals, keep.uvs = mesh.positions, mesh.normals, mesh.uvs
    keep.colors = [(1.0, 1.0, 1.0)] * len(mesh.positions)
    for t in range(0, len(mesh.indices), 3):
        if round(mesh.colors[mesh.indices[t]][0]) == wanted:
            keep.indices += mesh.indices[t:t + 3]
    return keep


def flat(mesh, dy=0.0, grow=1.0):
    mesh.positions = [(x * grow, y + dy, z) for x, y, z in mesh.positions]
    return mesh


def shell(art, body, cabin):
    """Puts the two shapes into `art`, and empties Blender again."""
    bpy.context.view_layer.update()
    art.put("paint", split(body, 0))
    art.put("paint", split(cabin, PAINT))
    art.put("glass", flat(split(cabin, GLASS), -0.006, 0.995))
    for thing in list(bpy.data.objects):
        bpy.data.objects.remove(thing)


def wells(art, axles, radius, x=0.92, deep=0.30, gap=0.085):
    """The dark inside of the wheel arches."""
    r = radius + gap + 0.005
    for z in axles:
        for s in (-1, 1):
            well = two_sided(lathe([(r, 0), (r, deep), (0.0, deep + 0.01)], BLACK, 20))
            art.put("trim", well, (s * x, radius + 0.03, z), quat(0, 0, 90 * s))


def finish(art, lay=None):
    """Shade in the corners, and the livery's coordinates for the paint."""
    ground = grid((-4, 0, 4), (8, 0, 0), (0, 0, -8), 1, 1)
    solid = [mesh for name, mesh in art.surfaces.items() if name not in ("lamp", "tail")]
    occlude(solid, [ground], reach=0.9, rays=40, floor=0.25)
    art.surfaces["paint"] = painted(art["paint"], lay)
    if "badge" in art.surfaces:
        art["paint"].add(art.surfaces.pop("badge"))
    return art


def tyre(art, radius, width, letters=(0.75, 0.72, 0.66)):
    """A tyre lying with its face towards +X, turning around X. Returns the rim's radius."""
    w, r = width / 2, radius
    tread = [(r - 0.115, -w * 0.80), (r - 0.05, -w), (r - 0.012, -w * 0.92), (r, -w * 0.72), (r, w * 0.72), (r - 0.012, w * 0.92), (r - 0.05, w), (r - 0.115, w * 0.80)]
    lie = quat(0, 0, -90)
    grey = shade(RUBBER, 1.7)
    art.put("tyre", lathe(tread, sides=36, colors=lambda b, k: RUBBER if b != 3 else (RUBBER if k % 2 else grey)), (0, 0, 0), lie)
    # White letters are for the show: a thin line is enough.
    if letters:
        art.put("tyre", lathe([(r - 0.066, w * 0.985), (r - 0.078, w * 0.965)], letters, 36), (0.002, 0, 0), lie)
    return r - 0.112


def wreck(art, seed=11):
    """Burnt out and beaten: every corner is pushed in a little, by the same rule
    everywhere so that nothing tears."""
    out = Mesh()
    soot = {"paint": (0.055, 0.046, 0.042), "glass": (0.015, 0.014, 0.014), "metal": (0.10, 0.075, 0.06), "trim": (0.02, 0.02, 0.02), "rust": (0.07, 0.05, 0.04)}
    for name, mesh in art.surfaces.items():
        if name not in soot:
            continue
        base = len(out.positions)
        for p, n, c in zip(mesh.positions, mesh.normals, mesh.colors):
            x, y, z = p
            dent = 0.05 * math.sin(3.1 * x + 2.3 * z + seed) + 0.045 * math.sin(5.7 * z - 4.1 * x) * math.sin(3 * y + 1.7)
            sag = -0.07 * max(0.0, y - 0.9) * 2.0 - 0.03 * abs(math.sin(2.1 * z + 0.4))
            out.positions.append((x * (0.985 - 0.05 * abs(dent) * 10 * abs(x)), y + dent * 0.8 + sag, z + 0.5 * dent))
            out.normals.append(n)
            out.uvs.append((x + z * 0.3, z + y))
            rust = 0.5 + 0.5 * math.sin(7 * x + 5.3 * z + 9 * y) * math.sin(4.1 * z - 6 * y + 2 * x)
            k = soot[name]
            burnt = tuple(k[i] + (0.16, 0.055, 0.02)[i] * max(0.0, rust - 0.55) * 1.8 for i in range(3)) if name == "paint" else k
            out.colors.append(shade(burnt, 0.35 + 0.65 * c[0] if name == "paint" else 1.0))
        out.indices += [base + i for i in mesh.indices]
    return out


def beaten(art, seed=3, dents=15):
    """The same car after some hard hits: dents, scraped paint, one headlamp and one tail
    lamp gone. What is stiffer than sheet metal is not in here."""
    rng = np.random.default_rng(seed)
    paint = art["paint"]
    points, normals = np.array(paint.positions), np.array(paint.normals)
    # Where one gets hit: on the flanks, the nose and the tail, and a little on top.
    likely = np.where(points[:, 1] > 0.35, 1.0, 0.0) * np.where(normals[:, 1] > 0.6, 0.25, 1.0) * (normals[:, 1] > -0.2)
    likely *= 0.3 + np.abs(points[:, 2]) / np.abs(points[:, 2]).max()
    chosen = rng.choice(len(points), dents, replace=False, p=likely / likely.sum())
    middles, ways = points[chosen], -normals[chosen]
    radii, depths = rng.uniform(0.28, 0.60, dents), rng.uniform(0.09, 0.17, dents)

    def pushed(at):
        """How far each point moves, and how much of its paint is scraped off."""
        move, scraped = np.zeros_like(at), np.zeros(len(at))
        for middle, way, radius, depth in zip(middles, ways, radii, depths):
            off = at - middle
            near = np.clip(1.0 - (off ** 2).sum(1) / radius ** 2, 0.0, 1.0)
            # Sheet metal folds: a dent has ridges, not just a hollow.
            folds = 1.0 + 0.35 * np.sin(off @ np.array((17.0, 23.0, 14.0)) + 9.0 * middle[2])
            move += (near ** 1.5 * depth * folds)[:, None] * way
            scraped = np.maximum(scraped, near)
        return move, scraped

    out = Art()
    for name in ("paint", "glass", "lamp", "tail"):
        if name not in art.surfaces:
            continue
        mesh = art[name]
        at, n = np.array(mesh.positions), np.array(mesh.normals)
        move, scraped = pushed(at)
        # A surface that is pushed unevenly also looks another way.
        slope = np.stack([((pushed(at + step)[0] - pushed(at - step)[0]) * n).sum(1) / 0.02 for step in np.eye(3) * 0.01], 1)
        turned = n - slope
        turned /= np.linalg.norm(turned, axis=1)[:, None]
        color = np.array(mesh.colors)
        if name == "paint":
            grain = 0.5 + 0.5 * np.sin(at @ np.array((31.0, 67.0, 9.0))) * np.sin(at @ np.array((-12.0, 41.0, 23.0)))
            color = color * (1.0 - 0.75 * np.clip((scraped * (0.6 + 0.8 * grain) - 0.45) * 3.0, 0.0, 1.0))[:, None]
        new = out[name]
        new.positions, new.normals = [tuple(map(float, p)) for p in at + move], [tuple(map(float, p)) for p in turned]
        new.colors, new.uvs, new.indices = [tuple(map(float, c)) for c in color], list(mesh.uvs), list(mesh.indices)
    # Seen from behind, the tail lamp says the most.
    for name, side in (("lamp", 1), ("tail", -1)):
        if name in out.surfaces:
            broken = Mesh()
            whole = out[name]
            keep = []
            for t in range(0, len(whole.indices), 3):
                corners = whole.indices[t:t + 3]
                if all(whole.positions[i][0] * side > 0.12 for i in corners):
                    broken.face([whole.positions[i] for i in corners], (0.35, 0.35, 0.35))
                else:
                    keep += corners
            whole.indices = keep
            out["glass"].add(broken)
    return out


def panel(color):
    """A piece of bodywork that came off: bent, painted outside, bare inside."""
    out = Mesh()
    bend = lambda u, v: (0.42 * u, 0.05 + 0.10 * u * u + 0.05 * math.sin(3.0 * v + 2.0 * u), 0.30 * v * (1.0 - 0.2 * u))
    steps = [i / 3 - 1 for i in range(7)]
    for a, b in zip(steps, steps[1:]):
        for c, d in zip(steps, steps[1:]):
            dirt = 0.55 + 0.45 * math.sin(5 * a + 7 * c) ** 2
            corners = [bend(a, c), bend(a, d), bend(b, d), bend(b, c)]
            out.face(corners, shade(color, dirt))
            out.face(corners[::-1], (0.08, 0.08, 0.085))
    return out


def bumper():
    """Bent in the middle."""
    return tube([(0.78 * u, 0.08, 0.20 * abs(u) - 0.05) for u in (-1, -0.7, -0.3, 0.05, 0.4, 0.75, 1)], 0.055, (0.55, 0.55, 0.57), 8)


def coarse(mesh, size):
    """Merges the corners that share a cube of `size` metres: for what nobody looks at
    closely, at a fraction of the download."""
    out, cells, place = Mesh(), {}, []
    for p, n, c in zip(mesh.positions, mesh.normals, mesh.colors):
        # Sheets back to back stay two sheets.
        key = (*(math.floor(v / size) for v in p), *(round(v) for v in n))
        cells.setdefault(key, []).append((p, n, c))
        place.append(key)
    index = {}
    for key, corners in cells.items():
        index[key] = len(out.positions)
        middle = lambda k: tuple(sum(corner[k][i] for corner in corners) / len(corners) for i in range(3))
        out.positions.append(middle(0)), out.normals.append(unit(middle(1))), out.colors.append(middle(2)), out.uvs.append((0.0, 0.0))
    # One place for all sheets that meet in a cube, or there would be gaps.
    together = {}
    for key in cells:
        together.setdefault(key[:3], []).append(index[key])
    for group in together.values():
        at = tuple(sum(out.positions[i][k] for i in group) / len(group) for k in range(3))
        for i in group:
            out.positions[i] = at
    seen = set()
    for t in range(0, len(mesh.indices), 3):
        a, b, c = (index[place[i]] for i in mesh.indices[t:t + 3])
        cubes = {out.positions[a], out.positions[b], out.positions[c]}
        if len(cubes) == 3 and (a, b, c) not in seen:
            seen.update(((a, b, c), (b, c, a), (c, a, b)))
            out.indices += [a, b, c]
    return out


def lay_along(top, side=None, rise=0.0):
    """Where a car's points lie in the Marlin's livery: its length is stretched piece by
    piece. `top` and `side`: (z here, z on the Marlin), from the nose to the tail. Round
    a mark the two must run at the same pace, or it is squashed. `rise`: how much higher
    than the Marlin's its sides are."""

    def at(points, z):
        for (a, u), (b, v) in zip(points, points[1:]):
            if z >= b or (b, v) == points[-1]:
                return u + (z - a) * (v - u) / (b - a)

    def lay(p, n):
        above = n[1] > 0.62
        # A bigger car than the Marlin stays inside its part of the picture.
        x, y = max(-1.0, min(1.0, p[0])), min(1.38, p[1] - (0 if above else rise))
        return (x, y, at(top if above else (side or top), p[2]))

    return lay


def badge(half):
    """A square panel, seen from +Z, with the seat's mark on it: a piece of the livery's door."""
    uv = lambda x, y: livery.car_uv((1.0, 0.665 + 0.24 * y, 0.02 - 0.24 * x), (1.0, 0.0, 0.0))
    corners = ((-1, -1), (1, -1), (1, 1), (-1, 1))
    mesh = Mesh()
    mesh.face([(x * half, y * half, 0.0) for x, y in corners], uvs=[uv(x, y) for x, y in corners])
    return mesh


def rusty(mesh, clean, strength=1.0):
    """Tints a mesh from its `clean` colour to rust, in patches and towards the ground."""
    for i, (x, y, z) in enumerate(mesh.positions):
        patch = 0.5 + 0.28 * math.sin(5.1 * z + 3.7 * y) * math.sin(4.3 * x - 2.1 * z + 1.0) + 0.22 * math.sin(11.0 * z + 7.0 * x) * math.sin(13.0 * y + 5.0 * z)
        much = max(0.0, min(1.0, (patch - 0.32 + 0.35 * max(0.0, 0.9 - y)) * 2.2 * strength))
        rust = shade((0.30, 0.105, 0.035), 0.65 + 0.7 * patch)
        mesh.colors[i] = tuple(c * (a + (b - a) * much) for c, a, b in zip(mesh.colors[i], clean, rust))
    return mesh


def arch_lips(art, axles, radius, x, color=BLACK, thick=0.022, gap=0.085, surface="trim"):
    """A rubber lip round every wheel arch."""
    r = radius + gap + 0.004
    for z in axles:
        for s in (-1, 1):
            arc = [math.radians(a) for a in range(-14, 195, 13)]
            art.put(surface, tube([(s * x, radius + 0.03 + r * math.sin(a), z + r * math.cos(a)) for a in arc], thick, color, 7))
