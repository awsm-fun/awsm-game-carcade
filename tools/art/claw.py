"""The Boardwalk's boss: a prize machine's claw as big as a truck. Its rails stand in
the pier's railings all the time; the rest are parts the game moves (app/src/game/claw_view.c),
which has the same heights.
"""

import math

from bundle import Mesh, ball
from kit import Art, beam, lathe, shade, text, tube
from layout import quat
from pier import CORAL, CREAM, DARK, HOT, MUSTARD, RED_GLOW, STEEL, TEAL, WARM, WHITE

RAIL_X, RAIL_Y = 39.7, 20.0  # over the railings, and clear of the Ferris wheel's frame
RAIL_Z0, RAIL_Z1 = -43.0, 58.0
POSTS = {-1: (-39.0, -31.0, -7.0, 3.0, 15.0, 23.0, 45.0, 56.0), 1: (-40.0, -25.0, -9.0, 7.0, 47.0, 56.0)}  # where a railing is
BUTTONS = ((0.0, 4.0), (24.0, -10.5), (-26.0, 44.0))  # CLAW_BUTTON in claw.h
BUTTON_SIZE = 2.5
REACH = 3.2


def bulb_row(art, a, b, every=1.6, size=0.09):
    n = max(2, round(math.dist(a, b) / every))
    for i in range(n + 1):
        art.put("glow", ball(size, HOT if i % 2 else RED_GLOW, sides=6), tuple(a[k] + (b[k] - a[k]) * i / n for k in range(3)))


def rails(art):
    for side, places in POSTS.items():
        x = side * RAIL_X
        middle, half = (RAIL_Z0 + RAIL_Z1) / 2, (RAIL_Z1 - RAIL_Z0) / 2
        for y, wide in ((RAIL_Y - 0.06, 0.26), (RAIL_Y - 0.62, 0.22)):
            art.put("paint", beam((wide, 0.06, half), 0.02, CORAL, step=4), (x, y, middle))
        art.put("paint", beam((0.06, 0.28, half), 0.0, shade(CORAL, 0.8), step=4), (x, RAIL_Y - 0.34, middle))
        for i in range(int(2 * half / 2.5) + 1):
            art.put("glow", ball(0.08, HOT if i % 2 else RED_GLOW, sides=5), (x - side * 0.27, RAIL_Y - 0.62, RAIL_Z0 + 2.5 * i))
        for z in places:
            art.put("paint", tube([(x, 1.0, z), (x, RAIL_Y - 0.6, z)], [0.27, 0.22], CREAM, 10, caps=False))
            art.put("paint", lathe([(0.34, 0.0), (0.34, 1.0), (0.26, 1.25), (0.22, 1.3)], sides=10, colors=(TEAL, CREAM, TEAL)), (x, 0, z))
            for way in (-1, 1):
                art.put("paint", tube([(x, RAIL_Y - 3.0, z), (x, RAIL_Y - 0.7, z + way * 2.0)], 0.07, CREAM, 6, caps=False))
    for x, z in BUTTONS:
        socket(art, x, z)


def socket(art, x, z):
    """What is always in the deck: a steel ring, and in it the button, dark."""
    r = BUTTON_SIZE
    art.put("paint", lathe([(r + 0.42, 0.0), (r + 0.34, 0.07), (r + 0.06, 0.09), (r, 0.05)], sides=40, colors=lambda b, k: (MUSTARD, DARK)[k // 2 % 2] if b == 1 else STEEL), (x, 0, z))
    art.put("paint", lathe([(r, 0.05), (r - 0.05, 0.05), (0.0, 0.055)], (0.20, 0.05, 0.04), 40), (x, 0, z))


def button():
    """The button, lit and up. The origin is the deck."""
    r = BUTTON_SIZE - 0.06
    art = Art(31)
    red = lambda band, k: ((0.55, 0.02, 0.015), (0.9, 0.05, 0.03), (0.75, 0.03, 0.02), (0.6, 0.02, 0.015))[band]
    art.put("glow", lathe([(r, 0.02), (r - 0.04, 0.15), (r - 0.35, 0.2), (r - 0.55, 0.17), (0.0, 0.19)], sides=40, colors=red))
    flat = quat(0, 90)  # to be read from above
    art.put("hot", text("SMASH", 1.15, 0.01, HOT), (0, 0.215, 0), flat)
    return art


def gantry():
    """Runs along Z on the rails; the origin is on their top, in the middle."""
    art = Art(32)
    for z in (-1.0, 1.0):
        for y, wide in ((0.95, 0.2), (0.35, 0.2)):
            art.put("paint", beam((RAIL_X, 0.07, wide), 0.02, MUSTARD, step=5), (0, y, z))
        n = 26
        for i in range(n):
            x0, x1 = -RAIL_X + 2 * RAIL_X * i / n, -RAIL_X + 2 * RAIL_X * (i + 1) / n
            up = i % 2 == 0
            art.put("paint", tube([(x0, 0.4 if up else 0.9, z), (x1, 0.9 if up else 0.4, z)], 0.055, shade(MUSTARD, 0.85), 5, caps=False))
        bulb_row(art, (-RAIL_X + 1, 0.2, z * 1.18), (RAIL_X - 1, 0.2, z * 1.18), 2.0, 0.1)
    for side in (-1, 1):
        x = side * RAIL_X
        art.put("paint", beam((0.45, 0.42, 1.9), 0.06, TEAL), (x, 0.62, 0))
        for z in (-1.4, 1.4):
            art.put("metal", tube([(x - 0.18, 0.24, z), (x + 0.18, 0.24, z)], 0.24, STEEL, 14))
        for z in (-1.92, 1.92):
            art.put("glow", ball(0.2, RED_GLOW, sides=8), (x, 0.75, z))
    # The sign, to both sides of the pier.
    art.put("paint", beam((6.6, 1.25, 0.16), 0.05, CORAL), (0, 2.7, 0))
    art.put("paint", beam((6.3, 0.98, 0.19), 0.03, DARK), (0, 2.7, 0))
    for turn, z in ((0, 0.2), (180, -0.2)):
        art.put("glow", text("THE CLAW", 1.75, 0.03, HOT), (0, 2.7, z), quat(turn))
    for y in (1.35, 4.05):
        for z in (-0.12, 0.12):
            bulb_row(art, (-6.5, y, z), (6.5, y, z), 0.8, 0.1)
    for x in (-5.0, 5.0):
        art.put("paint", tube([(x, 1.0, -1.0), (x, 2.0, 0), (x, 1.0, 1.0)], 0.08, STEEL, 6))
    return art


def trolley():
    """Runs along X in the gantry, with the pole through its middle. The same origin."""
    art = Art(33)
    for z in (-1, 1):
        art.put("paint", beam((1.5, 0.22, 0.2), 0.04, TEAL), (0, 1.2, z * 0.92))
        for x in (-1.1, 1.1):
            art.put("metal", tube([(x, 1.12, z * 1.06), (x, 1.12, z * 1.2)], 0.2, STEEL, 12))
    for x in (-1, 1):
        art.put("paint", beam((0.16, 0.2, 0.9), 0.04, TEAL), (x * 1.0, 1.2, 0))
        art.put("paint", beam((0.34, 0.4, 0.5), 0.06, MUSTARD), (x * 1.05, 1.65, 0))
        art.put("glow", ball(0.17, RED_GLOW, sides=8), (x * 1.05, 2.15, 0))
    art.put("metal", lathe([(0.62, 0.2), (0.62, 0.5), (0.4, 0.62), (0.4, 1.9), (0.3, 2.0)], STEEL, 16))
    return art


def pole():
    """The pole and what the fingers hang from: the origin is the fingers' joint. It
    slides through the trolley, so it stands out above that while the claw is up."""
    art = Art(34)
    art.put("metal", tube([(0, 0.7, 0), (0, 19.0, 0)], 0.19, (0.75, 0.76, 0.78), 12))
    for i in range(13):
        art.put("paint", lathe([(0.19, 0), (0.26, 0.05), (0.26, 0.16), (0.19, 0.21)], (CORAL, WHITE)[i % 2], 12), (0, 1.6 + 1.4 * i, 0))
    art.put("paint", lathe([(0.0, -0.75), (0.5, -0.7), (0.72, -0.45), (0.85, -0.1), (0.85, 0.12), (0.55, 0.5), (0.28, 0.75), (0.17, 0.95)], sides=20,
                           colors=lambda b, k: (DARK, DARK, CORAL, WHITE, CORAL, CORAL, WHITE)[b]))
    for k in range(12):
        a = 2 * math.pi * k / 12
        art.put("glow", ball(0.07, HOT if k % 2 else RED_GLOW, sides=6), (0.88 * math.sin(a), 0.01, 0.88 * math.cos(a)))
    return art


def finger():
    """One of four. Turns about X at the origin; it reaches out along +Z and down."""
    art = Art(35)
    way = [(0, 0, 0.55), (0, 0.1, 1.2), (0, -0.25, 1.95), (0, -1.1, 2.5), (0, -2.1, 2.45), (0, -2.95, 1.95), (0, -3.45, 1.25)]
    thick = [0.2, 0.25, 0.27, 0.25, 0.21, 0.16, 0.05]
    art.put("metal", tube(way, thick, (0.78, 0.79, 0.81), 12))
    art.put("paint", tube([(-0.32, 0, 0.62), (0.32, 0, 0.62)], 0.2, CORAL, 12))
    art.put("paint", tube([(0, -0.08, 1.72), (0, -0.42, 2.12)], 0.3, CORAL, 12))
    # A rubber tip, worn.
    art.put("paint", tube([(0, -2.8, 2.07), (0, -3.3, 1.5)], [0.21, 0.14], DARK, 10))
    return art


def ring(red):
    """Lies on the ground, and says who is under it."""
    art = Mesh()
    color = (1.0, 0.05, 0.03) if red else (1.0, 0.36, 0.02)
    points = lambda r, n=56, start=0.0, part=1.0: [(r * math.sin(start + 2 * math.pi * part * i / n), 0.09, r * math.cos(start + 2 * math.pi * part * i / n)) for i in range(n + 1)]
    if red:
        art.add(tube(points(REACH), 0.13, color, 6, caps=False))
        art.add(tube(points(REACH * 0.55, 36), 0.08, color, 6, caps=False))
        for k in range(4):
            a = math.pi * k / 2 + math.pi / 4
            at = lambda r: (r * math.sin(a), 0.09, r * math.cos(a))
            art.add(tube([at(0.5), at(REACH)], 0.09, color, 6))
    else:
        for k in range(8):
            art.add(tube(points(REACH, 6, math.pi * k / 4, 0.09), 0.09, color, 6))
        for k in range(4):
            a = math.pi * k / 2
            at = lambda r, b=0.0: (r * math.sin(a + b), 0.09, r * math.cos(a + b))
            art.add(tube([at(REACH - 0.25, 0.14), at(REACH - 1.0), at(REACH - 0.25, -0.14)], 0.08, color, 6))
    return art
