// YOUR GAME: start here
//
// headless.c — the game without a browser: the scene as the renderer would
// describe it, the native run's script of input, and what that run reports
// (see "Your game provides" in app/src/runtime/headless.h). Used by
// `task app:run` and the tests; the browser build never calls it.

#include <stdint.h>
#include <stdio.h>

#include "game/game.h"
#include "runtime/bridge.h"
#include "runtime/headless.h"
#include "runtime/runtime.h"

void game_headless_scene(bridge_header *bridge, bool used) {
    headless_scene_begin(bridge, used); // no collider nodes in scene.toml
    headless_scene_ready(bridge, 0);
}

// Hold D from half a second in.
void game_headless_input(bridge_header *bridge, double now_ms) {
    static bool pressed = false;
    if (!pressed && now_ms >= 500.0) {
        headless_key(bridge, BRIDGE_KEY_D, true);
        pressed = true;
    }
}

void game_headless_report(const runtime_state *runtime) {
    vec3 p = runtime->game.position;
    printf("  scene ready: %s, box at (%.2f, %.2f, %.2f)\n",
           runtime_scene_ready(runtime) ? "yes" : "no", (double)p.x, (double)p.y, (double)p.z);
}
