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


# ── Fire, smoke, dust, sparks ──────────────────────────────────────────────
#
# An effect is one mesh of many small squares. Each square's corners sit at the place
# its particle flies to (so that the mesh is as big as the effect), its uv says which
# corner it is, and its normal is three random numbers. The game turns the copy towards
# the camera and says how old it is: `age`, 0 .. 1. With `loops` it runs by itself.
#
# What a see-through shader returns is already multiplied by its alpha, so light can also
# be added without covering anything.

# A shader here is the inside of a function, so what two of them share is pasted in.
FX_AGE = """
var age = clamp((m.age - dice.x * m.spread) / max(1.0 - m.spread, 0.01), 0.0, 1.0);
if (m.loops > 0.0) { age = fract(time * m.loops + dice.x); }
"""

FX_VERTEX = """
let m = input.material;
let dice = input.normal * 0.5 + 0.5;
let time = input.globals.time;
""" + FX_AGE + """
let out = 1.0 - pow(1.0 - age, m.burst);
var at = input.position * out;
at.y += m.rise * age - m.fall * age * age;
at.x += m.drift * age * (dice.y - 0.3);
let corner = input.uv[0] * 2.0 - 1.0;
var size = mix(m.size, m.size_end, sqrt(age)) * (0.6 + 0.8 * dice.z);
if (age <= 0.0 || age >= 1.0) { size = 0.0; }
var offset: vec2<f32>;
if (m.stretch > 0.0) {
    // Sparks: long the way they fly.
    var way = input.position.xy * m.burst * pow(1.0 - age, m.burst - 1.0) + vec2<f32>(0.0, m.rise - 2.0 * m.fall * age);
    way = way / max(length(way), 0.001);
    offset = way * corner.x * size * m.stretch + vec2<f32>(-way.y, way.x) * corner.y * size;
} else {
    let turn = dice.y * 6.28 + (dice.x - 0.5) * age * 2.0;
    offset = vec2<f32>(corner.x * cos(turn) - corner.y * sin(turn), corner.x * sin(turn) + corner.y * cos(turn)) * size;
}
return VertexDisplaceOutput(at + vec3<f32>(offset, 0.0), input.normal, input.tangent);
"""

FX = """
let m = input.material;
let dice = material_vertex_color(input, 0u).rgb;
let time = frame_globals_from_raw(frame_globals_raw).time;
""" + FX_AGE + """
let corner = material_uv(input, 0u) * 2.0 - 1.0;
let far = length(corner);
if (m.stretch > 0.0) {
    let body = smoothstep(1.0, 0.0, abs(corner.y)) * smoothstep(1.0, 0.2, abs(corner.x));
    let hot = m.heat * (1.0 - age * 0.7) * m.spark * mix(vec3<f32>(1.0, 0.38, 0.14), vec3<f32>(1.0), (1.0 - age) * body);
    let left = body * m.alpha * (1.0 - age * age);
    return TransparentShadingOutput(vec4<f32>(hot * left, left));
}
var cloud = 0.0;
var q = corner * 1.7 + dice.xy * 37.0 + vec2<f32>(0.0, -age * 1.2);
var weight = 0.5;
for (var i = 0; i < 3; i = i + 1) {
    let cell = floor(q);
    let f = fract(q);
    let u = f * f * (3.0 - 2.0 * f);
    let k = vec2<f32>(127.1, 311.7);
    let h = fract(sin(vec4<f32>(dot(cell, k), dot(cell + vec2<f32>(1.0, 0.0), k), dot(cell + vec2<f32>(0.0, 1.0), k), dot(cell + 1.0, k))) * 43758.5453);
    cloud += weight * mix(mix(h.x, h.y, u.x), mix(h.z, h.w, u.x), u.y);
    q = q * 2.1 + 3.7;
    weight *= 0.6;
}
let thick = (1.0 - smoothstep(0.35, 0.95, far + (0.42 - cloud) * (1.1 + age * 0.9))) * (1.0 - smoothstep(0.72, 1.0, far));
// Fire first, from white over orange to red, then what it leaves.
let burn = clamp(1.0 - age / max(m.burn, 0.001), 0.0, 1.0);
var heat = burn * smoothstep(0.15, 0.85, thick * (0.35 + 0.9 * cloud) + burn * 0.45);
// What goes on burning is a flame, orange with dark folds. Only a blast is white.
if (m.loops > 0.0) { heat *= 0.14 + 0.52 * smoothstep(0.25, 0.75, cloud); }
let fire = m.heat * (vec3<f32>(1.0, 0.16, 0.02) * smoothstep(0.02, 0.45, heat) + vec3<f32>(0.8, 0.55, 0.12) * smoothstep(0.35, 0.8, heat)
    + vec3<f32>(0.5, 0.6, 0.55) * smoothstep(0.75, 1.0, heat));
// Smoke is lit from one side, and by the sky from the other.
let side = clamp(0.5 + 0.38 * corner.y + 0.30 * corner.x + (cloud - 0.5) * 0.9, 0.0, 1.0);
let smoke = m.tint * mix(m.dark_side, m.light_side, side);
let fade = smoothstep(0.0, 0.06, age) * pow(1.0 - age, 1.3);
let glow = clamp(heat * 1.6, 0.0, 1.0);
let alpha = thick * mix(m.alpha * fade, clamp(thick * 1.3, 0.0, 1.0), glow);
return TransparentShadingOutput(vec4<f32>(mix(smoke, fire, glow) * alpha, alpha));
"""

# The light over a pickup. It only adds, and is gone where one looks through its edge.
BEAM = """
let up = material_uv(input, 0u).y;
let c = material_vertex_color(input, 0u).rgb;
let facing = abs(dot(normalize(input.world_normal), input.surface_to_camera));
// Not in the way when it stands between the camera and one's own car.
let away = length(camera_from_raw(camera_raw).position - input.world_position);
let left = pow(1.0 - up, 1.6) * pow(facing, 2.5) * smoothstep(5.0, 13.0, away);
return TransparentShadingOutput(vec4<f32>(c * left * 0.40, 0.0));
"""

FX_UNIFORMS = [
    ("tint", "color3", [0.30, 0.28, 0.27]), ("spark", "color3", [1.0, 0.78, 0.42]), ("age", "f32", 0.0), ("loops", "f32", 0.0), ("spread", "f32", 0.25),
    ("burst", "f32", 2.5), ("rise", "f32", 1.0), ("fall", "f32", 0.0), ("drift", "f32", 0.0),
    ("size", "f32", 0.5), ("size_end", "f32", 1.5), ("stretch", "f32", 0.0),
    ("burn", "f32", 0.0), ("heat", "f32", 10.0), ("alpha", "f32", 0.6),
    ("dark_side", "color3", [0.20, 0.18, 0.23]), ("light_side", "color3", [1.10, 0.76, 0.52]),  # smoke at golden hour
]

# A bubble of light: brightest at its rim, with cells running over it.
SHIELD = """
let time = frame_globals_from_raw(frame_globals_raw).time;
let rim = pow(1.0 - abs(dot(normalize(input.world_normal), input.surface_to_camera)), 2.2);
let uv = material_uv(input, 0u) * vec2<f32>(14.0, 8.0);
let cell = abs(fract(uv + vec2<f32>(0.5 * floor(uv.y), 0.0)) - 0.5);
let grid = smoothstep(0.42, 0.50, max(cell.x, cell.y));
let wave = 0.5 + 0.5 * sin(input.world_position.y * 7.0 - time * 6.0);
let light = rim * 1.4 + grid * 0.22 * (0.4 + wave) + 0.03;
// Light that only adds: hardly any alpha.
return TransparentShadingOutput(vec4<f32>(input.material.color * input.material.strength * light, clamp(light * 0.25, 0.0, 0.3)));
"""

# Rubber on the boards. Its age only fades it.
SKID = """
let uv = material_uv(input, 0u);
let across = smoothstep(0.0, 0.2, uv.x) * smoothstep(1.0, 0.8, uv.x);
let tread = 0.75 + 0.25 * smoothstep(0.2, 0.5, abs(fract(uv.x * 4.0) - 0.5) * 2.0);
let grit = 0.72 + 0.28 * sin(uv.y * 41.0 + sin(uv.x * 23.0) * 2.0);
let dark = across * tread * grit * 0.62 * (1.0 - input.material.age);
return TransparentShadingOutput(vec4<f32>(vec3<f32>(0.006, 0.005, 0.005) * dark, dark));
"""


# A rope or a chain between two things: the mesh lies along +Z and is `whole` metres long.
# The game says how far apart the ends are (`long`) and how deep it hangs (`sag`).
ROPE_VERTEX = """
let m = input.material;
let part = input.position.z / m.whole;
let at = vec3<f32>(input.position.xy, m.long * part) - vec3<f32>(0.0, m.sag * 4.0 * part * (1.0 - part), 0.0);
return VertexDisplaceOutput(at, input.normal, input.tangent);
"""

ROPE = """
let n = normalize(input.world_normal);
let c = material_vertex_color(input, 0u).rgb;
let sun = max(dot(n, vec3<f32>(0.595, 0.259, 0.761)), 0.0);
return OpaqueShadingOutput(c * (sample_ibl_diffuse(n) + vec3<f32>(3.3, 2.0, 1.05) * sun), 1.0);
"""


def add(scene):
    lit = ["vertex_color", "textures", "camera", "frame_globals"]
    return {
        "glow": scene.shader("glow", GLOW, [("strength", "f32", 4.0)], ["vertex_color"], double_sided=True),
        "sea": scene.shader("sea", SEA, [("deep", "color3", [0.012, 0.075, 0.085]), ("shallow", "color3", [0.05, 0.32, 0.27])],
                            ["ibl", "camera", "frame_globals"], ["normals", "view_dir"]),
        "fx": scene.shader("fx", FX, FX_UNIFORMS, lit, alpha="blend", double_sided=True, vertex=FX_VERTEX),
        "rope": scene.shader("rope", ROPE, [("whole", "f32", 1.0), ("long", "f32", 1.0), ("sag", "f32", 0.0)],
                             ["vertex_color", "ibl"], ["normals"], vertex=ROPE_VERTEX),
        "shield": scene.shader("shield", SHIELD, [("color", "color3", [0.10, 0.75, 1.0]), ("strength", "f32", 3.0)], lit,
                               ["normals", "view_dir"], alpha="blend", double_sided=True),
        "beam": scene.shader("beam", BEAM, [], lit, ["normals", "view_dir"], alpha="blend", double_sided=True),
        "skid": scene.shader("skid", SKID, [("age", "f32", 0.0)], lit, alpha="blend"),
    }
