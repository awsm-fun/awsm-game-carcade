"""Comet: a wedge from a poster on a bedroom wall, with a rocket where its manners were.

Metres, +Y up, nose towards +Z, wheels standing on Y = 0. The body fills the wedge the
game collides with (app/src/sim/cars.c).

The one big nozzle at its tail, PIPES, is where it will burn from.
"""

import math

from bundle import Mesh
from coach import AMBER, BLACK, GUNMETAL, LAMP, RED, body_shape, cabin_shape, lay_along, shell, tyre, wells
from kit import Art, beam, lathe, shade, tube
from layout import quat

RADIUS, WIDTH, TRACK, FRONT, BACK = 0.36, 0.33, 0.86, 1.42, -1.36
PIPES = ((0.0, 0.50, -2.46),)
FLAMES = {"size": 2.7}
CARBON = (0.030, 0.031, 0.034)

BODY = {
    2.28: (0.29, (0.70, 0.29), (0.90, 0.30), (0.94, 0.37), (0.90, 0.435), (0.74, 0.455), 0.46),
    2.04: (0.22, (0.78, 0.22), (0.95, 0.24), (0.985, 0.39), (0.94, 0.575), (0.72, 0.515), 0.51),
    1.76: (0.20, (0.80, 0.20), (0.96, 0.23), (1.01, 0.46), (0.965, 0.770), (0.66, 0.720), 0.555),
    1.42: (0.20, (0.80, 0.20), (0.97, 0.23), (1.025, 0.50), (0.980, 0.875), (0.62, 0.880), 0.60),
    0.92: (0.20, (0.80, 0.20), (0.94, 0.23), (0.965, 0.46), (0.950, 0.800), (0.70, 0.775), 0.725),
    0.10: (0.20, (0.80, 0.20), (0.92, 0.23), (0.930, 0.44), (0.930, 0.770), (0.82, 0.785), 0.78),
    -0.62: (0.20, (0.80, 0.20), (0.94, 0.23), (0.965, 0.46), (0.965, 0.800), (0.84, 0.815), 0.80),
    -1.00: (0.20, (0.80, 0.20), (0.97, 0.23), (1.020, 0.50), (1.000, 0.865), (0.84, 0.835), 0.82),
    -1.72: (0.21, (0.80, 0.21), (0.97, 0.25), (1.025, 0.52), (1.000, 0.875), (0.84, 0.840), 0.82),
    -2.28: (0.33, (0.78, 0.33), (0.94, 0.35), (0.985, 0.55), (0.965, 0.800), (0.84, 0.800), 0.79),
}

#        z      waist          roof's edge    roof          crown
CABIN = [(1.02, (0.78, 0.735), (0.67, 0.742), (0.54, 0.745), 0.75),
         (0.06, (0.81, 0.775), (0.590, 1.045), (0.47, 1.085), 1.095),
         (-0.44, (0.82, 0.790), (0.580, 1.065), (0.46, 1.105), 1.115),
         (-0.98, (0.80, 0.800), (0.560, 0.985), (0.45, 1.015), 1.020),
         (-1.98, (0.70, 0.800), (0.600, 0.812), (0.50, 0.818), 0.820)]
WINDOWS = {(0, 2), (0, 3), (0, 0), (0, 5), (1, 0), (1, 5)}

LAY = lay_along(((2.30, 2.30), (1.00, 0.84), (0.08, 0.16), (-0.80, -0.72), (-1.02, -1.10), (-1.98, -2.00), (-2.30, -2.26)),
                ((2.30, 2.30), (0.62, 0.50), (-0.62, -0.74), (-2.30, -2.26)), rise=-0.165)


def creases(s, i, t, j):
    if i == j and i in (1, 2, 4, 5):
        return 0.85
    if s == t and s in (1, 2, 3):
        return 0.75
    return 1.0 if s in (0, 4) and s == t else 0.0


def nozzle():
    """A ring of steel petals round a throat, along +Y."""
    art = Art(9)
    steel = (0.36, 0.33, 0.32)
    art.put("metal", lathe([(0.205, -0.10), (0.215, 0.02), (0.200, 0.06)], steel, 30))
    n = 12
    for i in range(n):
        a = math.radians(i * 360 / n)
        half = math.radians(360 / n / 2 * 0.86)
        at = lambda t, r, y: (r * math.sin(a + t), y, r * math.cos(a + t))
        # The outside is steel. The inside is soot, or it would mirror the sky like a lid.
        for name, r0, r1, color in (("metal", 0.200, 0.172, steel if i % 2 else shade(steel, 0.8)), ("trim", 0.186, 0.158, (0.07, 0.035, 0.022))):
            corners = [at(-half, r0, 0.05), at(half, r0, 0.05), at(half, r1, 0.21), at(-half, r1, 0.21)]
            petal = Mesh()
            petal.face(corners[::-1] if name == "trim" else corners, color)
            art.put(name, petal)
        edge = Mesh()
        edge.face([at(-half, 0.172, 0.21), at(half, 0.172, 0.21), at(half, 0.158, 0.21), at(-half, 0.158, 0.21)], shade(steel, 1.4))
        art.put("metal", edge)
    art.put("trim", lathe([(0.19, 0.04), (0.10, -0.04), (0.0, -0.04)], BLACK, 24))
    # The pilot light.
    art.put("tail", lathe([(0.070, -0.03), (0.050, 0.0), (0.0, 0.02)], (1.0, 0.22, 0.03), 14))
    return art


def car():
    """The car without its wheels, as meshes by surface."""
    art = Art(8)
    axles = (FRONT, BACK)
    shell(art, body_shape(BODY, axles, RADIUS, corner=0.95, shoulder=0.80, sill=0.7, gap=0.055, bevel=0.009, inner=0.63), cabin_shape(CABIN, WINDOWS, creases))
    wells(art, axles, RADIUS, x=0.965, deep=0.33, gap=0.055)
    art.put("trim", beam((0.74, 0.03, 1.95), 0.012, BLACK), (0, 0.215, 0.0))

    # ── The nose: a blade over the road, and two narrow eyes ──
    art.put("trim", beam((0.93, 0.014, 0.17), 0.008, CARBON), (0, 0.255, 2.20))
    for s in (-1, 1):
        art.put("trim", beam((0.012, 0.075, 0.14), 0.006, CARBON), (s * 0.935, 0.315, 2.19))
        art.put("trim", beam((0.27, 0.036, 0.02), 0.010, BLACK), (s * 0.52, 0.352, 2.283), quat(s * 3))
        art.put("trim", beam((0.215, 0.022, 0.050), 0.010, BLACK), (s * 0.62, 0.472, 2.225), quat(s * 7, -13, s * -5))
        art.put("paint", beam((0.225, 0.012, 0.075), 0.008, (1, 1, 1)), (s * 0.62, 0.506, 2.200), quat(s * 7, -10, s * -5))
        art.put("lamp", beam((0.195, 0.012, 0.014), 0.005, shade(LAMP, 0.75)), (s * 0.62, 0.468, 2.272), quat(s * 7, 0, s * 5))
        art.put("lamp", beam((0.030, 0.012, 0.010), 0.004, shade(AMBER, 0.6)), (s * 0.87, 0.400, 2.255), quat(s * 20))
        # A gun in each wing, where the air used to go in.
        x = s * 0.30
        art.put("trim", beam((0.105, 0.030, 0.26), 0.014, BLACK), (x, 0.625, 1.64), quat(0, -11))
        for k in (-0.035, 0.035):
            art.put("metal", tube([(x + k, 0.665, 1.52), (x + k, 0.590, 2.05)], 0.020, GUNMETAL, 9))
            art.put("metal", tube([(x + k, 0.604, 1.95), (x + k, 0.583, 2.10)], 0.029, shade(GUNMETAL, 0.7), 9))
        # Slits over the front wheels let the air out again.
        for k in range(4):
            art.put("trim", beam((0.10, 0.006, 0.014), 0.003, BLACK), (s * 0.80, 0.872, 1.50 - k * 0.055))
    art.put("trim", tube([(0.42, 0.765, 0.98), (-0.05, 0.850, 0.72)], 0.009, BLACK, 5))

    # ── The sides: a deep intake before the back wheels ──
    for s in (-1, 1):
        art.put("trim", beam((0.030, 0.150, 0.215), 0.02, BLACK), (s * 0.952, 0.590, -0.66), quat(s * 6, 0, s * -4))
        for k in range(3):
            art.put("paint", beam((0.014, 0.012, 0.215), 0.004, (1, 1, 1)), (s * 0.985, 0.50 + k * 0.085, -0.66), quat(s * 6, 0, 0))
        art.put("trim", beam((0.030, 0.045, 0.66), 0.010, CARBON), (s * 0.925, 0.235, 0.03))
        art.put("trim", tube([(s * 0.79, 0.79, 0.50), (s * 0.95, 0.87, 0.44)], 0.012, BLACK, 5))
        art.put("paint", beam((0.075, 0.040, 0.050), 0.018, (1, 1, 1)), (s * 1.00, 0.895, 0.43), quat(s * 12))
        art.put("trim", tube([(s * 0.80, 0.780, 0.94), (s * 0.825, 0.782, 0.10), (s * 0.835, 0.80, -0.44), (s * 0.81, 0.808, -0.96)], 0.010, BLACK, 5))

    # ── The back of the roof: slats over the engine, all the way down ──
    for i in range(8):
        t = (i + 0.4) / 8
        y, z = 1.030 - 0.200 * t, -0.99 - 0.95 * t
        art.put("trim", beam((0.440 + 0.05 * t, 0.012, 0.050), 0.005, CARBON), (0, y + 0.018, z), quat(0, 3))
    art.put("metal", tube([(0, 1.05, -1.02), (0, 0.86, -1.92)], 0.016, GUNMETAL, 6))

    # ── The wing ──
    for s in (-1, 1):
        art.put("trim", beam((0.016, 0.135, 0.095), 0.006, CARBON), (s * 0.52, 0.935, -2.05), quat(0, -14))
        art.put("trim", beam((0.012, 0.105, 0.215), 0.006, CARBON), (s * 0.985, 1.070, -2.11), quat(0, 4))
    art.put("paint", beam((0.975, 0.018, 0.165), 0.010, (1, 1, 1)), (0, 1.075, -2.10), quat(0, -7))
    art.put("trim", beam((0.975, 0.024, 0.012), 0.005, CARBON), (0, 1.108, -2.262))

    # ── The tail: a black band, one line of light, and the nozzle ──
    art.put("trim", beam((0.915, 0.110, 0.025), 0.012, BLACK), (0, 0.665, -2.275))
    for s in (-1, 1):
        art.put("tail", beam((0.300, 0.016, 0.010), 0.004, shade(RED, 1.7)), (s * 0.590, 0.722, -2.303))
        for k in range(3):
            art.put("tail", beam((0.088, 0.032, 0.008), 0.004, shade(RED, 0.55 if k else 1.1)), (s * (0.80 - k * 0.205), 0.645, -2.300))
        art.put("trim", beam((0.115, 0.060, 0.02), 0.01, BLACK), (s * 0.62, 0.455, -2.285))
        for k in range(4):
            art.put("trim", beam((0.010, 0.115, 0.170), 0.004, CARBON), (s * (0.30 + k * 0.16), 0.315, -2.215), quat(0, -10))
    art.put("trim", beam((0.86, 0.016, 0.170), 0.006, CARBON), (0, 0.275, -2.16), quat(0, 9))
    for name, mesh in nozzle().surfaces.items():
        art.put(name, mesh, (PIPES[0][0], PIPES[0][1], -2.29), quat(0, 90))
    art.put("trim", lathe([(0.262, -0.02), (0.262, 0.015), (0.200, 0.015)], BLACK, 30), (0, 0.50, -2.285), quat(0, 90))
    return art


def wheel():
    """Lying with its face towards +X, turning around X: a turbine."""
    art = Art(4)
    w = WIDTH / 2
    lie = quat(0, 0, -90)
    rim = tyre(art, RADIUS, WIDTH, None)
    art.put("metal", lathe([(rim - 0.03, -w * 0.7), (rim + 0.008, -w * 0.82), (rim + 0.012, w * 0.80), (rim, w * 0.88), (rim - 0.016, w * 0.80), (rim - 0.025, w * 0.30)], (0.50, 0.42, 0.30), 30), (0, 0, 0), lie)
    art.put("metal", lathe([(rim - 0.025, w * 0.30), (0.0, w * 0.30)], shade(GUNMETAL, 0.25), 24), (0, 0, 0), lie)
    for i in range(11):
        a = i * 360 / 11
        far = 0.136
        art.put("metal", beam((0.012, 0.100, 0.020), 0.005, (0.50, 0.42, 0.30)), (w * 0.62, far * math.cos(math.radians(a)), far * math.sin(math.radians(a))), quat(28, -a))
    art.put("metal", lathe([(0.058, w * 0.40), (0.054, w * 0.80), (0.022, w * 0.90), (0.0, w * 0.90)], (0.50, 0.42, 0.30), 14), (0, 0, 0), lie)
    return art
