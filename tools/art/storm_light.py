"""Gladeport's light. For now it borrows the Drydock's sky, darker: a low sun under a
storm that is coming in.
"""

from bundle import floats
from golden_hour import SKY

SMOKE = (0.090, 0.095, 0.090), (0.420, 0.370, 0.270)  # its dark and its light side


def settings():
    return {
        "shadows": {
            "sscs_enabled": True, "sscs_step_count": 12, "sscs_step_world": 0.03, "sscs_thickness": 0.08,
            "atlas_size": 4096, "evsm_atlas_size": 1024,
        },
        "post_process": {
            "tonemapping": "aces", "exposure": -1.1, "bloom": True, "bloom_threshold": 1.2, "bloom_knee": 0.5,
            "bloom_intensity": 0.2, "bloom_scatter": 0.72,
            "atmosphere": {
                "mode": "fog", "color": floats((0.330, 0.350, 0.300)), "density": 0.0035,
                "base_height": -5.0, "height_falloff": 0.040,
            },
        },
    }


def light(scene):
    ktx = lambda name: {"ktx": {"asset_id": scene.file(name, SKY / f"{name}.ktx2")}}
    scene.settings["environment"] = {
        "skybox": ktx("white_sky_small"), "specular": ktx("white_reflections"), "irradiance": ktx("white_light"),
    }
    scene.sun(-70, 16, (1.0, 0.70, 0.36), 14.0, resolution=2048, max_distance=90.0, cascade_count=2,
              cascade_split_lambda=0.75)
