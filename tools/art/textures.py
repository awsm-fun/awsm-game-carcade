"""The arenas' surfaces, worked out instead of photographed.

    blender -b --python-exit-code 1 --python tools/art/textures.py [-- asphalt ...]

Writes media/original/textures/*.ktx2 (needs numpy, which Blender brings, and the
`ktx` tool). Every picture repeats without a seam. The mesh builders lay them out in
metres, and vertex colours tint them.

  planks    a deck of old boards      4 m across
  concrete  slabs with cracks         5 m
  paint     painted steel, chipped    3 m
  asphalt   a road after rain         6 m
  weather   stains and puddles       36 m, laid over the others so that nothing repeats
"""

import pathlib
import struct
import subprocess
import sys
import tempfile
import zlib

import numpy as np

OUT = pathlib.Path(__file__).parent / "../../media/original/textures"


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    return a + (b - a) * (t if np.ndim(a) < 3 and np.ndim(b) < 3 and np.ndim(t) == 2 and np.ndim(a) != 1 else t[..., None])


def noise(rng, size, cells_x, cells_y):
    """Smooth noise with this many cells across the picture; it wraps around."""
    grid = rng.random((cells_y, cells_x)).astype(np.float32)
    x = np.arange(size) / size * cells_x
    y = np.arange(size) / size * cells_y
    x0, y0 = x.astype(int), y.astype(int)
    fx, fy = x - x0, y - y0
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    x1, y1 = (x0 + 1) % cells_x, (y0 + 1) % cells_y
    top = grid[y0][:, x0] * (1 - fx) + grid[y0][:, x1] * fx
    low = grid[y1][:, x0] * (1 - fx) + grid[y1][:, x1] * fx
    return top * (1 - fy[:, None]) + low * fy[:, None]


def fbm(rng, size, cells_x, cells_y, octaves=5, gain=0.5):
    total, amount, weight = 0, 1.0, 0.0
    for _ in range(octaves):
        if max(cells_x, cells_y) > size // 2:
            break
        total = total + noise(rng, size, cells_x, cells_y) * amount
        weight += amount
        cells_x, cells_y, amount = cells_x * 2, cells_y * 2, amount * gain
    return total / weight


def normals(height, strength):
    """From a height map, in the glTF way: +X right, +Y up the picture."""
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * strength
    dy = (np.roll(height, 1, 0) - np.roll(height, -1, 0)) * strength
    n = np.stack([-dx, -dy, np.ones_like(dx)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n * 0.5 + 0.5


def color(*rgb):
    return np.array(rgb, np.float32)


# ── Surfaces: color (sRGB), height, occlusion, roughness, metalness ────────


def planks(size=1024, boards=16):
    rng = np.random.default_rng(3)
    v, u = np.mgrid[0:size, 0:size].astype(np.float32) / size
    at = u * boards
    board = at.astype(int) % boards
    across = at - np.floor(at)  # 0 .. 1 over a board
    r = rng.random((boards, 6)).astype(np.float32)
    # Two boards end to end in every row, staggered.
    along = (v + r[board, 0]) % 1.0
    half = (along * 2).astype(int)
    r2 = rng.random((boards, 2, 4)).astype(np.float32)
    own = r2[board, half]

    grain = fbm(rng, size, 128, 4, 4, 0.6)
    fine = fbm(rng, size, 256, 16, 2, 0.6)
    wave = fbm(rng, size, 6, 3, 3)
    rings = 0.5 + 0.5 * np.sin((across * 5 + wave * 9 + own[..., 0] * 20) * 2 * np.pi * (0.7 + own[..., 1]))
    figure = grain * 0.55 + fine * 0.25 + rings * 0.20

    gap = smooth(0.0, 0.035, across) * smooth(1.0, 0.965, across)
    end = along * 2 - half
    joint = smooth(0.0, 0.004, end) * smooth(1.0, 0.996, end)
    seam = gap * joint
    crack = smooth(0.80, 0.86, fbm(rng, size, 96, 3, 3, 0.55))
    # Two nails at each end of a board.
    nail = np.zeros_like(u)
    for side in (0.25, 0.75):
        for place in (0.018, 0.982):
            d = np.hypot((across - side) / boards, (end - place) / 2)
            nail = np.maximum(nail, smooth(0.0045, 0.0032, d))

    old, fresh = color(0.47, 0.42, 0.37), color(0.60, 0.44, 0.30)
    base = mix(np.broadcast_to(old, (size, size, 3)), np.broadcast_to(fresh, (size, size, 3)), np.clip(own[..., 2] * 0.9, 0, 1))
    base = base * (0.72 + 0.40 * own[..., 3])[..., None] * (0.62 + 0.62 * figure)[..., None]
    base = mix(base, np.broadcast_to(color(0.10, 0.075, 0.06), base.shape), np.clip((1 - seam) + crack * 0.6, 0, 1))
    base = mix(base, np.broadcast_to(color(0.22, 0.15, 0.11), base.shape), nail)

    cup = 1 - (across * 2 - 1) ** 2  # boards are a little higher in the middle
    height = figure * 0.35 + cup * 0.5 + own[..., 3] * 0.2
    # Rounded edges: under a low sun, steep ones turn black for less than a
    # pixel, and flicker as one drives over them.
    edge = smooth(-0.03, 0.10, across) * smooth(1.03, 0.90, across)
    height = height * edge - (1 - edge) * 0.55 - (1 - joint) * 0.25 - crack * 0.3 - nail * 0.2
    occlusion = 1 - (1 - seam) * 0.85 - crack * 0.25
    rough = 0.70 + 0.16 * (1 - figure) + (1 - seam) * 0.2 - nail * 0.25
    return base, height * 2.2, occlusion, rough, nail * 0.6


def concrete(size=1024):
    rng = np.random.default_rng(11)
    v, u = np.mgrid[0:size, 0:size].astype(np.float32) / size
    big, mid = fbm(rng, size, 3, 3, 5), fbm(rng, size, 16, 16, 5, 0.6)
    grit = rng.random((size, size)).astype(np.float32)
    cells = 2
    line = np.minimum(np.abs(u * cells - np.round(u * cells)), np.abs(v * cells - np.round(v * cells))) / cells
    joint = smooth(0.0032, 0.0014, line)
    ridge = np.abs(fbm(rng, size, 2, 2, 5, 0.38) - 0.5)
    crack = smooth(0.0032, 0.001, ridge) * smooth(0.48, 0.62, fbm(rng, size, 3, 3, 2))
    tone = 0.50 + 0.22 * (big - 0.5) + 0.20 * (mid - 0.5) + 0.07 * (grit - 0.5)
    base = tone[..., None] * color(1.03, 0.98, 0.91)
    base = mix(base, base * 0.52, np.clip(joint + crack * 0.8, 0, 1))
    stone = smooth(0.80, 0.9, fbm(rng, size, 64, 64, 2))
    base = mix(base, base * color(1.22, 1.16, 1.08), stone)
    height = mid * 1.3 + grit * 0.35 + stone * 0.25 - joint * 1.6 - crack * 1.6
    return base, height * 1.6, 1 - joint * 0.45 - crack * 0.5, 0.78 + 0.2 * (mid - 0.5) + 0.05 * grit, np.zeros_like(u)


def paint(size=1024):
    rng = np.random.default_rng(23)
    v, u = np.mgrid[0:size, 0:size].astype(np.float32) / size
    big, mid = fbm(rng, size, 4, 4, 5), fbm(rng, size, 20, 20, 5, 0.6)
    chip = smooth(0.755, 0.770, mid * 0.75 + fbm(rng, size, 5, 5, 3) * 0.35)
    # Rust comes in patches, and leaves most of a wall alone.
    chip = chip * smooth(0.50, 0.62, fbm(np.random.default_rng(24), size, 3, 3, 3))
    rim = smooth(0.715, 0.755, mid * 0.75 + fbm(np.random.default_rng(23), size, 5, 5, 1) * 0.35) * (1 - chip)
    streak = smooth(0.55, 0.85, fbm(rng, size, 90, 3, 3, 0.6)) * smooth(0.40, 0.7, big)
    tone = 0.86 + 0.10 * (big - 0.5) + 0.05 * (mid - 0.5)
    base = tone[..., None] * color(1.0, 0.99, 0.97)
    base = mix(base, base * color(0.74, 0.60, 0.48), np.clip(streak * 0.75 + rim * 0.4, 0, 1))
    rust = (0.55 + 0.7 * (fbm(rng, size, 60, 60, 3) - 0.3))[..., None] * color(0.62, 0.37, 0.24)
    base = mix(base, rust, chip)
    height = (1 - chip) * 0.9 + mid * 0.25
    rough = 0.36 + 0.18 * (mid - 0.5) + streak * 0.2 + chip * 0.45
    return base, height * 2.0, 1 - chip * 0.1, rough, np.zeros_like(u)


def asphalt(size=1024):
    """Stones in tar, still wet: smooth where the tar lies, rougher on the stones."""
    rng = np.random.default_rng(57)
    big, mid = fbm(rng, size, 3, 3, 5), fbm(rng, size, 24, 24, 4, 0.6)
    stones, fine = noise(rng, size, 200, 200), noise(rng, size, 420, 420)
    stone = smooth(0.52, 0.80, stones * 0.65 + fine * 0.35)
    pale = smooth(0.80, 0.92, noise(rng, size, 260, 260))
    # Cracks that were filled with tar, and lie there like black ribbons.
    ridge = np.abs(fbm(rng, size, 2, 2, 5, 0.42) - 0.5)
    where = smooth(0.47, 0.56, fbm(rng, size, 3, 3, 2))
    tar = smooth(0.0085, 0.0060, ridge) * where
    crack = smooth(0.0030, 0.0010, np.abs(fbm(rng, size, 5, 5, 4, 0.45) - 0.5)) * (1 - where)
    tone = 0.225 + 0.07 * (big - 0.5) + 0.07 * (mid - 0.5) + 0.055 * stone + 0.10 * pale
    base = tone[..., None] * color(0.98, 1.0, 1.05)
    base = mix(base, np.broadcast_to(color(0.085, 0.085, 0.095), base.shape), np.clip(tar + crack * 0.8, 0, 1))
    height = (stone * 0.30 + pale * 0.10 + mid * 0.25) * (1 - tar) + tar * 0.45 - crack * 0.8
    rough = 0.40 + 0.20 * stone + 0.14 * (mid - 0.5) - tar * 0.16
    return base, height, 1 - crack * 0.4, rough, np.zeros_like(tone)


def ribbed(size=512):
    """Corrugated steel, as wide and as high as a container: ten ribs, dents, and rust that
    runs down and gathers at the bottom."""
    rng = np.random.default_rng(83)
    v, u = np.mgrid[0:size, 0:size].astype(np.float32) / size
    big, mid, fine = fbm(rng, size, 3, 3, 4), fbm(rng, size, 14, 14, 4, 0.6), fbm(rng, size, 60, 60, 3)
    wave = np.abs((u * 10) % 1 * 2 - 1)
    rib = smooth(0.28, 0.62, wave)
    runs = smooth(0.52, 0.80, fbm(rng, size, 70, 2, 3, 0.6))
    low = smooth(0.72, 1.0, v + 0.25 * (mid - 0.5)) + 0.6 * smooth(0.06, 0.0, v)
    chip = smooth(0.66, 0.70, mid * 0.6 + big * 0.35 + 0.16 * low)
    tone = 0.84 + 0.16 * (big - 0.5) + 0.08 * (mid - 0.5) + 0.05 * (rib - 0.5)
    base = tone[..., None] * color(1.0, 0.99, 0.97)
    base = mix(base, base * color(0.66, 0.52, 0.42), np.clip(runs * (0.25 + 0.5 * low) + 0.35 * low, 0, 0.8))
    rust = (0.45 + 0.6 * (fine - 0.3))[..., None] * color(0.62, 0.36, 0.22)
    base = mix(base, rust, chip)
    dents = fbm(rng, size, 4, 4, 2)
    height = rib * 5.0 + dents * 3.0 + (1 - chip) * 0.3
    rough = 0.46 + 0.16 * (mid - 0.5) + 0.22 * runs * low + 0.36 * chip
    return base, height, 0.86 + 0.14 * rib - 0.1 * chip, rough, np.zeros_like(u)


def weather(size=512):
    """Neutral is mid-grey. Green is roughness: dark spots are wet."""
    rng = np.random.default_rng(41)
    big, mid = fbm(rng, size, 5, 5, 6, 0.55), fbm(rng, size, 14, 14, 5, 0.55)
    wet = smooth(0.560, 0.600, big * 0.75 + mid * 0.25)
    damp = smooth(0.520, 0.590, big * 0.75 + mid * 0.25)
    tone = 0.5 + 0.20 * (mid - 0.5) + 0.12 * (fbm(rng, size, 3, 3, 3) - 0.5)
    tint = tone[..., None] * color(1.0, 0.985, 0.96)
    tint = mix(tint, tint * color(0.62, 0.61, 0.62), damp)
    rough = 0.5 + 0.25 * (mid - 0.5) - damp * 0.16 - wet * 0.27
    return tint, np.clip(rough, 0.03, 1), np.ones_like(rough)


# ── Files ──────────────────────────────────────────────────────────────────


def write_png(path, picture):
    data = (np.clip(picture, 0, 1) * 255 + 0.5).astype(np.uint8)
    height, width = data.shape[:2]
    rows = b"".join(b"\0" + data[y].tobytes() for y in range(height))
    chunk = lambda kind, body: struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(rows, 6)) + chunk(b"IEND", b""))


def save(name, picture, srgb=False, quality=180):
    OUT.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as work:
        png, out = pathlib.Path(work) / "in.png", OUT / f"{name}.ktx2"
        write_png(png, picture)
        space = "srgb" if srgb else "linear"
        subprocess.run(
            ["ktx", "create", "--format", "R8G8B8_SRGB" if srgb else "R8G8B8_UNORM", "--assign-tf", space,
             "--generate-mipmap", "--encode", "basis-lz", "--clevel", "3", "--qlevel", str(quality), png, out], check=True)
        print(f"{out.name}: {out.stat().st_size / 1e3:.0f} KB")


def main(only):
    for name, make in (("planks", planks), ("concrete", concrete), ("paint", paint), ("asphalt", asphalt),
                       ("ribbed", ribbed)):
        if only and name not in only:
            continue
        base, height, occlusion, rough, metal = make()
        save(f"{name}_color", base, srgb=True)
        save(f"{name}_normal", normals(height, 1.0), quality=230)
        save(f"{name}_surface", np.stack([occlusion, rough, metal], -1))
    if only and "weather" not in only:
        return
    tint, rough, metal = weather()
    save("weather_color", tint)
    save("weather_surface", np.stack([np.ones_like(rough), rough, metal], -1))


if __name__ == "__main__":
    main(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])
