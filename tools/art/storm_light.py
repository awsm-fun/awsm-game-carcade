"""Gladeport's light: the last of the sun, straight down the runway, under a storm that is
nearly here. The sky's files come from `bake_sky.sh storm`.
"""

from bundle import floats
from golden_hour import SKY
from storm_sky import SUN_UP, SUN_YAW

SMOKE = (0.075, 0.085, 0.080), (0.520, 0.390, 0.240)  # its dark and its light side


def settings():
    return {
        "shadows": {
            "sscs_enabled": True, "sscs_step_count": 12, "sscs_step_world": 0.03, "sscs_thickness": 0.08,
            "atlas_size": 4096, "evsm_atlas_size": 1024,
        },
        "post_process": {
            "tonemapping": "aces", "exposure": 0.55, "bloom": True, "bloom_threshold": 1.4, "bloom_knee": 0.5,
            "bloom_intensity": 0.18, "bloom_scatter": 0.72,
            "atmosphere": {
                "mode": "fog", "color": floats((0.072, 0.098, 0.080)), "density": 0.0052,
                "base_height": -4.0, "height_falloff": 0.035,
            },
            "ssr": {
                "enabled": True, "intensity": 0.8, "max_distance": 40.0, "thickness": 0.6, "max_steps": 24,
                "spread_cutoff": 0.45, "edge_fade": 0.08, "resolution_scale": 0.5,
            },
        },
    }


def light(scene):
    ktx = lambda name: {"ktx": {"asset_id": scene.file(name, SKY / f"{name}.ktx2")}}
    scene.settings["environment"] = {
        "skybox": ktx("storm_sky"), "specular": ktx("storm_reflections"), "irradiance": ktx("storm_light"),
    }
    scene.sun(SUN_YAW, SUN_UP, (1.0, 0.60, 0.26), 9.0, resolution=2048, max_distance=90.0, cascade_count=2,
              cascade_split_lambda=0.75)
    # The lightning. Until it flashes, a little of it is the sky's own light: without that,
    # nobody sees in the shade where one can drive. As in storm_view.c.
    scene.sun(40, 62, (0.72, 0.84, 1.0), 2.6, name="flash", cast=False)
