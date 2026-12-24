"""Mulch: a dustcart with an appetite. What goes in at the front comes out again, faster.

Metres, +Y up, nose towards +Z, wheels standing on Y = 0. The body fills the box the game
collides with (app/src/sim/cars.c). Its grille is a mouth, and it means it.
"""

import math

from bundle import Mesh, ball
from coach import AMBER, BLACK, CHROME, GUNMETAL, LAMP, RED, RUBBER, arch_lips, badge, body_shape, cabin_shape, lay_along, shell, tyre, wells
from kit import Art, beam, lathe, shade, text, tube
from layout import quat

RADIUS, WIDTH, TRACK, FRONT, BACK = 0.50, 0.34, 0.93, 1.66, -1.60
PIPES = ((-0.80, 0.52, -2.80), (0.80, 0.52, -2.80))
FLAMES = {"size": 1.4}
COARSE = 0.07  # its wreck
JAW = (0.0, 0.56, 2.70)  # where the lower one is when it is shut
HAZARD, IVORY, FUR, WHITE = (0.80, 0.42, 0.02), (0.80, 0.74, 0.58), (0.36, 0.17, 0.065), (0.86, 0.85, 0.82)

BODY = {
    2.66: (0.50, (0.78, 0.50), (0.98, 0.54), (1.03, 0.78), (1.01, 1.04), (0.84, 1.12), 1.14),
    2.48: (0.46, (0.82, 0.46), (1.06, 0.50), (1.10, 0.78), (1.08, 1.08), (0.92, 1.15), 1.17),
    1.66: (0.47, (0.82, 0.47), (1.07, 0.51), (1.12, 0.78), (1.10, 1.10), (0.94, 1.16), 1.18),
    0.00: (0.47, (0.82, 0.47), (1.05, 0.51), (1.10, 0.78), (1.10, 1.10), (0.94, 1.16), 1.18),
    -1.60: (0.47, (0.82, 0.47), (1.07, 0.51), (1.12, 0.78), (1.10, 1.10), (0.94, 1.16), 1.18),
    -2.66: (0.52, (0.80, 0.52), (1.02, 0.56), (1.07, 0.78), (1.06, 1.08), (0.92, 1.14), 1.16),
}

# The cab, a step up to the load, and the slope at its end.
#        z      waist          roof's edge    roof          crown
CABIN = [(2.58, (1.00, 1.12), (0.93, 1.14), (0.80, 1.15), 1.17),
         (2.36, (1.06, 1.12), (0.960, 1.76), (0.82, 1.90), 1.940),
         (1.56, (1.07, 1.12), (0.975, 1.79), (0.84, 1.93), 1.970),
         (1.36, (1.07, 1.12), (0.965, 1.76), (0.83, 1.90), 1.940),
         (1.28, (1.115, 1.12), (1.085, 2.06), (0.900, 2.27), 2.320),
         (-1.84, (1.115, 1.12), (1.085, 2.08), (0.905, 2.29), 2.340),
         (-2.58, (1.090, 1.12), (1.040, 1.46), (0.880, 1.57), 1.600),
         (-2.68, (1.040, 1.12), (0.980, 1.14), (0.840, 1.15), 1.165)]
WINDOWS = {(0, 2), (0, 3), (1, 0), (1, 5)}

LAY = lay_along(((2.70, 2.30), (2.50, 0.95), (1.30, 0.30), (-1.46, -0.95), (-2.50, -1.70), (-2.75, -2.26)),
                ((2.70, 2.30), (1.05, 0.62), (0.00, 0.00), (-1.05, -0.62), (-2.75, -2.26)), rise=0.20)


def creases(s, i, t, j):
    if i == j and i in (1, 2, 4, 5):
        return 0.55
    if s == t and s in (1, 3, 4, 5, 6):
        return 0.80
    return 1.0 if s in (0, 7) and s == t else 0.0


def striped(half, bands):
    """A board in yellow and black."""
    mesh = Mesh()
    w = half[0] / bands
    for k in range(bands):
        mesh.add(beam((w, half[1], half[2]), 0.006, HAZARD if k % 2 == 0 else BLACK), ((2 * k + 1 - bands) * w, 0, 0))
    return mesh


def tooth(art, x, y, z, long, down):
    """A bit bent, and no two alike."""
    lean = 9 * math.sin(7 * x + y * 5)
    shape = lathe([(0.0, -0.02), (0.072, -0.02), (0.066, 0.35 * long), (0.030, 0.8 * long), (0.0, long)], IVORY, 9)
    art.put("trim", shape, (x, y, z), quat(0, 180 if down else 0, lean))


def bear(art, at):
    """Somebody lost it. It has seen more of the town since than they have."""
    x, y, z = at
    put = lambda r, dx, dy, dz, color, sides=9: art.put("trim", ball(r, color, sides=sides), (x + dx, y + dy, z + dz))
    put(0.145, 0, 0.00, 0, FUR, 11)
    put(0.090, 0, -0.01, -0.075, shade(FUR, 1.9))
    put(0.115, 0, 0.225, -0.01, FUR, 11)
    put(0.052, 0, 0.200, -0.105, shade(FUR, 1.9), 7)
    put(0.018, 0, 0.215, -0.155, BLACK, 5)
    for s in (-1, 1):
        put(0.045, s * 0.090, 0.310, 0.00, FUR, 7)
        put(0.016, s * 0.042, 0.255, -0.112, BLACK, 5)
        art.put("trim", tube([(x + s * 0.10, y + 0.08, z), (x + s * 0.24, y + 0.15, z - 0.03)], [0.052, 0.046], FUR, 7))
        art.put("trim", tube([(x + s * 0.07, y - 0.09, z - 0.04), (x + s * 0.11, y - 0.20, z - 0.14)], [0.060, 0.052], FUR, 7))
        put(0.050, s * 0.115, -0.215, -0.155, shade(FUR, 1.7), 7)
    # Tied on, round the middle.
    art.put("trim", tube([(x - 0.32, y + 0.02, z + 0.10), (x - 0.13, y + 0.055, z - 0.09), (x, y + 0.05, z - 0.165), (x + 0.13, y + 0.055, z - 0.09), (x + 0.32, y + 0.02, z + 0.10)], 0.014, (0.75, 0.60, 0.12), 5))


def gull(art, at, turn):
    """Along for the ride, and for the leftovers."""
    one = Art(5)
    grey = (0.36, 0.38, 0.41)
    one.put("trim", tube([(0, 0.17, -0.22), (0, 0.17, -0.10), (0, 0.18, 0.04), (0, 0.24, 0.13), (0, 0.31, 0.16)], [0.018, 0.070, 0.085, 0.055, 0.042], WHITE, 9))
    one.put("trim", ball(0.054, WHITE, sides=9), (0, 0.325, 0.175))
    one.put("trim", tube([(0, 0.320, 0.215), (0, 0.310, 0.300)], [0.020, 0.005], (0.90, 0.45, 0.03), 6))
    for s in (-1, 1):
        one.put("trim", tube([(s * 0.062, 0.215, 0.05), (s * 0.075, 0.200, -0.12), (s * 0.030, 0.185, -0.32)], [0.030, 0.042, 0.008], grey, 6))
        one.put("trim", tube([(s * 0.03, 0.0, 0.0), (s * 0.03, 0.12, 0.0)], 0.008, (0.90, 0.45, 0.03), 4))
        one.put("trim", ball(0.010, BLACK, sides=4), (s * 0.044, 0.340, 0.200))
    art.put("trim", one["trim"], at, quat(turn))


def car():
    """The car without its wheels, as meshes by surface."""
    art = Art(23)
    axles = (FRONT, BACK)
    shell(art, body_shape(BODY, axles, RADIUS, corner=0.85, shoulder=0.6, sill=0.7), cabin_shape(CABIN, WINDOWS, creases, 1))
    wells(art, axles, RADIUS, x=1.05, deep=0.38)
    arch_lips(art, axles, RADIUS, 1.095, thick=0.036)
    art.put("trim", beam((0.74, 0.07, 2.35), 0.02, BLACK), (0, 0.48, 0.0))

    # ── The mouth ──
    art.put("trim", beam((0.70, 0.245, 0.03), 0.02, (0.030, 0.012, 0.012)), (0, 0.795, 2.665))
    for k, long in enumerate((0.15, 0.22, 0.17, 0.20, 0.15, 0.23, 0.16)):
        tooth(art, (k - 3) * 0.195, 1.035, 2.715, long, True)
    lips = [(-0.72, 0.54), (-0.76, 0.80), (-0.68, 1.045), (0.0, 1.085), (0.68, 1.045), (0.76, 0.80), (0.72, 0.54)]
    art.put("metal", tube([(x, y, 2.690) for x, y in lips], 0.040, GUNMETAL, 8))
    for s in (-1, 1):
        # Eyes, and brows that explain the rest.
        at, turn = (s * 0.905, 0.930, 2.640), quat(s * 5, -90)
        art.put("metal", lathe([(0.095, -0.05), (0.112, 0.045), (0.094, 0.058), (0.090, 0.020)], CHROME, 18), at, turn)
        art.put("lamp", lathe([(0.090, 0.022), (0.055, 0.045), (0.0, 0.054)], shade(LAMP, 0.55), 14), at, turn)
        art.put("trim", beam((0.135, 0.030, 0.055), 0.012, BLACK), (s * 0.895, 1.052, 2.690), quat(0, 0, s * 17))
        art.put("lamp", beam((0.045, 0.030, 0.012), 0.006, shade(AMBER, 0.6)), (s * 0.945, 0.700, 2.672), quat(s * 8))
        # Its guns, below them.
        art.put("metal", tube([(s * 0.90, 0.600, 2.45), (s * 0.90, 0.600, 2.86)], 0.034, GUNMETAL, 9))
        art.put("metal", tube([(s * 0.90, 0.600, 2.78), (s * 0.90, 0.600, 2.90)], 0.050, shade(GUNMETAL, 0.7), 9))

    # ── The cab ──
    art.put("trim", beam((0.014, 0.300, 0.014), 0.005, BLACK), (0, 1.52, 2.500), quat(0, 16))
    art.put("paint", beam((0.84, 0.020, 0.110), 0.012, (1, 1, 1)), (0, 1.875, 2.440), quat(0, -10))
    for s in (-1, 1):
        art.put("trim", tube([(s * 1.04, 1.74, 2.30), (s * 1.24, 1.76, 2.44), (s * 1.24, 1.42, 2.46)], 0.016, BLACK, 5))
        art.put("trim", beam((0.080, 0.150, 0.022), 0.012, BLACK), (s * 1.22, 1.52, 2.45))
        art.put("metal", beam((0.066, 0.134, 0.004), 0.002, CHROME), (s * 1.22, 1.52, 2.425))
        art.put("metal", lathe([(0.100, 0.0), (0.100, 0.045), (0.0, 0.045)], CHROME, 14), (s * 0.58, 1.935, 1.86))
        art.put("lamp", lathe([(0.078, 0.04), (0.082, 0.11), (0.060, 0.150), (0.0, 0.165)], shade(AMBER, 0.55), 12), (s * 0.58, 1.935, 1.86))

    # ── The load: ribs that hold it together, and what didn't fit ──
    for s in (-1, 1):
        for z in (1.12, 0.45, -0.22, -0.89, -1.56):
            art.put("paint", beam((0.030, 0.470, 0.045), 0.014, (1, 1, 1)), (s * 1.112, 1.600, z), quat(0, 0, s * 1.8))
        art.put("trim", beam((0.012, 0.055, 1.22), 0.006, BLACK), (s * 1.130, 1.115, -0.18))
        # The rams that press.
        art.put("metal", tube([(s * 1.115, 2.00, -1.72), (s * 1.115, 1.62, -2.18)], 0.045, GUNMETAL, 8))
        art.put("metal", tube([(s * 1.115, 1.70, -2.08), (s * 1.095, 1.32, -2.54)], 0.028, CHROME, 8))
    gull(art, (0.52, 2.305, -1.02), 160)
    art.put("trim", tube([(-0.62, 2.28, 0.20), (-0.50, 2.36, 0.10), (-0.30, 2.37, 0.12), (-0.18, 2.31, 0.20)], [0.020, 0.040, 0.040, 0.014], (0.85, 0.62, 0.06), 7))

    # ── The tail: a flap, its name, and its friend ──
    slope = quat(180, 45)
    art.put("trim", beam((0.80, 0.330, 0.016), 0.012, (0.055, 0.050, 0.045)), (0, 1.975, -2.225), slope)
    art.put("trim", text("MULCH", 0.440, 0.008, IVORY, 1.0), (0, 1.990, -2.240), slope)
    art.put("badge", badge(0.170), (0, 1.375, -2.665), quat(180, 13))
    for s in (-1, 1):
        art.put("trim", beam((0.120, 0.215, 0.020), 0.012, BLACK), (s * 0.900, 0.880, -2.672))
        for k, color in ((0.095, shade(RED, 1.6)), (-0.045, shade(RED, 0.6))):
            art.put("tail", lathe([(0.075, 0.0), (0.066, 0.022), (0.0, 0.034)], color, 14), (s * 0.900, 0.880 + k, -2.690), quat(0, 90))
        art.put("lamp", beam((0.060, 0.022, 0.012), 0.008, shade(AMBER, 0.45)), (s * 0.900, 0.725, -2.690))
        # Handles for a crew that has long since jumped off.
        art.put("metal", tube([(s * 0.70, 1.52, -2.60), (s * 0.70, 1.50, -2.72), (s * 0.70, 1.22, -2.79), (s * 0.70, 1.20, -2.68)], 0.018, HAZARD, 6))
        art.put("trim", beam((0.19, 0.18, 0.012), 0.006, RUBBER), (s * 0.90, 0.36, -2.24))
        pipe = lathe([(0.052, -0.04), (0.056, 0.10), (0.068, 0.11), (0.068, 0.15), (0.050, 0.15), (0.044, 0.03), (0.0, 0.03)], sides=14, colors=(CHROME, CHROME, CHROME, CHROME, BLACK, BLACK))
        art.put("metal", pipe, (s * 0.80, 0.52, -2.66), quat(0, 90))
    art.put("trim", striped((0.70, 0.070, 0.045), 9), (0, 0.560, -2.700))
    bear(art, (0, 0.890, -2.790))
    return art


def jaw():
    """The lower one, around JAW: its bumper, its teeth and what it tastes with."""
    art = Art(3)
    art.put("trim", striped((1.06, 0.075, 0.050), 11), (0, -0.085, 0.0))
    art.put("trim", beam((0.40, 0.050, 0.075), 0.035, (0.55, 0.045, 0.075)), (0.05, 0.050, 0.0), quat(4, 10))
    for k, long in enumerate((0.20, 0.15, 0.13, 0.12, 0.17, 0.21)):
        tooth(art, (k - 2.5) * 0.215, -0.005, 0.035, long, False)
    for s in (-1, 1):  # inside the body while it is shut
        art.put("metal", tube([(s * 0.72, -0.060, 0.0), (s * 0.70, 0.030, -0.62)], 0.045, GUNMETAL, 8))
    return art


def wheel():
    """Lying with its face towards +X, turning around X: plain steel, and too much of it."""
    art = Art(4)
    w = WIDTH / 2
    lie = quat(0, 0, -90)
    rim = tyre(art, RADIUS, WIDTH, None)
    art.put("metal", lathe([(rim - 0.04, -w * 0.7), (rim + 0.008, -w * 0.82), (rim + 0.012, w * 0.80), (rim - 0.004, w * 0.90), (rim - 0.040, w * 0.70), (0.19, w * 0.36), (0.115, w * 0.36), (0.105, w * 0.80), (0.05, w * 0.92), (0.0, w * 0.92)],
                           sides=24, colors=lambda b, i: (HAZARD if b in (2, 3) else shade(CHROME, 0.75))), (0, 0, 0), lie)
    for i in range(6):
        a = math.radians(i * 60)
        art.put("tyre", lathe([(0.036, 0.0), (0.0, 0.004)], BLACK, 9), (w * 0.47, 0.235 * math.cos(a), 0.235 * math.sin(a)), quat(0, 0, -76))
        n = a + math.radians(30)
        art.put("metal", ball(0.017, CHROME, sides=5), (w * 0.42, 0.150 * math.cos(n), 0.150 * math.sin(n)))
    return art
