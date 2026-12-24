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
            "tonemapping": "aces", "exposure": -0.25, "bloom": True, "bloom_threshold": 1.6, "bloom_knee": 0.5,
            "bloom_intensity": 0.16, "bloom_scatter": 0.72,
            "atmosphere": {
                # Real shafts of light, as far as they are seen, and plain haze behind.
                "mode": "volumetric", "color": floats((0.560, 0.620, 0.680)), "density": 0.0042,
                "base_height": -14.0, "height_falloff": 0.022,
                "scattering_anisotropy": 0.60, "volumetric_distance": 90.0, "volumetric_temporal": True,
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
    scene.sun(SUN_YAW, SUN_UP, (1.0, 0.68, 0.38), 11.0, resolution=2048, max_distance=90.0, cascade_count=2,
              cascade_split_lambda=0.75)
