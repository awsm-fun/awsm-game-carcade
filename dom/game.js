// YOUR GAME: start here
//
// game.js — the game's side of the page: its name, the keys it listens to,
// the HUD's words, and what the page does with the game's cues. The runtime
// (dom/runtime/main.js) owns the canvas, the workers, the input plumbing and
// the panels, and reads what it needs from the exports below.

import { KEY } from './runtime/bridge.js';

// The name the HUD and the "cannot start" screen go by.
export const GAME_NAME = 'carcade';

// localStorage keys start with this (shared origin with other projects).
export const STORAGE_PREFIX = 'carcade_';

// KeyboardEvent.code → what it asks for (BRIDGE_KEY_* in app/src/runtime/bridge.h).
// Only these keys reach the game; app/src/game/game.c decides what they do.
export const KEY_CODES = {
  KeyW: KEY.FORWARD,
  ArrowUp: KEY.FORWARD,
  KeyS: KEY.BACK,
  ArrowDown: KEY.BACK,
  KeyA: KEY.LEFT,
  ArrowLeft: KEY.LEFT,
  KeyD: KEY.RIGHT,
  ArrowRight: KEY.RIGHT,
  Space: KEY.HANDBRAKE,
  KeyE: KEY.HOP,
  ShiftLeft: KEY.TURBO,
  ShiftRight: KEY.TURBO,
  KeyC: KEY.CAMERA,
  KeyV: KEY.LOOK_BACK,
};

// A gamepad's buttons, by number in the browser's "standard" layout. The triggers
// and the sticks are read by dom/runtime/gamepad.js.
export const PAD_BUTTONS = {
  2: KEY.HANDBRAKE, // X, square
  0: KEY.HOP, // A, cross
  1: KEY.TURBO, // B, circle
};
export const PAD_HOLD = {
  11: { tap: KEY.CAMERA, hold: KEY.LOOK_BACK }, // the right stick, pressed
};

// The HUD's lines under the name, and its status line in play.
export const HUD_CONTROLS = 'W/A/S/D or arrows: drive · Space: handbrake · E: hop · Shift: turbo · C: camera · V: look back';
export const PLAYING_STATUS = 'playing';

// Called once per cue the game sent (runtime_send_cue in C). `record.u(0)` is
// the cue id, `record.f(1)` its value and `record.f(2..4)` the world position.
// `record` is reused for the next cue, so copy out what you keep. The game
// sends none yet.
export function onGameCue(record, page) {
  page.showCue(`cue ${record.u(0)}`, record.f(1));
}

// The scene is going away (a reload, or a new app worker): stop anything
// continuous a cue started.
export function onSceneGone() {}

// Rows of your own for the stats panel's app group.
export function gameStatsRows(activePoses) {
  return [['driven nodes', `${activePoses}`]];
}
