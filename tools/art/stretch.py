"""Stretch: a limousine, far too long. It came for a wedding and stayed for the fight.

Metres, +Y up, nose towards +Z, wheels standing on Y = 0. The body fills the box the game
collides with (app/src/sim/cars.c). The hole of its sunroof is at ROOF; the lid is a mesh
of its own, because it slides.
"""

import math

from bundle import Mesh
from coach import AMBER, BLACK, CHROME, GUNMETAL, LAMP, RED, arch_lips, badge, body_shape, cabin_shape, lay_along, shell, tyre, wells
from kit import Art, beam, lathe, shade, text, tube
from layout import quat

RADIUS, WIDTH, TRACK, FRONT, BACK = 0.37, 0.25, 0.83, 2.28, -2.16
PIPES = ((-0.58, 0.34, -3.32), (0.58, 0.34, -3.32))
COARSE = 0.06  # its wreck
ROOF = (0.0, 1.405, 0.55)
WHITE, GOLD, NEON = (0.88, 0.86, 0.82), (0.80, 0.52, 0.12), (0.75, 0.10, 1.0)

BODY = {
    3.27: (0.40, (0.66, 0.40), (0.84, 0.44), (0.89, 0.62), (0.86, 0.80), (0.72, 0.86), 0.88),
    3.05: (0.32, (0.72, 0.32), (0.91, 0.37), (0.95, 0.62), (0.92, 0.84), (0.78, 0.90), 0.93),
    2.28: (0.29, (0.74, 0.29), (0.93, 0.34), (0.965, 0.62), (0.93, 0.87), (0.78, 0.93), 0.96),
    1.30: (0.28, (0.74, 0.28), (0.92, 0.33), (0.960, 0.62), (0.93, 0.89), (0.80, 0.95), 0.98),
    -0.60: (0.28, (0.74, 0.28), (0.92, 0.33), (0.960, 0.62), (0.93, 0.89), (0.80, 0.95), 0.98),
    -2.16: (0.29, (0.74, 0.29), (0.93, 0.34), (0.965, 0.62), (0.935, 0.89), (0.80, 0.94), 0.95),
    -3.02: (0.34, (0.70, 0.34), (0.90, 0.39), (0.945, 0.62), (0.925, 0.92), (0.82, 0.91), 0.87),
    -3.27: (0.42, (0.64, 0.42), (0.84, 0.46), (0.89, 0.62), (0.875, 0.92), (0.79, 0.89), 0.83),
}

#        z      waist          roof's edge    roof          crown
CABIN = [(1.62, (0.80, 0.93), (0.72, 0.945), (0.60, 0.955), 0.965),
         (0.98, (0.885, 0.90), (0.735, 1.285), (0.61, 1.345), 1.375),
         (0.20, (0.900, 0.90), (0.755, 1.315), (0.63, 1.375), 1.400),
         (-1.50, (0.900, 0.90), (0.755, 1.315), (0.63, 1.375), 1.400),
         (-2.02, (0.885, 0.90), (0.735, 1.290), (0.61, 1.350), 1.380),
         (-2.52, (0.80, 0.93), (0.72, 0.945), (0.60, 0.955), 0.965)]
WINDOWS = {(0, 2), (0, 3), (4, 2), (4, 3), (0, 0), (0, 5), (1, 0), (1, 5), (2, 0), (2, 5), (3, 0), (3, 5)}

LAY = lay_along(((3.30, 2.30), (1.60, 0.90), (0.98, 0.25), (-2.02, -0.95), (-2.52, -1.70), (-3.30, -2.26)),
                ((3.30, 2.30), (0.70, 0.62), (-0.70, -0.55), (-3.30, -2.26)))


def creases(s, i, t, j):
    if i == j and i in (1, 2, 4, 5):
        return 0.45
    if s == t and s in (1, 4):
        return 0.5
    return 1.0 if s in (0, 5) and s == t else 0.0


def can(art, at, turn):
    """A tin can that once was soup."""
    r = 0.062
    art.put("metal", lathe([(0.0, -0.085), (r, -0.085), (r, -0.070), (r * 0.94, -0.066)], CHROME, 12), at, turn)
    art.put("trim", lathe([(r * 0.95, -0.066), (r * 0.95, 0.066)], (0.75, 0.08, 0.05), 12), at, turn)
    art.put("metal", lathe([(r * 0.94, 0.066), (r, 0.070), (r, 0.085), (r * 0.9, 0.085), (r * 0.85, 0.0), (0.0, 0.0)], CHROME, 12), at, turn)


def car():
    """The car without its wheels, as meshes by surface."""
    art = Art(17)
    axles = (FRONT, BACK)
    shell(art, body_shape(BODY, axles, RADIUS, corner=0.75, shoulder=0.7, sill=0.6), cabin_shape(CABIN, WINDOWS, creases))
    wells(art, axles, RADIUS, x=0.92, deep=0.28)
    arch_lips(art, axles, RADIUS, 0.945, color=CHROME, thick=0.018, surface="metal")
    art.put("trim", beam((0.66, 0.05, 2.80), 0.02, BLACK), (0, 0.32, 0.0))
    for s in (-1, 1):
        # Chrome from end to end, five doors' worth of pillars, and light underneath.
        art.put("metal", beam((0.012, 0.022, 1.62), 0.006, CHROME), (s * 0.965, 0.66, 0.06))
        art.put("metal", beam((0.012, 0.035, 1.66), 0.006, CHROME), (s * 0.925, 0.345, 0.06))
        art.put("metal", beam((0.010, 0.012, 1.66), 0.005, CHROME), (s * 0.912, 0.915, -0.52))
        art.put("lamp", beam((0.014, 0.014, 1.56), 0.006, shade(NEON, 0.55)), (s * 0.86, 0.262, 0.06))
        for z in (0.66, 0.08, -0.50, -1.08, -1.66):
            art.put("paint", tube([(s * 0.900, 0.91, z), (s * 0.835, 1.12, z), (s * 0.752, 1.325, z)], 0.030, (1, 1, 1), 7))
            art.put("metal", beam((0.010, 0.012, 0.055), 0.004, CHROME), (s * 0.957, 0.80, z + 0.16))
        # Feelers, to know where the kerb is. They have found a few.
        for z, lean in ((1.62, 0.10), (-1.50, 0.16)):
            art.put("metal", tube([(s * 0.90, 0.36, z), (s * 1.02, 0.25, z - 0.02), (s * (1.02 + lean), 0.13, z - 0.05)], 0.009, CHROME, 5))
        art.put("trim", tube([(s * 0.86, 0.94, 1.32), (s * 1.02, 1.01, 1.34)], 0.014, BLACK, 5))
        art.put("metal", beam((0.075, 0.052, 0.035), 0.018, CHROME), (s * 1.08, 1.02, 1.34), quat(s * 10))

    # ── The face: a temple for a grille, and a very long dog on top ──
    art.put("metal", beam((0.29, 0.20, 0.050), 0.018, CHROME), (0, 0.72, 3.255))
    art.put("trim", beam((0.250, 0.150, 0.020), 0.006, BLACK), (0, 0.700, 3.300))
    for k in range(9):
        art.put("metal", beam((0.010, 0.150, 0.014), 0.004, CHROME), ((k - 4) * 0.055, 0.700, 3.318))
    art.put("metal", beam((0.310, 0.028, 0.070), 0.012, GOLD), (0, 0.930, 3.250))
    gold = lambda points, r: art.put("metal", tube(points, r, GOLD, 7))
    gold([(0, 1.055, 3.32), (0, 1.045, 3.02)], 0.026)
    gold([(0, 1.055, 3.30), (0, 1.105, 3.345)], 0.018)
    gold([(0, 1.110, 3.325), (0, 1.095, 3.405)], [0.024, 0.012])
    gold([(0, 1.045, 3.03), (0, 1.105, 2.97)], [0.012, 0.004])
    for s in (-1, 1):
        for z in (3.29, 3.05):
            gold([(s * 0.018, 1.045, z), (s * 0.020, 0.945, z)], 0.009)
        for x in (0.44, 0.66):
            at, turn = (s * x, 0.725, 3.225), quat(s * (4 if x < 0.5 else 9), -90)
            art.put("metal", lathe([(0.105, -0.06), (0.112, 0.045), (0.092, 0.058), (0.088, 0.020)], CHROME, 18), at, turn)
            art.put("lamp", lathe([(0.088, 0.020), (0.05, 0.042), (0.0, 0.050)], shade(LAMP, 0.55), 14), at, turn)
        art.put("lamp", beam((0.055, 0.020, 0.012), 0.005, shade(AMBER, 0.6)), (s * 0.60, 0.565, 3.262), quat(s * 7))
        # Two guns, where the fog lamps were.
        art.put("metal", tube([(s * 0.50, 0.425, 3.05), (s * 0.50, 0.425, 3.46)], 0.032, GUNMETAL, 9))
        art.put("metal", tube([(s * 0.50, 0.425, 3.38), (s * 0.50, 0.425, 3.49)], 0.045, CHROME, 9))
        # Flags, as if somebody important were inside.
        art.put("metal", tube([(s * 0.74, 0.90, 2.92), (s * 0.76, 1.22, 2.88)], 0.008, CHROME, 5))
        flag = Mesh()
        corners = [(s * 0.76, 1.215, 2.87), (s * 0.775, 1.200, 2.72), (s * 0.755, 1.190, 2.60), (s * 0.755, 1.090, 2.61), (s * 0.775, 1.085, 2.73), (s * 0.758, 1.080, 2.87)]
        for quad in ((0, 1, 4, 5), (1, 2, 3, 4)):
            flag.face([corners[i] for i in quad], WHITE)
            flag.face([corners[i] for i in quad][::-1], WHITE)
        art.put("trim", flag)
    bumper = lambda z, back: [(-0.94, 0.47, z - back), (-0.86, 0.47, z - back * 0.25), (0.86, 0.47, z - back * 0.25), (0.94, 0.47, z - back)]
    art.put("metal", tube(bumper(3.36, 0.30), 0.055, CHROME, 9))

    # ── The roof: a frame round the hole, and dark inside ──
    x, y, z = ROOF
    art.put("trim", beam((0.30, 0.012, 0.36), 0.010, BLACK), (x, y, z))
    for s in (-1, 1):
        art.put("metal", beam((0.016, 0.018, 0.80), 0.006, CHROME), (x + s * 0.315, y + 0.004, z - 0.42))
    art.put("metal", beam((0.33, 0.018, 0.016), 0.006, CHROME), (x, y + 0.002, z + 0.375))
    # A boomerang that nobody ever got a signal with.
    for s in (-1, 1):
        art.put("metal", tube([(0, 1.12, -2.72), (s * 0.20, 1.15, -2.82), (s * 0.34, 1.19, -2.98)], [0.020, 0.016, 0.009], CHROME, 6))
    art.put("metal", tube([(0, 0.92, -2.72), (0, 1.12, -2.72)], 0.014, CHROME, 6))

    # ── The tail: what the guests wrote on it, and what they tied to it ──
    for s in (-1, 1):
        art.put("metal", beam((0.115, 0.165, 0.022), 0.014, CHROME), (s * 0.70, 0.695, -3.262))
        art.put("tail", beam((0.090, 0.095, 0.020), 0.012, shade(RED, 1.4)), (s * 0.70, 0.745, -3.284))
        art.put("lamp", beam((0.090, 0.028, 0.020), 0.010, shade(AMBER, 0.45)), (s * 0.70, 0.575, -3.284))
        pipe = lathe([(0.045, -0.04), (0.048, 0.10), (0.056, 0.11), (0.056, 0.14), (0.042, 0.14), (0.036, 0.03), (0.0, 0.03)], sides=14, colors=(CHROME, CHROME, CHROME, CHROME, BLACK, BLACK))
        art.put("metal", pipe, (s * 0.58, 0.34, -3.18), quat(0, 90))
    art.put("trim", beam((0.545, 0.115, 0.012), 0.010, WHITE), (0, 0.765, -3.284), quat(0, 0, -1.5))
    art.put("trim", text("JUST WRECKED", 0.150, 0.006, (0.80, 0.05, 0.22), 1.0), (0, 0.772, -3.303), quat(180, 0, 1.5))
    art.put("badge", badge(0.165), (0, 1.200, -2.305), quat(180, 50))
    art.put("trim", beam((0.20, 0.048, 0.010), 0.006, BLACK), (0, 0.585, -3.290))
    art.put("trim", text("STRETCH", 0.070, 0.004, WHITE, 1.1), (0, 0.585, -3.304), quat(180))
    art.put("metal", tube([(a, b, -c) for a, b, c in bumper(3.36, 0.30)], 0.055, CHROME, 9))
    for x, long, side in ((-0.30, 0.52, 14), (-0.06, 0.78, -20), (0.20, 0.60, 32), (0.38, 0.86, -8)):
        end = (x + 0.05, 0.075, -3.36 - long)
        art.put("trim", tube([(x, 0.44, -3.38), (x, 0.16, -3.40 - 0.4 * long), end], 0.007, WHITE, 4))
        can(art, (end[0], 0.070, end[2] - 0.05), quat(side, 90))
    return art


def lid():
    """The sunroof, around the middle of its closed place."""
    art = Art(3)
    art.put("glass", beam((0.285, 0.012, 0.345), 0.008), (0, 0, 0))
    art.put("metal", beam((0.10, 0.010, 0.012), 0.004, CHROME), (0, 0.016, 0.30))
    return art


def wheel():
    """Lying with its face towards +X, turning around X: wire spokes, and a white wall."""
    art = Art(4)
    w = WIDTH / 2
    lie = quat(0, 0, -90)
    rim = tyre(art, RADIUS, WIDTH, None)
    art.put("tyre", lathe([(RADIUS - 0.040, w * 0.990), (RADIUS - 0.080, w * 0.93)], WHITE, 32), (0.003, 0, 0), lie)
    art.put("metal", lathe([(rim - 0.03, -w * 0.7), (rim + 0.010, -w * 0.82), (rim + 0.012, w * 0.80), (rim, w * 0.88), (rim - 0.022, w * 0.80), (rim - 0.03, w * 0.35), (0.0, w * 0.30)], sides=26,
                              colors=(GOLD, GOLD, GOLD, GOLD, GOLD, (0.05, 0.05, 0.055))), (0, 0, 0), lie)
    for k in range(12):
        t = math.radians(30 * k)
        a, b = (w * 0.72, 0.04 * math.cos(t), 0.04 * math.sin(t)), (w * 0.66, (rim - 0.02) * math.cos(t + 0.3), (rim - 0.02) * math.sin(t + 0.3))
        art.put("metal", tube([a, b], 0.0075, GOLD, 4, caps=False))
    art.put("metal", lathe([(0.055, 0.0), (0.050, 0.05), (0.0, 0.065)], GOLD, 12), (w * 0.62, 0, 0), lie)
    return art
