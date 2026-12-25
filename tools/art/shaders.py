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
let uv = material_uv(input, 0u);
let up = uv.y;
let c = material_vertex_color(input, 0u).rgb;
let facing = abs(dot(normalize(input.world_normal), input.surface_to_camera));
// Not in the way when it stands between the camera and one's own car.
let away = length(camera_from_raw(camera_raw).position - input.world_position);
let open = max(smoothstep(5.0, 13.0, away), input.material.close);
// Or it lies on a wall, and is as bright from everywhere.
let side = mix(pow(facing, 2.5), pow(sin(3.1416 * clamp(uv.x, 0.0, 1.0)), 2.0), input.material.wall);
let left = pow(1.0 - up, 1.6) * side * open;
// In white air light alone is not to be seen: there it also covers what is behind it.
let hides = left * input.material.cover;
return TransparentShadingOutput(vec4<f32>(c * left * (0.40 * input.material.strength + hides), hides));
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


# Water that stands up in a ring and rolls outwards. The mesh is as wide as it gets (`whole`);
# the game says how far it has come (`reach`), how high it stands and how much is left of it.
WAVE_VERTEX = """
let m = input.material;
let far = length(input.position.xz);
let out = input.position.xz / far;
let around = input.uv[0].x * 6.2832;
let uneven = 1.0 + 0.10 * sin(around * 9.0 + m.reach * 0.35) + 0.08 * sin(around * 23.0 - m.reach * 0.6);
let reach = max(m.reach + (far - m.whole) * clamp(m.reach / 5.0, 0.1, 1.0), 0.05);
return VertexDisplaceOutput(vec3<f32>(out.x * reach, input.position.y * m.high * uneven, out.y * reach), input.normal, input.tangent);
"""

WAVE = """
let m = input.material;
let uv = material_uv(input, 0u);
let n = normalize(input.world_normal);
let v = input.surface_to_camera;
let p = input.world_position;
// Noise in three sizes, drawn out along the way the water climbs, and closed in a ring.
var rough = vec3<f32>(0.0);
for (var i = 0; i < 3; i++) {
    let count = array<f32, 3>(90.0, 250.0, 640.0)[i];
    let q = vec2<f32>(uv.x * count, uv.y * array<f32, 3>(4.0, 9.0, 24.0)[i] - m.reach * 0.25 + sin(uv.x * 113.0) * 0.6);
    let cell = floor(q);
    var f = q - cell;
    f = f * f * (3.0 - 2.0 * f);
    let x = vec2<f32>(cell.x, (cell.x + 1.0) % count);
    let k = vec2<f32>(127.1, 311.7);
    let h = fract(sin(vec4<f32>(dot(vec2<f32>(x.x, cell.y), k), dot(vec2<f32>(x.y, cell.y), k), dot(vec2<f32>(x.x, cell.y + 1.0), k), dot(vec2<f32>(x.y, cell.y + 1.0), k))) * 43758.5453);
    rough[i] = mix(mix(h.x, h.y, f.x), mix(h.z, h.w, f.x), f.y);
}
let streak = rough.x * 0.6 + rough.y * 0.4;
let fizz = rough.y * 0.45 + rough.z * 0.55;
let lace = 0.5 + 0.5 * sin(p.x * 3.1 + sin(p.z * 2.3) * 2.0) * sin(p.z * 2.7 + sin(p.x * 1.9) * 2.0);
// Foam: ragged along the crest, running down the back in streaks, and churning at the foot.
let crest = smoothstep(0.42, 0.62, uv.y + (streak - 0.5) * 0.42) * (1.0 - smoothstep(0.66, 0.84, uv.y - (streak - 0.5) * 0.3));
let foot = smoothstep(0.86, 0.97, uv.y + (fizz - 0.5) * 0.25);
let trail = smoothstep(0.35, 0.05, uv.y) * smoothstep(0.45, 0.8, lace * 0.6 + streak * 0.5);
let foam = clamp(crest * (0.45 + 0.9 * fizz) + foot + trail * 0.6, 0.0, 1.0);
let sun = max(dot(n, vec3<f32>(0.595, 0.259, 0.761)), 0.0);
let sky = vec3<f32>(0.40, 0.40, 0.48); // what is see-through can't ask for the sky's light
let rim = pow(1.0 - abs(dot(n, v)), 3.0);
let water = vec3<f32>(0.012, 0.13, 0.15) * (sky + vec3<f32>(2.4, 1.5, 0.9) * sun) + vec3<f32>(0.01, 0.13, 0.12) * smoothstep(0.2, 0.6, uv.y) * (0.6 + 0.8 * streak) + sky * rim * 0.35;
let white = vec3<f32>(0.70) * (0.55 + 0.6 * fizz) * (sky + vec3<f32>(1.15, 0.78, 0.52) * (0.25 + sun));
// Not in the way when it rolls out under one's own camera.
let away = length(camera_from_raw(camera_raw).position - p);
let alpha = mix(0.80, 0.96, foam) * smoothstep(0.0, 0.22, uv.y + foam * 0.12) * m.left * smoothstep(3.0, 9.0, away);
return TransparentShadingOutput(vec4<f32>(mix(water, white, foam) * alpha, alpha));
"""


# A whirlpool. `age` goes from 0 to 1 while it pulls: it opens, turns faster, and closes
# just before it bursts.
POOL_VERTEX = """
let m = input.material;
let open = smoothstep(0.0, 0.14, m.age) * (1.0 - 0.55 * smoothstep(0.88, 1.0, m.age));
let high = 1.0 + 0.8 * m.age + 0.25 * sin(input.uv[0].x * 6.2832 * 3.0 + input.uv[0].y * 9.0 + m.age * 30.0);
return VertexDisplaceOutput(vec3<f32>(input.position.x * open, input.position.y * high * open, input.position.z * open), input.normal, input.tangent);
"""

POOL = """
let m = input.material;
let uv = material_uv(input, 0u);
let n = normalize(input.world_normal);
let v = input.surface_to_camera;
let out = max(uv.y, 0.02);
// Everything winds inwards, and faster near the middle.
let turn = m.age * (2.2 + 2.6 * m.age);
let wound = uv.x + turn + 0.42 * log(out);
var rough = vec2<f32>(0.0);
for (var i = 0; i < 2; i++) {
    let count = array<f32, 2>(14.0, 44.0)[i];
    let q = vec2<f32>(fract(wound) * count, log(out) * array<f32, 2>(3.0, 8.0)[i] + m.age * 9.0);
    let cell = floor(q);
    var f = q - cell;
    f = f * f * (3.0 - 2.0 * f);
    let x = vec2<f32>(cell.x, (cell.x + 1.0) % count);
    let k = vec2<f32>(127.1, 311.7);
    let h = fract(sin(vec4<f32>(dot(vec2<f32>(x.x, cell.y), k), dot(vec2<f32>(x.y, cell.y), k), dot(vec2<f32>(x.x, cell.y + 1.0), k), dot(vec2<f32>(x.y, cell.y + 1.0), k))) * 43758.5453);
    rough[i] = mix(mix(h.x, h.y, f.x), mix(h.z, h.w, f.x), f.y);
}
let arms = 0.5 + 0.5 * sin(wound * 6.2832 * 4.0 + (rough.x - 0.5) * 2.4);
let foam = clamp(smoothstep(0.62, 0.95, arms * 0.75 + rough.y * 0.4) + smoothstep(0.16, 0.05, out) * 0.9 + smoothstep(0.80, 0.95, out + (rough.y - 0.5) * 0.2) * 0.35, 0.0, 1.0);
let sun = max(dot(n, vec3<f32>(0.595, 0.259, 0.761)), 0.0);
let sky = vec3<f32>(0.40, 0.40, 0.48);
let rim = pow(1.0 - abs(dot(n, v)), 3.0);
let water = mix(vec3<f32>(0.004, 0.06, 0.08), vec3<f32>(0.014, 0.17, 0.18), smoothstep(0.05, 0.6, out)) * (sky + vec3<f32>(2.2, 1.4, 0.9) * sun) + sky * rim * 0.3;
let white = vec3<f32>(0.70) * (0.55 + 0.6 * rough.y) * (sky + vec3<f32>(1.15, 0.78, 0.52) * (0.25 + sun));
let alpha = mix(0.80, 0.95, foam) * (1.0 - smoothstep(0.80, 1.0, out + (rough.x - 0.5) * 0.16)) * smoothstep(0.0, 0.08, m.age);
return TransparentShadingOutput(vec4<f32>(mix(water, white, foam) * alpha, alpha));
"""


# What moves by itself in the wind. Gulls: a mesh of birds around one point, each with
# three random numbers as its normal. A flag hangs along +X. A lamp turns its light around.
ALIVE_VERTEX = """
let m = input.material;
let time = input.globals.time;
let p = input.position;
if (m.lamp > 0.0) { return VertexDisplaceOutput(p, input.normal, input.tangent); }
if (m.flag > 0.0) {
    let wave = sin(p.x * 2.6 - time * 5.0) * 0.16 + sin(p.x * 1.1 - time * 3.1 + p.y) * 0.12;
    return VertexDisplaceOutput(p + vec3<f32>(0.0, -0.05 * p.x * p.x, wave * min(p.x, 1.6)), input.normal, input.tangent);
}
let dice = input.normal * 0.5 + 0.5;
let turn = dice.y * 6.28 + time * (0.16 + 0.12 * dice.x);
let far = 9.0 + 17.0 * dice.z;
// They beat their wings for a while, and glide for a while.
let beats = smoothstep(-0.3, 0.4, sin(time * 0.7 + dice.y * 40.0));
let wing = abs(p.x);
let q = vec3<f32>(p.x, p.y + wing * (0.16 + beats * 0.55 * sin(time * (8.0 + 3.0 * dice.x) + dice.z * 9.0)) + 0.30 * p.x, p.z);
let ahead = vec3<f32>(-sin(turn), 0.0, cos(turn));
let out = vec3<f32>(cos(turn), 0.0, sin(turn));
let at = out * far + vec3<f32>(0.0, 5.0 * dice.x + 1.2 * sin(time * 0.4 + dice.y * 11.0), 0.0);
return VertexDisplaceOutput(at + out * q.x + ahead * q.z + vec3<f32>(0.0, q.y, 0.0), input.normal, input.tangent);
"""

ALIVE = """
let c = material_vertex_color(input, 0u).rgb;
if (input.material.lamp > 0.0) {
    let time = frame_globals_from_raw(frame_globals_raw).time;
    return OpaqueShadingOutput(c * (0.7 + input.material.lamp * pow(max(sin(time * 4.2 + input.world_position.z), 0.0), 8.0)), 1.0);
}
return OpaqueShadingOutput(c * sample_ibl_diffuse(vec3<f32>(0.0, 1.0, 0.0)) * 1.3, 1.0);
"""


# ── Gladeport's weather. The game says how the wind blows: `wind_x`, `wind_z`, 0 .. 1 ──
#
# Reeds and grass: uv.y is how far above its foot a corner is, in metres.
REEDS_VERTEX = """
let m = input.material;
let time = input.globals.time;
let p = input.position;
let high = input.uv[0].y;
let wind = vec2<f32>(m.wind_x, m.wind_z);
// Gusts run over the field, and everything shivers a little by itself.
let gust = 0.5 + 0.5 * sin(dot(p.xz, wind) * 0.45 - time * 5.0 + sin(p.x * 0.31 + p.z * 0.17) * 1.5);
let shiver = vec2<f32>(sin(time * 1.3 + p.x * 0.7 + p.z * 0.3), sin(time * 1.1 + p.z * 0.8)) * 0.07;
let bend = (wind * (0.50 + 0.38 * gust + 0.07 * sin(time * 13.0 + p.x * 7.0 + p.z * 5.0)) + shiver) * high;
return VertexDisplaceOutput(p + vec3<f32>(bend.x, -0.45 * dot(bend, bend) / max(high, 0.1), bend.y), input.normal, input.tangent);
"""

REEDS = """
let c = material_vertex_color(input, 0u).rgb;
let v = input.surface_to_camera;
var light = sample_ibl_diffuse(vec3<f32>(0.0, 1.0, 0.0));
let info = get_lights_info();
for (var i = 0u; i < info.n_lights; i = i + 1u) {
    let s = light_sample(get_light(i), vec3<f32>(0.0, 1.0, 0.0), input.world_position);
    // The sun shines through the leaves.
    light += s.radiance * (0.10 + 0.22 * pow(max(dot(-v, s.light_dir), 0.0), 3.0));
}
return OpaqueShadingOutput(c * light, 1.0);
"""

# Leaves (0), hanging moss (1) and a cypress's needles (2) on a card, see swamp.py. Whether
# there is something and how it looks are asked in two places, so this is in both.
LEAF = """
let seed = floor(uv.x);
let kind = floor(uv.y);
let q = fract(uv);
let e = q * 2.0 - 1.0;
var there = 0.0; // 1 where there is a leaf
var front = 0.0; // 0 .. 1, how far in front
var side = 0.0;  // -1 .. 1, across it
var dice = vec4<f32>(0.0);
if (kind == 1.0) {
    let hangs = 1.0 - q.y - 0.16 * abs(sin(q.x * 9.0 + seed)) - 0.10 * abs(sin(q.x * 23.0 + seed * 2.0));
    for (var i = 0; i < 3; i = i + 1) {
        let k = f32(i);
        let g = q.x * (6.0 + 3.0 * k) + 0.22 * sin(hangs * 6.0 + seed + k * 2.1) + k * 0.37;
        let cell = floor(g);
        let h = fract(sin(vec4<f32>(12.99, 39.35, 73.16, 26.61) * (cell + seed * 1.37 + k * 5.13)) * 43758.5453);
        let long = (0.30 + 0.70 * h.x) * (1.0 - 0.75 * e.x * e.x);
        let across = (fract(g) - 0.5) / max(0.46 * (1.0 - hangs / long), 0.001);
        if (hangs > 0.0 && hangs < long && abs(across) < 1.0) {
            there = 1.0;
            front = 0.35 + 0.32 * k;
            side = across;
            dice = h;
        }
    }
} else {
    let needles = kind == 2.0;
    for (var i = 0; i < 4; i = i + 1) {
        let k = f32(i);
        // Each layer lies another way round, so nobody sees rows.
        let a = seed * 1.7 + k * 1.9;
        let ca = cos(a);
        let sa = sin(a);
        let many = select(4.8, 5.0, needles) * (1.0 + 0.12 * k);
        let g = vec2<f32>(e.x * ca - e.y * sa, e.x * sa + e.y * ca) * many + 17.0;
        let cell = floor(g);
        let h = fract(sin(vec4<f32>(dot(cell, vec2<f32>(12.99, 78.23)), dot(cell, vec2<f32>(39.35, 11.14)), dot(cell, vec2<f32>(73.16, 52.24)), dot(cell, vec2<f32>(26.61, 91.73))) + seed * 1.37 + k * 5.13) * 43758.5453);
        // A leaf is there or not, never half: so the outline is made of leaves.
        let c = (cell + 0.5 - 17.0) / many;
        let at = vec2<f32>(c.x * ca + c.y * sa, c.y * ca - c.x * sa);
        let round = atan2(at.y, at.x);
        var rim = 0.70 + 0.17 * sin(round * 3.0 + seed * 2.1) + 0.10 * sin(round * 5.0 + seed);
        if (needles) {
            rim -= 0.22 * max(-at.y, 0.0);
        }
        if (length(at) > rim || h.w > 0.90 - 0.35 * length(at)) {
            continue;
        }
        var way = h.z * 6.2832;
        if (needles) { // they hang outwards
            way = a + atan2(at.x, -at.y - 0.35) + (h.z - 0.5) * 1.3;
        }
        let d = fract(g) - 0.5 - (h.xy - 0.5) * 0.22;
        let l = vec2<f32>(d.x * cos(way) + d.y * sin(way), d.y * cos(way) - d.x * sin(way));
        let part = clamp(l.y / 0.80 + 0.5, 0.0, 1.0);
        let wide = select(0.25, 0.19, needles) * sin(3.1416 * pow(part, 0.75));
        if (abs(l.x) < wide) {
            there = 1.0;
            front = (k + 0.4) / 3.4;
            side = l.x / max(wide, 0.001);
            dice = h;
        }
    }
}
"""
LEAVES_ALPHA = "let uv = input.uv;" + LEAF + "return there;\n"
LEAVES_VERTEX = """
let m = input.material;
let time = input.globals.time;
let p = input.position;
let kind = floor(input.uv[0].y);
let wind = vec2<f32>(m.wind_x, m.wind_z);
let gust = 0.5 + 0.5 * sin(dot(p.xz, wind) * 0.45 - time * 4.0 + sin(p.x * 0.31 + p.z * 0.17) * 1.5);
let shiver = vec2<f32>(sin(time * 1.3 + p.x * 0.7 + p.y), sin(time * 1.1 + p.z * 0.8 + p.y * 0.7));
// Moss swings from where it hangs.
let free = select(0.16, 0.75 * (1.0 - fract(input.uv[0].y)), kind == 1.0);
let bend = (wind * (0.3 + 0.9 * gust) + shiver * 0.12) * free;
return VertexDisplaceOutput(p + vec3<f32>(bend.x, 0.0, bend.y), input.normal, input.tangent);
"""
LEAVES = "let uv = material_uv(input, 0u);" + LEAF + """
var c = material_vertex_color(input, 0u).rgb * (0.72 + 0.50 * dice.x) * (1.0 - 0.18 * side);
if (kind == 0.0 && dice.y > 0.94) {
    c = c.g * vec3<f32>(1.75, 1.05, 0.50); // a dead one
}
c *= 0.42 + 0.72 * front * front;
var n = normalize(input.world_normal);
n *= sign(n.y + 0.0001); // the back of a card is lit like its front
let v = input.surface_to_camera;
var light = sample_ibl_diffuse(n);
let info = get_lights_info();
let thin = smoothstep(0.35, 0.95, length(e));
for (var i = 0u; i < info.n_lights; i = i + 1u) {
    let s = light_sample(get_light(i), n, input.world_position);
    let faces = clamp(dot(n, s.light_dir) * 0.6 + 0.4, 0.0, 1.0);
    // The low sun shines through at the edges.
    light += s.radiance * (0.26 * faces * faces + 0.55 * thin * pow(max(dot(-v, s.light_dir), 0.0), 8.0));
}
return OpaqueShadingOutput(c * light, 1.0);
"""


# Rain in a box around the camera. A square's normal says where its drop is in the box, its
# uv which corner it is. The drops stand in the world and only the box moves: the game puts
# it down in steps as long as itself, and says where in it the camera is (`at`), how far the
# wind has carried them (`gone`), and the streak that a drop draws (`go`).
RAIN_VERTEX = """
let m = input.material;
let time = input.globals.time;
let box = 28.0;
let dice = input.normal * 0.5 + 0.5;
let corner = input.uv[0];
let leaf = input.position.y;
let eye = vec3<f32>(m.at_x, m.at_y, m.at_z);
let sinks = mix(17.0 + 5.0 * dice.x, 1.2, leaf);
let p = dice * box + vec3<f32>(m.gone_x, -time * sinks, m.gone_z) - eye;
let at = p - box * floor(p / box + 0.5) + eye;
let to_eye = eye - at;
let away = length(to_eye);
var along = vec3<f32>(m.go_x, m.go_y, m.go_z);
var wide = 0.004 + 0.0011 * away;
if (leaf > 0.0) {
    let turn = time * (5.0 + 6.0 * dice.x) + dice.y * 40.0;
    along = vec3<f32>(cos(turn), sin(turn * 0.7), sin(turn)) * 0.10;
    wide = 0.035;
}
let across = normalize(cross(along, to_eye) + vec3<f32>(0.0001, 0.0, 0.0));
let shown = step(dice.z * 0.999, m.amount) * step(1.6, away) * step(leaf * 0.3, m.amount);
return VertexDisplaceOutput(at + (along * (corner.y - 0.5) + across * (corner.x - 0.5) * wide) * shown, input.normal, input.tangent);
"""

RAIN = """
let c = material_vertex_color(input, 0u).rgb;
let uv = material_uv(input, 0u);
let away = length(camera_from_raw(camera_raw).position - input.world_position);
if (c.r > 0.5) { return TransparentShadingOutput(vec4<f32>(vec3<f32>(0.05, 0.045, 0.018), 0.9)); }
let left = pow(sin(3.1416 * clamp(uv.y, 0.0, 1.0)), 0.7) * smoothstep(1.6, 4.0, away) * (1.0 - smoothstep(9.0, 14.0, away)) * 0.34;
// Grey, and gold towards the sun (storm_sky.py).
let light = vec3<f32>(0.20, 0.23, 0.22) + vec3<f32>(1.30, 0.70, 0.26) * pow(max(dot(-input.surface_to_camera, vec3<f32>(-0.927, 0.225, 0.301)), 0.0), 6.0);
return TransparentShadingOutput(vec4<f32>(light * left, left * 0.55));
"""

# Mud that swallows cars: black and smooth where it is wet, with a green skin on it, and
# rings where the rain falls.
MUD = """
let t = frame_globals_from_raw(frame_globals_raw).time;
let p = input.world_position.xz;
let v = input.surface_to_camera;
let away = length(camera_from_raw(camera_raw).position - input.world_position);
var skin = 0.0;
var q = p * 0.22 + vec2<f32>(t * 0.012, 0.0);
var weight = 0.5;
for (var i = 0; i < 4; i = i + 1) {
    let cell = floor(q);
    let f = fract(q);
    let u = f * f * (3.0 - 2.0 * f);
    let k = vec2<f32>(127.1, 311.7);
    let h = fract(sin(vec4<f32>(dot(cell, k), dot(cell + vec2<f32>(1.0, 0.0), k), dot(cell + vec2<f32>(0.0, 1.0), k), dot(cell + 1.0, k))) * 43758.5453);
    skin += weight * mix(mix(h.x, h.y, u.x), mix(h.z, h.w, u.x), u.y);
    q = vec2<f32>(q.x * 0.8 - q.y * 0.6, q.x * 0.6 + q.y * 0.8) * 2.3 + 5.1;
    weight *= 0.55;
}
let green = smoothstep(0.50, 0.60, skin);
let thick = smoothstep(0.42, 0.50, skin) * (1.0 - green);
var slope = vec2<f32>(sin(p.x * 0.9 + t * 0.6 + skin * 7.0), sin(p.y * 1.1 - t * 0.5 + skin * 6.0)) * 0.012;
// Rings: one drop in each cell, again and again.
let near = 1.0 - smoothstep(14.0, 34.0, away);
if (near > 0.0) {
    for (var i = 0; i < 2; i = i + 1) {
        let g = p * array<f32, 2>(1.1, 1.7)[i] + f32(i) * 0.37;
        let cell = floor(g);
        let dice = fract(sin(vec3<f32>(dot(cell, vec2<f32>(12.99, 78.23)), dot(cell, vec2<f32>(39.35, 11.14)), dot(cell, vec2<f32>(73.16, 52.24)))) * 43758.5453);
        let age = fract(t * 0.8 + dice.z);
        let d = fract(g) - 0.3 - 0.4 * dice.xy;
        let far = length(d);
        slope += d / max(far, 0.01) * sin((far - age * 0.42) * 46.0) * smoothstep(0.07, 0.0, abs(far - age * 0.42)) * (1.0 - age) * 0.22 * near;
    }
}
let n = normalize(vec3<f32>(-slope.x, 1.0, -slope.y));
let facing = max(dot(n, v), 0.02);
let rough = mix(0.10, 0.75, max(green, thick * 0.6));
var bounce = reflect(-v, n);
bounce.y = abs(bounce.y);
let sky = sample_ibl_specular(bounce, rough);
var color = mix(mix(vec3<f32>(0.016, 0.012, 0.006), vec3<f32>(0.040, 0.028, 0.013), thick), vec3<f32>(0.030, 0.052, 0.010) * (0.5 + skin * 0.9), green);
var light = sample_ibl_diffuse(vec3<f32>(0.0, 1.0, 0.0));
var glint = vec3<f32>(0.0);
let info = get_lights_info();
for (var i = 0u; i < info.n_lights; i = i + 1u) {
    let s = light_sample(get_light(i), n, input.world_position);
    light += s.radiance * s.n_dot_l * 0.32;
    let a = rough * rough + 0.004;
    let nh = max(dot(n, normalize(s.light_dir + v)), 0.0);
    let d = nh * nh * (a * a - 1.0) + 1.0;
    glint += s.radiance * s.n_dot_l * min(a * a / (3.14159 * d * d), 14.0) * 0.03 * (1.0 - green);
}
// Mud isn't water: seen flatly it still stays dark, so that nobody takes it for ground.
let mirror = (0.03 + 0.42 * pow(1.0 - facing, 5.0)) * mix(1.0, 0.25, max(green, thick * 0.7));
return OpaqueShadingOutput(color * light * (1.0 - mirror) + sky * mirror + glint, 1.0);
"""


def add_weather(scene):
    lit = ["vertex_color", "textures", "ibl", "camera", "frame_globals"]
    zeros = lambda names: [(name, "f32", 0.0) for name in names.split()]
    return {
        "reeds": scene.shader("reeds", REEDS, zeros("wind_x wind_z"), lit, ["view_dir"], double_sided=True, vertex=REEDS_VERTEX),
        "leaves": scene.shader("leaves", LEAVES, zeros("wind_x wind_z"), lit, ["normals", "view_dir"], alpha={"mask": {"cutoff": 0.5}}, double_sided=True,
                               vertex=LEAVES_VERTEX, holes=LEAVES_ALPHA),
        "rain": scene.shader("rain", RAIN, zeros("at_x at_y at_z gone_x gone_z go_x go_y go_z amount"), ["vertex_color", "textures", "camera", "frame_globals"], ["view_dir"],
                             alpha="blend", double_sided=True, vertex=RAIN_VERTEX),
        "mud": scene.shader("mud", MUD, (), ["ibl", "camera", "frame_globals"], ["view_dir"]),
    }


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
        "beam": scene.shader("beam", BEAM, [("strength", "f32", 1.0), ("cover", "f32", 0.0), ("close", "f32", 0.0), ("wall", "f32", 0.0)], lit,
                             ["normals", "view_dir"], alpha="blend", double_sided=True),
        "wave": scene.shader("wave", WAVE, [("whole", "f32", 1.0), ("reach", "f32", 1.0), ("high", "f32", 1.0), ("left", "f32", 1.0)],
                             lit, ["normals", "view_dir"], alpha="blend", double_sided=True, vertex=WAVE_VERTEX),
        "pool": scene.shader("pool", POOL, [("age", "f32", 0.5)], lit, ["normals", "view_dir"], alpha="blend", double_sided=True, vertex=POOL_VERTEX),
        "alive": scene.shader("alive", ALIVE, [("flag", "f32", 0.0), ("lamp", "f32", 0.0)], ["vertex_color", "ibl", "frame_globals"], double_sided=True, vertex=ALIVE_VERTEX),
        "skid": scene.shader("skid", SKID, [("age", "f32", 0.0)], lit, alpha="blend"),
    }
