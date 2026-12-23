"""The Boardwalk: an amusement pier at golden hour.

The shore is at -Z, the open sea at +Z. From the shore the pier runs out to a
stunt ramp, and across a gap to a barge. West of it is a lower deck, east a
roller coaster you can drive on. The Ferris wheel stands in the middle.
"""

from layout import CONCRETE, METAL, SAND, WOOD, Layout

DECK = 1.2  # how thick decks are
SHORE_X, SHORE_Z0, SHORE_Z1 = 62, -72, -42
PIER_X, PIER_Z1 = 40, 58
# Where the pier still has its railing, along z: west (-1) and east (1).
RAILS = {-1: [(-40, -30), (-8, 4), (14, 24), (44, 57)], 1: [(-41, -24), (-10, 8), (46, 57)]}
LOW_Y, LOW_X0, LOW_Z0, LOW_Z1 = -3.2, -62, -26, 42
COASTER_Y, COASTER_X, COASTER_W = 7.0, 51, 7.5
WHEEL = (0, 17.5, 4)  # the hub: high enough that what hangs from it clears the cars
WHEEL_RADIUS = 11.0


def build():
    a = Layout("boardwalk")

    # ── The shore: a concrete promenade with shops behind it ──
    a.box(-SHORE_X, SHORE_X, -DECK, 0, SHORE_Z0, SHORE_Z1, CONCRETE, "promenade")
    # It stands on a wall in the water: nobody gets under the street, nor the camera.
    a.box(-SHORE_X - 2, SHORE_X + 2, -10.4, -DECK, SHORE_Z0 - 8, SHORE_Z1 - 0.6, CONCRETE, "sea_wall")
    a.box(-SHORE_X - 1, SHORE_X + 1, 0, 9, SHORE_Z0 - 8, SHORE_Z0, CONCRETE, "shops")
    a.box(-SHORE_X - 2, -SHORE_X, 0, 6, SHORE_Z0, SHORE_Z1, CONCRETE, "end_wall")
    a.box(SHORE_X, SHORE_X + 2, 0, 6, SHORE_Z0, SHORE_Z1, CONCRETE, "end_wall")
    # Banked corners, to swing around at full speed. Up against the shops: a car
    # would get caught in a gap.
    a.ramp(-SHORE_X + 3.5, 0, -58, -90, 28, 7, 3.2, CONCRETE, "bank")
    a.ramp(SHORE_X - 3.5, 0, -64.5, 90, 15, 7, 3.2, CONCRETE, "bank")

    # ── The arcade hall: drive through it, or over its roof ──
    x0, x1, z0, z1, top = -34, -6, -66, -50, 5.0
    a.box(x0, x1, top - 0.6, top, z0, z1, CONCRETE, "hall_roof")
    a.box(x0, x1, 0, top - 0.6, z0, z0 + 0.8, CONCRETE, "hall_wall")
    a.box(x0, x0 + 9, 0, top - 0.6, z1 - 0.8, z1, CONCRETE, "hall_wall")
    a.box(x1 - 9, x1, 0, top - 0.6, z1 - 0.8, z1, CONCRETE, "hall_wall")
    for x in (x0 + 9.5, x1 - 9.5):
        a.column(x, 0, z1 - 0.5, 0.5, top - 0.6, METAL, "hall_column")
    a.ramp(x1 + 8.35, 0, -62, -90, 7, 17.3, top, WOOD, "roof_ramp")
    a.ramp(x0 + 2.5, top, -58, -90, 8, 4, 1.2, WOOD, "kicker")

    # ── The pier ──
    a.box(-PIER_X, PIER_X, -DECK, 0, SHORE_Z1, PIER_Z1, WOOD, "deck")
    # Its railing, with gaps where it has gone.
    for side in (-1, 1):
        x = side * (PIER_X - 0.3)
        for z in RAILS[side]:
            a.wall((x, z[0]), (x, z[1]), 0, 1.1)
    a.wall((-PIER_X, PIER_Z1 - 0.3), (-22, PIER_Z1 - 0.3), 0, 1.1)
    a.wall((22, PIER_Z1 - 0.3), (PIER_X, PIER_Z1 - 0.3), 0, 1.1)

    # ── The Ferris wheel's legs. Cars pass between them ──
    for side in (-1, 1):
        for lean in (-1, 1):
            foot = (side * 6.5, 0, WHEEL[2] + lean * 7)
            a.box(foot[0] - 0.7, foot[0] + 0.7, 0, 3.4, foot[2] - 0.7, foot[2] + 0.7, METAL, "wheel_foot")
    # Low ramps, to jump through under the wheel.
    a.ramp(0, 0, WHEEL[2] - 13, 0, 7, 6, 1.1, WOOD, "kicker")
    a.ramp(0, 0, WHEEL[2] + 13, 180, 7, 6, 1.1, WOOD, "kicker")

    # ── The lower deck in the west, and the ways to it ──
    a.box(LOW_X0, -PIER_X, LOW_Y - 0.8, LOW_Y, LOW_Z0, LOW_Z1, WOOD, "low_deck")
    a.slab((-51, 0, SHORE_Z1), (-51, LOW_Y, LOW_Z0), 14, 0.8, WOOD, "low_ramp")
    a.slab((-50, LOW_Y, LOW_Z1 - 0.4), (-34, 0.02, 55.5), 9, 0.8, WOOD, "low_ramp")
    a.ramp(-43.5, LOW_Y, 4, 90, 8, 7, -LOW_Y, WOOD, "low_ramp")
    a.wall((LOW_X0 + 0.3, LOW_Z0), (LOW_X0 + 0.3, 5), LOW_Y, 1.1)
    a.wall((LOW_X0 + 0.3, 13), (LOW_X0 + 0.3, LOW_Z1), LOW_Y, 1.1)
    # Pilings close the side under the pier, and railings the corners by the ramps.
    a.box(-PIER_X, -PIER_X + 0.5, LOW_Y - 0.8, -DECK, LOW_Z0, LOW_Z1, WOOD, "pilings")
    for x in ((-62, -58), (-44, -PIER_X)):
        a.wall((x[0], SHORE_Z1 + 0.2), (x[1], SHORE_Z1 + 0.2), 0, 1.1)
        a.wall((x[0], LOW_Z0 + 0.2), (x[1], LOW_Z0 + 0.2), LOW_Y, 1.1)
    a.wall((LOW_X0, LOW_Z1 - 0.2), (-56, LOW_Z1 - 0.2), LOW_Y, 1.1)
    a.wall((-44, LOW_Z1 - 0.2), (-PIER_X, LOW_Z1 - 0.2), LOW_Y, 1.1)
    # Boat sheds, to weave between.
    a.box(-59, -54, LOW_Y, LOW_Y + 3, -14, -7, WOOD, "shed")
    a.box(-59, -54, LOW_Y, LOW_Y + 3, 24, 31, WOOD, "shed")

    # ── The roller coaster: up on the shore, out over the water, across the pier ──
    cx, cy, w = COASTER_X, COASTER_Y, COASTER_W
    a.slab((cx, 0, -56), (cx, cy, -30), w, 0.6, WOOD, "coaster")
    # Solid at the bottom, so that nobody gets caught under the low end.
    a.ramp(cx, 0, -51.9, 0, w - 0.4, 8.2, 2.1, WOOD, "coaster_foot")
    a.ramp(-5.2, 0, 40, 90, w - 0.4, 7.6, 2.1, WOOD, "coaster_foot")
    a.slab((cx, cy, -30.2), (cx, cy, -8), w, 0.6, WOOD, "coaster")
    a.slab((cx, cy, -8.2), (cx, cy + 1.3, -1), w, 0.6, WOOD, "coaster_kicker")
    a.slab((cx, cy, 9), (cx, cy, 30), w, 0.6, WOOD, "coaster")
    a.slab((cx + 1.6, cy, 27.6), (cx - 11.5, cy, 40.7), w, 0.6, WOOD, "coaster")
    a.slab((cx - 9.0, cy, 40), (15, cy, 40), w, 0.6, WOOD, "coaster")
    a.slab((15.2, cy, 40), (-9, 0, 40), w, 0.6, WOOD, "coaster")
    for x, z in ((cx, -26), (cx, -10), (cx, 12), (cx, 28), (cx - 11, 40), (30, 40), (17, 40)):
        for side in (-1, 1):
            dx, dz = (side * 3.1, 0) if x == cx else (0, side * 3.1)
            if abs(x + dx) < PIER_X and z + dz < PIER_Z1:
                a.column(x + dx, 0, z + dz, 0.3, cy - 0.6, WOOD, "coaster_post")
    a.wall((cx + w / 2 - 0.15, -30), (cx + w / 2 - 0.15, -9), cy, 0.7, 0.3, METAL, "coaster_rail")
    a.wall((cx + w / 2 - 0.15, 9), (cx + w / 2 - 0.15, 27), cy, 0.7, 0.3, METAL, "coaster_rail")

    # ── The carousel ──
    a.column(-22, 0, 24, 8, 0.35, WOOD, "carousel_floor")
    a.column(-22, 0, 24, 2.2, 5, METAL, "carousel_core")

    # ── Stalls ──
    for x, z in ((20, -24), (-20, -22), (27, 10), (-30, -6), (12, 24), (-6, -34)):
        a.box(x - 2, x + 2, 0, 3.2, z - 1.6, z + 1.6, WOOD, "stall")

    # ── Three big bumpers from a pinball table ──
    for x, z in ((24, -6), (31, -14), (17, -12)):
        a.column(x, 0, z, 1.6, 1.8, METAL, "bumper")

    # ── The end of the pier: a jump to the barge, and a plank back ──
    a.ramp(0, 0, PIER_Z1 - 6, 0, 11, 12, 3.6, WOOD, "big_ramp")
    a.box(-13, 13, -10.4, -0.4, 78, 104, METAL, "barge")  # down into the water
    a.wall((-12.7, 78), (-12.7, 104), -0.4, 0.8, 0.5, METAL, "barge_rail")
    a.wall((12.7, 86), (12.7, 104), -0.4, 0.8, 0.5, METAL, "barge_rail")
    a.wall((-13, 103.7), (13, 103.7), -0.4, 0.8, 0.5, METAL, "barge_rail")
    # On a line of the bots' map (nav.c looks every 4 m), or they never find it.
    a.slab((10, -0.02, PIER_Z1 - 0.5), (10, -0.4, 79), 4.6, 0.4, METAL, "gangway")

    # ── Small jumps ──
    a.ramp(-30, 0, -30, 180, 6, 5, 1.2, WOOD, "kicker")
    a.ramp(33, 0, 26, 0, 6, 5, 1.3, WOOD, "kicker")

    # ── Loose things ──
    for i, (x, z) in enumerate(((-12, -28), (14, -36), (-33, 12), (34, -30), (8, 34), (-14, 46), (28, 50))):
        a.prop("CRATE", x, 0.56, z, 10 * i)
        a.prop("CRATE", x + 1.3, 0.56, z + 0.2, 25 * i)
        a.prop("CRATE", x + 0.6, 1.67, z + 0.1, 40 * i)
        a.prop("CRATE", x + 0.2, 0.56, z + 1.4, 15 * i)
    for x, z in ((-56, 10), (-46, 34), (-46, -18), (20, 2), (-8, 14), (36, 14), (-37, -36), (26, -38)):
        y = LOW_Y if x < -PIER_X else 0
        a.prop("BARREL", x, y + 0.56, z)
        a.prop("BARREL", x + 0.9, y + 0.56, z + 0.3)
        a.prop("BARREL", x + 0.3, y + 0.56, z + 0.95)
    for x, z in ((6, -20), (-26, 6), (10, 8), (-16, 34), (0, 90), (4, 94)):
        a.prop("BALL", x, 0.81 if z < 70 else 0.41, z)
    for x, z in ((-20, -44), (0, -44), (20, -44), (38, -46), (-40, -46), (14, 16), (-16, -8), (36, 4), (-34, 30)):
        a.prop("BIN", x, 0.51, z)

    # ── Things to pick up: weak ones on the way, good ones where it costs you ──
    for x, z in ((-14, 0), (14, 8), (-32, -18), (30, -36), (-10, 40), (32, 42), (-40, -52), (22, -56), (0, -30)):
        a.pickup(x, 0, z)
    a.pickup(-51, LOW_Y, 22)
    a.pickup(-51, LOW_Y, -4)
    a.pickup(-20, 5.0, -58, good=True)  # on the hall's roof
    a.pickup(-20, 0, -58)  # and inside it
    a.pickup(0, 0, WHEEL[2], good=True)  # under the wheel
    a.pickup(COASTER_X, COASTER_Y, -20, good=True)  # before the coaster's gap
    a.pickup(COASTER_X, COASTER_Y, 18, good=True)  # and after it
    a.pickup(24, COASTER_Y, 40)
    a.pickup(0, -0.4, 96, good=True)  # on the barge
    a.pickup(-6, -0.4, 86)
    a.pickup(-37, 0, 52, good=True)  # the corner over the sea

    # ── Where cars start, and come back ──
    a.start(-14, 0, -12, 5)
    a.start(14, 0, 18, -175)
    a.start(40, 0, -50, -90)
    a.start(-50, LOW_Y, 14, 0)
    a.start(-46, 0, -52, 100)
    a.start(30, 0, 34, -145)
    a.start(-28, 0, 50, 140)
    a.start(0, 0, -47, 0)
    return a


if __name__ == "__main__":
    import arena

    arena.write(build())
