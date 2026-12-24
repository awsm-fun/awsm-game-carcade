"""The Drydock's light: a low sun behind white haze, which swallows whatever is far
away. The sky's files come from `bake_sky.sh white`.
"""

from bundle import floats
from golden_hour import SKY
from white_sky import SUN_UP, SUN_YAW

SMOKE = (0.200, 0.215, 0.230), (0.900, 0.860, 0.800)  # its dark and its light side


def settings():
    return {
        "shadows": {
            "sscs_enabled": True, "sscs_step_count": 12, "sscs_step_world": 0.03, "sscs_thickness": 0.08,
            "atlas_size": 4096, "evsm_atlas_size": 1024,
        },
        "post_process": {
            "tonemapping": "aces", "exposure": -0.10, "bloom": True, "bloom_threshold": 1.6, "bloom_knee": 0.5,
            "bloom_intensity": 0.16, "bloom_scatter": 0.72,
            "atmosphere": {
                "mode": "fog", "color": floats((0.800, 0.800, 0.780)), "density": 0.0075,
                "base_height": -14.0, "height_falloff": 0.030,
            },
            "ssr": {
                "enabled": True, "intensity": 0.7, "max_distance": 40.0, "thickness": 0.6, "max_steps": 24,
                "spread_cutoff": 0.45, "edge_fade": 0.08, "resolution_scale": 0.5,
            },
        },
    }


def light(scene):
    ktx = lambda name: {"ktx": {"asset_id": scene.file(name, SKY / f"{name}.ktx2")}}
    scene.settings["environment"] = {
        "skybox": ktx("white_sky_small"), "specular": ktx("white_reflections"), "irradiance": ktx("white_light"),
    }
    scene.sun(SUN_YAW, SUN_UP, (1.0, 0.84, 0.64), 3.6, resolution=2048, max_distance=80.0, cascade_count=1)
