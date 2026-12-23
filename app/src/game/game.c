// game.c — the hooks the runtime calls (declared in runtime/runtime.h): keys and
// sticks in, one tick of the match, the picture out.

#include "game/game.h"

#include <math.h>

#include "game/follow.h"
#include "game/view.h"
#include "runtime/runtime.h"

// ── Life cycle ─────────────────────────────────────────────────────────────

void game_init(runtime_state *runtime, game_state *game) {
    *game = (game_state){0};
    *runtime_get_camera(runtime) = camera_default();
}

void game_scene_begin(runtime_state *runtime, game_state *game) {
    (void)runtime;
    follow_mode mode = game->follow.mode;
    *game = (game_state){.follow = {.mode = mode}};
}

void game_scene_ready(runtime_state *runtime, game_state *game) {
    sim_start(&(sim_setup){.arena = ARENA_BOARDWALK, .seed = 1});
    view_begin(runtime, game);
}

// ── Input ──────────────────────────────────────────────────────────────────

void game_key(runtime_state *runtime, game_state *game, uint32_t key, bool down) {
    (void)runtime;
    if (down && key == BRIDGE_KEY_CAMERA) {
        game->follow.mode = (follow_mode)((game->follow.mode + 1) % FOLLOW_MODES);
        game->follow.settled = false;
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

static float held(const runtime_state *runtime, uint32_t key) {
    return runtime_key_held(runtime, key) ? 1.0f : 0.0f;
}

static int8_t whole(float value) {
    return (int8_t)lroundf(clampf(value, -1.0f, 1.0f) * 127.0f);
}

// What I press, as the whole numbers the match takes.
static sim_input read_player(const runtime_state *runtime) {
    static const struct {
        uint32_t key;
        uint16_t button;
    } BUTTONS[] = {
        {BRIDGE_KEY_HANDBRAKE, SIM_BUTTON_HANDBRAKE},
        {BRIDGE_KEY_TURBO, SIM_BUTTON_TURBO},
        {BRIDGE_KEY_HOP, SIM_BUTTON_HOP},
    };
    runtime_sticks sticks = runtime_get_sticks(runtime);
    sim_input input = {
        .steer = whole(sticks.steer + held(runtime, BRIDGE_KEY_RIGHT) -
                       held(runtime, BRIDGE_KEY_LEFT)),
        .drive = whole(sticks.drive + held(runtime, BRIDGE_KEY_FORWARD) -
                       held(runtime, BRIDGE_KEY_BACK)),
    };
    for (size_t i = 0; i < sizeof BUTTONS / sizeof BUTTONS[0]; ++i) {
        if (runtime_key_held(runtime, BUTTONS[i].key)) {
            input.buttons |= BUTTONS[i].button;
        }
    }
    return input;
}

// ── The step ───────────────────────────────────────────────────────────────

void game_update(runtime_state *runtime, game_state *game, float dt) {
    sim_input inputs[SIM_CARS] = {0};
    inputs[game->me] = read_player(runtime);
    sim_events events;
    sim_step(inputs, &events);
    b3Profile profile = sim_profile();
    runtime_report_physics(runtime, &profile);

    view_step(runtime, game, &events, dt);
    follow_step(&game->follow, runtime_get_camera(runtime), &sim_get()->cars[game->me],
                runtime_get_sticks(runtime).look_x, runtime_key_held(runtime, BRIDGE_KEY_LOOK_BACK),
                dt);
}
