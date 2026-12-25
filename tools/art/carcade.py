"""Everything the game shows, written as the bundle it loads.

    blender -b --python-exit-code 1 --python tools/art/carcade.py -- media/live/bundle [scene ...]

One scene file for each arena, or only for those named, and what they share once.
Needs the skies (bake_sky.sh) and the surfaces (textures.py) made first.
"""

import pathlib
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).parent))

import airfield  # noqa: E402
import blue_hour  # noqa: E402
import claw  # noqa: E402
import coach  # noqa: E402
import comet  # noqa: E402
import golden_hour  # noqa: E402
import kahuna  # noqa: E402
import kit  # noqa: E402
import lift  # noqa: E402
import marlin  # noqa: E402
import mulch  # noqa: E402
import pier  # noqa: E402
import port  # noqa: E402
import repo  # noqa: E402
import riptide  # noqa: E402
import runaway  # noqa: E402
import shaders  # noqa: E402
import storm_light  # noqa: E402
import stretch  # noqa: E402
import strip  # noqa: E402
import swamp  # noqa: E402
import things  # noqa: E402
import white_haze  # noqa: E402
import zest  # noqa: E402
from bundle import Mesh, Scene  # noqa: E402

TEXTURES = pathlib.Path(__file__).parent / "../../media/original/textures"
CARS = (marlin, zest, repo, comet, kahuna, riptide, stretch, mulch)
MATTE = ("plain", "cloth", "leaves", "bark", "sand", "rubber")


def surface(scene, name, metres, normal=1.0, worn=True, wet=1.0):
    """The renderer's material for one of textures.py's surfaces, `metres` wide."""

    def use(file, kind, size=metres):
        return {"asset": scene.texture(TEXTURES / f"{file}.ktx2", kind), "transform": {"scale": [1 / size, 1 / size]},
                "sampler": {"anisotropy": 8}}

    material = {
        "metallic": 1.0, "roughness": 1.0, "normal_scale": normal,
        "base_color_texture": use(f"{name}_color", "albedo"),
        "normal_texture": use(f"{name}_normal", "normal"),
        "metallic_roughness_texture": use(f"{name}_surface", "metallic_roughness"),
        "occlusion_texture": use(f"{name}_surface", "metallic_roughness"),
    }
    if worn:
        material["extensions"] = {"secondary_maps": {
            "base_color_tex": use("weather_color", "metallic_roughness", 36.0), "base_color_strength": 0.9,
            "metallic_roughness_tex": use("weather_surface", "metallic_roughness", 36.0), "metallic_roughness_strength": wet,
        }}
    return material


def picture(scene, name, kind):
    return {"asset": scene.texture(TEXTURES / f"{name}.ktx2", kind), "sampler": {"anisotropy": 8}}


def cars(scene, shader):
    """Every car: whole and beaten in the four seats' paint, its fittings, a burnt one, a
    wheel, and the turbo's flames."""
    glow = lambda strength: {"shader": shader["glow"], "uniforms": {"strength": ("f32", strength)}, "shadow": False}
    parts = {
        "trim": {"roughness": 0.55},
        "metal": {"metallic": 1.0, "roughness": 0.24},
        "glass": {"base": (0.012, 0.016, 0.022), "roughness": 0.05},
        "lamp": glow(5.0), "tail": glow(1.7),
        "rust": surface(scene, "paint", 1.6, 0.8, worn=False),
    }
    for model in CARS:
        kind = model.__name__
        art = coach.finish(model.car(), getattr(model, "LAY", None))
        for state, body in (("car", art), ("beaten", coach.beaten(art))):
            for seat in range(4):
                name = f"{state}_{kind}_{seat + 1}"
                scene.group(name, template=True)
                # The four liveries fit every car: each says how they lie on it (LAY).
                scene.mesh("paint", body["paint"], group=name, metallic=1.0, roughness=1.0, normal_scale=0.8,
                           base_color_texture=picture(scene, f"livery_{seat + 1}_color", "albedo"),
                           normal_texture=picture(scene, "livery_normal", "normal"),
                           metallic_roughness_texture=picture(scene, "livery_surface", "metallic_roughness"),
                           occlusion_texture=picture(scene, "livery_surface", "metallic_roughness"),
                           extensions={"clearcoat": {"factor": 1.0, "roughness_factor": 0.05}})
                for part in ("glass", "lamp", "tail"):
                    if part in body.surfaces:
                        scene.mesh(part, body[part], group=name, **parts[part])
        # What never dents is one node for all of these.
        scene.group(f"fittings_{kind}", template=True)
        for part in ("trim", "metal", "rust"):
            if part in art.surfaces:
                scene.mesh(part, art[part], group=f"fittings_{kind}", **parts[part])
        wreck = coach.wreck(art)
        if hasattr(model, "COARSE"):
            wreck = coach.coarse(wreck, model.COARSE)
        scene.mesh(f"wreck_{kind}", wreck, roughness=0.9, template=True)
        wheel = model.wheel()
        scene.group(f"wheel_{kind}", template=True)
        scene.mesh("tyre", wheel["tyre"], group=f"wheel_{kind}", roughness=0.86)
        scene.mesh("rim", wheel["metal"], group=f"wheel_{kind}", metallic=1.0, roughness=0.3)
        scene.mesh(f"fx_turbo_{kind}", things.turbo(model.PIPES, **getattr(model, "FLAMES", {})), template=True, **glow(9.0))
        for name, one in (("car", art), ("wheel", wheel)):
            print(kind, name, sum(len(m.indices) // 3 for m in one.surfaces.values()), "triangles")

    # What comes off when they are hit hard.
    for seat, (base, *_) in enumerate(coach.livery.SEATS):
        scene.mesh(f"bit_panel_{seat + 1}", coach.panel(base), template=True, roughness=0.35, double_sided=True)
    scene.mesh("bit_bumper", coach.bumper(), template=True, metallic=1.0, roughness=0.3)

    for name, art in (("lid_stretch", stretch.lid()), ("jaw_mulch", mulch.jaw())):
        scene.group(name, template=True)
        for part, mesh in art.surfaces.items():
            scene.mesh(part, mesh, group=name, **parts[part])


def wheel(scene, shader):
    """The part of the Ferris wheel that turns, and what hangs from it."""
    for name, art in (("ferris_wheel", pier.wheel_turning()), ("gondola", pier.gondola())):
        scene.group(name, template=True)
        scene.mesh("paint", art["paint"], group=name, **surface(scene, "paint", 3.0, 0.6, worn=False))
        scene.mesh("glow", art["glow"], group=name, shader=shader["glow"], uniforms={"strength": ("f32", 4.0)}, shadow=False)


def carousel(scene):
    """The horses. The rest of the carousel stands still, and is part of the pier."""
    art = pier.carousel_turning()
    kit.occlude(art.surfaces.values(), reach=1.0, rays=24, floor=0.4)
    scene.mesh("carousel", art["paint"], template=True, roughness=0.30, extensions={"clearcoat": {"factor": 1.0, "roughness_factor": 0.12}})


def boss(scene, shader):
    """The claw over the pier, in its parts."""
    looks = {"paint": surface(scene, "paint", 3.0, 0.6, worn=False), "metal": {"metallic": 1.0, "roughness": 0.22},
             "glow": glowing(shader), "hot": glowing(shader, 5.0)}
    for name, art in (("claw_gantry", claw.gantry()), ("claw_trolley", claw.trolley()), ("claw_pole", claw.pole()),
                      ("claw_finger", claw.finger()), ("claw_button", claw.button())):
        scene.group(name, template=True)
        for part, mesh in art.surfaces.items():
            scene.mesh(part, mesh, group=name, **(glowing(shader, 1.6) if name == "claw_button" and part == "glow" else looks[part]))
    for name, red in (("claw_ring", False), ("claw_aim", True)):
        scene.mesh(name, claw.ring(red), template=True, **glowing(shader, 3.0 if red else 2.6))


def match(scene, shader, smoke=None, cover=0.0):
    """What every arena needs: cars, and what flies, lies about and burns."""
    cars(scene, shader)
    things.add(scene, shader, lambda name, metres, normal=1.0: surface(scene, name, metres, normal, worn=False), smoke, cover)


def together(surfaces, names):
    mesh = Mesh()
    for name in names:
        if name in surfaces:
            mesh.add(surfaces[name])
    return mesh


def solid(art):
    return {name: mesh for name, mesh in art.surfaces.items() if name != "glow"}


def shaded(*arts, floor=0.32):
    meshes = [mesh for art in arts for mesh in solid(art).values()]
    print("shading", sum(len(m.positions) for m in meshes), "corners")
    kit.occlude(meshes, floor=floor)


def vivid(mesh, power=1.8):
    """Deeper colours for lamps one sees by night: bright pale ones come out white."""
    mesh.colors = [tuple(max(c) * (v / max(max(c), 1e-6)) ** power for v in c) for c in mesh.colors]
    return mesh


def glowing(shader, strength=4.0):
    return {"shader": shader["glow"], "uniforms": {"strength": ("f32", strength)}, "shadow": False}


def boardwalk():
    scene = Scene("scene", golden_hour.settings())
    golden_hour.light(scene)
    shader = shaders.add(scene)
    art, far = pier.build()
    claw.rails(art)
    shaded(art, far)
    near, distant = solid(art), solid(far)

    scene.mesh("pier_planks", near["planks"], **surface(scene, "planks", 4.0, 0.9))
    scene.mesh("pier_concrete", near["concrete"], **surface(scene, "concrete", 5.0, 0.8))
    scene.mesh("pier_paint", near["paint"], **surface(scene, "paint", 3.0, 0.6, worn=False))
    scene.mesh("pier_matte", together(near, MATTE), roughness=0.92)
    scene.mesh("shore", together(distant, distant), roughness=0.92)
    scene.mesh("shore_glow", far["glow"], **glowing(shader))
    scene.mesh("pier_gloss", near["gloss"].add(near.get("glass", Mesh())), roughness=0.16)
    scene.mesh("pier_glow", art["glow"], **glowing(shader))
    scene.mesh("pier_rubber", pier.old_rubber(), shader=shader["skid"], uniforms={"age": ("f32", 0.35)}, shadow=False)
    scene.mesh("sea", kit.grid((-1400, pier.SEA, 1400), (2800, 0, 0), (0, 0, -2800), 2, 2), shader=shader["sea"], shadow=False)

    match(scene, shader)
    wheel(scene, shader)
    carousel(scene)
    boss(scene, shader)
    scene.camera((0, 6, -60), 0, -10)
    return scene


def neon_mile():
    scene = Scene("neon_mile", blue_hour.settings())
    shader = shaders.add(scene)
    made = strip.Strip()
    blue_hour.light(scene, made.lamps)
    shaded(made.art, made.far)
    near, distant = solid(made.art), solid(made.far)

    # Wet: everything flat mirrors a little, and the puddles a lot.
    scene.mesh("mile_asphalt", near["asphalt"], **{**surface(scene, "asphalt", 6.0, 0.55), "roughness": 0.80})
    scene.mesh("mile_concrete", near["concrete"], **{**surface(scene, "concrete", 5.0, 0.6), "roughness": 0.72})
    scene.mesh("mile_plaster", near["plaster"], **surface(scene, "concrete", 5.0, 0.5, worn=False))
    scene.mesh("mile_planks", near["planks"], **{**surface(scene, "planks", 4.0, 0.8), "roughness": 0.70})
    scene.mesh("mile_paint", near["paint"], **surface(scene, "paint", 3.0, 0.5, worn=False))
    scene.mesh("mile_metal", near["metal"], metallic=1.0, roughness=0.26)
    scene.mesh("mile_gloss", near["gloss"].add(near["glass"]), roughness=0.10)
    scene.mesh("mile_matte", together(near, MATTE), roughness=0.85)
    scene.mesh("mile_glow", vivid(made.art["glow"]), **glowing(shader, 1.7))
    scene.mesh("mile_town", together(distant, distant), roughness=0.92, shadow=False)
    scene.mesh("mile_town_glow", vivid(made.far["glow"]), **glowing(shader, 1.7))
    canal, sea = strip.CANAL, strip.WATER
    scene.mesh("canal", kit.grid((canal[0], sea, strip.EDGE_Z), (canal[1] - canal[0], 0, 0), (0, 0, -2 * strip.EDGE_Z), 2, 16), shader=shader["sea"], shadow=False)

    for name, art, strength in (("tram", strip.tram(), 2.2), ("tram_gate", strip.gate(), 0.0), ("tram_signals", strip.signals(made.masts), 6.0),
                                ("runaway", runaway.body(), 2.2), ("runaway_target", runaway.target(), 1.6)):
        scene.group(name, template=True)
        for part, mesh in art.surfaces.items():
            look = {"gloss": {"roughness": 0.16, "extensions": {"clearcoat": {"factor": 1.0, "roughness_factor": 0.06}}},
                    "metal": {"metallic": 1.0, "roughness": 0.35}, "paint": {"roughness": 0.5}, "plain": {"roughness": 0.9},
                    "glow": glowing(shader, strength), "hot": glowing(shader, 5.0)}[part]
            scene.mesh(part, vivid(mesh) if part in ("glow", "hot") else mesh, group=name, **look)
    for name, red in (("runaway_looks", False), ("runaway_lane", True)):
        scene.mesh(name, runaway.lane(red), template=True, **glowing(shader, 3.0 if red else 2.6))

    match(scene, shader, blue_hour.SMOKE)
    scene.camera((-60, 6, -8), 90, -8)
    return scene


def drydock():
    scene = Scene("drydock", white_haze.settings())
    white_haze.light(scene)
    shader = shaders.add(scene)
    art, far = port.build(), port.far_away()
    shaded(art, floor=0.22)
    near, distant = solid(art), solid(far)

    # Damp from the haze: the asphalt mirrors the white sky.
    scene.mesh("dock_asphalt", near["asphalt"], **{**surface(scene, "asphalt", 6.0, 0.55), "roughness": 0.85})
    scene.mesh("dock_concrete", near["concrete"], **surface(scene, "concrete", 5.0, 0.8))
    scene.mesh("dock_boxes", near["ribbed"], **surface(scene, "ribbed", port.BOX, 1.0, worn=False))
    scene.mesh("dock_steel", near["steel"], **surface(scene, "paint", 3.0, 0.5, worn=False))
    scene.mesh("dock_paint", near["paint"], **surface(scene, "paint", 3.0, 0.3, worn=False))
    scene.mesh("dock_metal", near["metal"], metallic=1.0, roughness=0.4)
    scene.mesh("dock_glass", near["glass"], roughness=0.08)
    scene.mesh("dock_matte", together(near, MATTE), roughness=0.9)
    scene.mesh("dock_glow", art["glow"].add(near["lit"]), **glowing(shader, 1.6))
    scene.mesh("dock_rubber", port.old_rubber(), shader=shader["skid"], uniforms={"age": ("f32", 0.35)}, shadow=False)
    scene.mesh("dock_lamplight", port.lamplight(), shader=shader["beam"], uniforms={"close": ("f32", 1.0), "wall": ("f32", 1.0)}, shadow=False)
    scene.mesh("harbour", together(distant, distant), roughness=1.0, shadow=False)

    for name, part in (("crane_bridge", port.bridge()), ("crane_trolley", port.trolley()), ("crane_cabin", port.cabin()), ("crane_magnet", port.magnet())):
        scene.group(name, template=True)
        for kind, mesh in part.surfaces.items():
            look = {"steel": surface(scene, "paint", 3.0, 0.5, worn=False), "paint": {"roughness": 0.5}, "glass": {"roughness": 0.08},
                    "lamp": {"shader": shader["alive"], "uniforms": {"lamp": ("f32", 14.0)}, "shadow": False}}[kind]
            scene.mesh(kind, mesh, group=name, **look)
    scene.mesh("pull", port.pull(), group="crane_magnet", shader=shader["beam"], uniforms={"strength": ("f32", 1.5), "cover": ("f32", 0.35), "close": ("f32", 1.0)}, shadow=False)
    scene.mesh("crane_cables", port.cables(), template=True, shader=shader["rope"], uniforms={"whole": ("f32", port.CABLE), "long": ("f32", port.CABLE)})
    # Light on the ground, and a curtain of it that one sees over other cars.
    scene.group("crane_mark", template=True)
    scene.mesh("paint", port.mark(), group="crane_mark", **glowing(shader))
    scene.mesh("curtain", port.curtain(), group="crane_mark", shader=shader["beam"], uniforms={"cover": ("f32", 0.5)}, shadow=False)

    # Its boss: a cab for that crane, and a light that goes where it wants.
    scene.group("lift_cab", template=True)
    for kind, mesh in lift.cab().surfaces.items():
        look = glowing(shader, 1.8) if kind == "glow" else surface(scene, "paint", 3.0, 0.5, worn=False)
        scene.mesh(kind, mesh, group="lift_cab", **look)
    scene.mesh("lift_shutter", lift.shutter(), template=True, metallic=0.0, roughness=0.8)
    scene.mesh("lift_lamp", lift.lamp(), template=True, **glowing(shader, 5.0))
    for name, red in (("lift_light", False), ("lift_aim", True)):
        scene.group(name, template=True)
        scene.mesh("ring", claw.ring(red), group=name, **glowing(shader, 3.0 if red else 2.6))
        scene.mesh("curtain", lift.curtain(red), group=name, shader=shader["beam"], uniforms={"cover": ("f32", 0.5)}, shadow=False)

    for i, (x, y, z) in enumerate(port.GULLS):
        scene.mesh(f"gulls_{i + 1}", port.gulls(i), shader=shader["alive"], shadow=False, position=(x, y, z))
    for name, mesh, (x, y, z), yaw in port.flags():
        scene.mesh(name, mesh, shader=shader["alive"], uniforms={"flag": ("f32", 1.0)}, shadow=False, position=(x, y, z), rotation=kit.quat(yaw))
    vapour = {"dark_side": things.color3(0.55, 0.58, 0.62), "light_side": things.color3(1.05, 0.95, 0.82), "tint": things.color3(1, 1, 1)}
    for i, ((x, y, z), yaw, size) in enumerate(port.STEAM):
        scene.mesh(f"steam_{i + 1}", things.particles(9, 0.5 * size, 60 + i, up=1.0), shader=shader["fx"], shadow=False, position=(x, y, z), rotation=kit.quat(yaw),
                   uniforms={**vapour, **{k: ("f32", v) for k, v in dict(loops=0.10, burst=0.8, rise=9.0 * size, drift=7.0 * size, size=0.6 * size, size_end=4.2 * size, alpha=0.55).items()}})

    match(scene, shader, white_haze.SMOKE, 0.75)
    scene.camera((-60, 6, -8), 90, -8)
    return scene


def airport():
    scene = Scene("gladeport", storm_light.settings())
    storm_light.light(scene)
    shader = shaders.add(scene) | shaders.add_weather(scene)
    art, (far, leaves) = airfield.build(), airfield.far_away()
    shaded(art, floor=0.25)
    near = solid(art)

    # Wet from the rain, but not so much that a car's paint is lost in it.
    scene.mesh("field_asphalt", near["asphalt"], **{**surface(scene, "asphalt", 6.0, 0.6), "roughness": 0.70})
    scene.mesh("field_concrete", near["concrete"], **{**surface(scene, "concrete", 5.0, 0.9), "roughness": 0.80})
    # Half of the wall never sees the sun: what the wet ground throws back lights it.
    scene.mesh("field_wall", near["wall"], emissive=(0.013, 0.014, 0.012), **{**surface(scene, "concrete", 5.0, 0.9), "roughness": 0.85})
    scene.mesh("field_letters", near["letters"], emissive=(0.10, 0.10, 0.085), roughness=0.8)
    scene.mesh("field_plaster", near["plaster"], **surface(scene, "concrete", 6.0, 0.5))
    scene.mesh("field_ribbed", near["ribbed"], **surface(scene, "ribbed", 2.6, 1.0))
    scene.mesh("field_steel", near["steel"], **surface(scene, "paint", 3.0, 0.5, worn=False))
    scene.mesh("field_paint", near["paint"], **surface(scene, "paint", 3.0, 0.3))
    scene.mesh("field_skin", near["skin"], metallic=0.85, roughness=0.36)
    scene.mesh("field_metal", near["metal"], metallic=1.0, roughness=0.4)
    scene.mesh("field_glass", near["glass"], roughness=0.08)
    scene.mesh("field_earth", near["earth"], **{**surface(scene, "asphalt", 4.0, 1.6, wet=0.5), "roughness": 0.95})
    scene.mesh("field_matte", together(near, MATTE), roughness=0.92)
    scene.mesh("field_lit", near["lit"], **glowing(shader, 1.3))
    scene.mesh("field_glow", art["glow"], **glowing(shader, 2.6))
    scene.mesh("field_lamp", near["lamp"], shader=shader["alive"], uniforms={"lamp": ("f32", 14.0)}, shadow=False)
    scene.mesh("field_rubber", airfield.old_rubber(), shader=shader["skid"], uniforms={"age": ("f32", 0.35)}, shadow=False)
    scene.mesh("swamp", together(far.surfaces, ("plain",)), roughness=1.0, shadow=False)
    scene.mesh("far_lights", far["glow"], **glowing(shader, 5.0))
    scene.mesh("mud", airfield.mud(), shader=shader["mud"], shadow=False)
    reeds = airfield.reeds()
    swamp.thicket(leaves, reeds)
    scene.mesh("reeds", reeds, shader=shader["reeds"], shadow=False)
    scene.mesh("leaves", swamp.snapped(leaves, 64), shader=shader["leaves"], shadow=False)

    scene.mesh("rain", airfield.rain(), template=True, shader=shader["rain"], shadow=False)
    scene.mesh("windsock", airfield.sock(), template=True, roughness=0.8)
    for name, part in (("mud_jaws", airfield.jaws()), ("mud_eyes", airfield.eyes())):
        scene.group(name, template=True)
        for kind, mesh in part.surfaces.items():
            scene.mesh(kind, mesh, group=name, **(glowing(shader, 5.0) if kind == "glow" else {"roughness": 0.30}))
    things.effects(scene, shader, airfield.EFFECTS, storm_light.SMOKE)

    match(scene, shader, storm_light.SMOKE)
    scene.camera((30, 6, -50), -20, -8)
    return scene


SCENES = {"scene": boardwalk, "neon_mile": neon_mile, "drydock": drydock, "gladeport": airport}


def main(folder, names):
    for name in names or SCENES:
        start = time.time()
        SCENES[name]().write(folder)
        print(f"{name} took {time.time() - start:.0f} s")


if __name__ == "__main__":
    after = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if not after or any(name not in SCENES for name in after[1:]):
        sys.exit(__doc__)
    main(after[0], after[1:])
