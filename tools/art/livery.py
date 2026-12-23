"""The cars' paint: colours, stripes, marks and dirt, drawn from above and from the side.

A livery is one square picture. car_uv() says which part of it lies where on a car:

  top     the car seen from above, nose to the right
  left    its left side,  right  its right side (so that numbers read well)
  ends    a strip of plain paint for the nose and the tail

    blender -b --python-exit-code 1 --python tools/art/livery.py

writes them to media/original/textures/, next to what textures.py makes.
"""

import pathlib
import sys

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).parent))

import textures  # noqa: E402
from textures import fbm, mix, smooth  # noqa: E402

SIZE = 1024
SCALE = 204.0  # pixels for a metre
MIDDLE = SIZE / 2
TOP, LEFT, RIGHT, ENDS = 210, 560, 830, 995  # the row of x = 0, or of y = 0.75

# Paint, the second colour, and what the seat's mark is drawn in: coral, teal, amber, violet.
SEATS = (
    ((0.72, 0.045, 0.030), (0.90, 0.86, 0.78), "circle"),
    ((0.010, 0.300, 0.300), (0.92, 0.88, 0.78), "triangle"),
    ((0.870, 0.400, 0.020), (0.055, 0.060, 0.075), "square"),
    ((0.200, 0.060, 0.480), (0.93, 0.80, 0.42), "diamond"),
)


def car_uv(p, n):
    """Where point p of a car, facing n, lies in its livery."""
    x, y, z = p
    if n[1] > 0.62:
        row, col = TOP - x * SCALE, MIDDLE + z * SCALE
    elif abs(n[2]) > 0.75:
        row, col = ENDS + (0.6 - y) * 20, MIDDLE + x * SCALE
    elif n[0] > 0:  # +X is the driver's left
        row, col = LEFT - (y - 0.75) * SCALE, MIDDLE - z * SCALE
    else:
        row, col = RIGHT - (y - 0.75) * SCALE, MIDDLE + z * SCALE
    return (col / SIZE, row / SIZE)


def line(x, y, points, width, closed=False):
    """How much of each pixel a pen of this width covers, in metres."""
    best = np.full(x.shape, 9.0, np.float32)
    ends = points[1:] + (points[:1] if closed else [])
    for (ax, ay), (bx, by) in zip(points, ends):
        dx, dy = bx - ax, by - ay
        t = np.clip(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy + 1e-9), 0, 1)
        best = np.minimum(best, np.hypot(x - ax - t * dx, y - ay - t * dy))
    return smooth(width / 2 + 0.004, width / 2 - 0.002, best)


def inside(x, y, points):
    """A filled polygon, with soft edges."""
    covered = np.zeros(x.shape, bool)
    for (ax, ay), (bx, by) in zip(points, points[1:] + points[:1]):
        cross = ((ay > y) != (by > y)) & (x < (bx - ax) * (y - ay) / (by - ay + 1e-12) + ax)
        covered ^= cross
    return np.maximum(covered.astype(np.float32), line(x, y, points, 0.004, True) * 0.5)


def mark(kind, x, y, r):
    """The seat's sign, as in the game's own table. Its top points to +y."""
    if kind == "circle":
        return smooth(r + 0.004, r - 0.004, np.hypot(x, y))
    shapes = {
        "triangle": [(0, 1.05), (1.0, -0.75), (-1.0, -0.75)],
        "square": [(-0.85, -0.85), (0.85, -0.85), (0.85, 0.85), (-0.85, 0.85)],
        "diamond": [(0, 1.15), (0.9, 0), (0, -1.15), (-0.9, 0)],
    }
    return inside(x, y, [(a * r, b * r) for a, b in shapes[kind]])


def views():
    """For each part of the picture: its rows, and the metres (along the car, across it) there."""
    row, col = np.mgrid[0:SIZE, 0:SIZE].astype(np.float32)
    along = (col - MIDDLE) / SCALE
    return {
        "top": (slice(0, 425), along, (TOP - row) / SCALE),
        "left": (slice(425, 700), -along, 0.75 + (LEFT - row) / SCALE),
        "right": (slice(700, 970), along, 0.75 + (RIGHT - row) / SCALE),
        "ends": (slice(970, 1024), along, 0 * row),
    }


def seams(view, z, h):
    """The gaps between the panels, 7 mm wide."""
    if view == "top":
        a = np.abs(h)
        hood = line(z, a, [(2.02, 0.0), (2.02, 0.70), (0.80, 0.76), (0.80, 0.0)], 0.008)
        trunk = line(z, a, [(-1.72, 0.0), (-1.72, 0.66), (-2.20, 0.64)], 0.008)
        return np.maximum(hood, trunk)
    if view in ("left", "right"):
        door = line(z, h, [(0.62, 0.92), (0.66, 0.42), (-0.50, 0.40), (-0.62, 0.70), (-0.60, 0.92)], 0.008)
        flap = line(z, h, [(-1.72, 0.80), (-1.72, 0.90), (-1.88, 0.90), (-1.88, 0.80)], 0.007, True)
        sill = line(z, h, [(1.0, 0.40), (-0.92, 0.40)], 0.006)
        return np.maximum(np.maximum(door, flap), sill)
    return 0 * z


def livery(seat, seed=70):
    """Colour, and the surface: occlusion, roughness, metalness."""
    base, second, kind = SEATS[seat]
    rng = np.random.default_rng(seed + seat)
    color = np.zeros((SIZE, SIZE, 3), np.float32)
    surface = np.zeros((SIZE, SIZE, 3), np.float32)
    grime, speck = fbm(rng, SIZE, 5, 5, 6, 0.6), fbm(rng, SIZE, 90, 90, 3, 0.6)
    streak = fbm(rng, SIZE, 60, 6, 4, 0.6)
    scratch = smooth(0.735, 0.76, fbm(rng, SIZE, 9, 160, 3, 0.5))
    for name, (rows, z, h) in views().items():
        z, h = z[rows], h[rows]
        paint = np.broadcast_to(np.array(base, np.float32), (*z.shape, 3)).copy()
        two = np.zeros(z.shape, np.float32)
        if name == "top":
            a = np.abs(h)
            if seat == 0:    # two stripes from nose to tail
                two = smooth(0.074, 0.070, np.abs(a - 0.165)) * 1.0
            elif seat == 1:  # a white roof and a broad nose
                two = np.maximum(smooth(-0.02, 0.02, 0.35 - np.abs(z + 0.20) + 0.10) * smooth(0.75, 0.74, a),
                                 smooth(1.62, 1.63, z - a * 0.35))
            elif seat == 2:  # one wide black stripe
                two = np.maximum(smooth(0.345, 0.340, a), smooth(0.014, 0.010, np.abs(a - 0.39)))
            else:            # an arrow over hood and tail
                two = np.maximum(smooth(0.09, 0.085, np.abs(z - 1.75 + a * 0.9)), smooth(0.035, 0.030, np.abs(z - 1.48 + a * 0.9)))
                two = np.maximum(two, smooth(0.07, 0.065, np.abs(z + 1.75 + a * 0.5)))
            place = -0.28 if seat != 1 else -0.25
            spot = mark(kind, h * -1, z - place, 0.36)
            rim = mark(kind, h * -1, z - place, 0.43)
            disc = {0: (base, second), 1: (second, base), 2: (second, base), 3: (base, second)}[seat]
            paint = mix(paint, np.broadcast_to(np.array(second, np.float32), paint.shape), two)
            paint = mix(paint, np.broadcast_to(np.array(disc[0], np.float32), paint.shape), rim)
            paint = mix(paint, np.broadcast_to(np.array(disc[1], np.float32), paint.shape), spot)
        elif name in ("left", "right"):
            if seat == 0:
                two = smooth(0.028, 0.024, np.abs(h - 0.50))
            elif seat == 1:
                two = smooth(0.565, 0.56, h)
            elif seat == 2:
                two = smooth(0.030, 0.026, np.abs(h - 0.50 - 0.02 * z)) + smooth(0.010, 0.007, np.abs(h - 0.56 - 0.02 * z))
            else:
                two = smooth(0.05, 0.046, np.abs(h - 0.52 - 0.10 * np.clip(-z, 0, 9)))
            paint = mix(paint, np.broadcast_to(np.array(second, np.float32), paint.shape), np.clip(two, 0, 1))
            forward = z if name == "right" else -z
            sign = mark(kind, forward - (0.02 if name == "right" else -0.02), h - 0.665, 0.185)
            rim = mark(kind, forward - (0.02 if name == "right" else -0.02), h - 0.665, 0.215)
            paint = mix(paint, np.broadcast_to(np.array(base, np.float32), paint.shape), rim)
            paint = mix(paint, np.broadcast_to(np.array(second, np.float32), paint.shape), sign)
        g, s, st, sc = grime[rows], speck[rows], streak[rows], scratch[rows]
        # Salt and road dirt: from the sills up, behind the wheels, a film on top.
        if name in ("left", "right"):
            low = smooth(0.66, 0.28, h + (g - 0.5) * 0.55)
            behind = sum(np.exp(-((z - c) ** 2) * 9) * smooth(0.95, 0.35, h) for c in (0.85, -2.0))
            dirt = np.clip(low * 0.75 + behind * 0.6 * g * 1.6 + smooth(0.55, 0.8, st) * 0.12, 0, 0.9)
        else:
            dirt = np.clip(smooth(0.56, 0.76, g) * 0.20 + smooth(0.65, 0.85, s) * 0.05, 0, 0.5)
        dust = np.array((0.36, 0.28, 0.21), np.float32) * (0.75 + 0.5 * s)[..., None]
        paint = mix(paint, dust, dirt * (0.55 + 0.45 * s))
        primer = np.broadcast_to(np.array((0.42, 0.38, 0.35), np.float32), paint.shape)
        paint = mix(paint, primer, sc * 0.55 * smooth(0.45, 0.6, g))
        gap = seams(name, z, h)
        paint = mix(paint, paint * 0.12, gap)
        color[rows] = paint
        surface[rows, :, 0] = 1 - gap * 0.7
        surface[rows, :, 1] = np.clip(0.24 + 0.5 * dirt + 0.18 * sc + 0.10 * (g - 0.5) + gap * 0.3, 0.05, 1)
        surface[rows, :, 2] = np.clip(0.35 * (1 - dirt) * (1 - sc), 0, 1)
    return np.clip(color, 0, 1), surface


def relief():
    """Panel gaps for the normal map."""
    height = np.zeros((SIZE, SIZE), np.float32)
    for name, (rows, z, h) in views().items():
        height[rows] = -seams(name, z[rows], h[rows]) * 2.2
    return textures.normals(height, 0.7)


def srgb(linear):
    return np.where(linear < 0.0031308, linear * 12.92, 1.055 * np.maximum(linear, 1e-6) ** (1 / 2.4) - 0.055)


def main():
    for seat in range(len(SEATS)):
        color, surface = livery(seat)
        textures.save(f"livery_{seat + 1}_color", srgb(color), srgb=True, quality=200)
        if seat == 0:
            textures.save("livery_surface", surface, quality=150)
    textures.save("livery_normal", relief(), quality=230)


if __name__ == "__main__":
    main()
