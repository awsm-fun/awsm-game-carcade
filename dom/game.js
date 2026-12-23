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

// KeyboardEvent.code → bridge key (BRIDGE_KEY_* in app/src/runtime/bridge.h).
// Only these keys reach the game; app/src/game/game.c decides what they do.
export const KEY_CODES = {
  KeyW: KEY.W,
  KeyA: KEY.A,
  KeyS: KEY.S,
  KeyD: KEY.D,
  ArrowUp: KEY.UP,
  ArrowDown: KEY.DOWN,
  ArrowLeft: KEY.LEFT,
  ArrowRight: KEY.RIGHT,
  KeyR: KEY.R,
};

// The HUD's lines under the name, and its status line in play.
export const HUD_CONTROLS = 'W/A/S/D or arrows: move · R: reset · F: fullscreen';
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
