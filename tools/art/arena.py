"""Writes an arena's collision into the game: app/src/sim/arena_<name>.inc.

    python3 tools/art/boardwalk.py
"""

import math
import pathlib

ROOT = pathlib.Path(__file__).resolve().parents[2]


def number(value):
    text = f"{value + 0.0:.6g}"
    if text == "-0":
        text = "0"
    if "." not in text and "e" not in text:
        text += ".0"
    return text + "f"


def numbers(values):
    return "{" + ", ".join(number(v) for v in values) + "}"


def write(layout):
    upper = layout.name.upper()
    out = [
        f"// Written by tools/art/{layout.name}.py. Change that, not this.",
        "",
        f"static const arena_piece {upper}_PIECES[] = {{",
    ]
    tag = None
    for p in layout.pieces:
        if p.tag != tag:
            tag = p.tag
            out.append(f"    // {tag}")
        out.append(
            f"    {{ARENA_{p.shape}, ARENA_SURFACE_{p.surface}, {numbers(p.position)}, "
            f"{numbers(p.rotation)}, {numbers(p.half)}}},"
        )
    out += ["};", "", f"static const arena_prop {upper}_PROPS[] = {{"]
    for kind, position, yaw in layout.props:
        out.append(f"    {{ARENA_PROP_{kind}, {{{numbers(position)}, {number(math.radians(yaw))}}}}},")
    out += ["};", "", f"static const arena_place {upper}_STARTS[] = {{"]
    for position, yaw in layout.starts:
        out.append(f"    {{{numbers(position)}, {number(math.radians(yaw))}}},")
    out += ["};", "", f"static const arena_pickup {upper}_PICKUPS[] = {{"]
    for position, good in layout.pickups:
        out.append(f"    {{{numbers(position)}, {'true' if good else 'false'}}},")
    out += ["};", ""]
    for name, places in (("MARKS", layout.marks), ("DROPS", layout.drops)):
        if places:
            out += [f"static const float {upper}_{name}[][3] = {{"] + [f"    {numbers(p)}," for p in places] + ["};", ""]
    if layout.leaps:
        out.append(f"static const arena_leap {upper}_LEAPS[] = {{")
        for edge, there, speed, run in layout.leaps:
            out.append(f"    {{{numbers(edge)}, {numbers(there)}, {number(speed)}, {number(run)}}},")
        out += ["};", ""]
    path = ROOT / "app" / "src" / "sim" / f"arena_{layout.name}.inc"
    path.write_text("\n".join(out))
    print(f"{path.relative_to(ROOT)}: {len(layout.pieces)} pieces, {len(layout.props)} props")
