"""The sky over Gladeport, as light: the last of the sun, and a storm that is nearly here.

    blender -b --python-exit-code 1 --python tools/art/storm_sky.py -- out.hdr

Like sky.py, which says how it works. In the west there is still a clear strip, and the
sun in it. The rest is under the storm: a shelf of cloud, black and green in the east
where it rains, its folds lit from below.
"""

import pathlib
import sys

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).parent))

from sky import WIDTH, direction, fbm, mix, noise, smooth, write_hdr  # noqa: E402

SUN_YAW, SUN_UP = -72.0, 9.5  # degrees: down the runway in the west


def paint(width=WIDTH):
    rgb = lambda *c: np.array(c, np.float32)
    height = width // 2
    v, u = np.mgrid[0:height, 0:width].astype(np.float32)
    yaw = np.pi - (u + 0.5) / width * 2 * np.pi
    up = np.pi / 2 - (v + 0.5) / height * np.pi
    d = np.stack([np.sin(yaw) * np.cos(up), np.sin(up), np.cos(yaw) * np.cos(up)], -1).astype(np.float32)
    h = d[..., 1]
    sun = direction(SUN_YAW, SUN_UP).astype(np.float32)
    near = np.clip(d @ sun, -1, 1)
    angle = np.degrees(np.arccos(near))
    across = np.array([sun[0], 0, sun[2]], np.float32) / np.hypot(sun[0], sun[2])
    west = np.clip((d @ across) / np.maximum(np.sqrt(np.clip(1 - h * h, 0, 1)), 0.05) * 0.5 + 0.5, 0, 1)  # 1 below the sun, 0 opposite

    # ── The clear strip: gold at the horizon, a pale green above it ──
    low = mix(rgb(0.150, 0.190, 0.170), rgb(1.150, 0.370, 0.065), west**3)
    high = mix(rgb(0.120, 0.170, 0.160), rgb(0.520, 0.275, 0.100), west**2)
    sky = mix(low, high, smooth(0.0, 0.32, h))
    sky += rgb(1.00, 0.46, 0.13) * (0.75 * np.exp(-((angle / 13) ** 1.2)))[..., None]

    # ── The shelf of cloud. It ends in a ragged edge over the west ──
    rng = np.random.default_rng(61)
    a, b = noise(rng), noise(rng)
    flat = 1.0 / np.maximum(h + 0.12, 0.06)
    x, z = d[..., 0] * flat, d[..., 2] * flat
    bend = fbm(b, x * 0.7, z * 0.7, 4) * 1.6
    roll = fbm(a, x * 0.55 + bend, z * 0.95 + bend * 0.6, 7, 0.55)
    step = 0.20
    behind = fbm(a, (x + sun[0] * step) * 0.55 + bend, (z + sun[2] * step) * 0.95 + bend * 0.6, 7, 0.55)
    edge = 0.265 * west**1.6 + 0.085 * (roll - 0.5) - 0.02  # how high the strip reaches
    cover = smooth(edge - 0.03, edge + 0.07, h)
    # Dark and green in the east, slate overhead, and warm from below towards the sun.
    dark = mix(rgb(0.007, 0.020, 0.016), rgb(0.022, 0.026, 0.030), smooth(0.15, 0.95, west) * 0.6 + 0.4 * smooth(0.35, 0.95, h))
    pale = mix(rgb(0.042, 0.082, 0.062), rgb(0.150, 0.118, 0.100), west**1.4)
    folds = smooth(0.38, 0.70, roll)
    cloud = mix(dark, pale, folds)
    fire = np.clip((behind - roll) * 7 + 0.18, 0, 1) * np.exp(-np.clip(h - edge, 0, 1) * 5.5) * west**2.2
    cloud += rgb(2.60, 1.05, 0.34) * fire[..., None]
    sky = mix(sky, cloud, cover)

    # ── Rain under it, in grey curtains that lean ──
    lean = yaw * 9 + h * 5.0
    veils = fbm(a, lean, np.full_like(lean, 3.3), 4, 0.6)
    rain = smooth(0.40, 0.68, veils) * (1 - smooth(0.02, 0.34, h)) * smooth(0.62, 0.25, west)
    sky = mix(sky, np.broadcast_to(rgb(0.050, 0.078, 0.070), sky.shape), rain * 0.75)
    # A thin light under the storm, all along the horizon.
    sky += rgb(0.110, 0.150, 0.095) * (np.exp(-np.abs(h) * 16) * (0.35 + 0.65 * west) * (1 - 0.6 * rain))[..., None]

    # ── The sun, sharp in the clear strip ──
    sky += rgb(30, 15, 5.5) * smooth(2.0, 1.2, angle)[..., None]

    # ── Below: swamp, dark, with the strip in its water ──
    ground = mix(rgb(0.045, 0.055, 0.035), rgb(0.260, 0.165, 0.075), west**3)
    far = mix(ground, low * 0.45, 1 - smooth(0.0, 0.10, -h))
    return np.where((h < 0)[..., None], far, sky)


if __name__ == "__main__":
    write_hdr(sys.argv[sys.argv.index("--") + 1], paint())
