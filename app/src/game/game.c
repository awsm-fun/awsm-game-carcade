// game.c — the hooks the runtime calls (declared in runtime/runtime.h): keys and
// sticks in, one tick of the match, the picture out. And which screen is open.

#include "game/game.h"

#include <math.h>

#include "game/follow.h"
#include "game/hud.h"
#include "game/view.h"
#include "runtime/runtime.h"
#include "sim/tuning.h"

// Matches against bots last this long.
static constexpr uint32_t MATCH_TICKS = 5 * 60 * SIM_HZ;
static constexpr float RESULTS_AFTER = 2.5f; // seconds, to see how it ended

// ── Life cycle ─────────────────────────────────────────────────────────────

void game_init(runtime_state *runtime, game_state *game) {
    *game = (game_state){.skill = 2, .wide = 1.0f, .shake = 1.0f, .killer = -1};
    *runtime_get_camera(runtime) = camera_default();
}

void game_scene_begin(runtime_state *runtime, game_state *game) {
    (void)runtime;
    // The settings outlive the scene.
    *game = (game_state){
        .follow = {.mode = game->follow.mode},
        .skill = game->skill,
        .wide = game->wide,
        .shake = game->shake,
        .killer = -1,
    };
}

static void open_screen(runtime_state *runtime, game_state *game, game_screen screen) {
    game->screen = (int)screen;
    game->mouse = game->mouse_tapped = 0;
    // In a pause everything stands still: the effects and the lights too.
    runtime_set_clock(runtime, screen == GAME_SCREEN_PAUSED ? 0.0f : 1.0f);
}

// A match against three bots, or on the title four of them without an end.
static void start_match(runtime_state *runtime, game_state *game, bool title) {
    uint8_t skill = (uint8_t)game->skill;
    sim_start(&(sim_setup){
        .arena = ARENA_BOARDWALK,
        // How long the page has been open makes it a different match every time.
        .seed = (runtime->step + 1u) * 2654435761u,
        .bots = {title ? 2 : 0, skill, skill, skill},
        .length = title ? 0 : MATCH_TICKS,
    });
    game->match += 1;
    game->over = 0.0f;
    game->killer = -1;
    game->watched = game->me;
    game->follow.settled = false;
    view_begin(runtime, game);
    open_screen(runtime, game, title ? GAME_SCREEN_TITLE : GAME_SCREEN_PLAY);
}

void game_scene_ready(runtime_state *runtime, game_state *game) {
    start_match(runtime, game, true);
}

// ── Input ──────────────────────────────────────────────────────────────────

void game_menu(runtime_state *runtime, game_state *game, uint32_t action, uint32_t value) {
    switch (action) { // settings, at any time
    case GAME_MENU_SHAKE:
        game->shake = clampf((float)value / 100.0f, 0.0f, 1.0f);
        return;
    case GAME_MENU_CAMERA:
        game->follow.mode = (follow_mode)(value % FOLLOW_MODES);
        game->follow.settled = false;
        return;
    case GAME_MENU_WIDE:
        game->wide = clampf((float)value / 100.0f, 0.7f, 1.3f);
        return;
    default:
        break;
    }
    if (!runtime_scene_ready(runtime)) {
        return;
    }
    switch (action) {
    case GAME_MENU_PLAY:
        game->skill = value >= 1 && value <= 3 ? (int)value : game->skill;
        start_match(runtime, game, false);
        break;
    case GAME_MENU_PAUSE:
        if (game->screen == GAME_SCREEN_PLAY) {
            open_screen(runtime, game, GAME_SCREEN_PAUSED);
        }
        break;
    case GAME_MENU_RESUME:
        if (game->screen == GAME_SCREEN_PAUSED) {
            open_screen(runtime, game, GAME_SCREEN_PLAY);
        }
        break;
    case GAME_MENU_RESTART:
        start_match(runtime, game, false);
        break;
    case GAME_MENU_TITLE:
        start_match(runtime, game, true);
        break;
    default:
        break;
    }
}

void game_key(runtime_state *runtime, game_state *game, uint32_t key, bool down) {
    if (!down) {
        return;
    }
    if (key == BRIDGE_KEY_CAMERA && game->screen == GAME_SCREEN_PLAY) {
        game->follow.mode = (follow_mode)((game->follow.mode + 1) % FOLLOW_MODES);
        game->follow.settled = false;
    } else if (key == BRIDGE_KEY_PAUSE) {
        bool paused = game->screen == GAME_SCREEN_PAUSED;
        game_menu(runtime, game, paused ? GAME_MENU_RESUME : GAME_MENU_PAUSE, 0);
    }
}

void game_pointer(runtime_state *runtime, game_state *game, const runtime_pointer *event) {
    (void)runtime;
    if (event->kind == RUNTIME_POINTER_WHEEL) {
        game->wheel = event->dy > 0.0f ? 1 : -1;
        return;
    }
    if (event->device != BRIDGE_POINTER_MOUSE) {
        return; // a finger doesn't shoot
    }
    switch (event->kind) {
    case RUNTIME_POINTER_DOWN:
        game->mouse |= event->button == 2 ? 2u : event->button == 0 ? 1u : 0u;
        break;
    case RUNTIME_POINTER_MOVE:
        game->mouse = event->buttons;
        break;
    default:
        game->mouse = 0;
        break;
    }
    game->mouse_tapped |= game->mouse;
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
static sim_input read_player(const runtime_state *runtime, game_state *game) {
    static const struct {
        uint32_t key;
        uint16_t button;
    } BUTTONS[] = {
        {BRIDGE_KEY_HANDBRAKE, SIM_BUTTON_HANDBRAKE},
        {BRIDGE_KEY_TURBO, SIM_BUTTON_TURBO},
        {BRIDGE_KEY_HOP, SIM_BUTTON_HOP},
        {BRIDGE_KEY_FIRE, SIM_BUTTON_FIRE},
        {BRIDGE_KEY_WEAPON, SIM_BUTTON_WEAPON},
        {BRIDGE_KEY_SPECIAL, SIM_BUTTON_SPECIAL},
        {BRIDGE_KEY_PARRY, SIM_BUTTON_PARRY},
        {BRIDGE_KEY_WEAPON_NEXT, SIM_BUTTON_NEXT},
        {BRIDGE_KEY_WEAPON_PREVIOUS, SIM_BUTTON_PREVIOUS},
        {BRIDGE_KEY_WEAPON_1, SIM_BUTTON_FIRST},
        {BRIDGE_KEY_WEAPON_2, SIM_BUTTON_FIRST << 1},
        {BRIDGE_KEY_WEAPON_3, SIM_BUTTON_FIRST << 2},
        {BRIDGE_KEY_HORN, SIM_BUTTON_HORN},
    };
    runtime_sticks sticks = runtime_get_sticks(runtime);
    sim_input input = {
        .steer =
            whole(sticks.steer + held(runtime, BRIDGE_KEY_RIGHT) - held(runtime, BRIDGE_KEY_LEFT)),
        .drive = whole(sticks.drive + held(runtime, BRIDGE_KEY_FORWARD) -
                       held(runtime, BRIDGE_KEY_BACK)),
    };
    for (size_t i = 0; i < sizeof BUTTONS / sizeof BUTTONS[0]; ++i) {
        if (runtime_key_held(runtime, BUTTONS[i].key)) {
            input.buttons |= BUTTONS[i].button;
        }
    }
    uint32_t mouse = game->mouse | game->mouse_tapped;
    input.buttons |= (mouse & 1u) != 0 ? SIM_BUTTON_FIRE : 0;
    input.buttons |= (mouse & 2u) != 0 ? SIM_BUTTON_WEAPON : 0;
    input.buttons |= game->wheel > 0 ? SIM_BUTTON_NEXT : game->wheel < 0 ? SIM_BUTTON_PREVIOUS : 0;
    game->mouse_tapped = 0;
    game->wheel = 0;
    return input;
}

// ── The step ───────────────────────────────────────────────────────────────

// Mine, or for a moment whoever wrecked me.
static int whom_to_watch(const game_state *game) {
    const sim_car *me = &sim_get()->cars[game->me];
    bool look = me->wrecked > 0 && me->wrecked < WRECKED - 45 && me->wrecked > 40;
    return look && game->killer >= 0 ? game->killer : game->me;
}

void game_update(runtime_state *runtime, game_state *game, float dt) {
    if (game->screen == GAME_SCREEN_PAUSED) {
        hud_step(runtime, game);
        return;
    }
    game->time += dt;
    sim_input inputs[SIM_CARS] = {0};
    if (game->screen == GAME_SCREEN_PLAY) {
        inputs[game->me] = read_player(runtime, game);
    }
    sim_events events;
    sim_step(inputs, &events);
    b3Profile profile = sim_profile();
    runtime_report_physics(runtime, &profile);
    hud_send_events(runtime, &events);
    view_step(runtime, game, &events, dt);

    if (game->screen == GAME_SCREEN_PLAY && sim_get()->phase == SIM_PHASE_OVER) {
        game->over += dt;
        if (game->over > RESULTS_AFTER) {
            open_screen(runtime, game, GAME_SCREEN_RESULTS);
        }
    }

    int watched = whom_to_watch(game);
    if (watched != game->watched) {
        game->watched = watched;
        game->follow.settled = false;
    }
    view_camera *camera = runtime_get_camera(runtime);
    bool mine = game->screen == GAME_SCREEN_PLAY;
    // On the title and the results it drifts around the car by itself.
    float look = mine ? runtime_get_sticks(runtime).look_x : sinf(game->time * 0.13f);
    follow_mode mode = game->follow.mode;
    if (!mine || watched != game->me) {
        game->follow.mode = FOLLOW_NEAR;
    }
    follow_step(&game->follow, camera, &sim_get()->cars[watched], look,
                mine && runtime_key_held(runtime, BRIDGE_KEY_LOOK_BACK), dt);
    game->follow.mode = mode;
    camera->fov_y *= game->wide;
    hud_step(runtime, game);
}
