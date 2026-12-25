"""The Drydock's boss: the cab of its crane, with three lamps to see by, and its light on
the ground. The crane itself is in port.py. The game moves these parts
(app/src/game/lift_view.c). The cab's origin is the middle lamp, as in lift.h.
"""

import math

import claw
from bundle import Mesh, ball
from kit import Art, beam, lathe, shade, text, tube
from layout import quat
from port import DARK, INK, IVORY, OCHRE_PAINT

APART = 1.7  # from lamp to lamp, as in lift.c
LAMP = 0.74  # radius; what flies hits them a little sooner
LOW, HIGH = 0.98, 2.70  # the cabin, over the lamps
GIRDER = 6.45  # the middle of the bridge's lower beam, which it hangs from
WARM = (1.0, 0.62, 0.22)
GALVANISED = (0.44, 0.46, 0.46)


def cab():
    art = Art(41)
    middle, half = (LOW + HIGH) / 2, (HIGH - LOW) / 2
    # A dark box around the lamps, open to both sides of the dock.
    for y in (0.96, -0.96):
        art.put("steel", beam((2.75, 0.07, 0.95), 0.02, INK), (0, y, 0))
    for x in (-2.7, 2.7):
        art.put("steel", beam((0.07, 0.96, 0.95), 0.02, INK), (x, 0, 0))
    art.put("steel", beam((2.65, 0.92, 0.05), 0, INK), (0, 0, 0))
    for i in (-1, 0, 1):  # what is left when a lamp is broken
        for turn in (0, 180):
            socket = lathe([(LAMP + 0.10, 0.05), (LAMP + 0.10, 0.20), (LAMP + 0.02, 0.20), (LAMP - 0.06, 0.06)], shade(GALVANISED, 0.7), 20)
            art.put("steel", socket, (i * APART, 0, 0), quat(turn, 90))
            for k in range(5):  # splinters in it
                a = math.tau * (k * 0.21 + 0.1 * i)
                rim = (i * APART + LAMP * 0.95 * math.cos(a), LAMP * 0.95 * math.sin(a), 0.14 if turn == 0 else -0.14)
                inner = (i * APART + LAMP * 0.62 * math.cos(a + 0.25), LAMP * 0.62 * math.sin(a + 0.25), rim[2] * 2.0)
                art.put("steel", tube([rim, inner], [0.09, 0.01], (0.55, 0.42, 0.22), 4), (0, 0, 0))
    # The cabin: light behind windows on every side, and nobody whom one could see.
    art.put("steel", beam((2.6, half, 1.35), 0.06, OCHRE_PAINT), (0, middle, 0))
    art.put("steel", beam((2.72, 0.09, 1.50), 0.03, IVORY), (0, HIGH + 0.05, 0))
    for turn, out, wide in ((0, 1.35, 2.25), (180, 1.35, 2.25), (90, 2.6, 1.05), (270, 2.6, 1.05)):
        a = math.radians(turn)
        at = lambda along, y, far: (along * math.cos(a) + far * math.sin(a), y, -along * math.sin(a) + far * math.cos(a))
        art.put("glow", beam((wide, 0.42, 0.012), 0, WARM, faces="Z"), at(0, 2.08, out + 0.012), quat(turn))
        for k in range(-2, 3) if wide > 2 else (-1, 0, 1):
            art.put("steel", beam((0.05, 0.44, 0.03), 0, INK, faces="xXZ"), at(k * wide / (2 if wide > 2 else 1), 2.08, out + 0.02), quat(turn))
        for y in (1.63, 2.53):
            art.put("steel", beam((wide + 0.05, 0.05, 0.04), 0, INK, faces="yYZ"), at(0, y, out + 0.02), quat(turn))
        if wide > 2:
            art.put("steel", text("THE BIG LIFT", 0.52, 0.012, INK, 1.1), at(0, 1.31, out + 0.01), quat(turn))
    # Bolted to the side of the bridge, clear of what runs along that.
    for z in (-0.95, 0.95):
        art.put("steel", beam((2.75, 0.15, 0.13), 0.03, OCHRE_PAINT), (-0.60, GIRDER, z))
        art.put("steel", tube([(-3.35, GIRDER + 2.6, z), (1.9, GIRDER + 0.1, z)], 0.10, shade(OCHRE_PAINT, 0.85), 6))
        for x in (-1.9, 1.9):
            art.put("steel", tube([(x, HIGH, z), (x, GIRDER, z)], 0.11, INK, 8))
        for s in (-1, 1):  # stiff, or it would swing
            art.put("steel", tube([(-1.9 * s, HIGH, z), (1.9 * s, GIRDER, z)], 0.06, shade(OCHRE_PAINT, 0.85), 5, caps=False))
    return art


def shutter():
    """Slats before the lamps, on both sides. Open, it is up in the cabin."""
    art = Mesh()
    for z in (-0.86, 0.86):
        for k in range(7):
            slat = beam((2.62, 0.118, 0.035), 0.03, shade(INK, 0.5 if k % 2 else 1.0))
            slat.positions = [(x, y - 0.75 + 0.25 * k, pz + z) for x, y, pz in slat.positions]
            art.add(slat)
    return art


def lamp():
    art = Mesh()
    globe = ball(LAMP, (1.0, 0.36, 0.035), sides=20)
    core = LAMP * 0.45
    globe.colors = [(1.0, 0.58, 0.14) if math.hypot(x, y) < core else color for (x, y, _), color in zip(globe.positions, globe.colors)]
    art.add(globe)
    return art


def curtain(red):
    """Light around the ring, which one sees over other cars."""
    mesh, n, high, r = Mesh(), 28, 4.5 if red else 3.0, claw.REACH
    color = (1.0, 0.06, 0.03) if red else (1.0, 0.30, 0.04)
    for i in range(n):
        (px, pz), (qx, qz) = ((math.sin(a), math.cos(a)) for a in (math.tau * i / n, math.tau * (i + 1) / n))
        mesh.face([(px * r, 0, pz * r), (qx * r, 0, qz * r), (qx * r, high, qz * r), (px * r, high, pz * r)], color,
                  uvs=[(0, 0), (1, 0), (1, 1), (0, 1)], normals=[(px, 0, pz), (qx, 0, qz), (qx, 0, qz), (px, 0, pz)])
    return mesh
