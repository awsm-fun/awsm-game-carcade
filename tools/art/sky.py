"""The sky over the Boardwalk, as light: an hour before sunset.

    blender -b --python-exit-code 1 --python tools/art/sky.py -- out.hdr

Only numpy is needed, and Blender brings it. The picture covers the whole sphere
(+Z in the middle, up on top) with real brightness, and tools/art/bake_sky.sh turns
it into what the renderer loads. SUN is also where the light in the scene comes from.
"""

import math
import sys

import numpy as np

SUN_YAW, SUN_UP = 38.0, 15.0  # degrees: over the sea, to the left of the pier's end
WIDTH = 4096


def direction(yaw, up):
    yaw, up = math.radians(yaw), math.radians(up)
    return np.array([math.sin(yaw) * math.cos(up), math.sin(up), math.cos(yaw) * math.cos(up)])


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    return a + (b - a) * t[..., None]


def noise(rng, size=256):
    """Smooth noise that repeats every `size`, as a function of a position."""
    grid = rng.random((size, size)).astype(np.float32)

    def at(x, y):
        xi, yi = np.floor(x), np.floor(y)
        fx, fy = x - xi, y - yi
        fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
        x0, y0 = xi.astype(np.int64) % size, yi.astype(np.int64) % size
        x1, y1 = (x0 + 1) % size, (y0 + 1) % size
        top = grid[y0, x0] * (1 - fx) + grid[y0, x1] * fx
        low = grid[y1, x0] * (1 - fx) + grid[y1, x1] * fx
        return top * (1 - fy) + low * fy

    return at


def fbm(at, x, y, octaves, gain=0.5):
    total, weight, amount = np.zeros_like(x), 0.0, 1.0
    for _ in range(octaves):
        total += at(x, y) * amount
        weight += amount
        x, y = x * 2.03 + 17.1, y * 2.01 + 9.7
        amount *= gain
    return total / weight


def paint(width=WIDTH):
    height = width // 2
    v, u = np.mgrid[0:height, 0:width].astype(np.float32)
    yaw = np.pi - (u + 0.5) / width * 2 * np.pi  # seen from inside: +X is on the left
    up = np.pi / 2 - (v + 0.5) / height * np.pi
    d = np.stack([np.sin(yaw) * np.cos(up), np.sin(up), np.cos(yaw) * np.cos(up)], -1).astype(np.float32)
    sun = direction(SUN_YAW, SUN_UP).astype(np.float32)
    near = np.clip(d @ sun, -1, 1)  # 1 towards the sun
    side = near * 0.5 + 0.5
    h = d[..., 1]

    # ── Clear air: deep above, warm along the horizon, pink away from the sun ──
    zenith = np.array([0.09, 0.22, 0.50], np.float32)
    middle = mix(np.array([0.36, 0.40, 0.62], np.float32), np.array([0.62, 0.55, 0.52], np.float32), side**2)
    horizon = mix(np.array([0.74, 0.46, 0.50], np.float32), np.array([1.75, 0.86, 0.34], np.float32), side**2.2)
    sky = mix(middle, np.broadcast_to(zenith, middle.shape), smooth(0.08, 0.75, h))
    sky = mix(horizon, sky, smooth(-0.02, 0.30, h) ** 0.75)
    glow = np.array([1.0, 0.55, 0.22], np.float32)
    sky += glow * (1.5 * np.exp((near - 1) * 22) + 0.45 * np.exp((near - 1) * 5))[..., None]

    # ── Clouds: a high thin sheet, and a few long banks that catch the light ──
    rng = np.random.default_rng(7)
    a, b = noise(rng), noise(rng)
    flat = 1.0 / np.maximum(h + 0.09, 0.05)
    x, z = d[..., 0] * flat, d[..., 2] * flat
    bend = fbm(b, x * 0.9, z * 0.9, 3) * 1.4
    veil = fbm(a, x * 0.55 + bend, z * 2.1 + bend, 7, 0.55)
    veil = smooth(0.52, 0.86, veil) * smooth(0.05, 0.28, h) * 0.55
    lit = mix(np.array([0.95, 0.62, 0.62], np.float32), np.array([2.6, 1.45, 0.72], np.float32), side**2)
    sky = mix(sky, lit, veil)

    bank = fbm(a, x * 0.42 + 31 + bend * 0.5, z * 0.80 + 5, 7, 0.52)
    thick = smooth(0.52, 0.72, bank) * smooth(0.015, 0.10, h) * (1 - smooth(0.42, 0.7, h))
    # The side towards the sun is bright: compare with the cloud a step that way.
    step = 0.22
    behind = fbm(a, (x + sun[0] * step) * 0.42 + 31 + bend * 0.5, (z + sun[2] * step) * 0.80 + 5, 7, 0.52)
    edge = np.clip((bank - behind) * 9 + 0.42, 0, 1)
    dark = mix(np.array([0.36, 0.30, 0.44], np.float32), np.array([0.70, 0.40, 0.36], np.float32), side**2)
    bright = mix(np.array([1.15, 0.74, 0.70], np.float32), np.array([3.6, 1.95, 0.92], np.float32), side**2.5)
    sky = mix(sky, mix(dark, bright, edge), thick * 0.92)

    # ── The sun itself, softened by the haze ──
    sky += np.array([46, 27, 12], np.float32) * smooth(math.cos(math.radians(2.1)), math.cos(math.radians(1.2)), near)[..., None]

    # ── Below: the sea, darker towards you, warm where it mirrors the glow ──
    sea = np.array([0.045, 0.115, 0.14], np.float32)
    shine = np.exp((near - 1) * 7)[..., None] * np.array([0.9, 0.5, 0.22], np.float32)
    far = mix(np.broadcast_to(sea, sky.shape), horizon * 0.42, 1 - smooth(0.0, 0.22, -h))
    return np.where((h < 0)[..., None], far + shine * 0.5, sky)


def write_hdr(path, picture):
    """Radiance RGBE, without its run lengths."""
    top = np.maximum(picture.max(-1), 1e-9)
    power = np.ceil(np.log2(top) + 1e-7)
    scale = 256.0 / 2.0**power
    data = np.empty((*top.shape, 4), np.uint8)
    data[..., :3] = np.clip(picture * scale[..., None], 0, 255)
    data[..., 3] = np.clip(power + 128, 0, 255)
    with open(path, "wb") as file:
        file.write(f"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y {top.shape[0]} +X {top.shape[1]}\n".encode())
        file.write(data.tobytes())


if __name__ == "__main__":
    out = sys.argv[sys.argv.index("--") + 1]
    write_hdr(out, paint())
