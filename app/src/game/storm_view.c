// storm_view.c — see storm_view.h.

#include "game/storm_view.h"

#include <math.h>

#include "sim/arena.h"
#include "sim/storm.h"

// The tops of the windsocks' poles, as in tools/art/airfield.py.
static const vec3 SOCKS[GAME_SOCKS] = {
    {0.0f, 4.6f, -24.0f}, {-20.0f, 4.6f, 21.2f}, {25.0f, 11.0f, 50.0f}};

static constexpr float RAIN_BOX = 28.0f; // m, as in tools/art/shaders.py
static constexpr float RAIN_FALLS = 19.5f;
static constexpr float RAIN_DRIFTS = 13.0f; // m/s, in the storm
static constexpr float STREAK = 0.030f;     // s, how long a drop is seen in one place

static constexpr int BITES = 80;     // steps, from the mud and back
static constexpr int SNAPS = 26;     // when it closes its jaws
static constexpr float FLASH = 7.0f; // and what is always there of its light, as in storm_light.py
static constexpr float SKYLIGHT = 2.6f;

static constexpr vec3 UP = {0.0f, 1.0f, 0.0f};
static constexpr vec3 ACROSS = {1.0f, 0.0f, 0.0f};

static quat turned(float yaw, float pitch) {
    return quat_mul(quat_from_axis_angle(UP, yaw), quat_from_axis_angle(ACROSS, pitch));
}

// Where the mud's top is.
static float mud(void) {
    return arena_get_spec(ARENA_GLADEPORT)->fall + 0.8f;
}

// They hang down when it is calm, turn when a storm is announced, and stand out when it
// blows.
static void step_socks(runtime_state *runtime, const game_state *game, vec3 way, bool teleport) {
    float turn = atan2f(way.x, way.z);
    float beat = (float)(sim_get()->tick % 628) * 0.1f; // round after ten beats
    for (int i = 0; i < GAME_SOCKS; ++i) {
        float sway = 0.16f * game->wind * sinf(beat + 2.0f * (float)i);
        float hangs = 1.45f * (1.0f - game->wind) + 0.5f * sway;
        runtime_set_pose(runtime, (uint32_t)(SLOT_SOCKS + i), SOCKS[i], turned(turn + sway, hangs),
                         teleport);
    }
}

// Whether the camera has a roof over it: it doesn't rain there.
static bool is_under_roof(vec3 eye) {
    float fraction;
    b3Vec3 normal;
    return sim_look((b3Vec3){eye.x, eye.y, eye.z}, (b3Vec3){0.0f, 30.0f, 0.0f}, &fraction, &normal);
}

static float wrapped(float x) {
    return x - RAIN_BOX * roundf(x / RAIN_BOX);
}

static void step_rain(runtime_state *runtime, game_state *game, vec3 wind, float dt) {
    vec3 eye = runtime_get_camera(runtime)->eye;
    vec3 speed = vec3_scale(vec3_sub(eye, game->rain_eye), 1.0f / dt);
    game->rain_eye = eye;
    if (vec3_length(speed) > 80.0f) {
        speed = (vec3){0}; // it cut to another place
    }
    float amount = is_under_roof(eye) ? 0.0f : 0.30f + 0.70f * game->wind;
    game->rain += 0.12f * (amount - game->rain);
    vec3 falls = {RAIN_DRIFTS * wind.x, -RAIN_FALLS, RAIN_DRIFTS * wind.z};
    game->rain_gone = (vec3){wrapped(game->rain_gone.x + falls.x * dt), 0.0f,
                             wrapped(game->rain_gone.z + falls.z * dt)};
    // The box is put down in steps as long as itself: so its drops stand still in the world.
    vec3 at = {wrapped(eye.x), wrapped(eye.y), wrapped(eye.z)};
    runtime_set_pose(runtime, SLOT_RAIN, vec3_sub(eye, at), quat_identity(), true);
    vec3 streak = vec3_scale(vec3_sub(falls, vec3_scale(speed, 0.6f)), STREAK);
    const struct {
        const char *name;
        float value;
    } SAYS[] = {{"at_x", at.x},        {"at_y", at.y},
                {"at_z", at.z},        {"gone_x", game->rain_gone.x},
                {"go_x", streak.x},    {"gone_z", game->rain_gone.z},
                {"go_y", streak.y},    {"go_z", streak.z},
                {"amount", game->rain}};
    for (size_t i = 0; i < sizeof SAYS / sizeof *SAYS; ++i) {
        runtime_set_slot_uniform(runtime, SLOT_RAIN, SAYS[i].name, SAYS[i].value);
    }
}

// A pair of eyes in the mud. It keeps to the bank that my car is closest to.
static void step_eyes(runtime_state *runtime, game_state *game, float dt, bool teleport) {
    // The bog between the causeways, and the arm that cuts the runway: x, z, half as wide.
    static constexpr float POOLS[][4] = {{-43.0f, 29.0f, 8.0f, 7.0f},
                                         {-3.0f, 29.0f, 19.0f, 7.0f},
                                         {39.5f, 29.0f, 8.0f, 7.0f},
                                         {0.0f, -40.0f, 4.0f, 14.0f}};
    b3Vec3 car = sim_get()->cars[game->me].position;
    vec3 to = game->lurks;
    float nearest = 1e9f;
    for (size_t i = 0; i < sizeof POOLS / sizeof *POOLS; ++i) {
        const float *pool = POOLS[i];
        vec3 at = {clampf(car.x, pool[0] - pool[2], pool[0] + pool[2]), 0.0f,
                   clampf(car.z, pool[1] - pool[3], pool[1] + pool[3])};
        float x = at.x - car.x, z = at.z - car.z, far = x * x + z * z;
        if (far < nearest) {
            nearest = far;
            to = at;
        }
    }
    vec3 way = vec3_sub(to, game->lurks);
    float far = vec3_length(way);
    bool dives = far > 26.0f; // it is in another pool: it goes down there and comes up here
    if (teleport || (dives && game->lurks_deep >= 1.0f)) {
        game->lurks = to;
    } else if (!dives && far > 0.5f) {
        game->lurks = vec3_add(game->lurks, vec3_scale(way, fminf(2.4f * dt / far, 1.0f)));
    }
    // It hides when I come very close, and while it eats.
    bool hides = dives || game->bite > 0 || nearest < 2.5f;
    game->lurks_deep = clampf(game->lurks_deep + (hides ? 1.6f : -0.5f) * dt, 0.0f, 1.0f);
    float yaw = atan2f(car.x - game->lurks.x, car.z - game->lurks.z);
    float bob = 0.03f * sinf(game->time * 1.3f);
    vec3 at = {game->lurks.x, mud() + 0.04f + bob - 0.7f * game->lurks_deep, game->lurks.z};
    runtime_set_pose(runtime, SLOT_EYES, at, turned(yaw, 0.0f), teleport || dives);
}

// Up out of the mud with its mouth open, shut, and down again with what it has got.
static void step_bite(runtime_state *runtime, game_state *game) {
    if (game->bite == 0) {
        return;
    }
    game->bite -= 1;
    if (game->bite == 0) {
        runtime_release_slot(runtime, SLOT_JAWS);
        runtime_release_slot(runtime, SLOT_JAWS + 1);
        return;
    }
    int since = BITES - game->bite;
    float rises = clampf((float)since / 12.0f, 0.0f, 1.0f);
    float sinks = clampf((float)(since - SNAPS - 8) / (float)(BITES - SNAPS - 8), 0.0f, 1.0f);
    float open = since < SNAPS ? 0.75f * rises : 0.75f - 0.25f * (float)(since - SNAPS);
    open = fmaxf(open, 0.05f);
    vec3 at = game->bite_at;
    at.y = mud() - 2.2f + 2.5f * rises - 3.4f * sinks * sinks;
    // Its nose points up, and the more it sinks, the more so.
    float up = -0.55f - 0.7f * sinks;
    quat upper = turned(game->bite_yaw, up - open);
    quat lower = quat_mul(turned(game->bite_yaw, up + open),
                          quat_from_axis_angle((vec3){0.0f, 0.0f, 1.0f}, MATH3D_PI));
    bool first = since == 1;
    if (first) {
        runtime_spawn_node(runtime, SLOT_JAWS, "mud_jaws", at, upper);
        runtime_spawn_node(runtime, SLOT_JAWS + 1, "mud_jaws", at, lower);
        runtime_set_scale(runtime, SLOT_JAWS, 1.35f);
        runtime_set_scale(runtime, SLOT_JAWS + 1, 1.35f);
    } else {
        runtime_set_pose(runtime, SLOT_JAWS, at, upper, false);
        runtime_set_pose(runtime, SLOT_JAWS + 1, at, lower, false);
    }
}

void storm_flash(game_state *game) {
    // "Less motion" turns the shaking off, and whoever does it by hand misses little.
    game->flash = game->shake > 0.0f ? 1.0f : 0.0f;
}

void storm_feed(game_state *game, int car) {
    if (sim_get()->arena != ARENA_GLADEPORT) {
        return;
    }
    // It waits ahead of the car, and looks at it: so whoever drives sees it.
    b3Vec3 at = sim_get()->cars[car].position, goes = sim_get()->cars[car].velocity;
    float far = sqrtf(goes.x * goes.x + goes.z * goes.z);
    vec3 ahead = far > 1.0f ? (vec3){goes.x / far, 0.0f, goes.z / far} : (vec3){0.0f, 0.0f, 1.0f};
    game->bite_yaw = atan2f(-ahead.x, -ahead.z);
    game->bite_at = vec3_add((vec3){at.x, 0.0f, at.z}, vec3_scale(ahead, 4.6f));
    game->bite = BITES;
}

void storm_step(runtime_state *runtime, game_state *game, bool teleport) {
    if (sim_get()->arena != ARENA_GLADEPORT) {
        return;
    }
    static constexpr float DT = 1.0f / (float)APP_STEP_HZ;
    storm_now now = {.way = {0.0f, 0.0f, 1.0f}};
    storm_look(sim_get(), &now);
    // Asked for anew every step: a rewind may have changed it.
    float full = now.blows ? 1.0f : now.warns ? 0.45f : 0.1f;
    game->wind = teleport ? full : game->wind + 0.04f * (full - game->wind);
    vec3 way = {now.way.x, 0.0f, now.way.z};
    vec3 turns = vec3_sub(vec3_scale(way, game->wind), game->blows);
    game->blows =
        teleport ? vec3_scale(way, game->wind) : vec3_add(game->blows, vec3_scale(turns, 0.06f));
    static const char *const GROWS[] = {"reeds", "leaves"};
    for (int i = 0; i < 2; ++i) {
        runtime_set_uniform(runtime, GROWS[i], "wind_x", game->blows.x);
        runtime_set_uniform(runtime, GROWS[i], "wind_z", game->blows.z);
    }
    step_socks(runtime, game, way, teleport);
    step_rain(runtime, game, game->blows, DT);
    step_eyes(runtime, game, DT, teleport);
    step_bite(runtime, game);
    if (game->flash > 0.0f || teleport) {
        // Two beats, as lightning has, and gone after a third of a second.
        game->flash = teleport ? 0.0f : fmaxf(game->flash - 0.05f, 0.0f);
        float beat = game->flash > 0.70f && game->flash < 0.82f ? 0.25f : 1.0f;
        runtime_set_light(runtime, "flash", SKYLIGHT + FLASH * beat * game->flash * game->flash);
    }
}

void storm_begin(runtime_state *runtime, game_state *game) {
    for (int i = 0; i < GAME_SOCKS; ++i) {
        runtime_spawn_node(runtime, (uint32_t)(SLOT_SOCKS + i), "windsock", SOCKS[i],
                           quat_identity());
    }
    runtime_spawn_node(runtime, SLOT_RAIN, "rain", (vec3){0}, quat_identity());
    runtime_spawn_node(runtime, SLOT_EYES, "mud_eyes", (vec3){0}, quat_identity());
    runtime_release_slot(runtime, SLOT_JAWS);
    runtime_release_slot(runtime, SLOT_JAWS + 1);
    game->rain_eye = runtime_get_camera(runtime)->eye;
    game->rain = 0.0f;
    game->bite = 0;
    game->lurks_deep = 1.0f;
}
