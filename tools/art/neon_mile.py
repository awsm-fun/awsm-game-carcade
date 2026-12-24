"""Neon Mile: a hotel strip after rain, at blue hour.

The strip runs from west (-X) to east, with the tram's rails down its middle. South
of it stands a car park of three floors: from its roof one jumps over the strip onto
the casino, or takes the skyway over the canal. The canal cuts off the east side, and
whoever falls into it is lost. Hotels stand in the north, with an alley behind them.
"""

from layout import CONCRETE, METAL, WOOD, Layout

WEST, EAST, EDGE_Z = -74, 88, 58  # the walls around it all
DEEP = -10.4  # how far down the quays go
SKY = 350  # and how far up nobody gets out: higher than the fastest car could ever fly
WATER = -5.2
CANAL = (40.5, 51)  # from x to x
STRIP = 13  # half its width
RAILS = 1.6  # half the width the tram takes, and a little
POOL = (14, 36, 42, 54, -2.0)  # x, x, z, z, its floor
PARK = (-62, -30, -52, -20)  # the car park
FLOOR, ROOF = 4.0, 8.0
CASINO = (-60, -32, 16, 36, 5.0)
TOWER = (-14, 10, 24, 40)
MOTEL = (18, 34, 18, 34)
CHAPEL = (62, 78, 20, 38, 5.0)
SKYWAY_Z, SKYWAY_Y = -46, 6.0
BRIDGE_Z = (30.5, 37.5)


def build():
    a = Layout("neon_mile")
    west, east = CANAL

    # ── The ground: two quays with the canal between them ──
    px0, px1, pz0, pz1, low = POOL
    a.box(WEST, west, DEEP, 0, -EDGE_Z, pz0, CONCRETE, "street")
    a.box(WEST, px0, DEEP, 0, pz0, EDGE_Z, CONCRETE, "street")
    a.box(px1, west, DEEP, 0, pz0, EDGE_Z, CONCRETE, "street")
    a.box(px0, px1, DEEP, 0, pz1, EDGE_Z, CONCRETE, "street")
    a.box(east, EAST, DEEP, 0, -EDGE_Z, EDGE_Z, CONCRETE, "street")
    a.box(west, east, -1.0, 0, -STRIP, STRIP, CONCRETE, "strip_bridge")
    a.box(west, east, -0.8, 0, *BRIDGE_Z, WOOD, "footbridge")
    # Walls around it. The tram comes through the two at the ends of the strip.
    for z in (-1, 1):
        a.box(WEST - 2, EAST + 2, DEEP, 9, z * EDGE_Z, z * (EDGE_Z + 2), CONCRETE, "edge")
    a.box(WEST - 2, WEST, DEEP, 9, -EDGE_Z, EDGE_Z, CONCRETE, "edge")
    a.box(EAST, EAST + 2, DEEP, 9, -EDGE_Z, EDGE_Z, CONCRETE, "edge")
    # They go on far over the roofs, where nobody sees them: with little gravity a car
    # flies high.
    for z in (-1, 1):
        a.box(WEST - 2, EAST + 2, 9, SKY, z * EDGE_Z, z * (EDGE_Z + 2), CONCRETE, "sky")
    a.box(WEST - 2, WEST, 9, SKY, -EDGE_Z, EDGE_Z, CONCRETE, "sky")
    a.box(EAST, EAST + 2, 9, SKY, -EDGE_Z, EDGE_Z, CONCRETE, "sky")
    # Along the canal, with gaps where one jumps, or falls.
    for x in (west - 0.3, east + 0.3):
        for z in ((-20, -STRIP), (STRIP, 24)):
            a.wall((x, z[0]), (x, z[1]), 0, 1.0, 0.5, CONCRETE, "parapet")
    for z in (-STRIP + 0.25, STRIP - 0.25):
        a.wall((west, z), (east, z), 0, 1.0, 0.5, CONCRETE, "parapet")

    # ── The hotel's empty pool: in at one end, out at the other ──
    a.box(px0, px1, DEEP, low, pz0, pz1, CONCRETE, "pool")
    a.ramp(px0 + 3.5, low, (pz0 + pz1) / 2, -90, pz1 - pz0, 7, -low, CONCRETE, "pool_end")
    a.ramp(px1 - 3.5, low, (pz0 + pz1) / 2, 90, pz1 - pz0, 7, -low, CONCRETE, "pool_end")

    # ── The car park ──
    x0, x1, z0, z1 = PARK
    for y in (FLOOR, ROOF):
        a.box(x0, x1, y - 0.5, y, z0, z1, CONCRETE, "park_floor")
    for x in (x0 + 0.6, x0 + 11, x1 - 11, x1 - 0.6):
        for z in (z0 + 0.6, z0 + 11, z1 - 11, z1 - 0.6):
            for y in (0, FLOOR):
                a.box(x - 0.45, x + 0.45, y, y + FLOOR - 0.5, z - 0.45, z + 0.45, CONCRETE, "park_column")
    # Up on the east side to the first floor, then on the west side to the roof.
    a.slab((-26, 0, -15.5), (-26, FLOOR, -36), 8, 0.5, CONCRETE, "park_ramp")
    # Solid for as long as it is too low to drive under. So are the others.
    a.ramp(-26, 0, -23.5, 180, 7.6, 16, 3.1, CONCRETE, "ramp_foot")
    for x in (-29.8, -22.2):
        a.slab((x, 0.8, -16.5), (x, FLOOR + 0.6, -36), 0.3, 0.8, CONCRETE, "park_rail")
    a.box(x1, -22, FLOOR - 0.5, FLOOR, -44, -35.9, CONCRETE, "park_floor")
    a.box(-70, x0, FLOOR - 0.5, FLOOR, z0, -45.9, CONCRETE, "park_floor")
    a.slab((-66, FLOOR, -46), (-66, ROOF, -26), 8, 0.5, CONCRETE, "park_ramp")
    for x in (-69.75, -62.15):
        a.slab((x, FLOOR + 0.8, -45), (x, ROOF + 0.6, -26.4), 0.3, 0.8, CONCRETE, "park_rail")
    a.box(-70, x0, ROOF - 0.5, ROOF, -26.1, z1, CONCRETE, "park_floor")
    for x, z in ((-22.5, -43.5), (-22.5, -36.5), (-69.5, -51.5), (-69.5, -46.5), (-69.5, -26.5), (-69.5, -20.5)):
        a.box(x - 0.35, x + 0.35, 0, (FLOOR if z < -30 else ROOF) - 0.5, z - 0.35, z + 0.35, CONCRETE, "park_column")
    # Walls at the edge of the floors, but not everywhere. A little way in, or the
    # bots' map (every 4 m) would have points on top of them.
    rail = lambda p, q, y: a.wall(p, q, y, 0.9, 0.3, CONCRETE, "park_rail")
    for y in (FLOOR, ROOF):
        rail((-61, z0 + 0.25), (-31, z0 + 0.25), y)
    rail((x0 + 0.25, -45.5), (x0 + 0.25, -20.4), FLOOR)
    rail((x0 + 0.25, -51.6), (x0 + 0.25, -26.4), ROOF)
    rail((x1 - 0.25, -35.5), (x1 - 0.25, -20.4), FLOOR)
    rail((x1 - 0.25, -42), (x1 - 0.25, -30), ROOF)
    rail((-22.25, -44), (-22.25, -36.2), FLOOR)
    rail((-29.6, -43.75), (-22.4, -43.75), FLOOR)
    rail((-69.75, -51.8), (-69.75, -46.2), FLOOR)
    rail((-69.75, -26), (-69.75, -20.2), ROOF)
    rail((-61.5, z1 - 0.25), (-52, z1 - 0.25), ROOF)
    rail((-40, z1 - 0.25), (-31, z1 - 0.25), ROOF)
    rail((-69.8, z1 - 0.25), (-62.5, z1 - 0.25), ROOF)
    # The jump over the strip.
    a.ramp(-46, ROOF, z1 - 3.6, 0, 9, 7, 1.7, METAL, "big_ramp")

    # ── The skyway: from its roof to a gap in the air over the canal ──
    a.slab((x1 - 0.1, ROOF, SKYWAY_Z), (-8, SKYWAY_Y, SKYWAY_Z), 7, 0.6, CONCRETE, "skyway")
    a.slab((-8.2, SKYWAY_Y, SKYWAY_Z), (31, SKYWAY_Y, SKYWAY_Z), 7, 0.6, CONCRETE, "skyway")
    a.slab((30.8, SKYWAY_Y, SKYWAY_Z), (37.5, SKYWAY_Y + 1.1, SKYWAY_Z), 7, 0.6, METAL, "skyway_end")
    a.slab((14, SKYWAY_Y, SKYWAY_Z + 3), (14, 0, -19), 7, 0.6, CONCRETE, "skyway_down")
    a.ramp(14, 0, -25.5, 180, 6.6, 13, 3.1, CONCRETE, "ramp_foot")
    for x in (-18, -6, 8, 20, 32):
        a.box(x - 0.6, x + 0.6, 0, SKYWAY_Y - 0.6, SKYWAY_Z - 0.6, SKYWAY_Z + 0.6, CONCRETE, "pillar")
    for x in ((-29, -8), (-7, 9), (19, 30)):
        y = lambda v: SKYWAY_Y + max(0.0, (-8 - v) / 22 * 2)
        for z in (SKYWAY_Z - 3.35, SKYWAY_Z + 3.35):
            a.slab((x[0], y(x[0]) + 0.7, z), (x[1], y(x[1]) + 0.7, z), 0.3, 0.7, METAL, "skyway_rail")
    a.slab((10, SKYWAY_Y + 0.7, SKYWAY_Z - 3.35), (18, SKYWAY_Y + 0.7, SKYWAY_Z - 3.35), 0.3, 0.7, METAL, "skyway_rail")

    # ── Under it: the diner and the petrol station ──
    a.box(-12, 4, 0, 4.4, -35, -25, METAL, "diner")
    a.box(23, 35, 4.2, 5.0, -32, -22, METAL, "canopy")
    for x in (25, 32):
        a.box(x - 0.5, x + 0.5, 0, 4.2, -29.5, -24.5, METAL, "pumps")

    # ── The casino: through its hall, or over its roof ──
    x0, x1, z0, z1, top = CASINO
    a.box(x0, x1, top - 0.6, top, z0, z1, CONCRETE, "casino_roof")
    for x in ((x0, -54), (-38, x1)):
        a.box(*x, 0, top - 0.6, z0, z0 + 0.8, CONCRETE, "casino_wall")
    for x in ((x0, -58.5), (-50, x1)):
        a.box(*x, 0, top - 0.6, z1 - 0.8, z1, CONCRETE, "casino_wall")
    a.box(x0, x0 + 0.8, 0, top - 0.6, z0 + 0.8, z1 - 0.8, CONCRETE, "casino_wall")
    a.box(x1 - 0.8, x1, 0, top - 0.6, z0 + 0.8, 21, CONCRETE, "casino_wall")
    a.box(x1 - 0.8, x1, 0, top - 0.6, 30, z1 - 0.8, CONCRETE, "casino_wall")
    for x in (-50.5, -41.5):
        a.column(x, 0, z0 + 0.5, 0.5, top - 0.6, METAL, "casino_column")
    a.slab((-38, 0, 55), (-38, top, z1), 7, 0.5, CONCRETE, "casino_ramp")
    a.ramp(-38, 0, 48.8, 180, 6.6, 12.4, 3.1, CONCRETE, "ramp_foot")
    a.ramp(x1 - 2.5, top, 26, 90, 8, 5, 1.2, METAL, "kicker")

    # ── The hotel one sees from everywhere, and the motel beside it ──
    x0, x1, z0, z1 = TOWER
    a.box(x0, x1, 0, 12, z0, z1, CONCRETE, "tower")
    a.column(-2, 0, 18, 2.6, 0.9, CONCRETE, "fountain")
    x0, x1, z0, z1 = MOTEL
    a.box(x0, x1, 0, 6.6, z0, z1, CONCRETE, "motel")

    # ── The chapel, for whoever is in a hurry ──
    x0, x1, z0, z1, top = CHAPEL
    a.box(x0, x1, top - 0.6, top, z0, z1, CONCRETE, "chapel_roof")
    a.box(x0, x0 + 0.8, 0, top - 0.6, z0, z1, CONCRETE, "chapel_wall")
    a.box(x1 - 0.8, x1, 0, top - 0.6, z0, z1, CONCRETE, "chapel_wall")

    # ── Over the canal, back over it into the pool, and corners to swing around ──
    a.ramp(west - 4, 0, -37, 90, 7, 8, 1.7, METAL, "kicker")
    a.ramp(east + 4, 0, 47, -90, 7, 8, 1.7, METAL, "kicker")
    a.ramp(EAST - 3.5, 0, -48, 90, 20, 7, 3.0, CONCRETE, "bank")
    a.ramp(EAST - 3.5, 0, 49, 90, 18, 7, 3.0, CONCRETE, "bank")
    a.ramp(WEST + 3.5, 0, 46, -90, 24, 7, 3.0, CONCRETE, "bank")

    # ── On the strip ──
    for x in (-56, -28, 20):
        for z in (-9, 9):
            a.column(x, 0, z, 1.1, 0.9, CONCRETE, "planter")
    # Two dice as big as cars.
    a.box(66, 69, 0, 3, -22, -19, WOOD, "die")
    a.box(-20, -17, 0, 3, 45, 48, WOOD, "die")

    # ── Loose things ──
    for i, (x, z) in enumerate(((-10, -20), (-68, 8), (30, 38), (62, 52), (-24, 30), (74, -32))):
        a.prop("CRATE", x, 0.56, z, 10 * i)
        a.prop("CRATE", x + 1.3, 0.56, z + 0.2, 25 * i)
        a.prop("CRATE", x + 0.6, 1.67, z + 0.1, 40 * i)
        a.prop("CRATE", x + 0.2, 0.56, z + 1.4, 15 * i)
    for x, y, z in ((-34, FLOOR, -26), (-57, FLOOR, -30), (-54, 0, -44), (6, 0, -52), (56, 0, 10), (-30, 0, 42), (-58, ROOF, -48)):
        a.prop("BARREL", x, y + 0.56, z)
        a.prop("BARREL", x + 0.9, y + 0.56, z + 0.3)
        a.prop("BARREL", x + 0.3, y + 0.56, z + 0.95)
    for x, y, z in ((25, POOL[4], 45), (22, POOL[4], 51), (28, POOL[4], 50), (-52, CASINO[4], 31), (-6, 0, 48)):
        a.prop("BALL", x, y + 0.81, z)
    for x, z in ((-46, -12), (-22, -12), (2, -12), (30, -12), (-66, 12), (-28, 12), (12, 12), (36, 12), (54, -12), (54, 14), (80, 12), (-10, -38), (2, -38)):
        a.prop("BIN", x, 0.51, z)

    # ── Things to pick up: weak ones on the way, good ones where it costs you ──
    for x, z in ((-50, -8), (28, 7), (-24, -8), (-24, 20), (-46, 26), (-2, 46), (-62, 48), (66, -8), (55, 26), (70, 29), (-6, -16),
                 (-46, -36), (24, -38), (68, -46)):
        a.pickup(x, 0, z)
    a.pickup(-46, FLOOR, -36)
    a.pickup(2, 0, 0, good=True)  # on the rails
    a.pickup(-50, ROOF, -42, good=True)  # on the car park
    a.pickup(-46, CASINO[4], 26, good=True)  # on the casino, where the jump ends
    a.pickup(26, SKYWAY_Y, SKYWAY_Z, good=True)  # before the skyway's end
    a.pickup(45, 0, 34, good=True)  # on the narrow bridge
    a.pickup(25, POOL[4], 48, good=True)  # in the pool
    a.pickup(37, 0, -54, good=True)  # the corner over the canal

    # ── Where cars start, and come back ──
    a.start(-66, 0, -5.5, 90)
    a.start(78, 0, 8, -90)
    a.start(-24, 0, 50, 90)
    a.start(20, 0, -14, -90)
    a.start(58, 0, -50, 0)
    a.start(-2, 0, -54, -90)
    a.start(-66, 0, 24, 0)
    a.start(-34, ROOF, -34, -90)
    return a


if __name__ == "__main__":
    import arena

    arena.write(build())
