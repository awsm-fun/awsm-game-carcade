"""Gladeport: an abandoned airfield in the swamp, with a storm coming in.

An airliner lies across the middle, on its belly and tilted. One drives through it, or up
the wing that touches the ground, over its back and off the tip of the other one: over the
bog, on to the hangar in the north. The runway in the south is long and straight, and an
arm of the bog cuts it in two. West is the terminal, with a road over its roof, east are
hills of earth.
"""

import math

from layout import CONCRETE, METAL, SAND, Layout

WEST, EAST, SOUTH, NORTH = -78, 72, -58, 58  # the walls around it all
DEEP = -12
SKY = 350  # nobody gets out over the walls
BOG = (-53, 50, 20, 38)
ARM = (-6, 6, -22)  # west, east and north end of what cuts the runway
RUNWAY = (-54, -34)
CAUSEWAYS = ((-36, -24), (21, 33))
PLANE, HEADING = (10, -1), 70  # where the airliner lies, and where its nose points
BODY, WIDE = 4.2, 8.2  # as high as its back, and how wide
WING, CHORD = 4, 9  # where along it the wings are, and how wide
FOOT, TIP, HIGH = -21, 23, 8.0  # how far out the wings reach, and how high the upper one
FRONT, BACK = (-8, 16), (-36, -16)  # the two parts it broke into
HANGAR = (-26, 12, 43, 5.0)
TERMINAL = (-72, -56, -16, 14, 4.5)
TOWER = (-68.5, 9, 2.4, 21)
PAD = (57, 72, 44, 58, 3.0)


def on_plane(along, out, y=None):
    """A place on the airliner: metres towards its nose, and towards the upper wing's tip.
    (x, z), or with a height (x, y, z)."""
    s, c = math.sin(math.radians(HEADING)), math.cos(math.radians(HEADING))
    x, z = PLANE[0] + along * s - out * c, PLANE[1] + along * c + out * s
    return (x, z) if y is None else (x, y, z)


def hill(a, x, z, yaw, width, slope, high, top=3.0):
    """Of earth, to drive over: up, a few metres flat, and down."""
    s, c = math.sin(math.radians(yaw)), math.cos(math.radians(yaw))
    far = (slope + top) / 2
    a.ramp(x - far * s, 0, z - far * c, yaw, width, slope, high, SAND, "hill")
    a.ramp(x + far * s, 0, z + far * c, yaw + 180, width, slope, high, SAND, "hill")
    ends = [(x + e * top / 2 * s, high, z + e * top / 2 * c) for e in (-1, 1)]
    a.slab(*ends, width, high, SAND, "hill")


def build():
    a = Layout("gladeport")
    bx0, bx1, bz0, bz1 = BOG

    # ── The ground, with the bog in it ──
    a.box(WEST, ARM[0], DEEP, 0, SOUTH, ARM[2], CONCRETE, "ground")
    a.box(ARM[1], EAST, DEEP, 0, SOUTH, ARM[2], CONCRETE, "ground")
    a.box(WEST, EAST, DEEP, 0, ARM[2], bz0, CONCRETE, "ground")
    a.box(WEST, bx0, DEEP, 0, bz0, bz1, CONCRETE, "ground")
    a.box(bx1, EAST, DEEP, 0, bz0, bz1, CONCRETE, "ground")
    a.box(WEST, EAST, DEEP, 0, bz1, NORTH, CONCRETE, "ground")
    for x in CAUSEWAYS:
        a.box(*x, DEEP, 0, bz0, bz1, CONCRETE, "causeway")
    for z in (SOUTH - 2, NORTH):
        a.box(WEST - 2, EAST + 2, DEEP, 9, z, z + 2, CONCRETE, "edge")
        a.box(WEST - 2, EAST + 2, 9, SKY, z, z + 2, CONCRETE, "sky")
    for x in (WEST - 2, EAST):
        a.box(x, x + 2, DEEP, 9, SOUTH, NORTH, CONCRETE, "edge")
        a.box(x, x + 2, 9, SKY, SOUTH, NORTH, CONCRETE, "sky")
    for x in ((bx0, CAUSEWAYS[0][0]), (CAUSEWAYS[0][1], CAUSEWAYS[1][0]), (CAUSEWAYS[1][1], bx1)):
        a.wall((x[0], bz1 + 0.3), (x[1], bz1 + 0.3), 0, 0.9, 0.5, CONCRETE, "kerb")
    for x in ((bx0, CAUSEWAYS[0][0]), (CAUSEWAYS[0][1], -8), (CAUSEWAYS[1][1], bx1)):
        a.wall((x[0], bz0 - 0.3), (x[1], bz0 - 0.3), 0, 0.9, 0.5, CONCRETE, "kerb")

    for x in (bx0, bx1):
        a.wall((x, bz0), (x, bz1), 0, 0.9, 0.5, CONCRETE, "kerb")
    for x in sum(CAUSEWAYS, ()):  # open in the middle, to push someone off
        for z in ((bz0, bz0 + 5.5), (bz1 - 5.5, bz1)):
            a.wall((x, z[0]), (x, z[1]), 0, 0.9, 0.5, CONCRETE, "kerb")
    a.wall((ARM[0], ARM[2]), (ARM[1], ARM[2]), 0, 0.9, 0.5, CONCRETE, "kerb")

    # ── The runway: where it is broken, its ends stick up ──
    middle = sum(RUNWAY) / 2
    for x, yaw in ((ARM[0] - 4.5, 90), (ARM[1] + 4.5, -90)):
        a.ramp(x, 0, (SOUTH + RUNWAY[1]) / 2, yaw, RUNWAY[1] - SOUTH, 9, 1.9, CONCRETE, "lip")
    for x in ARM[:2]:  # beside the runway nobody is fast enough
        a.wall((x, RUNWAY[1]), (x, ARM[2]), 0, 0.9, 0.5, CONCRETE, "kerb")
    for x, yaw in ((EAST - 4, 90), (WEST + 4, -90)):  # to swing around at its ends
        a.ramp(x, 0, middle, yaw, 20, 8, 3.2, SAND, "bank")
    for x, side in ((WEST, 1), (EAST, -1)):  # nobody gets stuck in a corner
        a.wall((x, SOUTH + 11), (x + side * 11, SOUTH), -1, 5, 2.0, SAND, "mound")

    # ── The airliner ──
    for u0, u1 in (FRONT, BACK):
        a.slab(on_plane(u0, 0, BODY), on_plane(u1, 0, BODY), WIDE, 0.5, METAL, "body_roof")
        for v in (0.2 - WIDE / 2, WIDE / 2 - 0.2):
            a.wall(on_plane(u0, v), on_plane(u1, v), 0, BODY - 0.5, 0.4, METAL, "body_wall")
    a.wall(on_plane(BACK[0], 0), on_plane(BACK[0] + 6, 0), BODY, 10, 0.5, METAL, "fin")
    for side in (-1, 1):
        ends = [on_plane(BACK[0] + 2.5, side * out, BODY - 0.1) for out in (WIDE / 2 - 0.1, WIDE / 2 + 5)]
        a.slab(*ends, 5, 0.3, METAL, "tailplane")
    a.slab(on_plane(FRONT[1] + 0.1, 0, 8.0), on_plane(FRONT[1] + 4.2, 0, 7.0), 6.6, 3.7, METAL, "nose")  # swung up, to load it

    root = WIDE / 2
    a.slab(on_plane(WING, FOOT, 0), on_plane(WING, 0.1 - root, BODY), CHORD, 0.45, METAL, "wing")
    x, z = on_plane(WING, FOOT + 5)
    a.ramp(x, 0, z, HEADING - 90, CHORD - 0.2, 10, 10 * BODY / (0.1 - root - FOOT) - 0.03, METAL, "wing_foot")
    a.slab(on_plane(WING, root - 0.1, BODY), on_plane(WING, TIP, HIGH), CHORD, 0.45, METAL, "wing")
    x, z = on_plane(WING, 12)
    a.column(x, 0, z, 1.1, 5.0, METAL, "engine")

    # ── The hangar, with a road through it and one down from its roof ──
    hx0, hx1, hz, top = HANGAR
    a.box(hx0, hx1, top - 0.5, top, hz, NORTH, METAL, "hangar_roof")
    for x in ((hx0, -12), (-3, hx1)):
        a.box(*x, 0, top - 0.5, hz, hz + 0.5, METAL, "hangar_wall")
    a.wall((hx0, hz + 0.2), (hx1, hz + 0.2), top, 0.7, 0.4, METAL, "parapet")  # or they drive into the bog
    a.ramp((hx0 + hx1) / 2, top, NORTH - 2.5, 0, hx1 - hx0, 5, 2.6, METAL, "hangar_bank")  # catches who jumps too far
    a.slab((hx0 + 0.1, top, 51), (hx0 - 20, 0, 51), 9, 0.5, METAL, "gangway")
    a.ramp(hx0 - 15, 0, 51, 90, 8.8, 10, 2.45, METAL, "gangway_foot")

    # ── The terminal: up in the south, down in the north, and a bridge for passengers ──
    tx0, tx1, tz0, tz1, top = TERMINAL
    for z in ((tz0, -4.5), (4.5, tz1)):
        a.box(tx0, tx1, 0, top - 0.5, *z, CONCRETE, "terminal")
    a.box(tx0, tx1, top - 0.5, top, tz0, tz1, CONCRETE, "terminal_roof")
    a.ramp(-64, 0, tz0 - 10, 0, 9, 20, top, CONCRETE, "ramp")
    a.ramp(-64, 0, tz1 + 10, 180, 9, 20, top, CONCRETE, "ramp")
    a.box(tx1 - 0.1, -40, top - 0.5, top, -3.2, 3.2, METAL, "gangway")
    for z in (-2.6, 2.6):
        a.box(-48.4, -47.6, 0, top - 0.5, z - 0.4, z + 0.4, METAL, "post")
    a.slab((-40.1, top, 0), (-22, 0, 0), 6.4, 0.5, METAL, "gangway")
    a.ramp(-26.5, 0, 0, -90, 6.2, 9, 9 * top / 18.1 - 0.03, METAL, "gangway_foot")
    x, z, r, high = TOWER
    a.column(x, top, z, r, high - top, CONCRETE, "tower")

    # ── Hills in the east, and tanks and a pad to go around ──
    hill(a, 46, -12, 20, 12, 8, 2.4)
    hill(a, 66, 2, 0, 12, 8, 2.4)
    for x, z, r in ((-72, 52, 6), (25, 50, 3.5)):
        a.column(x, 0, z, r, 6, METAL, "tank")
    px0, px1, pz0, pz1, top = PAD
    a.box(px0, px1, 0, top, pz0, pz1, CONCRETE, "pad")
    a.ramp(px0 - 6, 0, 52, 90, 9, 12, top, CONCRETE, "ramp")
    a.ramp(65, 0, pz0 - 6, 0, 9, 12, top, CONCRETE, "ramp")

    # ── The big jumps, for the bots: where they end, where one lands, and how fast one must be ──
    for side in (-1, 1):
        a.leap((-side * ARM[1], 1.9, middle), (side * 18, 0, middle), 21, 60)
    a.leap(on_plane(WING, TIP, HIGH), on_plane(WING, 50, HANGAR[3]), 21, 68)

    # ── Loose things ──
    for i, (x, z) in enumerate(((-46, -14), (34, 2), (-18, 8), (42, -28), (-22, -46), (-48, 44), (54, 14), (18, 41))):
        a.prop("CRATE", x, 0.56, z, 10 * i)
        a.prop("CRATE", x + 1.3, 0.56, z + 0.2, 25 * i)
        a.prop("CRATE", x + 0.6, 1.67, z + 0.1, 40 * i)
        a.prop("CRATE", x + 0.2, 0.56, z + 1.4, 15 * i)
    for x, y, z in ((-66, 4.5, -8), (8, 5, 51), (69, 3, 55), (-75, 0, 20), (40, 0, 14), (-40, 0, -54), (58, 0, -54), (-20, 0, -28), (68, 0, -18)):
        a.prop("BARREL", x, y + 0.56, z)
        a.prop("BARREL", x + 0.9, y + 0.56, z + 0.3)
        a.prop("BARREL", x + 0.3, y + 0.56, z + 0.95)

    # ── Things to pick up: weak ones on the way, good ones where it costs you ──
    for x, z in ((-54, -35.5), (-20, -36), (24, -45), (56, -45), (-75, 0), (-44, 10), (-30, 29), (27, 29), (40, 2), (68, -14), (56, 38), (-66, 42),
                 (-36, 42), (32, 42), (58, 18), (0, -14)):
        a.pickup(x, 0, z)
    a.pickup(*on_plane(6, 0)[:1], 0, on_plane(6, 0)[1])  # in the airliner
    a.pickup(-7, 0, 52)  # in the hangar
    a.pickup(-7, HANGAR[3], 48, good=True)  # where a good jump ends
    a.pickup(on_plane(WING, 17)[0], BODY + (HIGH - BODY) * (17 - root) / (TIP - root), on_plane(WING, 17)[1], good=True)  # up the wing
    a.pickup(-64, TERMINAL[4], 0, good=True)
    a.pickup(65, PAD[4], 51, good=True)

    # ── Where cars start, and come back ──
    a.start(-66, 0, -45, 90)
    a.start(30, 0, -45, -20)  # up the wing
    a.start(56, 0, 32, 180)
    a.start(-56, 0, 41, 90)
    a.start(-44, 0, -20, 90)
    a.start(34, 0, 41, -90)
    a.start(51, 0, 6, -90)
    a.start(-50, 0, 14, 90)
    return a


if __name__ == "__main__":
    import arena

    arena.write(build())
