"""The Boardwalk in plain shapes, exactly as the game collides with it.

    python3 tools/art/greybox.py media/live/bundle

For trying out driving and layout before there is any art. Two shades on every
floor, so that you can see how fast you go.
"""

import sys

import boardwalk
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


def car():
    """The Marlin's size (app/src/sim/cars.c)."""
    def ring(z, width, low, high):
        return [(-width, low, z), (width, low, z), (width, high, z), (-width, high, z)]

    body = hull([ring(2.35, 0.86, 0.36, 0.66), ring(1.9, 0.92, 0.30, 0.80), ring(0.8, 0.94, 0.30, 0.92),
                 ring(-1.7, 0.94, 0.30, 0.95), ring(-2.35, 0.86, 0.52, 0.90)], (0.75, 0.08, 0.05))
    glass = hull([[(-0.80, 0.90, 0.75), (0.80, 0.90, 0.75), (0.78, 0.93, 0.70), (-0.78, 0.93, 0.70)],
                  [(-0.82, 0.90, 0.0), (0.82, 0.90, 0.0), (0.64, 1.34, 0.0), (-0.64, 1.34, 0.0)],
                  [(-0.82, 0.90, -0.75), (0.82, 0.90, -0.75), (0.64, 1.32, -0.75), (-0.64, 1.32, -0.75)],
                  [(-0.80, 0.90, -1.5), (0.80, 0.90, -1.5), (0.78, 0.94, -1.45), (-0.78, 0.94, -1.45)]],
                 (0.05, 0.07, 0.10))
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


def build():
    scene = Scene("carcade")
    scene.sun(150, 28, (1.0, 0.82, 0.62), 5.0)
    scene.mesh("boardwalk", arena(boardwalk.build()))
    scene.mesh("sea", Mesh().add(box((900, 0.1, 900), (0.04, 0.16, 0.22)), (0, -8.2, 0)), roughness=0.25)
    scene.mesh("car_marlin", car(), roughness=0.35, template=True)
    scene.mesh("wheel_marlin", wheel(), roughness=0.6, template=True)
    scene.mesh("prop_crate", box((0.55, 0.55, 0.55), (0.78, 0.55, 0.28)), template=True)
    scene.mesh("prop_barrel", cylinder(0.38, 0.55, (0.15, 0.35, 0.65), 16), roughness=0.5, template=True)
    scene.mesh("prop_ball", ball(0.8, (0.95, 0.95, 0.92), (0.9, 0.2, 0.15)), roughness=0.4, template=True)
    scene.mesh("prop_bin", cylinder(0.3, 0.5, (0.2, 0.45, 0.25), 12), template=True)
    scene.camera((0, 6, -60), 0, -10)
    return scene


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    build().write(sys.argv[1])
