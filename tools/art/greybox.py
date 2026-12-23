"""The Boardwalk in plain shapes, exactly as the game collides with it.

    python3 tools/art/greybox.py media/live/bundle

For trying out driving and layout before there is any art. Two shades on every
floor, so that you can see how fast you go.
"""

import math
import sys

import boardwalk
import golden_hour
from bundle import Mesh, Scene, ball, box, cylinder, hull, wedge
from layout import BOX, CYLINDER, quat

SHADES = {
    "WOOD": ((0.50, 0.40, 0.30), (0.42, 0.33, 0.25)),
    "CONCRETE": ((0.52, 0.52, 0.50), (0.45, 0.45, 0.44)),
    "METAL": ((0.35, 0.42, 0.50), (0.30, 0.36, 0.44)),
    "SAND": ((0.75, 0.65, 0.45), (0.70, 0.60, 0.42)),
}
# What you jump off stands out.
RAMP = ((0.85, 0.42, 0.12), (0.80, 0.70, 0.55))


def arena(layout):
    mesh = Mesh()
    for piece in layout.pieces:
        one, two = RAMP if "ramp" in piece.tag or "kicker" in piece.tag else SHADES[piece.surface]
        if piece.shape == BOX:
            part = box(piece.half, one, 2.0, two)
        elif piece.shape == CYLINDER:
            part = cylinder(piece.half[0], piece.half[1], one, 24, two)
        else:
            part = wedge(piece.half, one, two)
        mesh.add(part, piece.position, piece.rotation)
    return mesh


# The four seats' paint, as in dom/game.css.
PAINT = ((0.80, 0.07, 0.06), (0.02, 0.45, 0.42), (0.90, 0.42, 0.02), (0.32, 0.12, 0.72))
CHAR = (0.035, 0.03, 0.03)


def car(paint, wreck=False):
    """The Marlin's size (app/src/sim/cars.c)."""
    def ring(z, width, low, high):
        return [(-width, low, z), (width, low, z), (width, high, z), (-width, high, z)]

    body = hull([ring(2.35, 0.86, 0.36, 0.66), ring(1.9, 0.92, 0.30, 0.80), ring(0.8, 0.94, 0.30, 0.92),
                 ring(-1.7, 0.94, 0.30, 0.95), ring(-2.35, 0.86, 0.52, 0.90)], paint)
    glass = hull([[(-0.80, 0.90, 0.75), (0.80, 0.90, 0.75), (0.78, 0.93, 0.70), (-0.78, 0.93, 0.70)],
                  [(-0.82, 0.90, 0.0), (0.82, 0.90, 0.0), (0.64, 1.34, 0.0), (-0.64, 1.34, 0.0)],
                  [(-0.82, 0.90, -0.75), (0.82, 0.90, -0.75), (0.64, 1.32, -0.75), (-0.64, 1.32, -0.75)],
                  [(-0.80, 0.90, -1.5), (0.80, 0.90, -1.5), (0.78, 0.94, -1.45), (-0.78, 0.94, -1.45)]],
                 (0.05, 0.07, 0.10))
    if wreck:
        return body.add(glass)
    lights = Mesh()
    for x in (-0.62, 0.62):
        lights.add(box((0.2, 0.07, 0.03), (1.0, 0.05, 0.02)), (x, 0.74, -2.34))
        lights.add(box((0.18, 0.06, 0.03), (1.0, 0.95, 0.8)), (x, 0.58, 2.30))
    return body.add(glass).add(lights)


def wheel():
    tyre = cylinder(0.38, 0.13, (0.05, 0.05, 0.05), 20)
    tyre.add(box((0.26, 0.01, 0.05), (0.7, 0.7, 0.72)), (0, 0.13, 0))
    tyre.add(box((0.05, 0.01, 0.26), (0.7, 0.7, 0.72)), (0, 0.13, 0))
    # Lying down, its cap towards +X.
    return Mesh().add(tyre, (0, 0, 0), quat(0, 0, -90))


def pickup(color, *parts):
    """A coin of light with what it is on top."""
    mesh = Mesh().add(cylinder(0.75, 0.06, color, 20), (0, -0.7, 0))
    for part, position, turn in parts:
        mesh.add(part, position, turn)
    return mesh


def rocket(color, size=1.0):
    mesh = Mesh().add(box((0.11 * size, 0.11 * size, 0.42 * size), color))
    return mesh.add(box((0.3 * size, 0.03, 0.1 * size), (0.9, 0.9, 0.85)), (0, 0, -0.34 * size))


def crown():
    gold = (1.0, 0.72, 0.1)
    mesh = Mesh().add(cylinder(0.42, 0.08, gold, 16))
    for i in range(5):
        a = i * 2 * math.pi / 5
        mesh.add(box((0.07, 0.17, 0.07), gold), (0.36 * math.sin(a), 0.2, 0.36 * math.cos(a)))
    return mesh


def shield():
    """Two rings around the car: see-through materials come with the real one."""
    mesh = Mesh()
    for i in range(20):
        a = i * 2 * math.pi / 20
        mesh.add(box((0.32, 0.03, 0.04), (0.3, 0.9, 1.0)), (2.7 * math.sin(a), 0, 2.7 * math.cos(a)),
                 quat(math.degrees(a)))
    return mesh


def fight(scene):
    red, green, steel = (1.0, 0.2, 0.1), (0.3, 1.0, 0.35), (0.8, 0.85, 0.9)
    flat, up = quat(), quat(0, -90)
    glow = {"template": True, "roughness": 0.5}
    scene.mesh("shot_rocket", rocket(red, 1.5), emissive=(2.5, 0.5, 0.2), **glow)
    scene.mesh("shot_seeker", rocket(green, 1.3), emissive=(0.3, 2.2, 0.5), **glow)
    scene.mesh("shot_pinball", ball(0.42, steel, steel), metallic=1.0, roughness=0.15, template=True)
    scene.mesh("pickup_rocket", pickup(red, (rocket(red), (0, 0, 0), up)), emissive=(0.9, 0.2, 0.1), **glow)
    scene.mesh("pickup_seeker", pickup(green, (rocket(green), (0, 0, 0), up)), emissive=(0.1, 0.8, 0.2), **glow)
    scene.mesh("pickup_pinball", pickup(steel, (ball(0.4, steel, steel), (0, 0, 0), flat)), emissive=(0.4, 0.45, 0.5), **glow)
    white, blue, orange = (1.0, 1.0, 1.0), (0.2, 0.7, 1.0), (1.0, 0.5, 0.05)
    scene.mesh("pickup_repair", pickup(white, (box((0.42, 0.14, 0.14), red), (0, 0, 0), flat),
                                       (box((0.14, 0.42, 0.14), red), (0, 0, 0), flat)), emissive=(0.6, 0.45, 0.45), **glow)
    scene.mesh("pickup_turbo", pickup(orange, (box((0.12, 0.3, 0.1), orange), (0.1, 0.2, 0), quat(0, 0, -25)),
                                      (box((0.12, 0.3, 0.1), orange), (-0.1, -0.2, 0), quat(0, 0, -25))), emissive=(0.9, 0.4, 0.05), **glow)
    scene.mesh("pickup_shield", pickup(blue, (cylinder(0.4, 0.08, blue, 6), (0, 0, 0), up)), emissive=(0.1, 0.5, 0.9), **glow)
    scene.mesh("fx_flash", ball(1.0, (1.0, 0.8, 0.4), (1.0, 0.55, 0.15)), emissive=(5.0, 2.2, 0.6), template=True)
    scene.mesh("fx_tracer", box((0.035, 0.035, 1.6), (1.0, 0.9, 0.5)), emissive=(5.0, 3.6, 1.2), template=True)
    scene.mesh("fx_shield", shield(), emissive=(0.4, 1.8, 2.2), template=True)
    scene.mesh("crown", crown(), metallic=0.6, roughness=0.3, emissive=(0.5, 0.3, 0.02), template=True)


def things(scene):
    """All that moves."""
    for i, paint in enumerate(PAINT):
        scene.mesh(f"car_marlin_{i + 1}", car(paint), roughness=0.35, template=True)
    scene.mesh("wreck_marlin", car(CHAR, wreck=True), roughness=0.95, template=True)
    scene.mesh("wheel_marlin", wheel(), roughness=0.6, template=True)
    scene.mesh("prop_crate", box((0.55, 0.55, 0.55), (0.78, 0.55, 0.28)), template=True)
    scene.mesh("prop_barrel", cylinder(0.38, 0.55, (0.15, 0.35, 0.65), 16), roughness=0.5, template=True)
    scene.mesh("prop_ball", ball(0.8, (0.95, 0.95, 0.92), (0.9, 0.2, 0.15)), roughness=0.4, template=True)
    scene.mesh("prop_bin", cylinder(0.3, 0.5, (0.2, 0.45, 0.25), 12), template=True)
    fight(scene)


def build():
    scene = Scene("carcade", golden_hour.settings())
    golden_hour.light(scene)
    scene.mesh("boardwalk", arena(boardwalk.build()))
    scene.mesh("sea", Mesh().add(box((900, 0.1, 900), (0.04, 0.16, 0.22)), (0, -8.2, 0)), roughness=0.25)
    things(scene)
    scene.camera((0, 6, -60), 0, -10)
    return scene


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    build().write(sys.argv[1])
