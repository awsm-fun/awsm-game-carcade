// headless.c — the game without a browser: the scene as the renderer would
// describe it, the native run's script of input, and what that run reports
// (see "Your game provides" in app/src/runtime/headless.h). Used by
// `task app:run` and the tests; the browser build never calls it.

#include <stdint.h>
#include <stdio.h>

#include "game/game.h"
#include "game/hud.h"
#include "runtime/bridge.h"
#include "runtime/headless.h"
#include "runtime/runtime.h"

void game_headless_scene(bridge_header *bridge, bool used) {
    headless_scene_begin(bridge, used, "scene");
    headless_scene_ready(bridge, 0);
}

// Full throttle from half a second in.
void game_headless_input(bridge_header *bridge, double now_ms) {
    static bool pressed = false;
    if (!pressed && now_ms >= 500.0) {
        headless_menu(bridge, GAME_MENU_PLAY, 2);
        headless_key(bridge, BRIDGE_KEY_FORWARD, true);
        pressed = true;
    }
}

void game_headless_report(const runtime_state *runtime) {
    if (!runtime_scene_ready(runtime)) {
        printf("  the scene never came\n");
        return;
    }
    b3Vec3 p = sim_get()->cars[runtime->game.me].position;
    printf("  my car is at (%.1f, %.1f, %.1f)\n", (double)p.x, (double)p.y, (double)p.z);
}
