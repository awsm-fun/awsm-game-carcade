// RUNTIME: shared by every game; your game goes in app/src/game/ and dom/game.js
//
// runtime.c — the step loop around your game's hooks: reads the bridge rings,
// keeps the keys, the camera and the pose slots, publishes snapshots. See
// runtime.h for the contract.

#include "runtime/runtime.h"

#include <box3d/box3d.h>
#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "game/game.h"
#include "runtime/bridge.h"
#include "runtime/camera.h"
#include "runtime/math3d.h"

// ── Talking to the other threads ───────────────────────────────────────────

static void send_command(runtime_state *runtime, uint32_t type, uint32_t slot, uint32_t node,
                         uint32_t variant) {
    bridge_record rec = {.type = type, .step = runtime->step};
    rec.u[0] = slot;
    rec.u[1] = node;
    rec.u[2] = variant;
    if (!bridge_ring_push(bridge_get_ring(runtime->bridge, BRIDGE_RING_APP_TO_RENDERER), &rec)) {
        fprintf(stderr, "app: command ring full, a command was dropped\n");
    }
}

static void send_node_command(runtime_state *runtime, uint32_t type, const char *node,
                              uint32_t word1, uint32_t word2) {
    bridge_record rec = {.type = type, .step = runtime->step};
    rec.u[0] = bridge_hash(node);
    rec.u[1] = word1;
    rec.u[2] = word2;
    if (!bridge_ring_push(bridge_get_ring(runtime->bridge, BRIDGE_RING_APP_TO_RENDERER), &rec)) {
        fprintf(stderr, "app: command ring full, a command was dropped\n");
    }
}

static uint32_t float_bits(float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

void runtime_set_visible(runtime_state *runtime, const char *node, bool visible) {
    send_node_command(runtime, BRIDGE_CMD_SET_VISIBLE, node, visible ? 1u : 0u, 0u);
}

void runtime_set_uniform(runtime_state *runtime, const char *node, const char *uniform,
                         float value) {
    send_node_command(runtime, BRIDGE_CMD_SET_UNIFORM, node, bridge_hash(uniform),
                      float_bits(value));
}

void runtime_set_slot_uniform(runtime_state *runtime, uint32_t slot, const char *uniform,
                              float value) {
    send_command(runtime, BRIDGE_CMD_SET_SLOT_UNIFORM, slot, bridge_hash(uniform),
                 float_bits(value));
}

void runtime_set_light(runtime_state *runtime, const char *node, float intensity) {
    send_node_command(runtime, BRIDGE_CMD_SET_LIGHT, node, float_bits(intensity), 0u);
}

void runtime_set_scale(runtime_state *runtime, uint32_t slot, float factor) {
    send_command(runtime, BRIDGE_CMD_SET_SCALE, slot, float_bits(factor), 0u);
}

void runtime_set_clock(runtime_state *runtime, float rate) {
    send_command(runtime, BRIDGE_CMD_SET_CLOCK, float_bits(rate), 0u, 0u);
}

void runtime_set_rate(runtime_state *runtime, float rate) {
    if (rate != runtime->rate) {
        runtime->rate = rate;
        runtime_set_clock(runtime, rate);
    }
}

void runtime_set_lens(runtime_state *runtime, float f_stop) {
    send_command(runtime, BRIDGE_CMD_SET_LENS, float_bits(f_stop), 0u, 0u);
}

void runtime_send_cue(runtime_state *runtime, uint32_t cue, float value, vec3 where) {
    runtime_send_cue_more(runtime, cue, value, where, nullptr, 0);
}

void runtime_send_cue_more(runtime_state *runtime, uint32_t cue, float value, vec3 where,
                           const float *more, int count) {
    bridge_record rec = {.type = BRIDGE_CUE, .step = runtime->step};
    rec.u[0] = cue;
    rec.f[1] = value;
    rec.f[2] = where.x;
    rec.f[3] = where.y;
    rec.f[4] = where.z;
    for (int i = 0; i < count && i < RUNTIME_CUE_MORE; ++i) {
        rec.f[5 + i] = more[i];
    }
    // If the ring is full the page is not draining it (a hidden tab, say);
    // losing a sound is fine, so the result is not checked.
    (void)bridge_ring_push(bridge_get_ring(runtime->bridge, BRIDGE_RING_APP_TO_DOM), &rec);
}

bool runtime_send_message(runtime_state *runtime, const bridge_message *message,
                          const uint8_t *bytes, bool may_be_lost) {
    bridge_bytes *ring = bridge_get_bytes(runtime->bridge, BRIDGE_BYTES_APP_TO_DOM);
    bool fits = bridge_bytes_push(ring, message, bytes, may_be_lost);
    runtime->sent = runtime->sent || fits;
    return fits;
}

void runtime_read_messages(runtime_state *runtime, double now_ms) {
    bridge_bytes *ring = bridge_get_bytes(runtime->bridge, BRIDGE_BYTES_DOM_TO_APP);
    bridge_message message;
    while (bridge_bytes_pop(ring, &message, runtime->message)) {
        game_message(runtime, &runtime->game, &message, runtime->message, now_ms);
    }
    game_tend(runtime, &runtime->game, now_ms);
}

bool runtime_send_cue_throttled(runtime_state *runtime, uint32_t cue, float value, vec3 where,
                                float min_gap_s) {
    if (cue < RUNTIME_CUE_IDS) {
        uint32_t gap_steps = (uint32_t)((double)min_gap_s * (double)APP_STEP_HZ + 0.5);
        if (runtime->step - runtime->last_cue_step[cue] < gap_steps) {
            return false;
        }
        runtime->last_cue_step[cue] = runtime->step;
    }
    runtime_send_cue(runtime, cue, value, where);
    return true;
}

// ── Slots ──────────────────────────────────────────────────────────────────

static void take_node(runtime_state *runtime, uint32_t command, uint32_t slot, const char *node,
                      vec3 position, quat rotation) {
    if (slot >= GAME_SLOT_COUNT) {
        fprintf(stderr, "app: slot %u is beyond GAME_SLOT_COUNT; the node is not driven\n", slot);
        return;
    }
    runtime->slots[slot] = (runtime_slot){
        .active = true,
        .teleported = true,
        .position = position,
        .rotation = rotation,
    };
    send_command(runtime, command, slot, bridge_hash(node), 0u);
}

void runtime_bind_node(runtime_state *runtime, uint32_t slot, const char *node, vec3 position,
                       quat rotation) {
    take_node(runtime, BRIDGE_CMD_BIND, slot, node, position, rotation);
}

void runtime_spawn_node(runtime_state *runtime, uint32_t slot, const char *node, vec3 position,
                        quat rotation) {
    runtime_release_slot(runtime, slot); // whatever it showed before
    take_node(runtime, BRIDGE_CMD_SPAWN, slot, node, position, rotation);
}

void runtime_set_pose(runtime_state *runtime, uint32_t slot, vec3 position, quat rotation,
                      bool teleport) {
    if (slot >= GAME_SLOT_COUNT || !runtime->slots[slot].active) {
        return;
    }
    runtime_slot *entry = &runtime->slots[slot];
    entry->position = position;
    entry->rotation = rotation;
    entry->teleported = entry->teleported || teleport;
}

void runtime_release_slot(runtime_state *runtime, uint32_t slot) {
    if (slot >= GAME_SLOT_COUNT || !runtime->slots[slot].active) {
        return;
    }
    runtime->slots[slot].active = false;
    send_command(runtime, BRIDGE_CMD_DESPAWN, slot, 0, 0);
}

void runtime_cut(runtime_state *runtime) {
    for (int i = 0; i < GAME_SLOT_COUNT; ++i) {
        runtime->slots[i].teleported = true;
    }
}

const runtime_slot *runtime_get_slot(const runtime_state *runtime, uint32_t slot) {
    static const runtime_slot none = {0};
    return slot < GAME_SLOT_COUNT ? &runtime->slots[slot] : &none;
}

// No DESPAWN goes out: this happens when the renderer has dropped (or is about
// to drop) everything on its side too.
static void empty_slots(runtime_state *runtime) {
    for (int i = 0; i < GAME_SLOT_COUNT; ++i) {
        runtime->slots[i].active = false;
    }
    runtime->scene_ready = false;
}

// ── 1. The scene (renderer → app) ──────────────────────────────────────────
//
// The renderer sends SCENE_BEGIN, one SCENE_COLLIDER per collider node (which
// this game has no use for: its arenas are part of the build), then SCENE_READY.

bool runtime_scene_ready(const runtime_state *runtime) {
    return runtime->scene_ready;
}

bool runtime_scene_is(const runtime_state *runtime, const char *name) {
    return runtime->scene == bridge_hash(name);
}

void runtime_load_scene(runtime_state *runtime, const char *name) {
    if (runtime->reload_pending) {
        return; // already asked
    }
    bridge_record rec = {.type = BRIDGE_CMD_RELOAD_SCENE, .step = runtime->step};
    size_t length = name != nullptr ? strlen(name) : 0;
    if (length >= BRIDGE_SCENE_NAME) {
        fprintf(stderr, "app: the name of scene %s is too long\n", name);
        return;
    }
    if (length > 0) {
        memcpy(rec.u, name, length);
    }
    if (!bridge_ring_push(bridge_get_ring(runtime->bridge, BRIDGE_RING_APP_TO_RENDERER), &rec)) {
        fprintf(stderr, "app: command ring full, the scene was not reloaded\n");
        return;
    }
    empty_slots(runtime);
    runtime->reload_pending = true;
}

// A scene description is starting: the world begins again from nothing, as
// it was when the app started.
static void scene_begin(runtime_state *runtime, bool used_by_a_previous_app, uint32_t scene) {
    // The renderer describes its scene from a clean baseline: anything bound
    // or spawned before is gone on its side, so forget it here too.
    empty_slots(runtime);
    runtime->scene = scene;
    memset(runtime->last_cue_step, 0, sizeof runtime->last_cue_step);
    game_scene_begin(runtime, &runtime->game);

    if (!used_by_a_previous_app) {
        runtime->reload_pending = false; // this is the fresh scene
    } else if (GAME_RELOAD_SCENE_ON_HOT_SWAP) {
        // This app was hot-swapped into a scene another build has been
        // playing with. Skip its description and ask for a clean one.
        runtime_load_scene(runtime, nullptr);
    }
}

static void scene_ready(runtime_state *runtime) {
    runtime->scene_ready = true;
    game_scene_ready(runtime, &runtime->game);
}

static void read_scene(runtime_state *runtime) {
    bridge_ring *ring = bridge_get_ring(runtime->bridge, BRIDGE_RING_RENDERER_TO_APP);
    bridge_record rec;
    while (bridge_ring_pop(ring, &rec)) {
        switch (rec.type) {
        case BRIDGE_SCENE_BEGIN:
            scene_begin(runtime, rec.u[0] != 0, rec.u[1]);
            break;
        case BRIDGE_SCENE_READY:
            if (!runtime->reload_pending) {
                scene_ready(runtime);
            }
            break;
        default:
            break; // a collider, or a record type this app does not know: skip it
        }
    }
}

// ── 2. Input (dom → app) ───────────────────────────────────────────────────
//
// Everything arrives as records on the dom → app ring, in the order it
// happened: keys going down and up, pointer presses, moves and releases, the
// wheel. Which keys are held is worked out from those records too
// (runtime_key_held), rather than read from the page's live bridge_input
// bits, so that a step sees exactly the input that has been applied, and a
// tap shorter than a frame is not lost between two steps.
//
// In the browser the records are applied one page frame at a time, in the
// first step of each burst (runtime_frame_input; see BRIDGE_EV_FRAME_MARK in
// bridge.h for why).

static void key_event(runtime_state *runtime, uint32_t key, bool down) {
    if (key == BRIDGE_KEY_NONE || key >= BRIDGE_KEY_COUNT) {
        return;
    }
    uint32_t bit = 1u << (key % 32u);
    if (down) {
        runtime->keys_down[key / 32u] |= bit;
        runtime->keys_tapped[key / 32u] |= bit;
    } else {
        runtime->keys_down[key / 32u] &= ~bit;
    }
    // Held keys are remembered either way; the game only hears about presses
    // once there is a world for them to act on.
    if (runtime->scene_ready) {
        game_key(runtime, &runtime->game, key, down);
    }
}

static float stick_value(float value) {
    return isfinite(value) ? clampf(value, -1.0f, 1.0f) : 0.0f;
}

static void apply_input(runtime_state *runtime, const bridge_record *rec) {
    runtime_pointer pointer;
    switch (rec->type) {
    case BRIDGE_EV_KEY:
        key_event(runtime, rec->u[0], rec->u[1] != 0);
        return;
    case BRIDGE_EV_POINTER_DOWN:
    case BRIDGE_EV_POINTER_UP:
        pointer = (runtime_pointer){
            .kind = rec->type == BRIDGE_EV_POINTER_DOWN ? RUNTIME_POINTER_DOWN : RUNTIME_POINTER_UP,
            .button = rec->u[0],
            .ndc_x = rec->f[1],
            .ndc_y = rec->f[2],
            .device = rec->u[3],
            .time_us = rec->u[4],
        };
        break;
    case BRIDGE_EV_POINTER_MOVE:
        pointer = (runtime_pointer){
            .kind = RUNTIME_POINTER_MOVE,
            .dx = rec->f[0],
            .dy = rec->f[1],
            .ndc_x = rec->f[2],
            .ndc_y = rec->f[3],
            .buttons = rec->u[4],
            .device = rec->u[5],
            .time_us = rec->u[6],
        };
        break;
    case BRIDGE_EV_WHEEL:
        pointer = (runtime_pointer){.kind = RUNTIME_POINTER_WHEEL, .dy = rec->f[0]};
        break;
    case BRIDGE_EV_DEV_START:
        game_dev_start(runtime, &runtime->game, rec->u[0]);
        return;
    case BRIDGE_EV_MENU:
        game_menu(runtime, &runtime->game, rec->u[0], rec->u[1]);
        return;
    case BRIDGE_EV_STICK:
        runtime->sticks = (runtime_sticks){
            .steer = stick_value(rec->f[0]),
            .drive = stick_value(rec->f[1]),
            .look_x = stick_value(rec->f[2]),
            .look_y = stick_value(rec->f[3]),
        };
        return;
    default:
        return; // a FRAME_MARK, or a record type this app does not know: skip it
    }
    game_pointer(runtime, &runtime->game, &pointer);
}

// Takes records off the ring into the queue while there is room, noting when.
static void pull_input(runtime_state *runtime, uint32_t frame_time_us) {
    runtime_input *in = &runtime->input;
    bridge_ring *ring = bridge_get_ring(runtime->bridge, BRIDGE_RING_DOM_TO_APP);
    while (in->count < RUNTIME_INPUT_QUEUE && bridge_ring_pop(ring, &in->queue[in->count])) {
        bridge_record *rec = &in->queue[in->count];
        rec->step = frame_time_us;
        if (rec->type == BRIDGE_EV_FRAME_MARK) {
            in->seen_mark = true;
        }
        in->count += 1;
    }
}

void runtime_frame_input(runtime_state *runtime, uint32_t frame_time_us, double period_ms) {
    runtime_input *in = &runtime->input;
    in->framed = true;
    pull_input(runtime, frame_time_us);

    // A page that sends no marks (an older one), or a game that wants its
    // input the moment it arrives: apply everything now.
    if (GAME_IMMEDIATE_INPUT || !in->seen_mark) {
        in->released = in->count;
        return;
    }
    // Up to and including the newest mark at or before the cutoff. Marks come
    // in time order, so every mark after a late one is late too. Half a frame
    // of margin makes the choice robust to how the page's frame and this one
    // are phased: this frame's own mark is always left for the next burst,
    // and the previous frame's is always taken.
    uint32_t cutoff = frame_time_us - (uint32_t)llround(period_ms * 500.0);
    for (int i = in->released; i < in->count; ++i) {
        const bridge_record *rec = &in->queue[i];
        if (rec->type != BRIDGE_EV_FRAME_MARK) {
            continue;
        }
        if ((int32_t)(rec->u[0] - cutoff) > 0) {
            break;
        }
        in->released = i + 1;
    }
    // Input still waiting for its mark after RUNTIME_MARK_TIMEOUT_US: apply it
    // anyway (a lost mark, a page that stalled half way through a frame).
    if (in->released < in->count && (int32_t)(frame_time_us - in->queue[in->released].step) >
                                        (int32_t)RUNTIME_MARK_TIMEOUT_US) {
        in->released = in->count;
    }
}

static void read_input(runtime_state *runtime) {
    runtime_input *in = &runtime->input;
    if (!in->framed) {
        // No frame loop (most tests): apply whatever has arrived.
        bridge_ring *ring = bridge_get_ring(runtime->bridge, BRIDGE_RING_DOM_TO_APP);
        bridge_record rec;
        while (bridge_ring_pop(ring, &rec)) {
            apply_input(runtime, &rec);
        }
        return;
    }
    if (in->released == 0) {
        return; // a later step of the burst: its input went in the first one
    }
    for (int i = 0; i < in->released; ++i) {
        apply_input(runtime, &in->queue[i]);
    }
    in->count -= in->released;
    memmove(in->queue, in->queue + in->released, (size_t)in->count * sizeof in->queue[0]);
    in->released = 0;
}

bool runtime_key_held(const runtime_state *runtime, uint32_t key) {
    if (key >= BRIDGE_KEY_COUNT) {
        return false;
    }
    uint32_t word = runtime->keys_down[key / 32u] | runtime->keys_tapped[key / 32u];
    return ((word >> (key % 32u)) & 1u) != 0;
}

runtime_sticks runtime_get_sticks(const runtime_state *runtime) {
    return runtime->sticks;
}

void runtime_pointer_now(const runtime_state *runtime, float *ndc_x, float *ndc_y) {
    bridge_input *input = bridge_get_input(runtime->bridge);
    *ndc_x = bridge_pointer_ndc_x(input);
    *ndc_y = bridge_pointer_ndc_y(input);
}

view_camera *runtime_get_camera(runtime_state *runtime) {
    return &runtime->camera;
}

uint32_t runtime_current_step(const runtime_state *runtime) {
    return runtime->step;
}

// ── Timing (for the stats panel) ───────────────────────────────────────────
//
// The panel shows the step in two parts: the app's own code (the runtime and
// your game), and Box3D's step, which the game reports. Each has
// a breakdown, measured only while the panel has it open (runtime->profile,
// runtime->profile_physics). These are their entries in the bridge's timing
// table.
enum {
    // The step's own code, in the order it runs.
    PHASE_SCENE,
    PHASE_INPUT,
    PHASE_LOGIC,
    PHASE_PUBLISH,
    // The stages of b3World_Step, and the parts of its solve stage, as
    // Box3D reports them (b3Profile).
    STAGE_PAIRS,
    STAGE_COLLIDE,
    STAGE_SOLVE,
    STAGE_SENSORS,
    SOLVE_SETUP,
    SOLVE_CONSTRAINTS,
    SOLVE_TRANSFORMS,
    SOLVE_REFIT,
    SOLVE_BULLETS,
    SOLVE_SLEEP,
    TIMING_ENTRIES,
};
static_assert(TIMING_ENTRIES <= BRIDGE_TIMING_APP_SLOTS, "more entries than the app's slots");

float runtime_aspect(const runtime_state *runtime) {
    return bridge_canvas_aspect(bridge_get_input(runtime->bridge));
}

void runtime_set_hud(runtime_state *runtime, const float *values, int count) {
    bridge_hud_write(runtime->bridge, values, count);
}

static void name_timings(bridge_header *bridge) {
    bridge_timing_name(bridge, PHASE_SCENE, BRIDGE_TIMING_APP_PHASE, "read scene");
    bridge_timing_name(bridge, PHASE_INPUT, BRIDGE_TIMING_APP_PHASE, "read input");
    bridge_timing_name(bridge, PHASE_LOGIC, BRIDGE_TIMING_APP_PHASE, "game logic");
    bridge_timing_name(bridge, PHASE_PUBLISH, BRIDGE_TIMING_APP_PHASE, "publish");
    bridge_timing_name(bridge, STAGE_PAIRS, BRIDGE_TIMING_PHYSICS_STAGE, "find pairs");
    bridge_timing_name(bridge, STAGE_COLLIDE, BRIDGE_TIMING_PHYSICS_STAGE, "collide");
    bridge_timing_name(bridge, STAGE_SOLVE, BRIDGE_TIMING_PHYSICS_STAGE, "solve");
    bridge_timing_name(bridge, STAGE_SENSORS, BRIDGE_TIMING_PHYSICS_STAGE, "sensors");
    bridge_timing_name(bridge, SOLVE_SETUP, BRIDGE_TIMING_PHYSICS_SOLVE, "set up");
    bridge_timing_name(bridge, SOLVE_CONSTRAINTS, BRIDGE_TIMING_PHYSICS_SOLVE, "constraints");
    bridge_timing_name(bridge, SOLVE_TRANSFORMS, BRIDGE_TIMING_PHYSICS_SOLVE, "update bodies");
    bridge_timing_name(bridge, SOLVE_REFIT, BRIDGE_TIMING_PHYSICS_SOLVE, "refit the tree");
    bridge_timing_name(bridge, SOLVE_BULLETS, BRIDGE_TIMING_PHYSICS_SOLVE, "fast bodies");
    bridge_timing_name(bridge, SOLVE_SLEEP, BRIDGE_TIMING_PHYSICS_SOLVE, "sleep");
}

// While profiling: charges the time since the last lap to `phase` and starts
// the next one. (Box3D's clock, since it is there on every platform.)
static void lap(runtime_state *runtime, uint32_t phase) {
    if (runtime->profile) {
        bridge_timing_add(runtime->bridge, phase,
                          (double)b3GetMillisecondsAndReset(&runtime->lap_ticks));
    }
}

void runtime_report_physics(runtime_state *runtime, const b3Profile *profile) {
    runtime->physics_ms += (double)profile->step;
    if (!runtime->profile_physics) {
        return;
    }
    bridge_header *bridge = runtime->bridge;
    bridge_timing_add(bridge, STAGE_PAIRS, (double)profile->pairs);
    bridge_timing_add(bridge, STAGE_COLLIDE, (double)profile->collide);
    bridge_timing_add(bridge, STAGE_SOLVE, (double)profile->solve);
    bridge_timing_add(bridge, STAGE_SENSORS, (double)profile->sensors);
    bridge_timing_add(bridge, SOLVE_SETUP, (double)profile->solverSetup);
    bridge_timing_add(bridge, SOLVE_CONSTRAINTS, (double)profile->constraints);
    bridge_timing_add(bridge, SOLVE_TRANSFORMS, (double)profile->transforms);
    bridge_timing_add(bridge, SOLVE_REFIT, (double)profile->refit);
    bridge_timing_add(bridge, SOLVE_BULLETS, (double)profile->bullets);
    bridge_timing_add(bridge, SOLVE_SLEEP, (double)profile->sleepIslands);
}

// ── 3. Publishing ──────────────────────────────────────────────────────────

static void publish_snapshot(runtime_state *runtime) {
    bridge_snapshot_header *snapshot = bridge_snapshot_begin(runtime->bridge, runtime->step);
    snapshot->camera = camera_to_bridge(&runtime->camera);
    // Frame-clock microseconds, wrapped; 0 is kept for "no time" (bridge.h).
    uint32_t time_us = (uint32_t)llround(runtime->step_time_ms * 1000.0);
    snapshot->time_us = time_us != 0 ? time_us : 1u;

    bridge_pose *poses = bridge_snapshot_poses(snapshot);
    uint32_t pose_count = 0;
    uint32_t active = 0;
    for (int i = 0; i < GAME_SLOT_COUNT; ++i) {
        runtime_slot *slot = &runtime->slots[i];
        uint32_t flags = 0;
        if (slot->active) {
            flags = (uint32_t)BRIDGE_POSE_ACTIVE;
            if (slot->teleported) {
                flags |= (uint32_t)BRIDGE_POSE_TELEPORT;
            }
            pose_count = (uint32_t)i + 1u;
            active += 1;
        }
        poses[i] = (bridge_pose){
            .position = {slot->position.x, slot->position.y, slot->position.z},
            .rotation = {slot->rotation.x, slot->rotation.y, slot->rotation.z, slot->rotation.w},
            .flags = flags,
        };
        slot->teleported = false;
    }
    snapshot->pose_count = pose_count;
    bridge_snapshot_publish(runtime->bridge, snapshot);

    atomic_store_explicit(&bridge_get_stats(runtime->bridge)->active_poses, active,
                          memory_order_relaxed);
}

// ── The step ───────────────────────────────────────────────────────────────

void runtime_init(runtime_state *runtime, bridge_header *bridge) {
    // memset rather than assigning a compound literal: runtime_state is large
    // (the input queue alone is 32 KB) and a literal would be built on the
    // stack.
    memset(runtime, 0, sizeof *runtime);
    runtime->bridge = bridge;
    runtime->rate = 1.0f;
    name_timings(bridge);
    game_init(runtime, &runtime->game);
}

void runtime_step(runtime_state *runtime, float dt) {
    runtime->step += 1;
    if (runtime->profile) {
        runtime->lap_ticks = b3GetTicks();
    }

    read_scene(runtime);
    lap(runtime, PHASE_SCENE);
    read_input(runtime);
    lap(runtime, PHASE_INPUT);
    // Before the scene is known there is nothing to simulate, but the
    // snapshot still goes out: it carries the camera the renderer draws with.
    if (runtime->scene_ready) {
        game_update(runtime, &runtime->game, dt);
    }
    // The game's physics are part of this.
    lap(runtime, PHASE_LOGIC);
    publish_snapshot(runtime);
    // A tap counts for one step only.
    runtime->keys_tapped[0] = 0;
    runtime->keys_tapped[1] = 0;
    lap(runtime, PHASE_PUBLISH);
}

void runtime_follow(runtime_state *runtime, double now_ms, double frame_ms) {
    constexpr double STEP_MS = 1000.0 / (double)APP_STEP_HZ;
    read_scene(runtime);
    // Also while hidden: a key that was let go must not stay down for the others.
    read_input(runtime);
    if (!game_online()) {
        return; // the player has just left it
    }
    double moment = game_advance(runtime, &runtime->game, now_ms);
    runtime->keys_tapped[0] = 0;
    runtime->keys_tapped[1] = 0;
    if (frame_ms < 0.0) {
        return;
    }
    // The renderer draws the moment one step before this frame, and waits for a
    // snapshot that reaches it. When there is nothing new (the match waits for the
    // others), it gets the same picture once more, for that moment.
    double needed = frame_ms - STEP_MS;
    bool shows_new = moment >= 0.0 && runtime->scene_ready;
    bool publishes = shows_new || runtime->step_time_ms < needed;
    if (publishes) {
        runtime->step += 1; // before the commands, which are for this step
        runtime->step_time_ms = shows_new && moment > needed ? moment : needed;
    }
    if (runtime->scene_ready) {
        game_show(runtime, &runtime->game);
    }
    if (publishes) {
        publish_snapshot(runtime);
    }
}
