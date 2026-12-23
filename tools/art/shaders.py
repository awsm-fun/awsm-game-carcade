"""Materials written as shaders: lamps and signs, and the sea."""

# A light you look into. Its colour comes from the mesh.
GLOW = """
let c = material_vertex_color(input, 0u).rgb;
return OpaqueShadingOutput(c * input.material.strength, 1.0);
"""

# Waves are sines that bend each other, so no pattern shows. Far away they turn
# into roughness instead of flicker.
SEA = """
let globals = frame_globals_from_raw(frame_globals_raw);
let t = globals.time;
let p = input.world_position.xz;
let v = input.surface_to_camera;
let away = length(camera_from_raw(camera_raw).position - input.world_position);
var slope = vec2<f32>(0.0);
var bend = vec2<f32>(0.0);
var frequency = 0.16;
var strength = 0.085;
var angle = 0.9;
var crest = 0.0;
for (var i = 0; i < 11; i = i + 1) {
    let direction = vec2<f32>(sin(angle), cos(angle));
    let seen = exp(-away * frequency * 0.0055);
    let phase = dot(direction, p + bend) * frequency + t * sqrt(9.8 * frequency) * 0.8;
    let wave = exp(sin(phase) - 1.0);
    let steep = wave * cos(phase);
    slope += direction * steep * strength * seen;
    crest += wave * strength * seen;
    bend -= direction * steep * 0.9 / frequency * 0.35;
    frequency *= 1.52;
    strength *= 0.93;
    angle += 2.17;
}
let n = normalize(vec3<f32>(-slope.x, 1.0, -slope.y));
let rough = clamp(0.06 + 0.22 * (1.0 - exp(-away * 0.004)), 0.05, 0.4);
let facing = max(dot(n, v), 0.02);
let fresnel = 0.02 + 0.98 * pow(1.0 - facing, 5.0) / (1.0 + 2.2 * rough);
var bounce = reflect(-v, n);
bounce.y = abs(bounce.y);
let sky = sample_ibl_specular(bounce, rough);
let deep = input.material.deep;
var water = deep * (0.55 + 0.45 * sample_ibl_diffuse(vec3<f32>(0.0, 1.0, 0.0)));
var glint = vec3<f32>(0.0);
let info = get_lights_info();
for (var i = 0u; i < info.n_lights; i = i + 1u) {
    let s = light_sample(get_light(i), n, input.world_position);
    let h = normalize(s.light_dir + v);
    let a = rough * rough * 1.6 + 0.0012;
    let nh = max(dot(n, h), 0.0);
    let d = nh * nh * (a * a - 1.0) + 1.0;
    glint += s.radiance * s.n_dot_l * min(a * a / (3.14159 * d * d), 40.0) * 0.02 * (1.0 + 10.0 * pow(1.0 - max(dot(h, v), 0.0), 5.0));
    // Light through the tops of the waves.
    let through = pow(max(dot(-v, s.light_dir) * 0.5 + 0.5, 0.0), 3.0);
    water += input.material.shallow * s.radiance * max(crest - 0.12, 0.0) * (0.10 + 0.35 * through);
}
// Foam: where the water meets the beach, and on a few crests.
let ripple = sin(p.x * 0.35 + sin(p.y * 0.8 + t * 0.4) * 1.3) * 1.2 + sin(p.x * 1.7 + t * 0.7) * 0.25;
let shore = p.y + 37.0 + sin(t * 0.45) * 1.1 + ripple;
let lace = 0.5 + 0.5 * sin(p.x * 3.1 + sin(p.y * 2.3 + t) * 2.0) * sin(p.y * 2.7 - t * 0.8 + sin(p.x * 1.9) * 2.0);
var foam = smoothstep(4.5, 0.0, shore) * smoothstep(0.25, 0.75, lace + smoothstep(2.5, 0.0, shore) * 0.6) * step(62.0, abs(p.x));
foam += smoothstep(0.30, 0.44, crest) * smoothstep(0.35, 0.8, lace) * 0.5 * exp(-away * 0.01);
let white = (sample_ibl_diffuse(vec3<f32>(0.0, 1.0, 0.0)) * 0.7 + vec3<f32>(0.5, 0.36, 0.25)) * 0.8;
var color = mix(water, sky, fresnel) + glint;
color = mix(color, white, clamp(foam, 0.0, 0.85));
return OpaqueShadingOutput(color, 1.0);
"""


def add(scene):
    glow = scene.shader("glow", GLOW, [("strength", "f32", 4.0)], ["vertex_color"], double_sided=True)
    sea = scene.shader("sea", SEA, [("deep", "color3", [0.012, 0.075, 0.085]), ("shallow", "color3", [0.05, 0.32, 0.27])],
                       ["ibl", "camera", "frame_globals"], ["normals", "view_dir"])
    return {"glow": glow, "sea": sea}
