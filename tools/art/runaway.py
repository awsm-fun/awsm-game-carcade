"""Neon Mile's boss: the front car of the last tram, off its rails, and what goes with it.
The game moves these parts (app/src/game/runaway_view.c), which has the same sizes.
"""

import math

from bundle import Mesh, ball
from kit import Art, beam, lathe, tube
from layout import quat
from pier import DARK, HOT, STEEL, WHITE
from strip import tram

HALF = 5.0  # m, half its length: RUNAWAY_HALF in runaway.h
WIDE = 1.45  # half the lane that it takes, on the ground
PIECE = 4.5  # one piece of that lane
SIZE = 2.0  # radius: RUNAWAY_TARGET_SIZE in runaway.h


def body():
    """Nobody is in it, and it doesn't look pleased. It looks along +X, as the tram does."""
    art = tram(HALF, "NOT IN SERVICE", empty=True)
    for s in (-1, 1):  # lids over its headlights
        art.put("paint", beam((0.05, 0.10, 0.34), 0.02, DARK), (HALF + 0.03, 1.14, s * 0.80), quat(0, s * 20))
    # What is left of the coupling to the other cars.
    art.put("metal", tube([(-HALF, 0.55, 0.0), (-HALF - 0.7, 0.50, 0.12), (-HALF - 0.95, 0.24, 0.30)], 0.09, STEEL, 6))
    return art


def lane(red):
    """One piece of the way it will take, along +Z from its origin."""
    art = Mesh()
    color = (1.0, 0.05, 0.03) if red else (1.0, 0.36, 0.02)
    thick = 0.10 if red else 0.07
    if red:
        for s in (-1, 1):
            art.add(tube([(s * WIDE, 0.06, 0.0), (s * WIDE, 0.06, PIECE)], thick, color, 6, caps=False))
    art.add(tube([(-WIDE * 0.72, 0.06, 1.2), (0.0, 0.06, 2.9), (WIDE * 0.72, 0.06, 1.2)], thick * 1.3, color, 6))
    return art


def target():
    """On a wall, seen from +Z. The origin is its middle, on the wall."""
    art = Art(35)
    away = quat(0, -90)  # what a lathe turns lies flat, and this stands it up
    rings = ((SIZE, WHITE), (SIZE * 0.86, (0.9, 0.04, 0.03)), (SIZE * 0.56, WHITE), (SIZE * 0.30, (0.9, 0.04, 0.03)))
    art.put("paint", lathe([(SIZE + 0.16, 0.0), (SIZE + 0.16, 0.10), (SIZE, 0.14), (0.0, 0.14)], DARK, 40), (0, 0, 0), away)
    for k, (radius, color) in enumerate(rings):
        art.put("glow", lathe([(radius, 0.145 + 0.012 * k), (0.0, 0.146 + 0.012 * k)], color, 40), (0, 0, 0), away)
    for i in range(16):
        a = 2 * math.pi * i / 16
        art.put("hot", ball(0.09, HOT, sides=6), ((SIZE + 0.08) * math.sin(a), (SIZE + 0.08) * math.cos(a), 0.16))
    return art
