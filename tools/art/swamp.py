"""What grows around Gladeport: the thicket over its walls and the cypresses behind it.

Leaves and moss are cards. The shader "leaves" (shaders.py) draws them and cuts them out, so
a hundred leaves take four corners. A card's texture coordinates say which: the whole part of
u is its dice, the whole part of v its kind.
"""

import math
import random

from bundle import Mesh
from gladeport import EAST, NORTH, SOUTH, WEST
from kit import shade, tube

LEAVES, MOSS, CROWN = range(3)  # as in shaders.py
GREENS = ((0.058, 0.076, 0.030), (0.078, 0.088, 0.034), (0.046, 0.064, 0.036), (0.088, 0.078, 0.036))
NEEDLES = ((0.050, 0.068, 0.032), (0.064, 0.076, 0.032), (0.040, 0.058, 0.034), (0.092, 0.070, 0.032))
HANGING = ((0.088, 0.092, 0.066), (0.070, 0.077, 0.052))
BARK, BLEACHED = (0.165, 0.145, 0.120), (0.250, 0.235, 0.205)


def snapped(mesh, steps):
    """On a grid of so many steps a metre: nobody sees it, and it takes far less to send."""
    mesh.positions = [tuple(round(v * steps) / steps for v in p) for p in mesh.positions]
    mesh.normals = [tuple(round(v * 8) / 8 for v in n) for n in mesh.normals]
    return mesh


def bumps(x, y, seed=0.0):
    """-1 .. 1, never the same twice."""
    return 0.5 * math.sin(x * 0.83 + 1.9 * math.sin(y * 0.71 + seed)) + 0.5 * math.sin(y * 1.27 + 2.3 * math.sin(x * 0.39 + seed))


def card(mesh, r, kind, at, right, up, normal, color, low=0.75):
    """From its middle half of it goes `right` and half `up`. It is darker below."""
    corners = [tuple(at[i] + a * right[i] + b * up[i] for i in range(3)) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    u, v, e = r.randrange(48), kind, 1 / 64
    mesh.face(corners, color, normals=[normal] * 4, uvs=[(u + e, v + e), (u + 1 - e, v + e), (u + 1 - e, v + 1 - e), (u + e, v + 1 - e)])
    mesh.colors[-4:] = [shade(color, low), shade(color, low), color, color]


def turned(yaw, pitch, roll, wide, high):
    """A card's right and up, in metres. At yaw 0 it looks to +Z."""
    s, c = math.sin(yaw), math.cos(yaw)
    x, back = (c, 0.0, -s), (s, 0.0, c)
    y = tuple(math.sin(pitch) * back[i] + (math.cos(pitch) if i == 1 else 0.0) for i in range(3))
    a, b = math.cos(roll), math.sin(roll)
    return tuple(wide / 2 * (a * x[i] + b * y[i]) for i in range(3)), tuple(high / 2 * (a * y[i] - b * x[i]) for i in range(3))


def canopy(x):
    """How high the thicket grows, along a wall."""
    return 7.6 + 1.5 * bumps(x * 0.9, 0.0, 2.0) + 0.6 * math.sin(x * 1.7 + 1.0)


def thicket(leaves, dark):
    """Behind the walls, as high as nobody jumps: something dark, and clumps of leaves before it."""
    r = random.Random(77)
    for a, b in (((WEST, NORTH), (EAST, NORTH)), ((EAST, NORTH), (EAST, SOUTH)), ((EAST, SOUTH), (WEST, SOUTH)), ((WEST, SOUTH), (WEST, NORTH))):
        far = math.dist(a, b)
        dx, dz = (b[0] - a[0]) / far, (b[1] - a[1]) / far
        nx, nz = dz, -dx  # inwards
        yaw = math.atan2(nx, nz)
        shift = a[0] * 3.1 + a[1]  # so that no two walls are the same

        def place(t, y, out):
            return (a[0] + dx * t - nx * out, y, a[1] + dz * t - nz * out)

        def deep(t, y):
            return 0.75 + 1.5 * max(0.0, y / 7.6) ** 2 + 0.75 * bumps(t * 0.8 + shift, y * 0.9)

        wide, high = round(far / 2.2), 4
        for i in range(wide):
            for k in range(high):
                corners = []
                for u, v in ((i, k), (i + 1, k), (i + 1, k + 1), (i, k + 1)):
                    t = far * u / wide
                    y = (canopy(t + shift) - 1.7 + 0.5 * math.sin(i * 2.7)) * v / high
                    corners.append(place(t, y, deep(t, y) + 1.15))
                dark.face(corners[::-1], shade(GREENS[2], 0.10 + 0.03 * k), normals=[(0, 1, 0)] * 4, uvs=[(0, 0)] * 4)
        rows = 8
        for i in range(round(far / 0.92)):
            for k in range(rows):
                t = min(max((i + r.uniform(-0.2, 1.2)) * 0.92, 0.0), far)
                top = canopy(t + shift)
                y = 2.0 + (top - 2.0) * (k + r.uniform(0.0, 1.0)) / rows
                part, size = (y - 2.0) / (top - 2.0), r.uniform(1.4, 2.3)
                if r.random() < 0.06:
                    continue  # a hole
                bulge = bumps(t * 0.8 + shift, y * 0.9)
                right, up = turned(yaw + r.uniform(-0.7, 0.7), r.uniform(-0.5, 0.35), r.uniform(-0.6, 0.6), size, size * r.uniform(0.75, 1.0))
                nor = (nx * 0.75 + dx * r.uniform(-0.5, 0.5), 0.25 + 0.75 * part, nz * 0.75 + dz * r.uniform(-0.5, 0.5))
                tone = (0.55 + 0.75 * part ** 1.5) * (1.0 - 0.35 * bulge) * r.uniform(0.75, 1.2)
                card(leaves, r, LEAVES, place(t, y, deep(t, y) + r.uniform(-0.15, 0.25)), right, up, nor, shade(r.choice(GREENS), round(tone * 8) / 8))
        for i in range(round(far / 0.55)):  # the crest, against the sky
            t = min(max((i + r.uniform(0.0, 1.0)) * 0.55, 0.0), far)
            size = r.uniform(1.3, 2.3)
            y = canopy(t + shift) - r.uniform(0.2, 1.7)
            right, up = turned(yaw + r.uniform(-0.6, 0.6), r.uniform(-0.3, 0.3), r.uniform(-0.6, 0.6), size, size)
            card(leaves, r, LEAVES, place(t, y, deep(t, y) + r.uniform(-0.1, 0.9)), right, up, (nx * 0.4, 0.9, nz * 0.4), shade(r.choice(GREENS), r.choice((0.7, 0.9, 1.1))))
        for i in range(round(far / 2.6)):  # twigs that stick out at the top
            t = r.uniform(0, far)
            y = canopy(t + shift) - 0.8
            foot = place(t, y, deep(t, y) + 0.2)
            for _ in range(r.randint(1, 3)):
                tip = (foot[0] + r.uniform(-0.9, 0.9), y + r.uniform(1.2, 2.7), foot[2] + r.uniform(-0.9, 0.9))
                bent = tuple((foot[j] + tip[j]) / 2 + r.uniform(-0.15, 0.15) for j in range(3))
                dark.add(tube([foot, bent, tip], [0.035, 0.022, 0.006], shade(BARK, 0.6), 3, caps=False))


def cypress(wood, leaves, x, z, foot, high, r, near):
    """A swollen foot, a long bare trunk, and thin crowns that never look the same."""
    dead = r.random() < 0.16
    bark = shade(BLEACHED if dead else BARK, r.uniform(0.75, 1.15))
    w = high * r.uniform(0.017, 0.024)
    lean, turn = r.uniform(-0.07, 0.07) * high, r.uniform(0, math.tau)
    crook = r.uniform(-0.02, 0.02) * high

    def trunk(t):
        return (x + lean * t * t + crook * math.sin(t * 7.0), foot + (high - foot) * t, z + crook * math.cos(t * 5.0))

    ts = (0.0, 0.035, 0.10, 0.22, 0.45, 0.72, 0.97) if near else (0.0, 0.08, 0.45, 0.97)
    rs = (3.6, 2.4, 1.40, 0.95, 0.74, 0.42, 0.06) if near else (3.0, 1.5, 0.74, 0.06)
    wood.add(tube([trunk(t) for t in ts], [w * k for k in rs], bark, 7 if near else 4, caps=False))
    n = r.randint(9, 13) if near else r.randint(6, 8)
    begins = r.uniform(0.42, 0.60)
    for i in range(n):
        t = begins + (0.97 - begins) * (i + r.uniform(0.1, 0.9)) / n
        turn += 2.4 + r.uniform(-0.8, 0.8)
        reach = high * r.uniform(0.07, 0.19) * (1.15 - 0.75 * (t - begins) / (1 - begins))
        s, c = math.sin(turn), math.cos(turn)
        root = trunk(t)
        tip = (root[0] + s * reach, root[1] + reach * r.uniform(0.05, 0.55), root[2] + c * reach)
        elbow = tuple(root[j] + (tip[j] - root[j]) * 0.55 + (reach * 0.10 if j == 1 else 0.0) for j in range(3))
        if near or dead:
            wood.add(tube([root, elbow, tip], [w * 0.42, w * 0.26, w * 0.07], bark, 3, caps=False))
        if dead:
            fork = (elbow[0] + c * reach * 0.4, elbow[1] + reach * 0.45, elbow[2] - s * reach * 0.4)
            wood.add(tube([elbow, fork], [w * 0.2, w * 0.05], bark, 3, caps=False))
        size = high * r.uniform(0.15, 0.25) * (1.15 - 0.45 * t)
        for k in range((2 if near else 1) * (0 if dead else 1)):  # needles, in loose sprays
            at = tuple(root[j] + (tip[j] - root[j]) * (0.95 - 0.5 * k) + r.uniform(-0.12, 0.12) * size for j in range(3))
            look = math.atan2(-x, -z) + r.uniform(-0.8, 0.8)
            right, up = turned(look, r.uniform(-0.9, -0.2), r.uniform(-0.35, 0.35), size * 1.45, size)
            card(leaves, r, CROWN, at, right, up, (s * 0.6, 0.65, c * 0.6), shade(r.choice(NEEDLES), r.choice((0.7, 0.9, 1.1, 1.3))), 0.6)
        if high < 26 and r.random() < (0.9 if dead else 0.7):
            long = high * r.uniform(0.07, 0.17)
            hang = r.uniform(0.35, 0.95)
            right, up = turned(math.atan2(-x, -z) + r.uniform(-0.6, 0.6), 0.0, r.uniform(-0.05, 0.05), long * 0.75, long)
            at = tuple(root[j] + (tip[j] - root[j]) * hang - (long * 0.47 if j == 1 else 0.0) for j in range(3))
            card(leaves, r, MOSS, at, right, up, (s * 0.5, 0.4, c * 0.5), shade(r.choice(HANGING), r.choice((0.7, 0.9, 1.1))), 0.8)
    if not dead:  # its top
        at = trunk(0.95)
        for k in range(2):
            size = high * r.uniform(0.10, 0.16)
            right, up = turned(math.atan2(-x, -z) + r.uniform(-0.5, 0.5), r.uniform(-0.3, 0.1), r.uniform(-0.3, 0.3), size * 1.1, size)
            card(leaves, r, CROWN, (at[0], at[1] - k * size * 0.5, at[2]), right, up, (0.0, 1.0, 0.0), shade(r.choice(NEEDLES), 1.2), 0.6)
