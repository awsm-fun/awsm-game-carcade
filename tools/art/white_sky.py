"""The sky over the Drydock, as light: early morning, and the haze hasn't lifted.

    blender -b --python-exit-code 1 --python tools/art/white_sky.py -- out.hdr

Like sky.py, which says how it works. The sun stands low behind the haze: a pale
disc one can look at, and a wide glow around it.
"""

import pathlib
import sys

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).parent))

from sky import WIDTH, fbm, mix, noise, smooth, write_hdr  # noqa: E402

SUN_YAW, SUN_UP = 62.0, 17.0  # degrees


def paint(width=WIDTH):
    rgb = lambda *c: np.array(c, np.float32)
    height = width // 2
    v, u = np.mgrid[0:height, 0:width].astype(np.float32)
    yaw = np.pi - (u + 0.5) / width * 2 * np.pi
    up = np.pi / 2 - (v + 0.5) / height * np.pi
    d = np.stack([np.sin(yaw) * np.cos(up), np.sin(up), np.cos(yaw) * np.cos(up)], -1).astype(np.float32)
    h = d[..., 1]
    a, b = np.radians(SUN_YAW), np.radians(SUN_UP)
    sun = np.array([np.sin(a) * np.cos(b), np.sin(b), np.cos(a) * np.cos(b)], np.float32)
    near = np.clip(d @ sun, -1, 1)
    angle = np.degrees(np.arccos(near))

    # ── Haze: milk at the horizon, a first cold blue where it thins out above ──
    toward = near * 0.5 + 0.5  # 1 at the sun
    low = mix(rgb(0.740, 0.790, 0.840), rgb(1.250, 1.080, 0.880), toward**4)
    high = mix(rgb(0.240, 0.390, 0.580), rgb(0.420, 0.520, 0.600), toward**2)
    sky = mix(low, high, smooth(0.10, 0.95, h) ** 0.8)

    # ── It isn't quite even: banks that drift, clearer where the sun doesn't blind ──
    rng = np.random.default_rng(31)
    n = noise(rng)
    flat = 1.0 / np.maximum(h + 0.22, 0.12)
    bank = fbm(n, d[..., 0] * flat * 0.9 + 7, d[..., 2] * flat * 0.5 + 2, 6, 0.5)
    sky *= (1 + (0.70 - 0.36 * toward**2) * (smooth(0.35, 0.70, bank) - 0.5) * smooth(0.03, 0.25, h))[..., None]

    # ── The sun behind it ──
    sky += rgb(1.00, 0.76, 0.48) * (1.10 * np.exp(-((angle / 24) ** 1.3)))[..., None]
    sky += rgb(1.00, 0.80, 0.52) * (2.60 * np.exp(-((angle / 7) ** 1.4)))[..., None]
    sky += rgb(1.00, 0.92, 0.78) * (9.0 * (1 - smooth(1.5, 2.3, angle)))[..., None]

    # ── Below: concrete and still water, pale as well ──
    ground = mix(rgb(0.240, 0.265, 0.285), rgb(0.400, 0.370, 0.330), toward**3)
    far = mix(ground, low * 0.9, 1 - smooth(0.0, 0.12, -h))
    return np.where((h < 0)[..., None], far, sky)


if __name__ == "__main__":
    write_hdr(sys.argv[sys.argv.index("--") + 1], paint())
