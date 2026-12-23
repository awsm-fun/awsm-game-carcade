"""The Boardwalk's light: sun, sky, haze and how the picture is finished.

The sky's files come from bake_sky.sh, and sky.py says where the sun stands.
"""

import pathlib

from bundle import floats

SKY = pathlib.Path(__file__).parent / "../../media/original/sky"
SUN_YAW, SUN_UP = 38.0, 15.0  # as in sky.py


def settings():
    return {
        "shadows": {
            "sscs_enabled": True, "sscs_step_count": 16, "sscs_step_world": 0.03, "sscs_thickness": 0.08,
            "atlas_size": 4096, "evsm_atlas_size": 1024,
        },
        "post_process": {
            "tonemapping": "aces", "exposure": -0.45, "bloom": True, "bloom_threshold": 1.4, "bloom_knee": 0.5,
            "bloom_intensity": 0.22, "bloom_scatter": 0.7,
            "atmosphere": {
                "mode": "fog", "color": floats((0.62, 0.42, 0.40)), "density": 0.0024,
                "base_height": -8.0, "height_falloff": 0.085,
            },
            "ssr": {
                "enabled": True, "intensity": 0.9, "max_distance": 60.0, "thickness": 0.6, "max_steps": 48,
                "spread_cutoff": 0.45, "edge_fade": 0.08, "resolution_scale": 0.5,
            },
        },
    }


def light(scene):
    ktx = lambda name: {"ktx": {"asset_id": scene.file(name, SKY / f"{name}.ktx2")}}
    scene.settings["environment"] = {
        # A small sky first; the sharp one follows while you play.
        "skybox": ktx("sky_small"), "specular": ktx("reflections"), "irradiance": ktx("light"),
        "stream": {"skybox": [scene.file("sky", SKY / "sky.ktx2")]},
    }
    scene.sun(SUN_YAW, SUN_UP, (1.0, 0.62, 0.32), 10.5, resolution=2048, max_distance=150.0, cascade_count=3,
              cascade_split_lambda=0.75)
