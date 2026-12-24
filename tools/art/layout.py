"""What an arena is made of, for the game's collision and for the drawing.

An arena script (boardwalk.py) fills a Layout. arena.py turns it into
app/src/sim/arena_<name>.inc, which the game is built with, and the models are
built around the same pieces, so what you see is what you hit.

Metres, +Y up, angles in degrees. Yaw turns around +Y (0 faces +Z), then pitch
raises the front (+Z) end, then roll. Plain Python, no packages, so that it also
runs inside Blender.
"""

import math
from dataclasses import dataclass, field

BOX, WEDGE, CYLINDER = "BOX", "WEDGE", "CYLINDER"
WOOD, CONCRETE, METAL, SAND = "WOOD", "CONCRETE", "METAL", "SAND"


def quat(yaw=0.0, pitch=0.0, roll=0.0):
    """x y z w"""

    def axis(x, y, z, degrees):
        half = math.radians(degrees) / 2
        return (x * math.sin(half), y * math.sin(half), z * math.sin(half), math.cos(half))

    def mul(a, b):
        ax, ay, az, aw = a
        bx, by, bz, bw = b
        return (
            aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw,
            aw * bw - ax * bx - ay * by - az * bz,
        )

    return mul(mul(axis(0, 1, 0, yaw), axis(1, 0, 0, -pitch)), axis(0, 0, 1, roll))


def rotate(q, v):
    x, y, z, w = q
    vx, vy, vz = v
    tx, ty, tz = 2 * (y * vz - z * vy), 2 * (z * vx - x * vz), 2 * (x * vy - y * vx)
    return (
        vx + w * tx + y * tz - z * ty,
        vy + w * ty + z * tx - x * tz,
        vz + w * tz + x * ty - y * tx,
    )


@dataclass
class Piece:
    shape: str
    surface: str
    position: tuple
    rotation: tuple
    half: tuple
    # What it is, for whoever draws it: "deck", "rail", "ramp", ...
    tag: str = ""


@dataclass
class Layout:
    name: str
    pieces: list = field(default_factory=list)
    props: list = field(default_factory=list)  # (kind, (x, y, z), yaw)
    starts: list = field(default_factory=list)  # ((x, y, z), yaw)
    pickups: list = field(default_factory=list)  # ((x, y, z), good)
    marks: list = field(default_factory=list)  # (x, y, z), where a crane grabs
    drops: list = field(default_factory=list)  # and what is under it when it lets go
    leaps: list = field(default_factory=list)  # ((x, y, z), (x, y, z), m/s, m)

    def box(self, x0, x1, y0, y1, z0, z1, surface=WOOD, tag="deck"):
        """An upright box from corner to corner."""
        centre = ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)
        half = (abs(x1 - x0) / 2, abs(y1 - y0) / 2, abs(z1 - z0) / 2)
        self.pieces.append(Piece(BOX, surface, centre, quat(), half, tag))

    def slab(self, start, end, width, thick=0.6, surface=WOOD, tag="track", roll=0.0):
        """A plank whose top runs from `start` to `end`: a road, sloping or not."""
        dx, dy, dz = (end[i] - start[i] for i in range(3))
        length = math.sqrt(dx * dx + dy * dy + dz * dz)
        yaw = math.degrees(math.atan2(dx, dz))
        pitch = math.degrees(math.asin(dy / length))
        q = quat(yaw, pitch, roll)
        down = rotate(q, (0, -thick / 2, 0))
        centre = tuple((start[i] + end[i]) / 2 + down[i] for i in range(3))
        self.pieces.append(Piece(BOX, surface, centre, q, (width / 2, thick / 2, length / 2), tag))

    def ramp(self, x, y, z, yaw, width, length, height, surface=WOOD, tag="ramp"):
        """A solid ramp standing on height y, its middle at x, z, rising towards `yaw`."""
        self.pieces.append(
            Piece(WEDGE, surface, (x, y + height / 2, z), quat(yaw), (width / 2, height / 2, length / 2), tag)
        )

    def column(self, x, y, z, radius, height, surface=METAL, tag="column"):
        self.pieces.append(
            Piece(CYLINDER, surface, (x, y + height / 2, z), quat(), (radius, height / 2, radius), tag)
        )

    def wall(self, a, b, y, height, thick=0.4, surface=WOOD, tag="rail"):
        """An upright wall on height y between two points (x, z)."""
        dx, dz = b[0] - a[0], b[1] - a[1]
        length = math.hypot(dx, dz)
        centre = ((a[0] + b[0]) / 2, y + height / 2, (a[1] + b[1]) / 2)
        yaw = math.degrees(math.atan2(dx, dz))
        self.pieces.append(Piece(BOX, surface, centre, quat(yaw), (thick / 2, height / 2, length / 2), tag))

    def prop(self, kind, x, y, z, yaw=0.0):
        self.props.append((kind, (x, y, z), yaw))

    def pickup(self, x, y, z, good=False):
        """Something to pick up. `good`: a better one, in a place that costs you."""
        self.pickups.append(((x, y, z), good))

    def leap(self, edge, there, speed, run):
        """A jump that bots know: from `edge`, with at least `speed`, after a straight `run`."""
        self.leaps.append((edge, there, speed, run))

    def start(self, x, y, z, yaw):
        self.starts.append(((x, y, z), yaw))
