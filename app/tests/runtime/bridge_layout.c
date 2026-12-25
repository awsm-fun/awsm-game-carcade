// RUNTIME: shared by every game; your game goes in app/src/game/ and dom/game.js
//
// Prints the bridge block's layout, as this compiler sees it, as JSON.
//
// tools/check-bridge.mjs compares it with the hand-written mirrors
// (renderer/src/bridge.rs, dom/runtime/bridge.js, dom/layout.js and audio/mixer/src/layout.rs), so
// a field that moves here without its mirrors being updated fails `task test` instead of drawing
// garbage. When you add a field or a constant that a mirror uses, add it
// here too: a mirror may only name things this file prints.

#include <stddef.h>
#include <stdio.h>

#include "game/hud.h"
#include "net/net.h"
#include "runtime/bridge.h"
#include "sim/arena.h"
#include "sim/tuning.h"

static bool first_group = true;
static bool first_entry = true;

static void group(const char *name) {
    printf("%s\n  \"%s\": {", first_group ? "" : "\n  },", name);
    first_group = false;
    first_entry = true;
}

static void entry(const char *name, size_t value) {
    printf("%s\n    \"%s\": %zu", first_entry ? "" : ",", name, value);
    first_entry = false;
}

#define OFFSET(type, field) entry(#field, offsetof(type, field))

int main(void) {
    printf("{");

    group("handshake");
    entry("magic", BRIDGE_MAGIC);
    entry("version", BRIDGE_VERSION);

    group("header");
    OFFSET(bridge_header, magic);
    OFFSET(bridge_header, version);
    OFFSET(bridge_header, total_size);
    OFFSET(bridge_header, header_size);
    OFFSET(bridge_header, step_hz);
    OFFSET(bridge_header, frame_tick);
    OFFSET(bridge_header, latest_step);
    OFFSET(bridge_header, wake);
    OFFSET(bridge_header, input_offset);
    OFFSET(bridge_header, input_size);
    OFFSET(bridge_header, stats_offset);
    OFFSET(bridge_header, stats_size);
    OFFSET(bridge_header, snapshot_offset);
    OFFSET(bridge_header, snapshot_count);
    OFFSET(bridge_header, snapshot_stride);
    OFFSET(bridge_header, snapshot_header_size);
    OFFSET(bridge_header, pose_capacity);
    OFFSET(bridge_header, pose_stride);
    OFFSET(bridge_header, ring_offset);
    OFFSET(bridge_header, ring_header_size);
    OFFSET(bridge_header, record_size);
    OFFSET(bridge_header, timing_offset);
    OFFSET(bridge_header, timing_capacity);
    OFFSET(bridge_header, timing_stride);
    OFFSET(bridge_header, hud_offset);
    OFFSET(bridge_header, hud_words);
    OFFSET(bridge_header, bytes_header_size);
    OFFSET(bridge_header, bytes_offset);
    OFFSET(bridge_header, frame_time_us);
    OFFSET(bridge_header, frame_time_valid);

    group("input");
    OFFSET(bridge_input, keys);
    OFFSET(bridge_input, canvas_width);
    OFFSET(bridge_input, canvas_height);
    OFFSET(bridge_input, pointer_ndc_x);
    OFFSET(bridge_input, pointer_ndc_y);
    OFFSET(bridge_input, pointer_buttons);

    group("stats");
    OFFSET(bridge_stats, step_work_us);
    OFFSET(bridge_stats, active_poses);
    OFFSET(bridge_stats, frame_count);
    OFFSET(bridge_stats, frame_work_us);
    OFFSET(bridge_stats, gpu_frame_us);
    OFFSET(bridge_stats, gpu_frame_count);
    OFFSET(bridge_stats, solver_threads);
    OFFSET(bridge_stats, frame_span_us);
    OFFSET(bridge_stats, app_late);
    OFFSET(bridge_stats, detail);
    OFFSET(bridge_stats, physics_step_us);
    OFFSET(bridge_stats, frame_interval);
    OFFSET(bridge_stats, paced_skips);

    group("timing");
    OFFSET(bridge_timing, kind);
    OFFSET(bridge_timing, total_ns);
    OFFSET(bridge_timing, count);
    OFFSET(bridge_timing, name);
    entry("name_size", sizeof(((bridge_timing *)0)->name));
    entry("app_slots", BRIDGE_TIMING_APP_SLOTS);

    group("timing_kind");
    entry("app_phase", BRIDGE_TIMING_APP_PHASE);
    entry("renderer_phase", BRIDGE_TIMING_RENDERER_PHASE);
    entry("renderer_pass", BRIDGE_TIMING_RENDERER_PASS);
    entry("gpu_pass", BRIDGE_TIMING_GPU_PASS);
    entry("renderer_prep", BRIDGE_TIMING_RENDERER_PREP);
    entry("renderer_submit", BRIDGE_TIMING_RENDERER_SUBMIT);
    entry("renderer_hook", BRIDGE_TIMING_RENDERER_HOOK);
    entry("physics_stage", BRIDGE_TIMING_PHYSICS_STAGE);
    entry("physics_solve", BRIDGE_TIMING_PHYSICS_SOLVE);

    group("detail");
    entry("app", BRIDGE_DETAIL_APP);
    entry("renderer", BRIDGE_DETAIL_RENDERER);
    entry("gpu", BRIDGE_DETAIL_GPU);
    entry("physics", BRIDGE_DETAIL_PHYSICS);

    group("snapshot");
    OFFSET(bridge_snapshot_header, version);
    OFFSET(bridge_snapshot_header, step);
    OFFSET(bridge_snapshot_header, pose_count);
    OFFSET(bridge_snapshot_header, time_us);
    OFFSET(bridge_snapshot_header, camera);

    group("camera");
    OFFSET(bridge_camera, eye);
    OFFSET(bridge_camera, target);
    OFFSET(bridge_camera, up);
    OFFSET(bridge_camera, fov_y);
    OFFSET(bridge_camera, near);
    OFFSET(bridge_camera, far);

    group("pose");
    OFFSET(bridge_pose, position);
    OFFSET(bridge_pose, rotation);
    OFFSET(bridge_pose, flags);

    group("ring");
    OFFSET(bridge_ring, head);
    OFFSET(bridge_ring, tail);
    OFFSET(bridge_ring, capacity);
    OFFSET(bridge_ring, dropped);

    group("bytes");
    OFFSET(bridge_bytes, head);
    OFFSET(bridge_bytes, tail);
    OFFSET(bridge_bytes, capacity);
    OFFSET(bridge_bytes, dropped);
    OFFSET(bridge_bytes, broken);
    entry("kept", BRIDGE_BYTES_KEPT);

    group("message");
    OFFSET(bridge_message, length);
    OFFSET(bridge_message, type);
    OFFSET(bridge_message, u);
    entry("max", BRIDGE_MESSAGE_MAX);

    group("bytes_index");
    entry("dom_to_app", BRIDGE_BYTES_DOM_TO_APP);
    entry("app_to_dom", BRIDGE_BYTES_APP_TO_DOM);

    group("record");
    OFFSET(bridge_record, type);
    OFFSET(bridge_record, step);
    entry("payload", offsetof(bridge_record, u));

    group("size");
    entry("header", sizeof(bridge_header));
    entry("input", sizeof(bridge_input));
    entry("stats", sizeof(bridge_stats));
    entry("camera", sizeof(bridge_camera));
    entry("snapshot_header", sizeof(bridge_snapshot_header));
    entry("pose", sizeof(bridge_pose));
    entry("ring", sizeof(bridge_ring));
    entry("bytes", sizeof(bridge_bytes));
    entry("message", sizeof(bridge_message));
    entry("record", sizeof(bridge_record));
    entry("timing", sizeof(bridge_timing));

    group("ring_index");
    entry("dom_to_app", BRIDGE_RING_DOM_TO_APP);
    entry("renderer_to_app", BRIDGE_RING_RENDERER_TO_APP);
    entry("app_to_renderer", BRIDGE_RING_APP_TO_RENDERER);
    entry("app_to_dom", BRIDGE_RING_APP_TO_DOM);

    group("record_type");
    entry("ev_key", BRIDGE_EV_KEY);
    entry("ev_pointer_down", BRIDGE_EV_POINTER_DOWN);
    entry("ev_pointer_up", BRIDGE_EV_POINTER_UP);
    entry("ev_pointer_move", BRIDGE_EV_POINTER_MOVE);
    entry("ev_wheel", BRIDGE_EV_WHEEL);
    entry("ev_frame_mark", BRIDGE_EV_FRAME_MARK);
    entry("ev_stick", BRIDGE_EV_STICK);
    entry("ev_dev_start", BRIDGE_EV_DEV_START);
    entry("ev_menu", BRIDGE_EV_MENU);
    entry("scene_begin", BRIDGE_SCENE_BEGIN);
    entry("scene_collider", BRIDGE_SCENE_COLLIDER);
    entry("scene_ready", BRIDGE_SCENE_READY);
    entry("cmd_bind", BRIDGE_CMD_BIND);
    entry("cmd_spawn", BRIDGE_CMD_SPAWN);
    entry("cmd_despawn", BRIDGE_CMD_DESPAWN);
    entry("cmd_reload_scene", BRIDGE_CMD_RELOAD_SCENE);
    entry("cmd_set_visible", BRIDGE_CMD_SET_VISIBLE);
    entry("cmd_set_uniform", BRIDGE_CMD_SET_UNIFORM);
    entry("cmd_set_light", BRIDGE_CMD_SET_LIGHT);
    entry("cmd_set_lens", BRIDGE_CMD_SET_LENS);
    entry("cmd_set_scale", BRIDGE_CMD_SET_SCALE);
    entry("cmd_set_clock", BRIDGE_CMD_SET_CLOCK);
    entry("cmd_set_slot_uniform", BRIDGE_CMD_SET_SLOT_UNIFORM);
    entry("cue", BRIDGE_CUE);

    group("shape");
    entry("box", BRIDGE_SHAPE_BOX);
    entry("sphere", BRIDGE_SHAPE_SPHERE);
    entry("capsule", BRIDGE_SHAPE_CAPSULE);
    entry("cylinder", BRIDGE_SHAPE_CYLINDER);
    entry("cone", BRIDGE_SHAPE_CONE);

    group("scene");
    entry("name", BRIDGE_SCENE_NAME);

    group("pose_flag");
    entry("active", BRIDGE_POSE_ACTIVE);
    entry("teleport", BRIDGE_POSE_TELEPORT);

    group("hud_block");
    entry("sequence", offsetof(bridge_hud, sequence));
    entry("words", offsetof(bridge_hud, words));

    group("button");
    entry("cancelled", BRIDGE_BUTTON_CANCELLED);

    group("pointer");
    entry("mouse", BRIDGE_POINTER_MOUSE);
    entry("touch", BRIDGE_POINTER_TOUCH);
    entry("pen", BRIDGE_POINTER_PEN);

    group("key");
    entry("forward", BRIDGE_KEY_FORWARD);
    entry("back", BRIDGE_KEY_BACK);
    entry("left", BRIDGE_KEY_LEFT);
    entry("right", BRIDGE_KEY_RIGHT);
    entry("handbrake", BRIDGE_KEY_HANDBRAKE);
    entry("hop", BRIDGE_KEY_HOP);
    entry("turbo", BRIDGE_KEY_TURBO);
    entry("fire", BRIDGE_KEY_FIRE);
    entry("special", BRIDGE_KEY_SPECIAL);
    entry("parry", BRIDGE_KEY_PARRY);
    entry("weapon_next", BRIDGE_KEY_WEAPON_NEXT);
    entry("weapon_previous", BRIDGE_KEY_WEAPON_PREVIOUS);
    entry("weapon_1", BRIDGE_KEY_WEAPON_1);
    entry("weapon_2", BRIDGE_KEY_WEAPON_2);
    entry("weapon_3", BRIDGE_KEY_WEAPON_3);
    entry("camera", BRIDGE_KEY_CAMERA);
    entry("look_back", BRIDGE_KEY_LOOK_BACK);
    entry("horn", BRIDGE_KEY_HORN);
    entry("pause", BRIDGE_KEY_PAUSE);
    entry("confirm", BRIDGE_KEY_CONFIRM);
    entry("away", BRIDGE_KEY_AWAY);
    entry("calm", BRIDGE_KEY_CALM);
    entry("skip", BRIDGE_KEY_SKIP);
    entry("weapon", BRIDGE_KEY_WEAPON);
    entry("count", BRIDGE_KEY_COUNT);

    // The game's own (game/hud.h, dom/layout.js).
    group("game_screen");
    entry("title", GAME_SCREEN_TITLE);
    entry("play", GAME_SCREEN_PLAY);
    entry("paused", GAME_SCREEN_PAUSED);
    entry("results", GAME_SCREEN_RESULTS);
    entry("garage", GAME_SCREEN_GARAGE);

    group("game_menu");
    entry("play", GAME_MENU_PLAY);
    entry("pause", GAME_MENU_PAUSE);
    entry("resume", GAME_MENU_RESUME);
    entry("restart", GAME_MENU_RESTART);
    entry("title", GAME_MENU_TITLE);
    entry("garage", GAME_MENU_GARAGE);
    entry("next", GAME_MENU_NEXT);
    entry("shake", GAME_MENU_SHAKE);
    entry("camera", GAME_MENU_CAMERA);
    entry("wide", GAME_MENU_WIDE);
    entry("distance", GAME_MENU_DISTANCE);
    entry("height", GAME_MENU_HEIGHT);
    entry("steady", GAME_MENU_STEADY);
    entry("reversed", GAME_MENU_REVERSED);
    entry("arena", GAME_MENU_ARENA);
    entry("car", GAME_MENU_CAR);

    group("arena");
    entry("boardwalk", ARENA_BOARDWALK);
    entry("proving", ARENA_PROVING);
    entry("neon_mile", ARENA_NEON_MILE);
    entry("drydock", ARENA_DRYDOCK);
    entry("gladeport", ARENA_GLADEPORT);

    group("game_hud");
    entry("screen", GAME_HUD_SCREEN);
    entry("match", GAME_HUD_MATCH);
    entry("phase", GAME_HUD_PHASE);
    entry("clock", GAME_HUD_CLOCK);
    entry("me", GAME_HUD_ME);
    entry("leader", GAME_HUD_LEADER);
    entry("skill", GAME_HUD_SKILL);
    entry("camera", GAME_HUD_CAMERA);
    entry("health", GAME_HUD_HEALTH);
    entry("turbo", GAME_HUD_TURBO);
    entry("heat", GAME_HUD_HEAT);
    entry("jammed", GAME_HUD_JAMMED);
    entry("weapon", GAME_HUD_WEAPON);
    entry("ammo", GAME_HUD_AMMO);
    entry("parry", GAME_HUD_PARRY);
    entry("shield", GAME_HUD_SHIELD);
    entry("wrecked", GAME_HUD_WRECKED);
    entry("speed", GAME_HUD_SPEED);
    entry("chain", GAME_HUD_CHAIN);
    entry("threat", GAME_HUD_THREAT);
    entry("threat_at", GAME_HUD_THREAT_AT);
    entry("speed_marks", GAME_HUD_SPEED_MARKS);
    entry("armour_marks", GAME_HUD_ARMOUR_MARKS);
    entry("grip_marks", GAME_HUD_GRIP_MARKS);
    entry("special", GAME_HUD_SPECIAL);
    entry("special_kind", GAME_HUD_SPECIAL_KIND);
    entry("cars", GAME_HUD_CARS);
    entry("sound", GAME_HUD_SOUND);
    entry("stage", GAME_HUD_STAGE);
    entry("stages", GAME_HUD_STAGES);
    entry("run_score", GAME_HUD_RUN_SCORE);
    entry("arena", GAME_HUD_ARENA);
    entry("next_arena", GAME_HUD_NEXT_ARENA);
    entry("boss", GAME_HUD_BOSS);
    entry("boss_here", GAME_HUD_BOSS_HERE);
    entry("boss_hit", GAME_HUD_BOSS_HIT);
    entry("bolt", GAME_HUD_BOLT);
    entry("count", GAME_HUD_COUNT);

    group("game_hud_car");
    entry("score", GAME_HUD_CAR_SCORE);
    entry("health", GAME_HUD_CAR_HEALTH);
    entry("wrecks", GAME_HUD_CAR_WRECKS);
    entry("deaths", GAME_HUD_CAR_DEATHS);
    entry("seen", GAME_HUD_CAR_SEEN);
    entry("x", GAME_HUD_CAR_X);
    entry("y", GAME_HUD_CAR_Y);
    entry("angle", GAME_HUD_CAR_ANGLE);
    entry("far", GAME_HUD_CAR_FAR);
    entry("temper", GAME_HUD_CAR_TEMPER);
    entry("kind", GAME_HUD_CAR_KIND);
    entry("size", GAME_HUD_CAR_SIZE);

    group("game_cue");
    entry("car", GAME_CUE_CAR);
    entry("other", GAME_CUE_OTHER);
    entry("normal", GAME_CUE_NORMAL);
    entry("made_of", GAME_CUE_MADE_OF);
    entry("bounce", GAME_CUE_BOUNCE);

    group("car");
    entry("kinds", CAR_KINDS);

    group("game_sound");
    entry("eye", GAME_SOUND_EYE);
    entry("target", GAME_SOUND_TARGET);
    entry("watched", GAME_SOUND_WATCHED);
    entry("cars", GAME_SOUND_CARS);
    entry("shot", GAME_SOUND_SHOT);
    entry("shots", GAME_SOUND_SHOTS);
    entry("fire", GAME_SOUND_FIRE);
    entry("wheel", GAME_SOUND_WHEEL);
    entry("arena", GAME_SOUND_ARENA);
    entry("tram", GAME_SOUND_TRAM);
    entry("crane", GAME_SOUND_CRANE);
    entry("storm", GAME_SOUND_STORM);
    entry("waits", GAME_SOUND_WAITS);
    entry("boss", GAME_SOUND_BOSS);
    entry("count", GAME_SOUND_COUNT);

    group("game_sound_wheel");
    entry("at", GAME_SOUND_WHEEL_AT);
    entry("there", GAME_SOUND_WHEEL_THERE);
    entry("rolls", GAME_SOUND_WHEEL_ROLLS);

    group("game_sound_boss");
    entry("state", GAME_SOUND_BOSS_STATE);
    entry("at", GAME_SOUND_BOSS_AT);
    entry("velocity", GAME_SOUND_BOSS_VELOCITY);
    entry("left", GAME_SOUND_BOSS_LEFT);

    group("game_sound_tram");
    entry("gate", GAME_SOUND_TRAM_GATE);
    entry("nose", GAME_SOUND_TRAM_NOSE);
    entry("tail", GAME_SOUND_TRAM_TAIL);
    entry("until", GAME_SOUND_TRAM_UNTIL);
    entry("speed", GAME_SOUND_TRAM_SPEED);

    group("game_sound_crane");
    entry("at", GAME_SOUND_CRANE_AT);
    entry("until", GAME_SOUND_CRANE_UNTIL);
    entry("holds", GAME_SOUND_CRANE_HOLDS);

    group("game_sound_storm");
    entry("at", GAME_SOUND_STORM_AT);
    entry("on", GAME_SOUND_STORM_ON);
    entry("strikes", GAME_SOUND_STORM_STRIKES);
    entry("way", GAME_SOUND_STORM_WAY);
    entry("until", GAME_SOUND_STORM_UNTIL);
    entry("blows", GAME_SOUND_STORM_BLOWS);
    entry("rain", GAME_SOUND_STORM_RAIN);

    group("game_sound_car");
    entry("at", GAME_SOUND_CAR_AT);
    entry("velocity", GAME_SOUND_CAR_VELOCITY);
    entry("kind", GAME_SOUND_CAR_KIND);
    entry("speed", GAME_SOUND_CAR_SPEED);
    entry("drive", GAME_SOUND_CAR_DRIVE);
    entry("boost", GAME_SOUND_CAR_BOOST);
    entry("wheels", GAME_SOUND_CAR_WHEELS);
    entry("slip_front", GAME_SOUND_CAR_SLIP_FRONT);
    entry("slip_back", GAME_SOUND_CAR_SLIP_BACK);
    entry("tread", GAME_SOUND_CAR_TREAD);
    entry("surface", GAME_SOUND_CAR_SURFACE);
    entry("scrape", GAME_SOUND_CAR_SCRAPE);
    entry("scrape_on", GAME_SOUND_CAR_SCRAPE_ON);
    entry("sunk", GAME_SOUND_CAR_SUNK);
    entry("horn", GAME_SOUND_CAR_HORN);
    entry("water", GAME_SOUND_CAR_WATER);
    entry("size", GAME_SOUND_CAR_SIZE);

    group("game_sound_shot");
    entry("kind", GAME_SOUND_SHOT_KIND);
    entry("slot", GAME_SOUND_SHOT_SLOT);
    entry("at", GAME_SOUND_SHOT_AT);
    entry("velocity", GAME_SOUND_SHOT_VELOCITY);
    entry("close", GAME_SOUND_SHOT_CLOSE);
    entry("size", GAME_SOUND_SHOT_SIZE);

    group("game_sound_of");
    entry("wood", ARENA_SURFACE_WOOD);
    entry("concrete", ARENA_SURFACE_CONCRETE);
    entry("metal", ARENA_SURFACE_METAL);
    entry("sand", ARENA_SURFACE_SAND);
    entry("car", GAME_SOUND_OF_CAR);
    entry("crate", GAME_SOUND_OF_PROP + ARENA_PROP_CRATE);
    entry("barrel", GAME_SOUND_OF_PROP + ARENA_PROP_BARREL);
    entry("ball", GAME_SOUND_OF_PROP + ARENA_PROP_BALL);
    entry("bin", GAME_SOUND_OF_PROP + ARENA_PROP_BIN);
    entry("panel", GAME_SOUND_OF_PANEL);
    entry("bumper", GAME_SOUND_OF_BUMPER);
    entry("tyre", GAME_SOUND_OF_TYRE);

    group("net");
    entry("go", NET_GO);
    entry("leave", NET_LEAVE);
    entry("cheater", NET_CHEATER);
    entry("lobby_opened", NET_LOBBY_OPENED);
    entry("lobby_closed", NET_LOBBY_CLOSED);
    entry("lobby_heard", NET_LOBBY_HEARD);
    entry("link_opened", NET_LINK_OPENED);
    entry("link_closed", NET_LINK_CLOSED);
    entry("link_signal", NET_LINK_SIGNAL);
    entry("link_heard", NET_LINK_HEARD);
    entry("signed", NET_SIGNED);
    entry("lobby_open", NET_LOBBY_OPEN);
    entry("lobby_shut", NET_LOBBY_SHUT);
    entry("lobby_say", NET_LOBBY_SAY);
    entry("link_dial", NET_LINK_DIAL);
    entry("link_shut", NET_LINK_SHUT);
    entry("link_told", NET_LINK_TOLD);
    entry("link_send", NET_LINK_SEND);
    entry("sign", NET_SIGN);
    entry("keep", NET_KEEP);
    entry("caught", NET_CAUGHT);
    entry("view", NET_VIEW);
    entry("health", NET_HEALTH);
    entry("no_block", NET_NO_BLOCK);
    entry("no_delay", NET_NO_DELAY);

    group("net_stage");
    entry("offline", NET_OFFLINE);
    entry("waiting", NET_WAITING);
    entry("meeting", NET_MEETING);
    entry("returning", NET_RETURNING);
    entry("playing", NET_PLAYING);
    entry("short", NET_SHORT);
    entry("paused", NET_PAUSED);
    entry("over", NET_OVER);

    group("net_error");
    entry("fine", NET_FINE);
    entry("old", NET_ERROR_OLD);
    entry("full", NET_ERROR_FULL);
    entry("refused", NET_ERROR_REFUSED);
    entry("lost", NET_ERROR_LOST);
    entry("slow", NET_ERROR_SLOW);
    entry("replaced", NET_ERROR_REPLACED);
    entry("gone", NET_ERROR_GONE);
    entry("lineup", NET_ERROR_LINEUP);
    entry("few", NET_ERROR_FEW);
    entry("out", NET_ERROR_OUT);
    entry("broken", NET_ERROR_BROKEN);
    entry("sign", NET_ERROR_SIGN);

    group("net_quality");
    entry("no_link", NET_NO_LINK);
    entry("poor", NET_POOR);
    entry("fair", NET_FAIR);
    entry("good", NET_GOOD);

    group("net_seat");
    entry("ready", NET_SEAT_READY);
    entry("here", NET_SEAT_HERE);
    entry("cheated", NET_SEAT_CHEATED);
    entry("signed", NET_SEAT_SIGNED);

    group("net_go");
    OFFSET(net_go, key);
    OFFSET(net_go, room);
    OFFSET(net_go, build);
    OFFSET(net_go, boot);
    OFFSET(net_go, strict);
    OFFSET(net_go, choice);
    OFFSET(net_go, signed_before);
    OFFSET(net_go, name_length);
    OFFSET(net_go, name);
    OFFSET(net_go, turn);
    entry("size", sizeof(net_go));

    group("net_view");
    OFFSET(net_view, stage);
    OFFSET(net_view, error);
    OFFSET(net_view, waiting);
    OFFSET(net_view, seconds);
    OFFSET(net_view, me);
    OFFSET(net_view, count);
    OFFSET(net_view, room);
    OFFSET(net_view, turn);
    OFFSET(net_view, seats);
    entry("size", sizeof(net_view));

    group("net_health");
    OFFSET(net_health, tick);
    OFFSET(net_health, settled);
    OFFSET(net_health, rewound);
    OFFSET(net_health, waited);
    OFFSET(net_health, repairs);
    OFFSET(net_health, usual);
    OFFSET(net_health, jump);
    entry("size", sizeof(net_health));

    group("net_view_seat");
    entry("flags", offsetof(struct net_view_seat, flags));
    entry("quality", offsetof(struct net_view_seat, quality));
    entry("delay", offsetof(struct net_view_seat, delay));
    entry("name_length", offsetof(struct net_view_seat, name_length));
    entry("name", offsetof(struct net_view_seat, name));
    entry("size", sizeof(struct net_view_seat));

    group("sim_points");
    entry("double_for", DOUBLE_POINTS / SIM_HZ);

    group("sim_phase");
    entry("free", SIM_PHASE_FREE);
    entry("countdown", SIM_PHASE_COUNTDOWN);
    entry("play", SIM_PHASE_PLAY);
    entry("over", SIM_PHASE_OVER);

    group("sim_shot");
    entry("pip", SIM_SHOT_PIP);
    entry("hook", SIM_SHOT_HOOK);
    entry("star", SIM_SHOT_STAR);

    group("car_special");
    entry("harpoon", CAR_SPECIAL_HARPOON);
    entry("pips", CAR_SPECIAL_PIPS);
    entry("ball", CAR_SPECIAL_BALL);
    entry("afterburn", CAR_SPECIAL_AFTERBURN);
    entry("wipeout", CAR_SPECIAL_WIPEOUT);
    entry("undertow", CAR_SPECIAL_UNDERTOW);
    entry("sunroof", CAR_SPECIAL_SUNROOF);
    entry("compactor", CAR_SPECIAL_COMPACTOR);

    group("sim_how");
    entry("fall", SIM_BY_FALL);
    entry("skyrocket", SIM_BY_SKYROCKET);
    entry("roof", SIM_BY_ROOF);

    group("sim_weapon");
    entry("rocket", SIM_WEAPON_ROCKET);
    entry("seeker", SIM_WEAPON_SEEKER);
    entry("pinball", SIM_WEAPON_PINBALL);
    entry("gum", SIM_WEAPON_GUM);
    entry("zapper", SIM_WEAPON_ZAPPER);
    entry("remote", SIM_WEAPON_REMOTE);
    entry("skyrocket", SIM_WEAPON_SKYROCKET);

    group("sim_event");
    entry("hit", SIM_EVENT_HIT);
    entry("hop", SIM_EVENT_HOP);
    entry("land", SIM_EVENT_LAND);
    entry("right", SIM_EVENT_RIGHT);
    entry("placed", SIM_EVENT_PLACED);
    entry("prop", SIM_EVENT_PROP);
    entry("shot", SIM_EVENT_SHOT);
    entry("jam", SIM_EVENT_JAM);
    entry("launch", SIM_EVENT_LAUNCH);
    entry("bounce", SIM_EVENT_BOUNCE);
    entry("explode", SIM_EVENT_EXPLODE);
    entry("hurt", SIM_EVENT_HURT);
    entry("saved", SIM_EVENT_SAVED);
    entry("parry", SIM_EVENT_PARRY);
    entry("wreck", SIM_EVENT_WRECK);
    entry("points", SIM_EVENT_POINTS);
    entry("pickup", SIM_EVENT_PICKUP);
    entry("phase", SIM_EVENT_PHASE);
    entry("zap", SIM_EVENT_ZAP);
    entry("stick", SIM_EVENT_STICK);
    entry("snap", SIM_EVENT_SNAP);
    entry("special", SIM_EVENT_SPECIAL);
    entry("hook", SIM_EVENT_HOOK);
    entry("loose", SIM_EVENT_LOOSE);
    entry("reels", SIM_EVENT_REELS);
    entry("jackpot", SIM_EVENT_JACKPOT);
    entry("ball", SIM_EVENT_BALL);
    entry("wheel", SIM_EVENT_WHEEL);
    entry("tram", SIM_EVENT_TRAM);
    entry("thrown", SIM_EVENT_THROWN);
    entry("burst", SIM_EVENT_BURST);
    entry("boss", SIM_EVENT_BOSS);
    entry("swallow", SIM_EVENT_SWALLOW);
    entry("chew", SIM_EVENT_CHEW);
    entry("spit", SIM_EVENT_SPIT);
    entry("close", SIM_EVENT_CLOSE);
    entry("crane", SIM_EVENT_CRANE);
    entry("grab", SIM_EVENT_GRAB);
    entry("drop", SIM_EVENT_DROP);
    entry("storm", SIM_EVENT_STORM);
    entry("charge", SIM_EVENT_CHARGE);
    entry("bolt", SIM_EVENT_BOLT);

    group("sim_wheel_news");
    entry("hurt", SIM_WHEEL_HURT);
    entry("breaks", SIM_WHEEL_BREAKS);
    entry("lands", SIM_WHEEL_LANDS);
    entry("crashes", SIM_WHEEL_CRASHES);
    entry("splashes", SIM_WHEEL_SPLASHES);

    group("sim_boss");
    entry("claw", SIM_BOSS_CLAW);
    entry("runaway", SIM_BOSS_RUNAWAY);

    group("sim_boss_state");
    entry("aims", SIM_BOSS_AIMS);
    entry("charges", SIM_BOSS_CHARGES);
    entry("lifts", SIM_BOSS_LIFTS);
    entry("carries", SIM_BOSS_CARRIES);

    group("sim_boss_news");
    entry("warns", SIM_BOSS_WARNS);
    entry("slams", SIM_BOSS_SLAMS);
    entry("drops", SIM_BOSS_DROPS);
    entry("hurt", SIM_BOSS_HURT);
    entry("falls", SIM_BOSS_FALLS);

    group("sim_pickup");
    entry("rocket", SIM_WEAPON_ROCKET);
    entry("seeker", SIM_WEAPON_SEEKER);
    entry("pinball", SIM_WEAPON_PINBALL);
    entry("gum", SIM_WEAPON_GUM);
    entry("zapper", SIM_WEAPON_ZAPPER);
    entry("remote", SIM_WEAPON_REMOTE);
    entry("skyrocket", SIM_WEAPON_SKYROCKET);
    entry("repair", SIM_PICKUP_REPAIR);
    entry("turbo", SIM_PICKUP_TURBO);
    entry("shield", SIM_PICKUP_SHIELD);
    entry("jackpot", SIM_PICKUP_JACKPOT);

    group("sim_jackpot");
    entry("none", SIM_JACKPOT_NONE);
    entry("moon", SIM_JACKPOT_MOON);
    entry("swap", SIM_JACKPOT_SWAP);
    entry("turbo", SIM_JACKPOT_TURBO);
    entry("arsenal", SIM_JACKPOT_ARSENAL);
    entry("tilt", SIM_JACKPOT_TILT);

    // Not a layout: a test vector, so the check can also compare the other
    // implementations of bridge_hash().
    group("hash");
    entry("foobar", bridge_hash("foobar"));

    printf("\n  }\n}\n");
    return 0;
}
