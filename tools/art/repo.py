"""Repo: a tow truck older than its driver, held together by rust and habit.

Metres, +Y up, nose towards +Z, wheels standing on Y = 0. The body fills the box the
game collides with, crane and all (app/src/sim/cars.c).

The cable runs over the crane's end and hangs at HOOK: whatever it swings later hangs there.
"""

import math

import bpy

from bundle import Mesh, ball
from coach import AMBER, BLACK, CHROME, GUNMETAL, LAMP, RED, RUBBER, arch_lips, badge, body_shape, cabin_shape, lay_along, rusty, shell, split, tyre, wells
from kit import Art, beam, lathe, shade, text, tube
from layout import quat

RADIUS, WIDTH, TRACK, FRONT, BACK = 0.46, 0.32, 0.93, 1.72, -1.55
PIPES = ((-0.93, 2.13, -0.66), (0.93, 2.13, -0.66))
FLAMES = {"size": 1.5, "pitch": 28}
HOOK = (0.0, 1.80, -2.66)
CREAM, HAZARD = (0.62, 0.55, 0.42), (0.80, 0.42, 0.02)

FRONT_BODY = {
    2.64: (0.58, (0.66, 0.58), (0.90, 0.60), (0.98, 0.74), (0.93, 0.92), (0.62, 1.05), 1.11),
    2.42: (0.50, (0.74, 0.50), (1.03, 0.54), (1.10, 0.74), (1.03, 1.00), (0.66, 1.14), 1.21),
    1.72: (0.45, (0.78, 0.45), (1.08, 0.50), (1.135, 0.78), (1.07, 1.08), (0.70, 1.18), 1.26),
    1.20: (0.43, (0.80, 0.43), (1.03, 0.48), (1.09, 0.74), (1.06, 1.09), (0.90, 1.18), 1.24),
    0.40: (0.43, (0.80, 0.43), (1.01, 0.48), (1.075, 0.74), (1.065, 1.11), (0.98, 1.18), 1.20),
    -0.50: (0.43, (0.80, 0.43), (1.01, 0.48), (1.075, 0.74), (1.065, 1.11), (0.98, 1.18), 1.19),
}
BED = {
    -0.56: (0.46, (0.80, 0.46), (1.04, 0.50), (1.10, 0.78), (1.105, 1.12), (1.04, 1.17), 1.17),
    -1.10: (0.46, (0.80, 0.46), (1.05, 0.50), (1.115, 0.78), (1.115, 1.12), (1.05, 1.17), 1.17),
    -1.95: (0.46, (0.80, 0.46), (1.05, 0.50), (1.115, 0.78), (1.115, 1.12), (1.05, 1.17), 1.17),
    -2.62: (0.56, (0.78, 0.56), (1.02, 0.58), (1.09, 0.78), (1.10, 1.12), (1.04, 1.17), 1.17),
}

#        z      waist          roof's edge    roof          crown
CABIN = [(1.26, (1.00, 1.17), (0.92, 1.18), (0.80, 1.19), 1.21),
         (0.86, (1.01, 1.16), (0.865, 1.80), (0.745, 1.90), 1.945),
         (0.20, (1.01, 1.16), (0.870, 1.84), (0.755, 1.945), 1.990),
         (-0.30, (1.01, 1.16), (0.860, 1.82), (0.745, 1.915), 1.955),
         (-0.46, (0.99, 1.16), (0.900, 1.20), (0.780, 1.21), 1.215)]
WINDOWS = {(0, 2), (0, 3), (0, 0), (0, 5), (1, 0), (1, 5), (3, 2), (3, 3)}

LAY = lay_along(((2.70, 2.30), (1.32, 0.84), (0.68, 0.20), (-0.24, -0.72), (-0.50, -1.10), (-2.70, -2.26)),
                ((2.70, 2.30), (1.05, 0.62), (0.42, 0.01), (-0.42, -0.62), (-2.70, -2.26)), rise=0.19)


def creases(s, i, t, j):
    if i == j and i in (1, 2, 4, 5):
        return 0.45
    if s == t and s in (1, 3):
        return 0.55
    return 1.0 if s in (0, 4) and s == t else 0.0


def striped(a, b, thick, bands):
    """A square bar in yellow and black, from a to b."""
    mesh = Mesh()
    way = [b[i] - a[i] for i in range(3)]
    long = math.sqrt(sum(w * w for w in way))
    turn = quat(math.degrees(math.atan2(way[0], way[2])), math.degrees(math.asin(way[1] / long)))
    for k in range(bands):
        t = (k + 0.5) / bands
        mesh.add(beam((thick, thick * 1.35, long / bands / 2), 0.008, HAZARD if k % 2 == 0 else (0.05, 0.045, 0.04)),
                 tuple(a[i] + way[i] * t for i in range(3)), turn)
    return mesh


def crane(art):
    """Two bars from behind the cab, up over the tail, on a frame, with a winch and a cable."""
    for s in (-1, 1):
        art.put("rust", striped((s * 0.30, 1.24, -0.62), (s * 0.085, 1.83, -2.54), 0.048, 9))
        art.put("rust", beam((0.045, 0.34, 0.045), 0.01, (0.40, 0.20, 0.10)), (s * 0.34, 1.33, -1.72), quat(0, 0, s * 17))
        art.put("metal", tube([(s * 0.42, 1.18, -2.42), (s * 0.17, 1.66, -1.98)], 0.030, GUNMETAL, 7))
        art.put("metal", lathe([(0.0, -0.02), (0.125, -0.02), (0.125, 0.02), (0.0, 0.02)], GUNMETAL, 18), (s * 0.055, 1.84, -2.56), quat(0, 0, 90))
    for t in (0.30, 0.62):
        art.put("rust", beam((0.30 - 0.2 * t, 0.03, 0.03), 0.008, (0.40, 0.20, 0.10)), (0, 1.24 + 0.59 * t, -0.62 - 1.92 * t))
    art.put("metal", tube([(-0.10, 1.84, -2.56), (0.10, 1.84, -2.56)], 0.030, CHROME, 8))
    # The winch, the cable over the wheel, and the hook, held back by a chain.
    art.put("metal", tube([(-0.26, 1.33, -0.92), (0.26, 1.33, -0.92)], 0.105, shade(GUNMETAL, 0.55), 14))
    for s in (-1, 1):
        art.put("metal", lathe([(0.0, -0.015), (0.16, -0.015), (0.16, 0.015), (0.0, 0.015)], GUNMETAL, 18), (s * 0.26, 1.33, -0.92), quat(0, 0, 90))
    cable = [(0, 1.43, -0.95), (0, 1.965, -2.56), (0, 1.94, -2.64), (0, 1.86, -2.685), (0, 1.52, -2.70)]
    art.put("metal", tube(cable, 0.014, (0.30, 0.29, 0.28), 6))
    art.put("metal", lathe([(0.0, -0.09), (0.045, -0.07), (0.055, 0.02), (0.020, 0.09)], HAZARD, 12), (0, 1.46, -2.70))
    hook = [(0, 1.38, -2.70), (0, 1.33, -2.70), (0.055, 1.27, -2.70), (0.052, 1.19, -2.70), (-0.02, 1.155, -2.70), (-0.075, 1.20, -2.70), (-0.07, 1.25, -2.70)]
    art.put("metal", tube(hook, [0.022, 0.024, 0.028, 0.030, 0.028, 0.020, 0.006], CHROME, 8))


def car():
    """The car without its wheels, as meshes by surface."""
    art = Art(7)
    bed = body_shape(BED, (BACK,), RADIUS, corner=0.92, shoulder=0.9, sill=0.7)
    # The bed is bare steel, or was.
    bpy.context.view_layer.update()
    art.put("rust", rusty(split(bed, 0), CREAM, 1.1))
    bpy.data.objects.remove(bed)
    shell(art, body_shape(FRONT_BODY, (FRONT,), RADIUS, corner=0.75, shoulder=0.35, sill=0.5), cabin_shape(CABIN, WINDOWS, creases))
    # Rust eats the painted part from below.
    for i, (x, y, z) in enumerate(art["paint"].positions):
        eaten = max(0.0, min(1.0, (0.80 - y) * 2.4 + 0.45 * math.sin(6 * z + 3 * x) * math.sin(9 * y - 4 * z)))
        art["paint"].colors[i] = tuple(1 + (c - 1) * eaten for c in (0.42, 0.30, 0.22))
    wells(art, (FRONT, BACK), RADIUS, x=1.06, deep=0.36)
    arch_lips(art, (FRONT,), RADIUS, 1.075, thick=0.034)
    arch_lips(art, (BACK,), RADIUS, 1.085, thick=0.034, color=(0.16, 0.075, 0.04))
    art.put("trim", beam((0.72, 0.07, 2.30), 0.02, BLACK), (0, 0.46, 0.0))

    # ── The nose: a tall grille, eyes on stalks, and something to push with ──
    art.put("trim", beam((0.40, 0.235, 0.03), 0.02, BLACK), (0, 0.845, 2.635))
    for i in range(9):
        art.put("metal", beam((0.017, 0.225 - 0.010 * abs(i - 4), 0.022), 0.006, CHROME), ((i - 4) * 0.088, 0.845, 2.672))
    art.put("metal", tube([(-0.43, 0.63, 2.65), (-0.43, 0.98, 2.65), (-0.36, 1.08, 2.63), (0.36, 1.08, 2.63), (0.43, 0.98, 2.65), (0.43, 0.63, 2.65)], 0.030, CHROME, 9))
    for s in (-1, 1):
        at, turn = (s * 0.74, 0.90, 2.60), quat(s * 6, -90)
        art.put("metal", lathe([(0.05, -0.18), (0.135, -0.08), (0.150, 0.05), (0.124, 0.064), (0.118, 0.020)], CHROME, 22), at, turn)
        # One of them has seen better days.
        art.put("lamp", lathe([(0.118, 0.022), (0.080, 0.050), (0.0, 0.062)], shade(LAMP, 0.55 if s > 0 else 0.10), 16), at, turn)
        art.put("lamp", beam((0.06, 0.03, 0.014), 0.006, shade(AMBER, 0.6)), (s * 0.90, 0.69, 2.628), quat(s * 12))
    art.put("rust", rusty(beam((1.02, 0.115, 0.055), 0.02, step=0.16), (0.30, 0.27, 0.23), 0.9), (0, 0.55, 2.70))
    for s in (-1, 1):
        art.put("trim", beam((0.075, 0.19, 0.045), 0.02, RUBBER), (s * 0.34, 0.60, 2.785))
        x = s * 0.56
        art.put("metal", tube([(x, 0.735, 2.40), (x, 0.735, 2.88)], 0.034, GUNMETAL, 10))
        art.put("metal", tube([(x, 0.735, 2.80), (x, 0.735, 2.94)], 0.052, shade(GUNMETAL, 0.7), 10))
    art.put("metal", beam((0.018, 0.030, 0.10), 0.008, CHROME), (0, 1.185, 2.50), quat(0, -14))

    # ── The cab ──
    art.put("paint", beam((0.80, 0.020, 0.135), 0.012, (1, 1, 1)), (0, 1.865, 1.00), quat(0, -14))
    art.put("trim", beam((0.018, 0.37, 0.018), 0.006, BLACK), (0, 1.55, 1.075), quat(0, 29))
    for s in (-1, 1):
        art.put("trim", tube([(s * 1.01, 1.18, 0.80), (s * 1.16, 1.32, 0.86)], 0.016, BLACK, 6))
        art.put("trim", beam((0.075, 0.125, 0.022), 0.012, BLACK), (s * 1.12, 1.42, 0.86))
        art.put("metal", beam((0.062, 0.110, 0.004), 0.002, CHROME), (s * 1.12, 1.42, 0.835))
        art.put("metal", beam((0.014, 0.018, 0.075), 0.006, CHROME), (s * 1.082, 1.03, -0.12))
        art.put("trim", tube([(s * 1.005, 1.175, 1.16), (s * 1.02, 1.17, 0.20), (s * 1.00, 1.175, -0.42)], 0.016, BLACK, 6))
        art.put("rust", rusty(beam((0.10, 0.030, 0.62), 0.01, step=0.2), (0.25, 0.22, 0.19)), (s * 1.02, 0.435, 0.32))
        # Lights that say: out of the way.
        art.put("metal", lathe([(0.105, 0.0), (0.105, 0.045), (0.0, 0.045)], CHROME, 16), (s * 0.40, 1.955, 0.18))
        art.put("lamp", lathe([(0.082, 0.04), (0.086, 0.11), (0.064, 0.155), (0.0, 0.17)], shade(AMBER, 0.55), 14), (s * 0.40, 1.955, 0.18))
        # Chimneys behind the cab.
        x = s * 0.93
        art.put("metal", tube([(x, 1.16, -0.64), (x, 2.02, -0.64), (x * 1.0, 2.13, -0.70)], [0.055, 0.055, 0.060], CHROME, 12, caps=False))
        art.put("trim", tube([(x, 2.10, -0.685), (x, 2.12, -0.695)], 0.052, BLACK, 12))
        art.put("trim", tube([(x, 1.36, -0.64), (x, 1.80, -0.64)], 0.078, (0.05, 0.047, 0.045), 12))
    art.put("metal", tube([(-0.40, 2.00, 0.18), (0.40, 2.00, 0.18)], 0.022, GUNMETAL, 7))

    # ── The bed ──
    for s in (-1, 1):
        art.put("paint", beam((0.065, 0.055, 1.00), 0.012, (1, 1, 1)), (s * 1.05, 1.195, -1.60))
        art.put("rust", rusty(beam((0.15, 0.10, 0.30), 0.015, step=0.15), (0.35, 0.07, 0.03), 0.7), (s * 0.80, 1.265, -1.02))
    art.put("trim", beam((0.95, 0.010, 1.00), 0.004, (0.05, 0.043, 0.038)), (0, 1.18, -1.60))
    spare = Art(1)
    tyre(spare, 0.40, 0.24, None)
    art.put("trim", spare["tyre"], (0.70, 1.33, -1.72), quat(0, 0, 90))
    crane(art)

    # ── The tail: its name, and whose it is ──
    art.put("rust", rusty(beam((1.03, 0.235, 0.020), 0.010, step=0.2), (0.74, 0.67, 0.53), 0.35), (0, 0.900, -2.645))
    art.put("badge", badge(0.215), (0, 0.900, -2.668), quat(180))
    for s, word in ((1, "RE"), (-1, "PO")):
        art.put("trim", text(word, 0.36, 0.006, (0.045, 0.035, 0.03), 1.05), (s * 0.475, 0.900, -2.668), quat(180))
        art.put("trim", beam((0.115, 0.085, 0.03), 0.012, BLACK), (s * 0.885, 0.900, -2.662))
        for k, color in ((0.045, shade(RED, 1.6)), (-0.045, shade(RED, 0.5))):
            art.put("tail", lathe([(0.0, 0.02), (0.036, 0.012), (0.038, 0.0)][::-1], color, 12), (s * 0.885 + k, 0.900, -2.692), quat(0, 90))
        art.put("trim", beam((0.19, 0.17, 0.012), 0.006, RUBBER), (s * 0.90, 0.36, -2.22))
        chain = [(s * 0.62, 0.66, -2.70), (s * 0.45, 0.52, -2.73), (s * 0.22, 0.47, -2.74), (0, 0.50, -2.73)]
        art.put("metal", tube(chain, 0.020, (0.24, 0.17, 0.13), 6))
    art.put("rust", rusty(beam((1.05, 0.075, 0.065), 0.015, step=0.2), (0.28, 0.25, 0.22), 0.9), (0, 0.585, -2.655))
    return art


def wheel():
    """Lying with its face towards +X, turning around X: steel, once white."""
    art = Art(4)
    w = WIDTH / 2
    lie = quat(0, 0, -90)
    rim = tyre(art, RADIUS, WIDTH, None)
    steel, rust = (0.52, 0.46, 0.38), (0.34, 0.14, 0.055)
    for k in range(18):  # lugs, for mud it will never see again
        a = math.radians(k * 20)
        for s in (-1, 1):
            b = a + math.radians(5 * s)
            art.put("tyre", beam((w * 0.30, 0.012, 0.026), 0.005, shade(RUBBER, 1.3)), (s * w * 0.62, (RADIUS + 0.002) * math.cos(b), (RADIUS + 0.002) * math.sin(b)), quat(0, -math.degrees(b)))
    art.put("metal", lathe([(rim - 0.04, -w * 0.7), (rim + 0.008, -w * 0.82), (rim + 0.012, w * 0.80), (rim - 0.004, w * 0.90), (rim - 0.030, w * 0.78), (rim - 0.045, w * 0.30)], steel, 28), (0, 0, 0), lie)
    art.put("metal", lathe([(rim - 0.045, w * 0.30), (0.20, w * 0.52), (0.13, w * 0.56), (0.105, w * 0.40), (0.0, w * 0.40)], sides=28, colors=(rust, steel, rust, shade(rust, 0.6))), (0, 0, 0), lie)
    for i in range(8):
        a = math.radians(i * 45)
        art.put("tyre", lathe([(0.030, 0.0), (0.0, 0.0)], BLACK, 10), (w * 0.47, 0.245 * math.cos(a), 0.245 * math.sin(a)), quat(0, 0, -78))
        n = a + math.radians(22)
        art.put("metal", ball(0.017, CHROME, sides=6), (w * 0.57, 0.155 * math.cos(n), 0.155 * math.sin(n)))
    art.put("metal", lathe([(0.075, w * 0.40), (0.070, w * 0.80), (0.030, w * 0.92), (0.0, w * 0.92)], shade(steel, 0.8), 14), (0, 0, 0), lie)
    return art
