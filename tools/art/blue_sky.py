"""The sky over Neon Mile, as light: half an hour after sunset, and after the rain.

    blender -b --python-exit-code 1 --python tools/art/blue_sky.py -- out.hdr

Like sky.py, which says how it works. The last glow stands at the west end of the
strip, where the rails lead.
"""

import pathlib
import sys

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).parent))

from sky import WIDTH, fbm, mix, noise, smooth, write_hdr  # noqa: E402

GLOW_YAW = -90.0  # degrees: west


def paint(width=WIDTH):
    rgb = lambda *c: np.array(c, np.float32)
    height = width // 2
    v, u = np.mgrid[0:height, 0:width].astype(np.float32)
    yaw = np.pi - (u + 0.5) / width * 2 * np.pi
    up = np.pi / 2 - (v + 0.5) / height * np.pi
    d = np.stack([np.sin(yaw) * np.cos(up), np.sin(up), np.cos(yaw) * np.cos(up)], -1).astype(np.float32)
    h = d[..., 1]
    west = np.clip(-d[..., 0], -1, 1) * 0.5 + 0.5  # 1 towards the glow

    # ── Clear air: a band of ember, rose above it, then blue that deepens ──
    zenith = rgb(0.020, 0.050, 0.170)
    middle = mix(rgb(0.050, 0.095, 0.270), rgb(0.130, 0.120, 0.330), west**2)
    low = mix(rgb(0.085, 0.120, 0.290), rgb(0.620, 0.200, 0.330), west**2.5)
    ember = mix(rgb(0.120, 0.130, 0.270), rgb(1.900, 0.640, 0.230), west**4)
    sky = mix(middle, np.broadcast_to(zenith, middle.shape), smooth(0.25, 0.9, h))
    sky = mix(low, sky, smooth(0.06, 0.38, h))
    sky = mix(ember, sky, smooth(-0.01, 0.15, h) ** 0.8)

    # ── What is left of the rain: torn banks, dark above, lit from below in the west ──
    rng = np.random.default_rng(19)
    a, b = noise(rng), noise(rng)
    flat = 1.0 / np.maximum(h + 0.10, 0.06)
    x, z = d[..., 0] * flat, d[..., 2] * flat
    bend = fbm(b, x * 0.8, z * 0.8, 3) * 1.3
    bank = fbm(a, x * 0.75 + 13 + bend * 0.6, z * 0.42 + 3 + bend * 0.3, 7, 0.52)
    thick = smooth(0.50, 0.72, bank) * smooth(0.02, 0.12, h) * (1 - 0.55 * smooth(0.45, 0.9, h))
    step = 0.25
    behind = fbm(a, (x - step) * 0.75 + 13 + bend * 0.6, z * 0.42 + 3 + bend * 0.3, 7, 0.52)
    edge = np.clip((bank - behind) * 8 + 0.35, 0, 1)
    dark = mix(rgb(0.028, 0.042, 0.115), rgb(0.120, 0.075, 0.170), west**2)
    bright = mix(rgb(0.075, 0.095, 0.210), rgb(1.250, 0.330, 0.330), west**3)
    sky = mix(sky, mix(dark, bright, edge), thick * 0.90)

    # ── The town throws its light up into the haze ──
    sky += rgb(0.085, 0.030, 0.075) * (np.exp(-np.abs(h) * 9))[..., None]

    # ── Below: wet streets, dark, with some of the glow in them ──
    ground = mix(rgb(0.014, 0.018, 0.034), rgb(0.070, 0.034, 0.045), west**3)
    far = mix(ground, low * 0.35, 1 - smooth(0.0, 0.15, -h))
    return np.where((h < 0)[..., None], far, sky)


if __name__ == "__main__":
    write_hdr(sys.argv[sys.argv.index("--") + 1], paint())
