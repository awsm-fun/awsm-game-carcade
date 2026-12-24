"""The Marlin: a long-nosed coupe from an age that loved cars, armed later.

Metres, +Y up, nose towards +Z, wheels standing on Y = 0. The body stays inside the
box the game collides with (app/src/sim/cars.c).
"""

import math

from bundle import ball
from coach import AMBER, BLACK, CHROME, GUNMETAL, LAMP, RED, body_shape, cabin_shape, shell, tyre, wells
from kit import Art, beam, lathe, shade, text, tube
from layout import quat

RADIUS, WIDTH, TRACK, FRONT, BACK = 0.38, 0.26, 0.86, 1.45, -1.40
PIPES = ((-0.50, 0.42, -2.36), (-0.62, 0.42, -2.36), (0.50, 0.42, -2.36), (0.62, 0.42, -2.36))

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

#        z      waist          roof's edge    roof          crown
CABIN = [(0.86, (0.80, 0.925), (0.74, 0.935), (0.66, 0.940), 0.955),
         (0.22, (0.82, 0.915), (0.655, 1.255), (0.575, 1.292), 1.312),
         (-0.42, (0.83, 0.925), (0.645, 1.280), (0.565, 1.318), 1.336),
         (-0.86, (0.83, 0.940), (0.640, 1.262), (0.560, 1.298), 1.315),
         (-1.92, (0.76, 0.985), (0.700, 0.995), (0.620, 1.000), 1.008)]
WINDOWS = {(0, 2), (0, 3), (3, 2), (3, 3), (0, 0), (0, 5), (1, 0), (1, 5)}


def cabin_creases(s, i, t, j):
    if i == j and i in (1, 2, 4, 5):
        return 0.55
    if s == t and s in (1, 3):
        return 0.45
    return 1.0 if s in (0, 4) and s == t else 0.0


def car():
    """The car without its wheels, as meshes by surface."""
    art = Art(3)
    shell(art, body_shape(BODY, (FRONT, BACK), RADIUS), cabin_shape(CABIN, WINDOWS, cabin_creases))

    # ── Under the arches, and below ──
    wells(art, (FRONT, BACK), RADIUS)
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


def wheel():
    """Lying with its face towards +X, turning around X."""
    art = Art(4)
    w, r = WIDTH / 2, RADIUS
    lie = quat(0, 0, -90)
    rim = tyre(art, r, WIDTH)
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
