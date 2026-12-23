// YOUR GAME: start here
//
// game.c — the hooks the runtime calls (declared in runtime/runtime.h). The
// game loop is game_update(): held keys (or a touch stick) push the box, and
// its pose slot carries it to the renderer.
//
// The step uses only + - * / and square root: every browser must compute the
// same match.

#include "game/game.h"

#include <math.h>
#include <stdint.h>

#include "runtime/bridge.h"
#include "runtime/camera.h"
#include "runtime/math3d.h"
#include "runtime/runtime.h"

static const char *const BOX_NODE = "Box"; // in media/live/bundle/scene.toml

static constexpr quat UPRIGHT = {0.0f, 0.0f, 0.0f, 1.0f};
static constexpr vec3 BOX_START = {0.0f, BOX_HALF, 0.0f};

// ── Life cycle ─────────────────────────────────────────────────────────────

void game_init(runtime_state *runtime, game_state *game) {
    *game = (game_state){.position = BOX_START};
    // From above, a little tilted, so the box reads as one. Up on screen is -z.
    orbit_camera *camera = runtime_get_camera(runtime);
    *camera = camera_default((vec3){0.0f, 0.0f, 0.0f});
    camera->pitch = 1.15f;
    camera->radius = 27.0f; // the whole arena in view
}

void game_scene_begin(runtime_state *runtime, game_state *game) {
    (void)runtime;
    *game = (game_state){.position = BOX_START};
}

void game_scene_ready(runtime_state *runtime, game_state *game) {
    runtime_bind_node(runtime, SLOT_BOX, BOX_NODE, game->position, UPRIGHT);
}

// ── Input ──────────────────────────────────────────────────────────────────

void game_key(runtime_state *runtime, game_state *game, uint32_t key, bool down) {
    if (key == BRIDGE_KEY_R && down) {
        *game = (game_state){.position = BOX_START};
        runtime_set_pose(runtime, SLOT_BOX, game->position, UPRIGHT, true);
    }
}

void game_pointer(runtime_state *runtime, game_state *game, const runtime_pointer *event) {
    (void)runtime;
    (void)game;
    (void)event;
}

void game_dev_start(runtime_state *runtime, game_state *game, uint32_t level) {
    (void)runtime;
    (void)game;
    (void)level;
}

static float held(const runtime_state *runtime, uint32_t key, uint32_t other) {
    return runtime_key_held(runtime, key) || runtime_key_held(runtime, other) ? 1.0f : 0.0f;
}

// Where the player steers, on the ground: length at most 1.
static vec3 steering(const runtime_state *runtime) {
    float x, up;
    runtime_stick(runtime, &x, &up);
    x += held(runtime, BRIDGE_KEY_D, BRIDGE_KEY_RIGHT) -
         held(runtime, BRIDGE_KEY_A, BRIDGE_KEY_LEFT);
    up += held(runtime, BRIDGE_KEY_W, BRIDGE_KEY_UP) - held(runtime, BRIDGE_KEY_S, BRIDGE_KEY_DOWN);
    float length = sqrtf(x * x + up * up);
    float scale = length > 1.0f ? 1.0f / length : 1.0f; // diagonals are no faster
    return (vec3){x * scale, 0.0f, -up * scale};
}

// ── The step ───────────────────────────────────────────────────────────────

// Keeps one axis inside the arena; the wall takes the speed.
static void keep_inside(float *position, float *velocity) {
    constexpr float REACH = ARENA_HALF - BOX_HALF;
    if (*position > REACH) {
        *position = REACH;
        *velocity = 0.0f;
    } else if (*position < -REACH) {
        *position = -REACH;
        *velocity = 0.0f;
    }
}

void game_update(runtime_state *runtime, game_state *game, float dt) {
    if (!runtime_scene_ready(runtime)) {
        return;
    }
    vec3 wanted = vec3_scale(steering(runtime), BOX_SPEED);
    vec3 change = vec3_sub(wanted, game->velocity);
    float size = sqrtf(change.x * change.x + change.z * change.z);
    float most = BOX_ACCEL * dt;
    if (size > most) {
        change = vec3_scale(change, most / size);
    }
    game->velocity = vec3_add(game->velocity, change);
    game->position = vec3_add(game->position, vec3_scale(game->velocity, dt));
    keep_inside(&game->position.x, &game->velocity.x);
    keep_inside(&game->position.z, &game->velocity.z);
    runtime_set_pose(runtime, SLOT_BOX, game->position, UPRIGHT, false);
}

// ── Physics events: no Box3D bodies yet ────────────────────────────────────

void game_contact(runtime_state *runtime, game_state *game, b3ShapeId a, b3ShapeId b,
                  bool touching) {
    (void)runtime;
    (void)game;
    (void)a;
    (void)b;
    (void)touching;
}

void game_hit(runtime_state *runtime, game_state *game, b3ShapeId a, b3ShapeId b, float speed,
              vec3 where) {
    (void)runtime;
    (void)game;
    (void)a;
    (void)b;
    (void)speed;
    (void)where;
}

void game_after_physics(runtime_state *runtime, game_state *game) {
    (void)runtime;
    (void)game;
}
