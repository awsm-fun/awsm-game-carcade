"""The Drydock: a container port in the morning haze, with a ship on the dry.

The dock lies from west (-X) to east, open and deep, and the ship stands in it. A low
road runs along each of its sides, and one goes from side to side through the hull. South
of it are the containers, a maze with two roads over it, one of which leads on to the
ship's deck. North is a narrow quay. The crane goes from mark to mark over all of it.
"""

from layout import CONCRETE, METAL, WOOD, Layout

WEST, EAST, SOUTH, NORTH = -82, 84, -60, 64  # the walls around it all
DEEP = -14
SKY = 350  # nobody gets out over the walls
DOCK = (-46, 70, 2, 48)
LOW, LEDGE = -4, 6.5  # the low roads: their height and width
SHIP = (-34, 60, 15.5, 34.5)
DECK = 6.4
HOLD = (-4, 8, 1.0)  # the way through the ship, and its ceiling
TOWER = (40, 54, 20, 30, 16.4)
BOX = 2.9  # as high as a container
ROW_A, ROW_B, ROW_C = (-18, -10.5), (-33.5, -26), (-49, -41.5)  # each is three wide


def build():
    a = Layout("drydock")
    x0, x1, z0, z1 = DOCK

    # ── The ground, with the dock in it ──
    a.box(WEST, EAST, DEEP, 0, SOUTH, z0, CONCRETE, "quay")
    a.box(WEST, EAST, DEEP, 0, z1, NORTH, CONCRETE, "quay")
    a.box(WEST, x0, DEEP, 0, z0, z1, CONCRETE, "quay")
    a.box(x1, EAST, DEEP, 0, z0, z1, CONCRETE, "quay")
    a.box(x0, x1, DEEP - 1, DEEP + 1, z0, z1, CONCRETE, "dock_floor")
    for z in ((z0, z0 + LEDGE), (z1 - LEDGE, z1)):
        a.box(x0, x1, DEEP, LOW, *z, CONCRETE, "low_road")
        for x, yaw in ((x0 + 10, -90), (x1 - 10, 90)):
            a.ramp(x, LOW, sum(z) / 2, yaw, LEDGE, 20, -LOW, CONCRETE, "low_ramp")
    for z in (SOUTH - 2, NORTH):
        a.box(WEST - 2, EAST + 2, DEEP, 9, z, z + 2, CONCRETE, "edge")
    for x in (WEST - 2, EAST):
        a.box(x, x + 2, DEEP, 9, SOUTH, NORTH, CONCRETE, "edge")
    # And far up, where nobody sees them: with little gravity a car flies high.
    for z in (SOUTH - 2, NORTH):
        a.box(WEST - 2, EAST + 2, 9, SKY, z, z + 2, CONCRETE, "sky")
    for x in (WEST - 2, EAST):
        a.box(x, x + 2, 9, SKY, SOUTH, NORTH, CONCRETE, "sky")
    # Kerbs, with gaps to jump or to be pushed through.
    for x in (x0 - 0.3, x1 + 0.3):
        for z in ((z0 + LEDGE, 17), (33, z1 - LEDGE)):
            a.wall((x, z[0]), (x, z[1]), 0, 0.9, 0.5, CONCRETE, "kerb")
    for z, edge in ((z0 + LEDGE - 0.25, z0), (z1 - LEDGE + 0.25, z1)):
        for x, end in ((x0, x0 + 20), (x1, x1 - 20)):  # climbing with the ramps
            a.slab((x, 0.9, z), (end, LOW + 0.9, z), 0.5, 0.9, CONCRETE, "kerb")
        for x in ((-14, HOLD[0]), (HOLD[1], 16)):
            a.wall((x[0], z), (x[1], z), LOW, 0.9, 0.5, CONCRETE, "kerb")
        for x in ((x0 + 3, -21), (-12, 23), (32, x1 - 3)):
            a.wall((x[0], edge), (x[1], edge), 0, 0.9, 0.5, CONCRETE, "kerb")

    # ── The ship, with a hole through its hold ──
    sx0, sx1, sz0, sz1 = SHIP
    hx0, hx1, ceiling = HOLD
    a.box(sx0, hx0, DEEP, DECK, sz0, sz1, METAL, "hull")
    a.box(hx1, sx1, DEEP, DECK, sz0, sz1, METAL, "hull")
    a.box(hx0, hx1, ceiling, DECK, sz0, sz1, METAL, "hull")
    a.box(hx0, hx1, DEEP, LOW, sz0, sz1, METAL, "hold")
    for z in ((z0 + LEDGE, sz0), (sz1, z1 - LEDGE)):
        a.box(hx0, hx1, LOW - 0.5, LOW, *z, METAL, "scaffold")
        for x in (hx0 + 0.2, hx1 - 0.2):
            a.wall((x, z[0]), (x, z[1]), LOW, 0.9, 0.4, METAL, "scaffold_rail")
    tx0, tx1, tz0, tz1, top = TOWER
    a.box(tx0, tx1, DECK, top, tz0, tz1, METAL, "tower")
    # Bulwarks, but not everywhere.
    for x in ((sx0 + 1, -9), (0, 23.8), (31.2, sx1 - 4)):
        a.wall((x[0], sz0 + 0.2), (x[1], sz0 + 0.2), DECK, 0.9, 0.4, METAL, "bulwark")
    for x in ((sx0 + 1, -20.2), (-12.8, 8), (18, sx1 - 4)):
        a.wall((x[0], sz1 - 0.2), (x[1], sz1 - 0.2), DECK, 0.9, 0.4, METAL, "bulwark")
    a.ramp(sx0 + 2.5, DECK, 25, -90, 9, 5, 1.2, METAL, "kicker")  # off the bow, to the quay

    # Up to it from the north quay.
    a.slab((-46, 0, 60), (-20, DECK, 60), 7, 0.5, METAL, "gangway")
    a.ramp(-39.75, 0, 60, 90, 6.8, 12.5, 3.05, METAL, "ramp_foot")
    a.box(-20.1, -13, DECK - 0.5, DECK, 56.5, 63.5, METAL, "gangway")
    a.box(-20, -13, DECK - 0.5, DECK, sz1, 56.6, METAL, "gangway")
    for z in (57.2, 47):
        for x in (-19.4, -13.6):
            a.box(x - 0.4, x + 0.4, 0 if z > z1 else LOW, DECK - 0.5, z - 0.4, z + 0.4, METAL, "post")

    # ── Containers. The first road: up in the west, higher, over to the ship, and down ──
    z0, z1 = ROW_A
    middle = (z0 + z1) / 2
    a.ramp(-60, 0, middle, 90, 7.5, 12, BOX, METAL, "box_ramp")
    a.box(-54, -29.6, 0, BOX, z0, z1, METAL, "stack")
    a.box(-29.7, -21.5, BOX - 0.35, BOX, z0 + 0.25, z1 - 0.25, METAL, "plank")
    a.box(-21.6, 2.8, 0, BOX, z0, z1, METAL, "stack")
    a.ramp(-3.2, BOX, middle, 90, 7.5, 12, BOX, METAL, "box_ramp")
    a.box(2.7, 10.9, 2 * BOX - 0.35, 2 * BOX, z0 + 0.25, z1 - 0.25, METAL, "plank")
    a.box(10.8, 35.2, 0, 2 * BOX, z0, z1, METAL, "stack")
    a.box(35.1, 43.3, 2 * BOX - 0.35, 2 * BOX, z0 + 0.25, z1 - 0.25, METAL, "plank")
    a.box(43.2, 46, 0, 2 * BOX, z0, z1, METAL, "stack")
    a.box(46, 58, 0, BOX, z0, z1, METAL, "stack")
    a.ramp(52, BOX, middle, -90, 7.5, 12, BOX, METAL, "box_ramp")
    a.ramp(64, 0, middle, -90, 7.5, 12, BOX, METAL, "box_ramp")
    a.slab((27.5, 2 * BOX, z1 - 0.1), (27.5, DECK, sz0 + 0.1), 7, 0.5, METAL, "gangway")
    for x in (24.6, 30.4):
        a.box(x - 0.4, x + 0.4, 0, 5.5, 1.0, 1.8, METAL, "post")

    # ── The second: long and straight, over a tunnel of open containers ──
    z0, z1 = ROW_B
    middle = (z0 + z1) / 2
    a.ramp(-46, 0, middle, 90, 7.5, 12, BOX, METAL, "box_ramp")
    a.box(-40, -15.6, 0, BOX, z0, z1, METAL, "stack")
    a.box(-15.7, -7.5, BOX - 0.35, BOX, z0 + 0.25, z1 - 0.25, METAL, "plank")
    a.box(-7.6, 16.8, BOX - 0.25, BOX, z0, z1, METAL, "tunnel_roof")
    for z in ((z0, z0 + 0.3), (z1 - 0.3, z1)):
        a.box(-7.6, 16.8, 0, BOX - 0.25, *z, METAL, "tunnel_wall")
    a.box(16.7, 24.9, BOX - 0.35, BOX, z0 + 0.25, z1 - 0.25, METAL, "plank")
    a.box(24.8, 49.2, 0, BOX, z0, z1, METAL, "stack")
    a.ramp(55.2, 0, middle, -90, 7.5, 12, BOX, METAL, "box_ramp")

    # ── The third is high: two islands, up from the second road and down over an edge ──
    z0, z1 = ROW_C
    for x, high in ((-60, 3), (0, 4), (58, 3)):
        a.box(x, x + 12.2, 0, high * BOX, z0, z1, METAL, "stack")
    for x in (-36, 22):
        a.box(x, x + 24.4, 0, 2 * BOX, z0, z1, METAL, "stack")
    for x in (-28, 38):
        a.slab((x, BOX, ROW_B[0] + 0.1), (x, 2 * BOX, z1 - 0.1), 6, 0.3, METAL, "gangway")

    # ── Corners to swing around, and something to jump off on the long ways ──
    a.ramp(EAST - 3.5, 0, -30, 90, 24, 7, 3.0, CONCRETE, "bank")
    a.ramp(WEST + 3.5, 0, 30, -90, 24, 7, 3.0, CONCRETE, "bank")
    a.ramp(-56, 0, 25, 90, 7, 8, 1.9, METAL, "kicker")  # over the end of the dock
    for x, z in ((14.5, 52), (-26.5, -55)):  # from both sides, or one runs into its back
        a.ramp(x - 2.5, 0, z, 90, 6, 5, 1.2, METAL, "kicker")
        a.ramp(x + 2.5, 0, z, -90, 6, 5, 1.2, METAL, "kicker")

    # ── The crane ──
    # Marks where the ways meet, so that there is one near wherever the cars are.
    a.marks += [(-10, 0, -4), (14, DECK, 25), (20, 0, -37.5), (36, 0, 53), (66, 0, -4), (62, 0, -22), (-28, 0, -22), (-50, 0, -4)]
    a.drops += [(-66, 0, -26), (-40.5, 0, 25), (0, 0, 53), (-24, 2 * BOX, -45.25), (-24, DECK, 25), (65, 0, 25), (-40.5, 0, 25)]

    # ── Loose things ──
    for i, (x, z) in enumerate(((-13, -5), (16, -39), (39, 55), (-70, 10), (74, 20), (-52, -22), (60, -36))):
        a.prop("CRATE", x, 0.56, z, 10 * i)
        a.prop("CRATE", x + 1.3, 0.56, z + 0.2, 25 * i)
        a.prop("CRATE", x + 0.6, 1.67, z + 0.1, 40 * i)
        a.prop("CRATE", x + 0.2, 0.56, z + 1.4, 15 * i)
    for x, y, z in ((12, DECK, 27), (-10, DECK, 21), (30, LOW, 4), (-14, LOW, 46), (30, BOX, -31), (-44, BOX, -13), (74, 0, -50), (-72, 0, -44), (64, 0, 60)):
        a.prop("BARREL", x, y + 0.56, z)
        a.prop("BARREL", x + 0.9, y + 0.56, z + 0.3)
        a.prop("BARREL", x + 0.3, y + 0.56, z + 0.95)

    # ── Things to pick up: weak ones on the way, good ones where it costs you ──
    for x, z in ((-50, -4), (46, -4), (74, -8), (-34, -22), (40, -22), (-22, -37.5), (62, -22), (-70, -30), (-50, -54.5), (14, -54.5), (76, 40), (-74, 40),
                 (16, 60), (56, 52)):
        a.pickup(x, 0, z)
    a.pickup(4, 0, -29.75)  # in the tunnel
    a.pickup(-10, 0, -4, good=True)  # on two of the marks
    a.pickup(14, DECK, 25, good=True)
    a.pickup(-24, 2 * BOX, -45.25, good=True)  # up on the third row
    a.pickup(2, LOW, 25, good=True)  # in the hold
    a.pickup(57, DECK, 25, good=True)  # behind the tower
    a.pickup(20, 2 * BOX, -14.25, good=True)

    # ── Where cars start, and come back: all south of the dock. A wreck comes back where the
    # others aren't, and from the far side it took too long to find anybody ──
    a.start(-66, 0, -4, 90)
    a.start(77, 0, 8, 180)
    a.start(28, 0, -4, -90)
    a.start(2, 0, -37.5, 90)
    a.start(-72, 0, 12, 180)
    a.start(-36, 0, -37.5, 90)
    a.start(46, 0, -37.5, -90)
    a.start(24, 0, -22, -90)
    return a


if __name__ == "__main__":
    import arena

    arena.write(build())
