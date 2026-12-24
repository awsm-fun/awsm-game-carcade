// RUNTIME: shared by every game; your game goes in app/src/game/ and dom/game.js
//
// runtime.h — runs your game, one fixed step at a time. It owns the camera and
// the pose slots, and is the only code that talks to the other two threads for
// your game. It knows nothing of the game's rules or its physics.
//
// Nothing here knows about the browser. The runtime talks to the outside world
// only through the bridge block, so the same code runs in the page's worker
// (web_main.c), natively with no browser at all (main.c), and in the tests
// (app/tests/).
//
// Every fixed step (runtime_step) does four things, in order:
//
//   1. read what the renderer says about the scene    (renderer → app ring)
//        → game_scene_begin, game_scene_ready
//   2. read what the user did                          (dom → app ring)
//        → game_key, game_pointer
//   3. let the game move the world                     → game_update
//   4. publish the result                              (a snapshot: camera + poses)
//
// A match with others can't wait for frames, and has a clock of its own. While one
// runs (game_online), runtime_follow() takes the place of runtime_step: it goes on
// at every wake-up, and shows something only when there is a frame.
//
// ── The contract with your game (app/src/game/) ────────────────────────────
//
// game.h provides game_state, APP_STEP_HZ, GAME_SLOT_COUNT and
// GAME_RELOAD_SCENE_ON_HOT_SWAP; game.c provides the game_* hooks declared
// below. The game calls back only the runtime_* functions in "The API your
// game calls".
//
// Pose slots: the game hands each thing that moves to a slot, naming the scene
// node that shows it (runtime_bind_node, runtime_spawn_node), and then sets the
// slot's pose (runtime_set_pose). The runtime publishes every slot with every
// step. So the game never sees a ring or a snapshot.

#ifndef RUNTIME_H
#define RUNTIME_H

#include <box3d/types.h>
#include <stdint.h>

#include "game/game.h"
#include "runtime/bridge.h"
#include "runtime/camera.h"
#include "runtime/math3d.h"

static_assert((unsigned)GAME_SLOT_COUNT <= BRIDGE_POSE_CAPACITY, "more slots than pose slots");

enum {
    // Cue ids runtime_send_cue_throttled() keeps a cooldown for (0 .. this-1).
    RUNTIME_CUE_IDS = 64,
    // Input records taken off the dom → app ring but not applied yet (see
    // runtime_input). Twice the ring, so emptying a full ring always fits.
    RUNTIME_INPUT_QUEUE = 2 * BRIDGE_RING_CAPACITY,
};

// Input that has waited this long (microseconds, frame clock) for its
// FRAME_MARK is applied without it: a lost mark, or a page stalled half way
// through a frame, should not hold back what was sent.
constexpr uint32_t RUNTIME_MARK_TIMEOUT_US = 100'000;

// ── What the game is handed ────────────────────────────────────────────────

// A pose slot: one thing the renderer draws where the game says.
typedef struct runtime_slot {
    bool active; // the slot drives something
    // Moved discontinuously since the last snapshot (just created, or
    // teleported), so the renderer must not glide into the new pose.
    bool teleported;
    vec3 position;
    quat rotation;
} runtime_slot;

// What a game_pointer() call is about.
typedef enum runtime_pointer_kind {
    RUNTIME_POINTER_DOWN,  // a button went down (or a finger touched)
    RUNTIME_POINTER_MOVE,  // the pointer moved while pressed
    RUNTIME_POINTER_UP,    // the button came up (or the browser cancelled the press)
    RUNTIME_POINTER_WHEEL, // the wheel turned
} runtime_pointer_kind;

// One pointer event from the page. Which fields are set depends on `kind`.
typedef struct runtime_pointer {
    runtime_pointer_kind kind;
    // DOWN, UP: 0 left (and any touch or pen contact), 1 middle, 2 right.
    // UP: BRIDGE_BUTTON_CANCELLED for a press the browser cancelled.
    uint32_t button;
    uint32_t buttons;   // MOVE: the buttons held (1 left, 2 right, 4 middle)
    uint32_t device;    // DOWN, MOVE, UP: BRIDGE_POINTER_MOUSE, _TOUCH or _PEN
    float ndc_x, ndc_y; // DOWN, MOVE, UP: where, in normalized device coordinates
    // MOVE: how far it moved, CSS pixels. WHEEL: dy is the wheel's deltaY in
    // CSS pixels (positive = towards the user).
    float dx, dy;
    // DOWN, MOVE, UP: the browser's event time in microseconds, wrapped to 32
    // bits. Only differences mean anything; subtract as uint32_t.
    uint32_t time_us;
} runtime_pointer;

// ── State ──────────────────────────────────────────────────────────────────

// The dom → app input, batched one page frame at a time (see
// BRIDGE_EV_FRAME_MARK in bridge.h). Records are taken off the ring into
// `queue` as they arrive; runtime_frame_input() releases the ones the coming
// burst may apply, and the first step of the burst applies them.
typedef struct runtime_input {
    // runtime_frame_input() has been called: the browser loop. Without it
    // (most tests) each step applies whatever is in the ring.
    bool framed;
    bool seen_mark; // a FRAME_MARK has ever arrived
    int count;      // records in queue
    int released;   // queue[0, released) may be applied
    // Each record's `step` field is overwritten here with the frame time at
    // which it was taken off the ring (the page leaves it 0), for the timeout.
    bridge_record queue[RUNTIME_INPUT_QUEUE];
} runtime_input;

// Sticks and triggers, each -1 .. 1; all 0 when nothing is touched.
typedef struct runtime_sticks {
    float steer, drive;   // right, forward
    float look_x, look_y; // right, up
} runtime_sticks;

typedef struct runtime_state {
    bridge_header *bridge;
    uint32_t step; // the last step run; the first is 1
    // The moment the current step stands for, in milliseconds on the clock
    // fixed_step_advance() was given. Published with the step, as frame-clock
    // microseconds (bridge_snapshot_header.time_us).
    double step_time_ms;
    // How fast time goes: at 0.5 each step stands for twice its time, so everything is
    // half as fast and as smooth as ever, and the steps themselves are the same. Only
    // where the steps follow the clock (fixed_step.c). See runtime_set_rate().
    float rate;

    // ── The scene ──
    // Set once the renderer has described the scene. The game is not stepped
    // before.
    bool scene_ready;
    uint32_t scene; // hash of its name, 0: none could be loaded
    // runtime_load_scene() was called: what the renderer still says about
    // the old scene is ignored until the description of the fresh one begins.
    bool reload_pending;

    // Messages were written for the page since the run loop last took this.
    bool sent;
    // The latest one from the page (runtime_read_messages).
    uint8_t message[BRIDGE_MESSAGE_MAX];

    // The view the renderer draws, published with every step.
    view_camera camera;

    runtime_slot slots[GAME_SLOT_COUNT];
    // The step each cue id was last sent at by runtime_send_cue_throttled().
    uint32_t last_cue_step[RUNTIME_CUE_IDS];

    // ── Input ──
    runtime_input input;
    // Keys held, by BRIDGE_KEY_* bit, as the EV_KEY records applied so far
    // say. `keys_tapped` also has every key that went down in this step's
    // input, even if it came back up in the same batch: a tap shorter than a
    // frame still counts as held for one step.
    uint32_t keys_down[2];
    uint32_t keys_tapped[2];
    // The gamepad's or the touch screen's sticks (BRIDGE_EV_STICK).
    runtime_sticks sticks;

    // ── Timing, for the page's stats panel ──
    // The run loop sets the two flags while the panel has that breakdown open,
    // and only then: `profile` times the phases of the step, `profile_physics`
    // passes on the stages of Box3D's step.
    bool profile;
    bool profile_physics;
    uint64_t lap_ticks; // where the phase being timed began
    // Time inside the physics since the run loop last took it
    // (runtime_report_physics).
    double physics_ms;

    // Your game's own state. The runtime only hands it to the hooks.
    game_state game;
} runtime_state;

// ── Running the runtime (web_main.c, main.c, fixed_step.c and the tests) ────

// Sets `runtime` up to talk through `bridge` (which must outlive it), then
// calls game_init().
void runtime_init(runtime_state *runtime, bridge_header *bridge);

// Runs one fixed step of `dt` seconds and publishes the result as a snapshot.
// The first step after runtime_frame_input() applies the input it released.
void runtime_step(runtime_state *runtime, float dt);

// Hands every message the page has sent to the game. Call it at every wake-up, with
// a frame or without.
void runtime_read_messages(runtime_state *runtime, double now_ms);

// While game_online(): one wake-up at `now_ms`. `frame_ms` is the frame's time on the
// same clock, or negative if there is none: then the match goes on, and nothing is
// sent to the renderer or to the page's rings of records, which nobody empties while
// the page is hidden.
void runtime_follow(runtime_state *runtime, double now_ms, double frame_ms);

// Called once per frame, before that frame's steps, with the frame's time on
// the frame clock and the display's frame period. Takes new input off the
// ring and releases what this frame's burst should apply: everything up to
// the newest FRAME_MARK at or before `frame_time_us - period / 2`. Records
// after it wait for a later frame; released records a burst of zero steps did
// not get to wait for the next step that runs.
void runtime_frame_input(runtime_state *runtime, uint32_t frame_time_us, double period_ms);

// ═══ Your game provides (app/src/game/game.c) ══════════════════════════════

// Once, when the app starts (and so after every hot swap): set up `game` and
// the camera. No scene yet.
void game_init(runtime_state *runtime, game_state *game);

// A scene description is starting (after the first load, after every reload,
// and when a hot-swapped app attaches): everything begins again from nothing.
// The runtime has already emptied every slot; reset your game state here.
void game_scene_begin(runtime_state *runtime, game_state *game);

// The scene is there: hand out the slots. The game starts running.
void game_scene_ready(runtime_state *runtime, game_state *game);

// Key `key` (BRIDGE_KEY_*) went down or up. Only called while the scene is
// ready. For one-off actions; keys that act for as long as they are held are
// polled with runtime_key_held() in game_update().
void game_key(runtime_state *runtime, game_state *game, uint32_t key, bool down);

// A `?dev` page's request to start somewhere other than the beginning
// (BRIDGE_EV_DEV_START): `level` is the game's to read. Called whether or not
// the scene is ready; never on a page without `?dev`.
void game_dev_start(runtime_state *runtime, game_state *game, uint32_t level);

// A button of the page's screens (BRIDGE_EV_MENU). Called whether or not the scene
// is ready.
void game_menu(runtime_state *runtime, game_state *game, uint32_t action, uint32_t value);

// A pointer or wheel event. Called whether or not the scene is ready (so the
// camera can be turned while it loads): check runtime_scene_ready() before
// touching the world.
void game_pointer(runtime_state *runtime, game_state *game, const runtime_pointer *pointer);

// One fixed step of `dt` seconds, while the scene is ready: your game loop.
void game_update(runtime_state *runtime, game_state *game, float dt);

// A message from the page (bridge.h, "Byte rings"). `bytes` are gone afterwards.
// Called whether or not the scene is ready, and also without a frame. The time is that
// of the run loop's own clock: milliseconds since 1970.
void game_message(runtime_state *runtime, game_state *game, const bridge_message *message,
                  const uint8_t *bytes, double now_ms);

// Whether the game has something to look after that waits neither for frames nor for
// messages. Then game_tend() is called at least twenty times a second, also while
// the page is hidden. It is called at every other wake-up too, after the messages.
bool game_awake(void);
void game_tend(runtime_state *runtime, game_state *game, double now_ms);

// Whether a match with others is running, which goes on without frames and by its
// own clock. Then the two below are called instead of game_update().
bool game_online(void);
// It has more to do right away than one call of game_advance() did.
bool game_busy(void);

// Goes on to `now_ms`, with what the player does now. Shows nothing: no slots, no
// cues. Returns the moment on that clock which the newest state stands for, or a
// negative number if that has been shown already.
double game_advance(runtime_state *runtime, game_state *game, double now_ms);

// Once per frame while the scene is ready: shows what is new since the last time.
void game_show(runtime_state *runtime, game_state *game);

// ═══ The API your game calls ═══════════════════════════════════════════════

// ── The scene ──

// Whether the scene is described and the game is running.
bool runtime_scene_ready(const runtime_state *runtime);

// Whether that scene is `bundle/<name>.toml`. When a scene could not be loaded
// the page shows why, the game goes on with an empty one, and this is false for
// every name.
bool runtime_scene_is(const runtime_state *runtime, const char *name);

// Asks the renderer to destroy everything in the scene and load
// `bundle/<name>.toml` (null: the same scene again), without touching the GPU
// device or reloading the page (BRIDGE_CMD_RELOAD_SCENE). What both scenes use is
// not downloaded twice. Every slot is emptied at once, and the game is
// not stepped until the renderer has described the fresh scene; it then
// starts over, from game_scene_begin(), exactly as after the first load.
void runtime_load_scene(runtime_state *runtime, const char *name);

// The step being run, counting from 1. Steps are 1 / APP_STEP_HZ apart.
uint32_t runtime_current_step(const runtime_state *runtime);

// ── Input ──

// Whether key `key` (BRIDGE_KEY_*) counts as held in the current step.
bool runtime_key_held(const runtime_state *runtime, uint32_t key);

// A gamepad's or a touch screen's sticks and triggers.
runtime_sticks runtime_get_sticks(const runtime_state *runtime);

// Where the pointer is now, in normalized device coordinates: the latest
// position the page has seen, hovering included (game_pointer hears only of
// presses and drags).
void runtime_pointer_now(const runtime_state *runtime, float *ndc_x, float *ndc_y);

// ── The camera ──

// The camera the renderer draws from. Change it at any time; every step
// publishes it as it is then.
view_camera *runtime_get_camera(runtime_state *runtime);

// ── Slots ──

// Scene node `node` (a name, or a path from the top level) is drawn at slot
// `slot`'s pose, starting at `position`, `rotation`.
void runtime_bind_node(runtime_state *runtime, uint32_t slot, const char *node, vec3 position,
                       quat rotation);

// The same for a new copy of scene node `node`.
void runtime_spawn_node(runtime_state *runtime, uint32_t slot, const char *node, vec3 position,
                        quat rotation);

// Moves slot `slot`. `teleport`: do not glide into the new pose.
void runtime_set_pose(runtime_state *runtime, uint32_t slot, vec3 position, quat rotation,
                      bool teleport);

// Draws whatever slot `slot` drives at its authored scale times `factor`
// (BRIDGE_CMD_SET_SCALE). Send it after the BIND or SPAWN: those start at 1.
void runtime_set_scale(runtime_state *runtime, uint32_t slot, float factor);

// How fast the scene's own clock runs (BRIDGE_CMD_SET_CLOCK): its clips,
// particles and material animation. 1 is real time, 0 stands it still.
void runtime_set_clock(runtime_state *runtime, float rate);

// Slow motion, from the next step on: 1 is real time. The shaders' clock follows.
void runtime_set_rate(runtime_state *runtime, float rate);

// Lets go of slot `slot`: a copy is gone, a bound node is back in its place.
void runtime_release_slot(runtime_state *runtime, uint32_t slot);

// Everything is somewhere else at once: no slot glides into its next pose.
void runtime_cut(runtime_state *runtime);

const runtime_slot *runtime_get_slot(const runtime_state *runtime, uint32_t slot);

// ── Scene nodes (by name, or by path from the top level) ──

// Shows or hides node `node` and everything under it (BRIDGE_CMD_SET_VISIBLE).
void runtime_set_visible(runtime_state *runtime, const char *node, bool visible);

// Sets f32 uniform `uniform` on the custom materials under node `node`.
void runtime_set_uniform(runtime_state *runtime, const char *node, const char *uniform,
                         float value);

// Sets f32 uniform `uniform` on the custom materials of what pose slot `slot`
// drives (BRIDGE_CMD_SET_SLOT_UNIFORM): a spawned copy's own materials, which
// it does not share with its source or other copies.
void runtime_set_slot_uniform(runtime_state *runtime, uint32_t slot, const char *uniform,
                              float value);

// Sets the intensity of the lights under node `node`.
void runtime_set_light(runtime_state *runtime, const char *node, float intensity);

// Sets the camera's f-stop (BRIDGE_CMD_SET_LENS): a high one keeps everything
// sharp, a low one blurs what is away from the camera's target.
void runtime_set_lens(runtime_state *runtime, float f_stop);

// ── Cues (sound and UI, for the page) ──

// Tells the page something happened: `cue` is one of your GAME_CUE_* ids,
// `value` a number that goes with it (an intensity, a speed, an angle) and
// `where` a world position. dom/game.js gets all three.
void runtime_send_cue(runtime_state *runtime, uint32_t cue, float value, vec3 where);

// The same, with up to RUNTIME_CUE_MORE more words after `where` (payload
// words f[5] on): what they mean is the game's (see its GAME_CUE_*).
enum { RUNTIME_CUE_MORE = 9 };
void runtime_send_cue_more(runtime_state *runtime, uint32_t cue, float value, vec3 where,
                           const float *more, int count);

// The same, unless cue `cue` was already sent less than `min_gap_s` seconds
// ago: a ball grinding along a rail knocks, it does not rattle. Returns
// whether it was sent. Cue ids from RUNTIME_CUE_IDS up are always sent.
bool runtime_send_cue_throttled(runtime_state *runtime, uint32_t cue, float value, vec3 where,
                                float min_gap_s);

// ── Messages of any length (for the page) ──

// Sends `message` and its bytes. They also reach a hidden page. Returns false if
// there was no room (bridge_bytes_push).
bool runtime_send_message(runtime_state *runtime, const bridge_message *message,
                          const uint8_t *bytes, bool may_be_lost);

// ── The HUD ──

// The picture's width over its height.
float runtime_aspect(const runtime_state *runtime);

// What the page shows over the picture. Call it once a step.
void runtime_set_hud(runtime_state *runtime, const float *values, int count);

// ── Stats panel ──

// What the physics cost in this step, in Box3D's own figures. Call it once per
// physics step; the panel adds them up.
void runtime_report_physics(runtime_state *runtime, const b3Profile *profile);

#endif // RUNTIME_H
