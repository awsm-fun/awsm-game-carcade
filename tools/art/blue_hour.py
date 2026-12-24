"""Neon Mile's light: what the sky still gives, the signs, and how the picture is
finished. The sky's files come from `bake_sky.sh blue`.
"""

from bundle import floats
from golden_hour import SKY

SMOKE = (0.045, 0.055, 0.120), (0.300, 0.200, 0.300)  # its dark and its light side


def settings():
    return {
        "shadows": {
            "sscs_enabled": True, "sscs_step_count": 12, "sscs_step_world": 0.03, "sscs_thickness": 0.08,
            "atlas_size": 4096, "evsm_atlas_size": 1024,
        },
        "post_process": {
            "tonemapping": "aces", "exposure": 0.45, "bloom": True, "bloom_threshold": 0.85, "bloom_knee": 0.5,
            "bloom_intensity": 0.34, "bloom_scatter": 0.72,
            "atmosphere": {
                "mode": "fog", "color": floats((0.105, 0.085, 0.190)), "density": 0.0030,
                "base_height": -5.0, "height_falloff": 0.060,
            },
            "ssr": {
                "enabled": True, "intensity": 1.0, "max_distance": 60.0, "thickness": 0.6, "max_steps": 32,
                "spread_cutoff": 0.45, "edge_fade": 0.08, "resolution_scale": 0.5,
            },
        },
    }


def light(scene, lamps):
    """`lamps`: (position, colour, strength, how far) for everything that throws light."""
    ktx = lambda name: {"ktx": {"asset_id": scene.file(name, SKY / f"{name}.ktx2")}}
    scene.settings["environment"] = {
        "skybox": ktx("blue_sky_small"), "specular": ktx("blue_reflections"), "irradiance": ktx("blue_light"),
    }
    # The west still throws soft shadows, long enough to keep the cars on the ground.
    scene.sun(-78, 34, (0.78, 0.60, 1.0), 0.85, resolution=2048, max_distance=80.0, cascade_count=2, cascade_split_lambda=0.75)
    for i, (position, color, strength, reach) in enumerate(lamps):
        scene.lamp(f"lamp_{i}", position, color, strength * 1.5, reach)
