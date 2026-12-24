"""Everything the game shows, written as the bundle it loads.

    blender -b --python-exit-code 1 --python tools/art/carcade.py -- media/live/bundle

Needs the sky (bake_sky.sh) and the surfaces (textures.py) made first.
"""

import pathlib
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).parent))

import coach  # noqa: E402
import comet  # noqa: E402
import golden_hour  # noqa: E402
import kit  # noqa: E402
import marlin  # noqa: E402
import pier  # noqa: E402
import repo  # noqa: E402
import shaders  # noqa: E402
import things  # noqa: E402
import zest  # noqa: E402
from bundle import Mesh, Scene  # noqa: E402

TEXTURES = pathlib.Path(__file__).parent / "../../media/original/textures"
CARS = (marlin, zest, repo, comet)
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
    """Every car: four in their seats' paint, a burnt one, a wheel, and the turbo's flames."""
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
        for seat in range(4):
            name = f"car_{kind}_{seat + 1}"
            scene.group(name, template=True)
            # The four liveries fit every car: each says how they lie on it (LAY).
            scene.mesh("paint", art["paint"], group=name, metallic=1.0, roughness=1.0, normal_scale=0.8,
                       base_color_texture=picture(scene, f"livery_{seat + 1}_color", "albedo"),
                       normal_texture=picture(scene, "livery_normal", "normal"),
                       metallic_roughness_texture=picture(scene, "livery_surface", "metallic_roughness"),
                       occlusion_texture=picture(scene, "livery_surface", "metallic_roughness"),
                       extensions={"clearcoat": {"factor": 1.0, "roughness_factor": 0.05}})
            for part, look in parts.items():
                if part in art.surfaces:
                    scene.mesh(part, art[part], group=name, **look)
        scene.mesh(f"wreck_{kind}", coach.wreck(art), roughness=0.9, template=True)
        wheel = model.wheel()
        scene.group(f"wheel_{kind}", template=True)
        scene.mesh("tyre", wheel["tyre"], group=f"wheel_{kind}", roughness=0.86)
        scene.mesh("rim", wheel["metal"], group=f"wheel_{kind}", metallic=1.0, roughness=0.3)
        scene.mesh(f"fx_turbo_{kind}", things.turbo(model.PIPES, **getattr(model, "FLAMES", {})), template=True, **glow(9.0))
        for name, one in (("car", art), ("wheel", wheel)):
            print(kind, name, sum(len(m.indices) // 3 for m in one.surfaces.values()), "triangles")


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


def main(folder):
    start = time.time()
    scene = Scene("scene", golden_hour.settings())
    golden_hour.light(scene)
    shader = shaders.add(scene)
    art, far = pier.build()
    solid = {name: mesh for name, mesh in art.surfaces.items() if name != "glow"}
    distant = {name: mesh for name, mesh in far.surfaces.items() if name != "glow"}
    print("shading", sum(len(m.positions) for m in [*solid.values(), *distant.values()]), "corners")
    kit.occlude([*solid.values(), *distant.values()])

    scene.mesh("pier_planks", solid["planks"], **surface(scene, "planks", 4.0, 0.9))
    scene.mesh("pier_concrete", solid["concrete"], **surface(scene, "concrete", 5.0, 0.8))
    scene.mesh("pier_paint", solid["paint"], **surface(scene, "paint", 3.0, 0.6, worn=False))
    matte = Mesh()
    for name in MATTE:
        if name in solid:
            matte.add(solid[name])
    scene.mesh("pier_matte", matte, roughness=0.92)
    shore = Mesh()
    for mesh in distant.values():
        shore.add(mesh)
    scene.mesh("shore", shore, roughness=0.92)
    scene.mesh("shore_glow", far["glow"], shader=shader["glow"], uniforms={"strength": ("f32", 4.0)}, shadow=False)
    scene.mesh("pier_gloss", solid["gloss"].add(solid.get("glass", Mesh())), roughness=0.16)
    scene.mesh("pier_glow", art["glow"], shader=shader["glow"], uniforms={"strength": ("f32", 4.0)}, shadow=False)
    scene.mesh("pier_rubber", pier.old_rubber(), shader=shader["skid"], uniforms={"age": ("f32", 0.35)}, shadow=False)
    scene.mesh("sea", kit.grid((-1400, pier.SEA, 1400), (2800, 0, 0), (0, 0, -2800), 2, 2), shader=shader["sea"], shadow=False)

    cars(scene, shader)
    things.add(scene, shader, lambda name, metres, normal=1.0: surface(scene, name, metres, normal, worn=False))
    wheel(scene, shader)
    carousel(scene)
    scene.camera((0, 6, -60), 0, -10)
    scene.write(folder)
    print(f"took {time.time() - start:.0f} s")


if __name__ == "__main__":
    after = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if len(after) != 1:
        sys.exit(__doc__)
    main(after[0])
