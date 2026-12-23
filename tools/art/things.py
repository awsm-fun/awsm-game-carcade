"""What lies about, flies, and burns: loose things, pickups, shots and effects."""

import math
import random

from bundle import Mesh, ball, unit
from kit import Art, beam, grid, lathe, occlude, shade, text, tube
from layout import quat
from pier import CORAL, CREAM, CYAN_GLOW, DARK, GOLD_GLOW, MUSTARD, NAVY, PINK_GLOW, RED_GLOW, STEEL, TEAL, WHITE

RED, GREEN, SILVER, ORANGE, BLUE = (1.0, 0.10, 0.04), (0.16, 1.0, 0.22), (0.72, 0.80, 0.95), (1.0, 0.36, 0.03), (0.10, 0.55, 1.0)


# ── Loose things: as big as their bodies in app/src/sim/arena.c ────────────


def crate():
    art, h = Art(1), 0.55
    art.put("planks", beam((h - 0.03, h - 0.03, h - 0.03), 0.01, (0.80, 0.74, 0.66)))
    for a in range(3):
        for i in (-1, 1):
            for j in (-1, 1):
                size, at = [0.055, 0.055, 0.055], [0, 0, 0]
                size[a] = h
                at[(a + 1) % 3], at[(a + 2) % 3] = i * (h - 0.055), j * (h - 0.055)
                art.put("planks", beam(tuple(size), 0.012, (1.0, 0.95, 0.88), i + j + a), tuple(at))
    for turn in (0, 90, 180, 270):
        art.put("planks", beam((0.05, 0.62, 0.02), 0.008, (0.95, 0.9, 0.84), turn), (0, 0, h - 0.028) if turn == 0 else rotated(turn, h - 0.028),
                mix_turn(turn, 45))
    return art


def rotated(turn, far):
    a = math.radians(turn)
    return (far * math.sin(a), 0, far * math.cos(a))


def mix_turn(yaw, roll):
    return quat(yaw, 0, roll)


def barrel():
    art, r, h = Art(2), 0.38, 0.55
    side = [(0.0, -h), (r - 0.03, -h), (r - 0.02, -h + 0.02), (r - 0.03, -h + 0.05), (r - 0.03, -0.22), (r, -0.19), (r - 0.03, -0.16),
            (r - 0.03, 0.16), (r, 0.19), (r - 0.03, 0.22), (r - 0.03, h - 0.05), (r - 0.02, h - 0.02), (r - 0.03, h), (r - 0.05, h - 0.03), (0.0, h - 0.03)]
    bands = lambda b, k: (0.55, 0.06, 0.03) if not 6 <= b <= 7 else (0.80, 0.52, 0.10)
    art.put("paint", lathe(side, sides=20, colors=bands))
    art.put("paint", lathe([(0.05, h - 0.03), (0.05, h - 0.005), (0.0, h - 0.005)], STEEL, 8), (0.2, 0, 0))
    return art


def beach_ball():
    # Faded by the sun: what one looks for on the deck are the pickups.
    colors = ((0.66, 0.62, 0.55), (0.46, 0.20, 0.16), (0.66, 0.62, 0.55), (0.18, 0.28, 0.35), (0.66, 0.62, 0.55), (0.52, 0.38, 0.18))
    mesh, r, sides, rows = Mesh(), 0.8, 30, 16
    at = lambda i, j: (math.sin(math.pi * j / rows) * math.sin(2 * math.pi * i / sides), math.cos(math.pi * j / rows),
                       math.sin(math.pi * j / rows) * math.cos(2 * math.pi * i / sides))
    for j in range(rows):
        for i in range(sides):
            corners = [at(i, j + 1), at(i + 1, j + 1), at(i + 1, j), at(i, j)]
            corners = corners[:3] if j == 0 else ([corners[0], corners[2], corners[3]] if j == rows - 1 else corners)
            color = (0.66, 0.62, 0.55) if j in (0, rows - 1) else colors[i * 6 // sides]
            mesh.face([tuple(c * r for c in p) for p in corners], color, corners)
    return mesh


def bin_():
    art, r, h = Art(3), 0.30, 0.5
    art.put("paint", lathe([(0.0, -h), (r - 0.05, -h), (r - 0.02, h - 0.12), (r, h - 0.12), (r, h - 0.04), (r - 0.04, h), (r - 0.09, h - 0.05), (0, h - 0.10)],
                           sides=16, colors=lambda b, k: DARK if b > 5 else shade(TEAL, 0.8 if k % 2 and b == 1 else 1.0)))
    art.put("paint", lathe([(r - 0.028, 0.05), (r - 0.024, 0.18)], CREAM, 16))
    return art


# ── Shots and pickups ──────────────────────────────────────────────────────


def rocket(color, size=1.0):
    """Flies towards +Z."""
    art, k = Art(4), size
    turn = quat(0, -90)
    art.put("metal", lathe([(0.0, -0.34 * k), (0.055 * k, -0.34 * k), (0.08 * k, -0.28 * k), (0.085 * k, 0.12 * k), (0.085 * k, 0.16 * k)], (0.75, 0.74, 0.70), 14), (0, 0, 0), turn)
    art.put("bright", lathe([(0.088 * k, 0.12 * k), (0.085 * k, 0.24 * k), (0.05 * k, 0.36 * k), (0.0, 0.42 * k)], color, 14), (0, 0, 0), turn)
    art.put("bright", lathe([(0.089 * k, -0.12 * k), (0.089 * k, -0.06 * k)], color, 14), (0, 0, 0), turn)
    for i in range(4):
        a = i * 90 + 45
        c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
        art.put("metal", beam((0.09 * k, 0.008 * k, 0.09 * k), 0.003, (0.25, 0.25, 0.27)), (c * 0.13 * k, s * 0.13 * k, -0.26 * k), quat(0, 0, a))
    return art


def flame(art, color):
    art.put("glow", lathe([(0.0, -0.75), (0.05, -0.55), (0.075, -0.40), (0.05, -0.33), (0.0, -0.33)], (1.0, 0.55, 0.18), 10), (0, 0, 0), quat(0, -90))
    # A streak in the nose's colour, so that one sees it coming from across the pier.
    art.put("glow", tube([(0, 0, -0.45), (0, 0, -1.0), (0, 0, -3.6)], [0.03, 0.10, 0.004], color, 8))


def pinball(r=0.42):
    art = Art(5)
    art.put("chrome", ball(r, (0.95, 0.95, 0.97), sides=28))
    return art


def pickup(color, thing, size=1.0):
    """What you get, over a ring of light with a beam you see from afar."""
    art = Art(6)
    for name, mesh in thing.surfaces.items():
        art.put(name, mesh, (0, 0.06, 0), quat(20, 24))
    art.put("glow", lathe([(0.86, -0.90), (0.86, -0.86), (0.74, -0.86), (0.74, -0.90)], color, 40, sharp=10))
    art.put("glow", lathe([(0.64, -0.90), (0.64, -0.885), (0.60, -0.885)], shade(color, 0.55), 40))
    for i in range(3):
        a = i * 120
        art.put("glow", beam((0.02, 0.07, 0.10), 0.005, color), (0.70 * math.sin(math.radians(a)), -0.80, 0.70 * math.cos(math.radians(a))), quat(a))
    # The light itself stands up from the ring and fades. `glow` is solid, `beam` isn't.
    pillar = Mesh()
    for i in range(20):
        a, b = 2 * math.pi * i / 20, 2 * math.pi * (i + 1) / 20
        at = lambda c, y: (0.62 * math.sin(c), y, 0.62 * math.cos(c))
        pillar.face([at(a, -0.88), at(b, -0.88), at(b, 4.6), at(a, 4.6)], color, [at(a, 0), at(b, 0), at(b, 0), at(a, 0)],
                    uvs=[(0, 0), (1, 0), (1, 1), (0, 1)])
    art.put("beam", pillar)
    return art


def bolt():
    """A cross with rounded arms."""
    art = Art(7)
    for size in ((0.34, 0.115, 0.10), (0.115, 0.34, 0.10)):
        art.put("bright", beam(size, 0.04, (0.90, 0.05, 0.04)))
    for size in ((0.40, 0.175, 0.07), (0.175, 0.40, 0.07)):
        art.put("metal", beam(size, 0.03, (0.95, 0.94, 0.90)))
    return art


def bottle():
    art = Art(8)
    art.put("bright", lathe([(0.0, -0.36), (0.13, -0.36), (0.15, -0.32), (0.15, 0.12), (0.10, 0.22), (0.05, 0.25)], (0.06, 0.18, 0.90), 18))
    art.put("metal", lathe([(0.152, -0.12), (0.152, 0.02)], WHITE, 18))
    art.put("metal", lathe([(0.05, 0.25), (0.05, 0.30), (0.085, 0.31), (0.085, 0.36), (0.03, 0.38), (0.0, 0.38)], (0.8, 0.8, 0.8), 14))
    art.put("glow", lathe([(0.153, -0.085), (0.153, -0.015)], ORANGE, 18))
    return art


def badge():
    art = Art(9)
    outline = [(0, -0.38), (0.24, -0.16), (0.30, 0.10), (0.28, 0.28), (0, 0.36), (-0.28, 0.28), (-0.30, 0.10), (-0.24, -0.16)]
    for name, k, half, color in (("metal", 1.0, 0.05, (0.9, 0.9, 0.92)), ("bright", 0.80, 0.075, (0.04, 0.30, 0.85))):
        mesh = Mesh()
        points = [(x * k, y * k) for x, y in outline]
        mesh.face([(x, y, half) for x, y in points], color)
        mesh.face([(x, y, -half) for x, y in reversed(points)], color)
        for (ax, ay), (bx, by) in zip(points, points[1:] + points[:1]):
            mesh.face([(ax, ay, -half), (bx, by, -half), (bx, by, half), (ax, ay, half)], shade(color, 0.8))
        art.put(name, mesh)
    return art


def crown():
    art, gold = Art(10), (1.0, 0.70, 0.16)
    n = 40
    points = 5
    top = lambda a: 0.10 + 0.22 * max(0.0, 1 - abs(((a * points / (2 * math.pi)) % 1.0) - 0.5) * 3.2)
    for i in range(n):
        a, b = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
        for r, flip in ((0.40, False), (0.36, True)):
            p = lambda t, y, grow: (r * grow * math.sin(t), y, r * grow * math.cos(t))
            corners = [p(a, -0.12, 1), p(b, -0.12, 1), p(b, top(b), 1.12), p(a, top(a), 1.12)]
            normals = [unit((math.sin(t) * (-1 if flip else 1), 0, math.cos(t) * (-1 if flip else 1))) for t in (a, b, b, a)]
            if flip:
                corners.reverse(), normals.reverse()
            mesh = Mesh()
            mesh.face(corners, gold, normals)
            art.put("gold", mesh)
    art.put("gold", lathe([(0.36, -0.12), (0.42, -0.12), (0.425, -0.05), (0.40, -0.03)], gold, 40))
    for i in range(points):
        a = 2 * math.pi * (i + 0.5) / points
        art.put("gold", ball(0.045, gold, sides=10), (0.45 * math.sin(a), 0.34, 0.45 * math.cos(a)))
        art.put("glow", ball(0.035, (RED_GLOW, CYAN_GLOW)[i % 2], sides=8), (0.42 * math.sin(a), -0.07, 0.42 * math.cos(a)))
    return art


# ── Effects: see shaders.py ────────────────────────────────────────────────


def particles(count, reach, seed, flat=1.0, up=0.0, start=0.0):
    """Squares whose places spread over a ball of radius `reach`; `flat` squashes it,
    `up` keeps them above, `start` keeps the middle free."""
    dice, mesh = random.Random(seed), Mesh()
    for i in range(count):
        while True:
            p = tuple(dice.uniform(-1, 1) for _ in range(3))
            length = math.sqrt(sum(c * c for c in p))
            if start <= length <= 1.0:
                break
        y = abs(p[1]) * up + p[1] * (1 - up)
        at = (p[0] * reach, y * reach * flat, p[2] * reach)
        chance = tuple(dice.random() for _ in range(3))
        base = len(mesh.positions)
        for uv in ((0, 0), (1, 0), (1, 1), (0, 1)):
            mesh.positions.append(at), mesh.uvs.append(uv)
            mesh.normals.append(tuple(c * 2 - 1 for c in chance)), mesh.colors.append(chance)
        mesh.indices += [base, base + 1, base + 2, base, base + 2, base + 3]
    return mesh


def color3(*rgb):
    return ("color3", [float(c) for c in rgb])


# name: count, reach, how they are spread, and the shader's values.
EFFECTS = {
    # A rocket, or a car, going up: fire that turns to smoke, and sparks.
    "fx_blast": [
        (26, 1.9, {"up": 0.6}, dict(size=0.7, size_end=1.75, burst=4.0, rise=2.6, burn=0.42, heat=16.0, alpha=0.85, spread=0.12, drift=0.8)),
        (34, 5.5, {"up": 0.75, "start": 0.3}, dict(size=0.045, size_end=0.02, burst=2.2, rise=2.0, fall=5.0, stretch=7.0, heat=26.0, alpha=1.0, spread=0.1)),
    ],
    # Something small: a bullet that hits, a scrape.
    "fx_spark": [
        (12, 1.1, {"up": 0.7, "start": 0.3}, dict(size=0.022, size_end=0.01, burst=2.0, rise=0.5, fall=1.6, stretch=7.0, heat=22.0, alpha=1.0, spread=0.15)),
        (3, 0.10, {}, dict(size=0.10, size_end=0.45, burst=2.0, rise=0.25, alpha=0.35, spread=0.1)),
    ],
    "fx_muzzle": [(5, 0.16, {}, dict(size=0.16, size_end=0.26, burst=2.0, rise=0.0, burn=1.2, heat=20.0, alpha=0.0, spread=0.0))],
    # Behind a rocket.
    "fx_trail": [(3, 0.22, {}, dict(size=0.16, size_end=0.62, burst=2.0, rise=0.35, burn=0.10, heat=14.0, alpha=0.6, spread=0.1, drift=0.3))],
    # Off the tyres.
    "fx_tyre": [(4, 0.45, {"up": 0.8}, dict(size=0.24, size_end=1.05, burst=2.2, rise=0.7, alpha=0.5, spread=0.15, drift=0.6, tint=color3(0.62, 0.58, 0.55)))],
    "fx_dust": [(6, 1.5, {"up": 1.0, "flat": 0.35}, dict(size=0.30, size_end=1.2, burst=2.6, rise=0.5, alpha=0.5, spread=0.1, drift=0.5, tint=color3(0.62, 0.50, 0.38)))],
    # Into the sea.
    "fx_splash": [(30, 3.4, {"up": 1.0, "flat": 1.6}, dict(size=0.35, size_end=1.1, burst=2.0, rise=3.5, fall=7.0, alpha=0.75, spread=0.15, tint=color3(0.80, 0.82, 0.84)))],
    # These run by themselves, on a car.
    "fx_fire": [
        (22, 1.35, {"flat": 0.3, "up": 1.0}, dict(size=0.52, size_end=0.26, loops=0.9, burst=0.7, rise=2.6, burn=0.95, heat=4.2, alpha=0.15)),
        (20, 1.0, {"flat": 0.3, "up": 1.0}, dict(size=0.60, size_end=2.3, loops=0.36, burst=0.8, rise=6.5, alpha=0.85, drift=2.4, tint=color3(0.12, 0.11, 0.11))),
    ],
    "fx_smoke": [(7, 0.25, {"flat": 0.4, "up": 1.0}, dict(size=0.16, size_end=0.85, loops=0.8, burst=0.8, rise=1.9, alpha=0.6, drift=1.0, tint=color3(0.30, 0.29, 0.29)))],
}


def turbo():
    """Four flames behind the exhausts, along -Z of the car. `strength` flickers in the game."""
    mesh = Mesh()
    for s in (-1, 1):
        for k in (0.50, 0.62):
            for r, long, color in ((0.060, 0.62, (0.16, 0.30, 1.0)), (0.036, 0.42, (1.0, 0.72, 0.40))):
                mesh.add(lathe([(r * 0.7, 0), (r, long * 0.18), (r * 0.62, long * 0.55), (0, long)], color, 10), (s * k, 0.42, -2.36), quat(0, 90))
    return mesh


def add(scene, shader, surface):
    """`surface(name)`: a material of carcade.py's."""
    flat = {
        "planks": surface("planks", 4.0), "paint": surface("paint", 3.0, 0.6), "metal": {"metallic": 0.85, "roughness": 0.3},
        "bright": {"roughness": 0.25, "extensions": {"clearcoat": {"factor": 1.0, "roughness_factor": 0.08}}},
        "chrome": {"metallic": 1.0, "roughness": 0.06}, "gold": {"metallic": 1.0, "roughness": 0.22},
    }

    def show(name, art, strength=4.0, dark=True):
        if dark:
            solid = [m for k, m in art.surfaces.items() if k not in ("glow", "beam")]
            occlude(solid, reach=0.4, rays=20, floor=0.45)
        scene.group(name, template=True)
        for part, mesh in art.surfaces.items():
            if part == "glow":
                scene.mesh(part, mesh, group=name, shader=shader["glow"], uniforms={"strength": ("f32", strength)}, shadow=False)
            elif part == "beam":
                scene.mesh(part, mesh, group=name, shader=shader["beam"], shadow=False)
            else:
                scene.mesh(part, mesh, group=name, **flat[part])

    show("prop_crate", crate())
    show("prop_barrel", barrel())
    scene.mesh("prop_ball", beach_ball(), roughness=0.32, template=True)
    show("prop_bin", bin_())

    for name, color, art in (("shot_rocket", RED, rocket(RED, 1.5)), ("shot_seeker", GREEN, rocket(GREEN, 1.35))):
        flame(art, color)
        show(name, art, 9.0)
    show("shot_pinball", pinball())
    show("pickup_rocket", pickup(RED, rocket(RED, 1.25)))
    show("pickup_seeker", pickup(GREEN, rocket(GREEN, 1.25)))
    show("pickup_pinball", pickup(SILVER, pinball(0.36)))
    show("pickup_repair", pickup((1.0, 0.86, 0.80), bolt()))
    show("pickup_turbo", pickup(ORANGE, bottle()))
    show("pickup_shield", pickup(BLUE, badge()))
    show("crown", crown())

    for name, layers in EFFECTS.items():
        scene.group(name, template=True)
        for i, (count, reach, how, values) in enumerate(layers):
            typed = {k: v if isinstance(v, tuple) else ("f32", float(v)) for k, v in values.items()}
            scene.mesh(f"layer{i}", particles(count, reach, i + len(name), **how), group=name, shader=shader["fx"], uniforms=typed, shadow=False)
    scene.mesh("fx_tracer", tube([(0, 0, -1.7), (0, 0, 1.0), (0, 0, 1.7)], [0.004, 0.028, 0.006], (1.0, 0.62, 0.22), 6), template=True,
               shader=shader["glow"], uniforms={"strength": ("f32", 14.0)}, shadow=False)
    scene.mesh("fx_turbo", turbo(), template=True, shader=shader["glow"], uniforms={"strength": ("f32", 9.0)}, shadow=False)
    bubble = ball(1.0, (1, 1, 1), sides=40)
    bubble.uvs = [(math.atan2(p[0], p[2]) / (2 * math.pi) + 0.5, p[1] * 0.5 + 0.5) for p in bubble.positions]
    # Where the way around ends, the last triangles end it at 1 and not at 0.
    for t in range(0, len(bubble.indices), 3):
        for k in range(3):
            corner = bubble.indices[t + k]
            if bubble.uvs[corner][0] < 0.25 and max(bubble.uvs[c][0] for c in bubble.indices[t:t + 3]) > 0.75:
                bubble.indices[t + k] = len(bubble.positions)
                for part in (bubble.positions, bubble.normals, bubble.colors):
                    part.append(part[corner])
                bubble.uvs.append((bubble.uvs[corner][0] + 1, bubble.uvs[corner][1]))
    bubble.positions = [(x * 1.55, y * 1.35, z * 2.95) for x, y, z in bubble.positions]
    scene.mesh("fx_shield", bubble, template=True, shader=shader["shield"], shadow=False,
               uniforms={"color": color3(0.10, 0.75, 1.0), "strength": ("f32", 1.3)})
    skid = Mesh()
    skid.face([(-0.12, 0, 1.0), (0.12, 0, 1.0), (0.12, 0, -1.0), (-0.12, 0, -1.0)], (1, 1, 1), uvs=[(0, 0), (1, 0), (1, 1), (0, 1)])
    scene.mesh("fx_skid", skid, template=True, shader=shader["skid"], shadow=False)
