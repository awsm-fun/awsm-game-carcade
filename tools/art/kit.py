"""Shapes with bevelled edges, tubes, lettering, and shade in the corners.

Runs inside Blender, which brings the fonts and the ray casting.
"""

import math
import pathlib
import random

import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

from bundle import Mesh, unit
from layout import quat, rotate


def mul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def shade(color, amount):
    return tuple(max(0.0, min(1.0, c * amount)) for c in color)


class Art:
    """Meshes by surface: everything that shares a material becomes one mesh."""

    def __init__(self, seed=1):
        self.surfaces = {}
        self.random = random.Random(seed)

    def __getitem__(self, surface):
        return self.surfaces.setdefault(surface, Mesh())

    def put(self, surface, mesh, position=(0, 0, 0), rotation=quat(), frame=None):
        """`frame`: a layout piece whose middle and turn the position is relative to."""
        if frame is not None:
            moved = rotate(frame.rotation, position)
            position = tuple(moved[i] + frame.position[i] for i in range(3))
            rotation = mul(frame.rotation, rotation)
        self[surface].add(mesh, position, rotation)


def grid(corner, du, dv, nu, nv, color=(1, 1, 1), uv=None):
    """A flat sheet with shared corners, from `corner` along du and dv; seen from du x dv."""
    mesh = Mesh()
    n = unit((du[1] * dv[2] - du[2] * dv[1], du[2] * dv[0] - du[0] * dv[2], du[0] * dv[1] - du[1] * dv[0]))
    for j in range(nv + 1):
        for i in range(nu + 1):
            p = tuple(corner[k] + du[k] * i / nu + dv[k] * j / nv for k in range(3))
            mesh.positions.append(p)
            mesh.normals.append(n)
            mesh.uvs.append(uv(p) if uv else Mesh._project(p, n))
            mesh.colors.append(color)
    for j in range(nv):
        for i in range(nu):
            a = j * (nu + 1) + i
            b, c, d = a + 1, a + nu + 2, a + nu + 1
            mesh.indices += [a, b, c, a, c, d]
    return mesh


def beam(half, bevel=0.02, color=(1, 1, 1), offset=0.0, faces="xXyYzZ", step=0.0):
    """A box with its edges cut off. The grain runs along its longest side.
    `step`: divides long faces, so that shade can vary along them."""
    h = half
    long = max(range(3), key=lambda i: h[i])
    mesh = Mesh()
    b = min(bevel, min(h) * 0.45)
    b = b if b > 0.008 else 0.0  # nobody sees less, and it costs as much

    def uv(p, axis):
        others = [i for i in range(3) if i != axis]
        along = long if long != axis else others[1]
        side = others[0] if others[1] == along else others[1]
        return (p[side] + offset * 3.7 + axis * 0.5, p[along] + offset * 7.1)

    def side(axis, sign):
        i, j = (axis + 1) % 3, (axis + 2) % 3
        pieces = max(1, round(2 * h[long] / step)) if step and long != axis else 1
        for k in range(pieces):
            lo, hi = -1 + 2 * k / pieces, -1 + 2 * (k + 1) / pieces
            corners = []
            for a, c in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                p = [0.0, 0.0, 0.0]
                p[axis] = sign * h[axis]
                p[i], p[j] = a * (h[i] - b), c * (h[j] - b)
                if pieces > 1:
                    along = a if long == i else c
                    p[long] = (hi if along > 0 else lo) * (h[long] - b)
                corners.append(tuple(p))
            if sign < 0:
                corners.reverse()
            mesh.face(corners, color, uvs=[uv(p, axis) for p in corners])

    for axis, name in enumerate("xyz"):
        if name in faces:
            side(axis, -1)
        if name.upper() in faces:
            side(axis, 1)
    if b > 0.001 and faces == "xXyYzZ":
        light = shade(color, 1.12)
        for axis in range(3):  # the edges along `axis`
            i, j = (axis + 1) % 3, (axis + 2) % 3
            for si in (-1, 1):
                for sj in (-1, 1):
                    corners = []
                    for end, first in ((-1, True), (-1, False), (1, False), (1, True)):
                        p = [0.0, 0.0, 0.0]
                        p[axis] = end * (h[axis] - b)
                        p[i] = si * (h[i] if first else h[i] - b)
                        p[j] = sj * (h[j] - b if first else h[j])
                        corners.append(tuple(p))
                    if si * sj < 0:
                        corners.reverse()
                    mesh.face(corners, light, uvs=[uv(p, i) for p in corners])
        for sx in (-1, 1):
            for sy in (-1, 1):
                for sz in (-1, 1):
                    s = (sx, sy, sz)
                    corners = [tuple(s[k] * (h[k] if k == axis else h[k] - b) for k in range(3)) for axis in range(3)]
                    if sx * sy * sz < 0:
                        corners.reverse()
                    mesh.face(corners, light)
    return mesh


def tube(points, radius, color=(1, 1, 1), sides=8, caps=True):
    """A pipe along the points. `radius` may be a list, one for each point."""
    mesh = Mesh()
    points = [Vector(p) for p in points]
    radii = radius if isinstance(radius, (list, tuple)) else [radius] * len(points)
    side, rings, run = None, [], 0.0
    for i, p in enumerate(points):
        ahead = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
        if side is None:
            side = ahead.cross(Vector((0, 1, 0)) if abs(ahead.y) < 0.9 else Vector((1, 0, 0))).normalized()
        side = (side - ahead * side.dot(ahead)).normalized()
        up = side.cross(ahead)
        if i:
            run += (p - points[i - 1]).length
        ring = []
        for k in range(sides + 1):
            a = 2 * math.pi * k / sides
            n = side * math.cos(a) + up * math.sin(a)
            ring.append((tuple(p + n * radii[i]), tuple(n), (k / sides * 2 * math.pi * radii[0], run)))
        rings.append(ring)
    base = len(mesh.positions)
    for ring in rings:
        for p, n, t in ring:
            mesh.positions.append(p), mesh.normals.append(n), mesh.uvs.append(t), mesh.colors.append(color)
    w = sides + 1
    for i in range(len(rings) - 1):
        for k in range(sides):
            a, b = base + i * w + k, base + (i + 1) * w + k
            mesh.indices += [a, a + 1, b + 1, a, b + 1, b]
    if caps:
        mesh.face([p for p, _, _ in reversed(rings[0][:-1])], color)
        mesh.face([p for p, _, _ in rings[-1][:-1]], color)
    # Wound the way its normals point.
    a, b, c = (Vector(mesh.positions[i]) for i in mesh.indices[:3])
    if (b - a).cross(c - a).dot(Vector(mesh.normals[mesh.indices[0]])) < 0:
        for t in range(0, len(mesh.indices), 3):
            mesh.indices[t + 1], mesh.indices[t + 2] = mesh.indices[t + 2], mesh.indices[t + 1]
        if caps:
            for k in range(base + len(rings) * w, len(mesh.normals)):
                mesh.normals[k] = tuple(-x for x in mesh.normals[k])
    return mesh


def lathe(profile, color=(1, 1, 1), sides=24, colors=None, sharp=35):
    """Turns (radius, height) points around +Y, from the bottom up. `colors`: one for
    each band, or a function of (band, side)."""
    mesh = Mesh()
    slopes = []
    for (r0, y0), (r1, y1) in zip(profile, profile[1:]):
        slopes.append(unit((y1 - y0, r0 - r1, 0)))
    for band, ((r0, y0), (r1, y1)) in enumerate(zip(profile, profile[1:])):
        n = slopes[band]

        def soften(other):
            if other is None or n[0] * other[0] + n[1] * other[1] < math.cos(math.radians(sharp)):
                return n
            return unit((n[0] + other[0], n[1] + other[1], 0))

        low = soften(slopes[band - 1] if band else None)
        high = soften(slopes[band + 1] if band + 1 < len(slopes) else None)
        for k in range(sides):
            a, b = 2 * math.pi * k / sides, 2 * math.pi * (k + 1) / sides
            at = lambda r, y, t: (r * math.sin(t), y, r * math.cos(t))
            turn = lambda m, t: (m[0] * math.sin(t), m[1], m[0] * math.cos(t))
            c = color if colors is None else (colors(band, k) if callable(colors) else colors[band])
            size = max(r0, r1)
            corners = [(at(r0, y0, a), turn(low, a), (a * size, y0)), (at(r0, y0, b), turn(low, b), (b * size, y0)),
                       (at(r1, y1, b), turn(high, b), (b * size, y1)), (at(r1, y1, a), turn(high, a), (a * size, y1))]
            if r0 < 1e-5:
                corners = [corners[0], corners[2], corners[3]]
            elif r1 < 1e-5:
                corners = corners[:3]
            mesh.face([p for p, _, _ in corners], c, [m for _, m, _ in corners], [t for _, _, t in corners])
    return mesh


def two_sided(mesh):
    """Leaves and cloth, seen from both sides."""
    base = len(mesh.positions)
    mesh.positions += mesh.positions[:base]
    mesh.normals += [tuple(-x for x in n) for n in mesh.normals[:base]]
    mesh.uvs += mesh.uvs[:base]
    mesh.colors += mesh.colors[:base]
    back = []
    for t in range(0, len(mesh.indices), 3):
        a, b, c = mesh.indices[t:t + 3]
        back += [base + a, base + c, base + b]
    mesh.indices += back
    return mesh


def from_blender(thing, color=(1, 1, 1), turned=False):
    """The finished mesh of a Blender object. Blender is Z up; `turned` turns it to Y up."""
    seen = thing.evaluated_get(bpy.context.evaluated_depsgraph_get())
    data = seen.to_mesh()
    data.calc_loop_triangles()
    turn = (lambda v: (v[0], v[2], -v[1])) if turned else tuple
    layer = data.uv_layers.active
    mesh, found = Mesh(), {}
    for triangle in data.loop_triangles:
        for loop in triangle.loops:
            vertex = data.loops[loop].vertex_index
            normal = tuple(round(x, 3) for x in data.corner_normals[loop].vector)
            uv = tuple(layer.data[loop].uv) if layer else (0.0, 0.0)
            tint = color(triangle.material_index) if callable(color) else color
            key = (vertex, normal, uv, tint)
            if key not in found:
                found[key] = len(mesh.positions)
                mesh.positions.append(turn(data.vertices[vertex].co))
                mesh.normals.append(unit(turn(normal)))
                mesh.uvs.append(uv)
                mesh.colors.append(tint)
            mesh.indices.append(found[key])
    seen.to_mesh_clear()
    return mesh


def lettering():
    """Inter, which comes with Blender and is free to use (docs/CREDITS.md)."""
    folder = pathlib.Path(bpy.utils.system_resource("DATAFILES")) / "fonts"
    return bpy.data.fonts.load(str(folder / "Inter.woff2"), check_existing=True)


def text(words, size=1.0, depth=0.05, color=(1, 1, 1), spacing=1.0):
    """Letters standing in the XY plane, read from +Z, centred."""
    curve = bpy.data.curves.new("words", "FONT")
    curve.font = lettering()
    curve.body, curve.size, curve.extrude = words, size, depth
    curve.align_x, curve.align_y, curve.space_character = "CENTER", "CENTER", spacing
    curve.resolution_u = 2
    curve.offset = size * 0.022  # a little bolder
    thing = bpy.data.objects.new("words", curve)
    bpy.context.collection.objects.link(thing)
    bpy.context.view_layer.update()
    mesh = from_blender(thing, color)
    bpy.data.objects.remove(thing)
    bpy.data.curves.remove(curve)
    return mesh


def width(mesh):
    return max(p[0] for p in mesh.positions) - min(p[0] for p in mesh.positions)


def occlude(meshes, others=(), reach=3.5, rays=28, floor=0.32, seed=5):
    """Darkens the colours of `meshes` where little sky gets in. `others` only cast shade."""
    points, triangles = [], []
    for mesh in [*meshes, *others]:
        base = len(points)
        points += mesh.positions
        idx = mesh.indices
        triangles += [(base + idx[t], base + idx[t + 1], base + idx[t + 2]) for t in range(0, len(idx), 3)]
    tree = BVHTree.FromPolygons(points, triangles, all_triangles=True)
    dice = random.Random(seed)
    # Directions over a hemisphere, more of them straight up.
    fan = []
    for i in range(rays):
        r, a = math.sqrt((i + 0.5) / rays), i * 2.39996
        fan.append((r * math.cos(a), r * math.sin(a), math.sqrt(1 - r * r)))
    known = {}
    for mesh in meshes:
        for i, (p, n) in enumerate(zip(mesh.positions, mesh.normals)):
            key = (*(round(x, 2) for x in p), *(round(x, 1) for x in n))
            if key not in known:
                normal = Vector(n)
                side = normal.cross(Vector((0, 1, 0)) if abs(normal.y) < 0.9 else Vector((1, 0, 0))).normalized()
                up = normal.cross(side)
                start = Vector(p) + normal * 0.02
                spin = dice.random() * 6.28
                cos, sin = math.cos(spin), math.sin(spin)
                open_sky = 0.0
                for x, y, z in fan:
                    x, y = x * cos - y * sin, x * sin + y * cos
                    hit = tree.ray_cast(start, side * x + up * y + normal * z, reach)
                    open_sky += 1.0 if hit[0] is None else min(1.0, hit[3] / reach) ** 0.8
                known[key] = floor + (1 - floor) * open_sky / rays
            mesh.colors[i] = shade(mesh.colors[i], known[key])
    return len(known)
