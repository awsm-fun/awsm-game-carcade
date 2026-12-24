// game.c — the hooks the runtime calls (declared in runtime/runtime.h): keys and
// sticks in, one tick of the match, the picture out. And which screen is open.

#include "game/game.h"

#include <math.h>
#include <string.h>

#include "game/connect.h"
#include "game/follow.h"
#include "game/hud.h"
#include "game/online.h"
#include "game/replay.h"
#include "game/tempo.h"
#include "game/view.h"
#include "runtime/runtime.h"
#include "sim/tuning.h"

// Matches against bots last this long.
static constexpr uint32_t MATCH_TICKS = 5 * 60 * SIM_HZ;
static constexpr float RESULTS_AFTER = 2.5f; // seconds, to see how it ended

// The scene of each arena: bundle/<name>.toml. The page starts with the first.
static const char *const SCENES[ARENA_COUNT] = {
    [ARENA_BOARDWALK] = "scene",
    [ARENA_PROVING] = "proving",
    [ARENA_NEON_MILE] = "neon_mile",
};

// ── Life cycle ─────────────────────────────────────────────────────────────

void game_init(runtime_state *runtime, game_state *game) {
    *game = (game_state){.skill = 2, .wide = 1.0f, .shake = 1.0f, .killer = -1};
    *runtime_get_camera(runtime) = camera_default();
    online_stop();
    connect_init(runtime);
}

void game_scene_begin(runtime_state *runtime, game_state *game) {
    (void)runtime;
    // The settings outlive the scene, and so does a match with others.
    *game = (game_state){
        .screen = online_running() ? game->screen : 0,
        .me = online_running() ? game->me : 0,
        .follow = {.mode = game->follow.mode},
        .skill = game->skill,
        .arena = game->arena,
        .asked = game->asked,
        .plays = game->plays,
        .kind = game->kind,
        .wide = game->wide,
        .shake = game->shake,
        .killer = -1,
    };
}

static void open_screen(runtime_state *runtime, game_state *game, game_screen screen) {
    game->screen = (int)screen;
    game->mouse = game->mouse_tapped = 0;
    // In a pause everything stands still: the effects and the lights too.
    runtime_set_rate(runtime, 1.0f);
    runtime_set_clock(runtime, screen == GAME_SCREEN_PAUSED ? 0.0f : 1.0f);
}

// The match in sim_get() is a new one: draw it from the start.
static void begin_drawing(runtime_state *runtime, game_state *game, game_screen screen) {
    game->match += 1;
    game->over = 0.0f;
    game->killer = -1;
    game->watched = game->me;
    game->follow.settled = false;
    game->tempo = (game_tempo){0};
    open_screen(runtime, game, screen);
    view_begin(runtime, game);
}

// The arena whose scene is loaded, or -1.
static int arena_on_screen(const runtime_state *runtime) {
    for (int i = 0; i < ARENA_COUNT; ++i) {
        if (runtime_scene_is(runtime, SCENES[i])) {
            return i;
        }
    }
    return -1;
}

static void load_arena(runtime_state *runtime, game_state *game, int arena, bool plays) {
    game->asked = arena;
    game->plays = plays;
    runtime_load_scene(runtime, SCENES[arena]);
}

// Mine, and three different ones.
static void deal_cars(sim_setup *setup, int mine) {
    uint8_t deck[CAR_KINDS];
    for (int k = 0; k < CAR_KINDS; ++k) {
        deck[k] = (uint8_t)((mine + k) % CAR_KINDS);
    }
    uint32_t dice = setup->seed;
    for (int c = 0; c < SIM_CARS; ++c) {
        int from = c == 0 ? 0 : c + (int)(dice % (uint32_t)(CAR_KINDS - c));
        setup->cars[c] = deck[from];
        deck[from] = deck[c];
        dice /= 7;
    }
}

// A match against three bots, on the title four of them without an end, and in the
// garage nobody drives. The bots take cars that I didn't, others every time. Only a
// match has to wait for its own arena; the others take the one that is there.
static void start_match(runtime_state *runtime, game_state *game, game_screen screen) {
    int there = arena_on_screen(runtime);
    online_stop();
    game->me = 0;
    if (screen == GAME_SCREEN_PLAY && there != game->arena) {
        load_arena(runtime, game, game->arena, true);
        return;
    }
    game->plays = false;
    uint8_t skill = (uint8_t)game->skill;
    sim_setup setup = {
        .arena = (uint8_t)(there >= 0 ? there : ARENA_BOARDWALK),
        // How long the page has been open makes it a different match every time.
        .seed = (runtime->step + 1u) * 2654435761u,
        .bots = {0, skill, skill, skill},
        .length = MATCH_TICKS,
    };
    if (screen == GAME_SCREEN_TITLE) {
        setup.bots[0] = 2;
        setup.length = 0;
    } else if (screen == GAME_SCREEN_GARAGE) {
        memset(setup.bots, 0, sizeof setup.bots);
        setup.length = 0;
    }
    deal_cars(&setup, game->kind);
    sim_start(&setup);
    begin_drawing(runtime, game, screen);
}

// A match with others goes on whatever is on the screen. Its arena may have to be loaded
// first; if that fails there is nothing better to show.
static void draw_online(runtime_state *runtime, game_state *game) {
    int arena = sim_get()->arena;
    if (arena_on_screen(runtime) != arena && game->asked != arena) {
        load_arena(runtime, game, arena, false);
    } else {
        begin_drawing(runtime, game, (game_screen)game->screen);
    }
}

void game_scene_ready(runtime_state *runtime, game_state *game) {
    if (online_running()) {
        draw_online(runtime, game);
        return;
    }
    bool came = arena_on_screen(runtime) >= 0;
    if (!came && game->asked != ARENA_BOARDWALK) {
        // Its scene didn't come; the page says why. Back to where one can play. Only
        // once: `asked` says so, not `arena`, which the page sets again with each scene.
        load_arena(runtime, game, ARENA_BOARDWALK, false);
        return;
    }
    start_match(runtime, game, came && game->plays ? GAME_SCREEN_PLAY : GAME_SCREEN_TITLE);
}

// ── A match with others ────────────────────────────────────────────────────

void game_message(runtime_state *runtime, game_state *game, const bridge_message *message,
                  const uint8_t *bytes, double now_ms) {
    (void)runtime;
    (void)game;
    connect_message(message, bytes, now_ms);
}

bool game_awake(void) {
    return connect_awake();
}

void game_tend(runtime_state *runtime, game_state *game, double now_ms) {
    (void)runtime;
    (void)game;
    connect_step(now_ms);
}

bool game_join(runtime_state *runtime, const online_setup *setup, const agree_host *host) {
    game_state *game = &runtime->game;
    if (!online_start(runtime, setup, host)) {
        return false;
    }
    game->me = (int)setup->me;
    game->screen = GAME_SCREEN_PLAY;
    if (runtime_scene_ready(runtime)) { // or else game_scene_ready() draws it
        game->asked = -1;
        draw_online(runtime, game);
    }
    return true;
}

void game_unjoin(runtime_state *runtime) {
    online_stop();
    if (runtime_scene_ready(runtime)) {
        start_match(runtime, &runtime->game, GAME_SCREEN_TITLE);
    }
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
    case GAME_MENU_ARENA:
        game->arena = value < ARENA_COUNT ? (int)value : game->arena;
        return;
    case GAME_MENU_CAR: {
        int kind = (int)(value % CAR_KINDS);
        // Where one looks at it, it is there at once.
        bool shown = game->screen == GAME_SCREEN_TITLE || game->screen == GAME_SCREEN_GARAGE;
        if (kind != game->kind) {
            game->kind = kind;
            if (shown && runtime_scene_ready(runtime)) {
                start_match(runtime, game, (game_screen)game->screen);
            }
        }
        return;
    }
    default:
        break;
    }
    if (!runtime_scene_ready(runtime)) {
        // The menu can be there a moment before the scene is. The match starts with it.
        if (action == GAME_MENU_PLAY && !online_running()) {
            game->skill = value >= 1 && value <= 3 ? (int)value : game->skill;
            game->plays = true;
        } else if (action == GAME_MENU_TITLE) {
            game->plays = false;
        }
        return;
    }
    // Any of these starts something else instead.
    bool leaves = action == GAME_MENU_PLAY || action == GAME_MENU_RESTART ||
                  action == GAME_MENU_TITLE || action == GAME_MENU_GARAGE;
    if (leaves && online_running()) {
        connect_leave(NET_FINE);
    }
    switch (action) {
    case GAME_MENU_PLAY:
        game->skill = value >= 1 && value <= 3 ? (int)value : game->skill;
        start_match(runtime, game, GAME_SCREEN_PLAY);
        break;
    case GAME_MENU_PAUSE:
        // Nothing pauses a match with others, looking away neither.
        if (game->screen == GAME_SCREEN_PLAY && !online_running()) {
            open_screen(runtime, game, GAME_SCREEN_PAUSED);
        }
        break;
    case GAME_MENU_RESUME:
        if (game->screen == GAME_SCREEN_PAUSED) {
            open_screen(runtime, game, GAME_SCREEN_PLAY);
        }
        break;
    case GAME_MENU_RESTART:
        start_match(runtime, game, GAME_SCREEN_PLAY);
        break;
    case GAME_MENU_TITLE:
        start_match(runtime, game, GAME_SCREEN_TITLE);
        break;
    case GAME_MENU_GARAGE:
        start_match(runtime, game, GAME_SCREEN_GARAGE);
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

// In the garage the car turns and the camera stands still, a little to the left of it,
// because the page writes there. It looks from the sun's side, with the town behind the car.
static void garage_camera(view_camera *camera, const sim_car *car) {
    constexpr float FROM = 1.35f; // rad
    // Every car fits, and a small one still looks small.
    float room = 0.5f + 0.5f * car_get_spec(car->kind)->half_length / 2.35f;
    vec3 at = {car->position.x, car->position.y, car->position.z};
    vec3 back = {sinf(FROM), 0.0f, cosf(FROM)};
    vec3 left = {-back.z, 0.0f, back.x};
    vec3 aside = vec3_scale(left, 1.55f * room);
    *camera = camera_default();
    camera->eye = vec3_add(vec3_add(at, aside), vec3_scale(back, 7.6f * room));
    camera->eye.y += 1.85f;
    camera->target = vec3_add(at, aside);
    camera->target.y += 0.85f;
    camera->fov_y = 0.72f;
}

// After the match went on by `dt` seconds and view_step() has drawn it: the screens
// and the camera. `drawn` says how a car is drawn, if that isn't where it really is.
static void look_on(runtime_state *runtime, game_state *game, sim_car (*drawn)(int car), float dt) {
    if (game->screen == GAME_SCREEN_PLAY && sim_get()->phase == SIM_PHASE_OVER) {
        game->over += dt;
        if (game->over > RESULTS_AFTER) {
            open_screen(runtime, game, GAME_SCREEN_RESULTS);
        }
    }

    if (game->screen == GAME_SCREEN_GARAGE) {
        garage_camera(runtime_get_camera(runtime), &sim_get()->cars[game->me]);
        return;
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
    const sim_car *car = &sim_get()->cars[watched];
    sim_car moved;
    if (drawn != nullptr) {
        moved = drawn(watched);
        car = &moved;
    }
    follow_step(&game->follow, camera, car, look,
                mine && runtime_key_held(runtime, BRIDGE_KEY_LOOK_BACK), dt);
    game->follow.mode = mode;
    camera->fov_y *= game->wide;
}

bool game_online(void) {
    return online_running();
}

bool game_busy(void) {
    return online_busy();
}

double game_advance(runtime_state *runtime, game_state *game, double now_ms) {
    sim_input input = read_player(runtime, game);
    if (game->screen != GAME_SCREEN_PLAY) {
        input = (sim_input){0};
    }
    double moment = online_step(now_ms, input);
    if (replay_failed()) {
        connect_leave(NET_ERROR_BROKEN);
        if (online_running()) {
            game_unjoin(runtime);
        }
        return -1.0;
    }
    return moment;
}

void game_show(runtime_state *runtime, game_state *game) {
    uint32_t ticks = replay_show(runtime, game, online_status().settled_tick);
    if (ticks > 0) {
        look_on(runtime, game, replay_car, (float)ticks / (float)SIM_HZ);
    }
    hud_step(runtime, game);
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
    if (game->screen == GAME_SCREEN_PLAY) {
        runtime_set_rate(runtime, tempo_step(game, &events));
    }
    view_step(runtime, game, &events, dt);
    look_on(runtime, game, nullptr, dt);
    hud_step(runtime, game);
}
