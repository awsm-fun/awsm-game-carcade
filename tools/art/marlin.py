"""The Marlin: a long-nosed coupe from an age that loved cars, armed later.

Metres, +Y up, nose towards +Z, wheels standing on Y = 0. The body stays inside the
box the game collides with (app/src/sim/cars.c).
"""

import math

import bpy

import livery
from bundle import Mesh, ball, unit
from kit import Art, beam, from_blender, grid, lathe, occlude, shade, text, tube, two_sided
from layout import quat

RADIUS, WIDTH, TRACK, FRONT, BACK = 0.38, 0.26, 0.86, 1.45, -1.40
RUBBER, BLACK, GUNMETAL, CHROME = (0.028, 0.027, 0.028), (0.02, 0.02, 0.022), (0.20, 0.21, 0.23), (0.62, 0.62, 0.64)
RED, AMBER, LAMP = (1.0, 0.012, 0.006), (1.0, 0.38, 0.04), (1.0, 0.86, 0.62)

# z: the belly, then the side from the sill up over the shoulder to the middle, (x, y).
BODY = {
    2.33: (0.46, (0.62, 0.46), (0.80, 0.48), (0.86, 0.60), (0.85, 0.735), (0.76, 0.775), 0.785),
    2.20: (0.36, (0.66, 0.36), (0.885, 0.40), (0.925, 0.58), (0.905, 0.775), (0.79, 0.825), 0.835),
    1.98: (0.32, (0.70, 0.32), (0.925, 0.36), (0.955, 0.58), (0.93, 0.81), (0.79, 0.862), 0.872),
    1.45: (0.30, (0.72, 0.30), (0.945, 0.34), (0.975, 0.58), (0.955, 0.865), (0.80, 0.905), 0.915),
    0.80: (0.30, (0.72, 0.30), (0.930, 0.33), (0.950, 0.57), (0.940, 0.875), (0.83, 0.918), 0.935),
    0.10: (0.30, (0.72, 0.30), (0.925, 0.33), (0.940, 0.57), (0.930, 0.880), (0.84, 0.920), 0.930),
    -0.70: (0.30, (0.72, 0.30), (0.930, 0.33), (0.950, 0.58), (0.945, 0.900), (0.85, 0.940), 0.945),
    -1.40: (0.32, (0.72, 0.32), (0.945, 0.36), (0.978, 0.62), (0.968, 0.945), (0.84, 0.980), 0.985),
    -2.00: (0.38, (0.70, 0.38), (0.915, 0.42), (0.955, 0.64), (0.935, 0.955), (0.81, 0.990), 0.998),
    -2.28: (0.46, (0.66, 0.46), (0.870, 0.48), (0.910, 0.64), (0.890, 0.945), (0.79, 0.985), 0.995),
}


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


def body_shape():
    """The body as one smooth shell, with wheel arches cut out."""
    points, faces, kind = [], [], {}
    stations = list(BODY.items())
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
            return 0.82
        if a % n == b % n and a % n in (4, 8):  # the shoulder line
            return 0.62
        if a % n == b % n and a % n in (1, 2, 10, 11):
            return 0.5
        return 0.0

    thing = smooth_mesh("body", points, faces, creases, 2)
    for z in (FRONT, BACK):
        bpy.ops.mesh.primitive_cylinder_add(vertices=40, radius=RADIUS + 0.085, depth=3, location=(0, RADIUS + 0.03, z), rotation=(0, math.pi / 2, 0))
        cutter = bpy.context.object
        # Keep the middle: only the arches are open.
        cut = thing.modifiers.new("arch", "BOOLEAN")
        cut.object, cut.operation, cut.solver = cutter, "DIFFERENCE", "EXACT"
        cutter.hide_render = True
    edge = thing.modifiers.new("edges", "BEVEL")
    edge.width, edge.segments, edge.limit_method, edge.angle_limit = 0.012, 2, "ANGLE", math.radians(50)
    normals = thing.modifiers.new("normals", "WEIGHTED_NORMAL")
    normals.keep_sharp = False
    return thing


PAINT_, GLASS_ = 0, 1


def cabin_shape():
    """Roof, pillars and windows: station by station from the windscreen's foot to the tail."""
    #        z      waist          roof's edge    roof          crown
    rows = [(0.86, (0.80, 0.925), (0.74, 0.935), (0.66, 0.940), 0.955),
            (0.22, (0.82, 0.915), (0.655, 1.255), (0.575, 1.292), 1.312),
            (-0.42, (0.83, 0.925), (0.645, 1.280), (0.565, 1.318), 1.336),
            (-0.86, (0.83, 0.940), (0.640, 1.262), (0.560, 1.298), 1.315),
            (-1.92, (0.76, 0.985), (0.700, 0.995), (0.620, 1.000), 1.008)]
    points, faces = [], []
    for z, waist, edge, roof, crown in rows:
        half = [waist, edge, roof, (0.0, crown)]
        points += [(x, y, z) for x, y in half] + [(-x, y, z) for x, y in reversed(half[:-1])]
    n = 7
    glass = {(0, 2), (0, 3), (3, 2), (3, 3), (0, 0), (0, 5), (1, 0), (1, 5)}
    for s in range(len(rows) - 1):
        for i in range(n - 1):
            a = s * n + i
            faces.append(((a, a + n, a + n + 1, a + 1), GLASS_ if (s, i) in glass else PAINT_))

    def creases(edge):
        a, b = edge
        i, j, s, t = a % n, b % n, a // n, b // n
        if i == j and i in (1, 2, 4, 5):
            return 0.55
        if s == t and s in (1, 3):
            return 0.45
        return 1.0 if s in (0, 4) and s == t else 0.0

    return smooth_mesh("cabin", points, faces, creases, 2, 2)


def painted(mesh):
    """Gives a mesh the livery's coordinates. Corners on a border are doubled, so that no
    triangle stretches from one view to another."""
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
                out.uvs.append(livery.car_uv(mesh.positions[i], n)), out.colors.append(mesh.colors[i])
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


def car():
    """The car without its wheels, as meshes by surface."""
    art = Art(3)
    body, cabin = body_shape(), cabin_shape()
    bpy.context.view_layer.update()
    art.put("paint", split(body, 0))
    art.put("paint", split(cabin, PAINT_))
    art.put("glass", flat(split(cabin, GLASS_), -0.006, 0.995))
    for thing in list(bpy.data.objects):
        bpy.data.objects.remove(thing)

    # ── Under the arches, and below ──
    for z in (FRONT, BACK):
        for s in (-1, 1):
            well = lathe([(0.47, 0), (0.47, 0.30), (0.0, 0.31)], BLACK, 20)
            well = two_sided(well)
            art.put("trim", well, (s * 0.92, RADIUS + 0.03, z), quat(0, 0, 90 * s))
    art.put("trim", beam((0.66, 0.05, 1.95), 0.02, BLACK), (0, 0.31, 0.0))
    for s in (-1, 1):
        art.put("trim", beam((0.035, 0.045, 0.72), 0.015, BLACK), (s * 0.925, 0.315, 0.02))
        art.put("metal", tube([(s * 0.95, 0.33, 0.78), (s * 1.0 * 0.965, 0.32, 0.70), (s * 0.965, 0.32, -0.66), (s * 0.95, 0.33, -0.76)], 0.03, GUNMETAL, 8))

    # ── The nose: a dark mouth, four lamps, a bar to push with ──
    art.put("trim", beam((0.80, 0.115, 0.02), 0.01, BLACK), (0, 0.635, 2.325))
    for i in range(6):
        art.put("metal", beam((0.42, 0.006, 0.012), 0.003, GUNMETAL), (0, 0.555 + i * 0.032, 2.345))
    for s in (-1, 1):
        for x in (0.53, 0.70):
            art.put("metal", lathe([(0.082, 0), (0.086, 0.03), (0.070, 0.035), (0.068, 0.012)], CHROME, 20), (s * x, 0.64, 2.32), quat(0, -90))
            art.put("lamp", lathe([(0.068, 0.012), (0.045, 0.028), (0.0, 0.034)], shade(LAMP, 0.55), 16), (s * x, 0.64, 2.32), quat(0, -90))
        art.put("lamp", beam((0.055, 0.022, 0.012), 0.005, shade(AMBER, 0.6)), (s * 0.70, 0.505, 2.33))
    bar = lambda y, w: [(-w, y, 2.24), (-w * 0.93, y, 2.315), (0, y, 2.325), (w * 0.93, y, 2.315), (w, y, 2.24)]
    art.put("metal", tube(bar(0.47, 0.80), 0.032, CHROME, 10))
    for s in (-1, 1):
        art.put("metal", tube([(s * 0.30, 0.42, 2.28), (s * 0.30, 0.60, 2.335), (s * 0.27, 0.80, 2.30)], 0.024, GUNMETAL, 8))
    art.put("metal", tube([(-0.27, 0.80, 2.30), (0.27, 0.80, 2.30)], 0.024, GUNMETAL, 8))

    # ── The hood: a scoop with two guns lying in it ──
    art.put("paint", beam((0.21, 0.045, 0.40), 0.03, (1, 1, 1)), (0, 0.965, 1.28), quat(0, -1.5))
    art.put("trim", beam((0.17, 0.028, 0.02), 0.008, BLACK), (0, 0.965, 1.675))
    for s in (-1, 1):
        x = s * 0.095
        art.put("metal", tube([(x, 0.985, 1.30), (x, 0.975, 2.02)], 0.022, GUNMETAL, 10))
        art.put("metal", tube([(x, 0.977, 1.90), (x, 0.974, 2.09)], 0.034, shade(GUNMETAL, 0.7), 10))
        for k in range(5):
            art.put("metal", tube([(x, 0.982, 1.70 + k * 0.035), (x, 0.982, 1.715 + k * 0.035)], 0.031, GUNMETAL, 10))
        art.put("metal", beam((0.06, 0.05, 0.15), 0.012, shade(GUNMETAL, 0.8)), (x, 1.02, 1.22))
        art.put("metal", beam((0.012, 0.012, 0.03), 0.004, CHROME), (s * 0.60, 0.925, 1.93))
    art.put("trim", beam((0.70, 0.012, 0.055), 0.006, BLACK), (0, 0.945, 0.86))
    for s in (-1, 1):
        art.put("trim", tube([(s * 0.36, 0.955, 0.84), (s * 0.12, 1.02, 0.70)], 0.008, BLACK, 5))

    # ── Mirrors, handles, gutters ──
    for s in (-1, 1):
        art.put("trim", tube([(s * 0.84, 0.95, 0.52), (s * 0.90, 1.00, 0.50)], 0.014, BLACK, 6))
        art.put("paint", ball(0.062, (1, 1, 1), sides=12), (s * 0.925, 1.015, 0.50))
        art.put("metal", beam((0.012, 0.012, 0.06), 0.005, CHROME), (s * 0.948, 0.80, -0.42))
        art.put("trim", tube([(s * 0.81, 0.934, 0.80), (s * 0.835, 0.925, 0.20), (s * 0.842, 0.935, -0.42), (s * 0.84, 0.95, -0.85)], 0.011, BLACK, 6))
        art.put("trim", tube([(s * 0.725, 0.955, 0.80), (s * 0.645, 1.27, 0.21)], 0.013, BLACK, 6))

    # ── The back window under its slats: you look at this all the time ──
    for i in range(7):
        t = (i + 0.5) / 7
        y, z = 1.318 - 0.292 * t, -0.90 - 0.90 * t
        art.put("paint", beam((0.545 + 0.045 * t, 0.009, 0.062), 0.004, (1, 1, 1)), (0, y + 0.028, z), quat(0, 4))
    for x in (-0.42, 0, 0.42):
        art.put("trim", tube([(x, 1.325, -0.88), (x * 1.08, 1.02, -1.82)], 0.012, BLACK, 6))

    # ── The tail ──
    art.put("paint", beam((0.80, 0.022, 0.085), 0.014, (1, 1, 1)), (0, 1.045, -2.17), quat(0, -11))
    for s in (-1, 1):
        art.put("paint", beam((0.02, 0.035, 0.05), 0.008, (1, 1, 1)), (s * 0.70, 1.015, -2.16))
    art.put("trim", beam((0.80, 0.115, 0.02), 0.012, BLACK), (0, 0.80, -2.275))
    for s in (-1, 1):
        for i in range(3):
            x = s * (0.37 + i * 0.155)
            # A chrome frame, a dark red glass in it, and behind that the bulb.
            for dx, dy, w, h in ((0, 0.080, 0.070, 0.008), (0, -0.080, 0.070, 0.008), (0.066, 0, 0.007, 0.086), (-0.066, 0, 0.007, 0.086)):
                art.put("metal", beam((w, h, 0.024), 0.004, CHROME), (x + dx, 0.80 + dy, -2.300))
            art.put("tail", beam((0.060, 0.073, 0.008), 0.004, shade(RED, 0.16)), (x, 0.80, -2.292))
            for k in range(5):
                art.put("tail", beam((0.056, 0.0045, 0.006), 0.002, shade(RED, 0.5)), (x, 0.80 + (k - 2) * 0.028, -2.301))
            art.put("tail", ball(0.034, shade(RED, 1.5 if i else 2.0), sides=12), (x, 0.80, -2.284))
    words = text("MARLIN", 0.095, 0.004, CHROME, 1.35)
    art.put("metal", words, (0, 0.80, -2.300), quat(180))
    art.put("metal", tube([(-0.80, 0.60, -2.22), (-0.76, 0.60, -2.30), (0, 0.60, -2.32), (0.76, 0.60, -2.30), (0.80, 0.60, -2.22)], 0.040, CHROME, 10))
    art.put("trim", beam((0.60, 0.075, 0.03), 0.015, BLACK), (0, 0.46, -2.245))
    for x in (-0.36, -0.18, 0.0, 0.18, 0.36):
        art.put("trim", beam((0.008, 0.07, 0.07), 0.003, GUNMETAL), (x, 0.43, -2.24))
    for s in (-1, 1):
        for k in (0.50, 0.62):
            pipe = lathe([(0.046, 0), (0.050, 0.16), (0.040, 0.16), (0.038, 0.02), (0.0, 0.02)], sides=14, colors=(CHROME, CHROME, BLACK, BLACK))
            art.put("metal", pipe, (s * k, 0.42, -2.19), quat(0, 90))
    # Rocket tubes, one on each side of the roof.
    for s in (-1, 1):
        art.put("metal", tube([(s * 0.60, 1.335, -0.62), (s * 0.60, 1.335, 0.02)], 0.050, GUNMETAL, 12))
        art.put("trim", tube([(s * 0.60, 1.335, 0.021), (s * 0.60, 1.335, 0.024)], 0.040, BLACK, 12))
        for z in (-0.5, -0.1):
            art.put("trim", beam((0.05, 0.022, 0.03), 0.006, BLACK), (s * 0.585, 1.292, z))
    return art


def finish(art):
    """Shade in the corners, and the livery's coordinates for the paint."""
    ground = grid((-4, 0, 4), (8, 0, 0), (0, 0, -8), 1, 1)
    solid = [mesh for name, mesh in art.surfaces.items() if name not in ("lamp", "tail")]
    occlude(solid, [ground], reach=0.9, rays=40, floor=0.25)
    art.surfaces["paint"] = painted(art["paint"])
    return art


def wheel():
    """Lying with its face towards +X, turning around X."""
    art = Art(4)
    w, r = WIDTH / 2, RADIUS
    tread = [(r - 0.115, -w * 0.80), (r - 0.05, -w), (r - 0.012, -w * 0.92), (r, -w * 0.72), (r, w * 0.72), (r - 0.012, w * 0.92), (r - 0.05, w), (r - 0.115, w * 0.80)]
    lie = quat(0, 0, -90)
    grey = shade(RUBBER, 1.7)
    art.put("tyre", lathe(tread, sides=36, colors=lambda b, k: RUBBER if b != 3 else (RUBBER if k % 2 else grey)), (0, 0, 0), lie)
    # White letters are for the show: a thin line is enough.
    art.put("tyre", lathe([(r - 0.066, w * 0.985), (r - 0.078, w * 0.965)], (0.75, 0.72, 0.66), 36), (0.002, 0, 0), lie)
    rim = r - 0.112
    art.put("metal", lathe([(rim - 0.03, -w * 0.7), (rim + 0.008, -w * 0.82), (rim + 0.012, w * 0.80), (rim, w * 0.86), (rim - 0.018, w * 0.80), (rim - 0.03, w * 0.2)], CHROME, 32), (0, 0, 0), lie)
    art.put("metal", lathe([(rim - 0.03, w * 0.02), (0.0, w * 0.02)], shade(GUNMETAL, 0.25), 24), (0, 0, 0), lie)
    art.put("metal", lathe([(0.19, w * 0.05), (0.19, w * 0.16), (0.06, w * 0.17)], shade(CHROME, 0.5), 28), (0, 0, 0), lie)
    for i in range(5):
        a = i * 72
        art.put("metal", beam((0.014, 0.105, 0.034), 0.010, shade(GUNMETAL, 1.7)), (w * 0.60, 0.135 * math.cos(math.radians(a)), 0.135 * math.sin(math.radians(a))), quat(0, -a))
        n = math.radians(a + 36)
        art.put("metal", ball(0.011, CHROME, sides=6), (w * 0.74, 0.045 * math.cos(n), 0.045 * math.sin(n)))
    art.put("metal", lathe([(0.075, w * 0.45), (0.070, w * 0.72), (0.030, w * 0.80), (0.0, w * 0.82)], shade(GUNMETAL, 1.7), 18), (0, 0, 0), lie)
    return art


def wreck(art, seed=11):
    """Burnt out and beaten: every corner is pushed in a little, by the same rule
    everywhere so that nothing tears."""
    out = Mesh()
    soot = {"paint": (0.055, 0.046, 0.042), "glass": (0.015, 0.014, 0.014), "metal": (0.10, 0.075, 0.06), "trim": (0.02, 0.02, 0.02)}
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
