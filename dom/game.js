// YOUR GAME: start here
//
// game.js — the game's side of the page: its name, the keys it listens to,
// its HUD and screens, and what the page does with the game's cues. The runtime
// (dom/runtime/main.js) owns the canvas, the workers, the input plumbing and
// the panels, and reads what it needs from the exports below.

import { MatchHud } from './hud.js';
import { EVENT, HUD, MENU, SCREEN } from './layout.js';
import { Lessons } from './lessons.js';
import { KEY } from './runtime/bridge.js';
import { Screens } from './screens.js';
import { GameSettings } from './settings.js';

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
  KeyJ: KEY.FIRE,
  KeyK: KEY.WEAPON,
  KeyL: KEY.SPECIAL,
  KeyQ: KEY.PARRY,
  Digit1: KEY.WEAPON_1,
  Digit2: KEY.WEAPON_2,
  Digit3: KEY.WEAPON_3,
  KeyH: KEY.HORN,
  Escape: KEY.PAUSE,
  KeyP: KEY.PAUSE,
  KeyC: KEY.CAMERA,
  KeyV: KEY.LOOK_BACK,
};

// A gamepad's buttons, by number in the browser's "standard" layout. The triggers
// and the sticks are read by dom/runtime/gamepad.js.
export const PAD_BUTTONS = {
  2: KEY.HANDBRAKE, // X, square
  0: KEY.HOP, // A, cross
  1: KEY.TURBO, // B, circle
  5: KEY.FIRE, // the right bumper
  3: KEY.WEAPON, // Y, triangle
  4: KEY.PARRY, // the left bumper
  9: KEY.PAUSE, // Menu, Options
  12: KEY.SPECIAL, // the D-pad
  13: KEY.HORN,
  14: KEY.WEAPON_PREVIOUS,
  15: KEY.WEAPON_NEXT,
};
export const PAD_HOLD = {
  11: { tap: KEY.CAMERA, hold: KEY.LOOK_BACK }, // the right stick, pressed
};

// The status line, for the console's readers and the browser tests; players see
// the game's own screens.
export const HUD_CONTROLS = '';
export const PLAYING_STATUS = 'playing';

// ── The HUD and the screens ───────────────────────────────────────────────

let match = null;
let screens = null;
let settings = null;
let lessons = null;
let gone = true; // no game yet, or a new one that knows no settings
let lastFrame = 0;

// Once, before anything runs. `page.ui` holds all that lies over the picture,
// `page.sendMenu(action, value)` reaches game_menu() in C, and `page.storage`
// remembers things in this browser.
export function installGame(page) {
  settings = new GameSettings(page.storage, page.sendMenu, matchMedia('(prefers-reduced-motion: reduce)').matches);
  lessons = new Lessons(page.storage);
  match = new MatchHud(page.ui);
  screens = new Screens(page.ui, page, settings, () => match.best);
  // Looking away stops a match against bots.
  const pause = () => page.sendMenu(MENU.PAUSE);
  window.addEventListener('blur', pause);
  document.addEventListener('visibilitychange', () => document.hidden && pause());
}

// Once a frame: `hud` is what runtime_set_hud() said last (layout.js, HUD).
export function onGameFrame(hud) {
  if (gone) {
    gone = false;
    settings.apply();
  }
  const now = performance.now();
  const dt = Math.min(0.1, (now - lastFrame) / 1000);
  lastFrame = now;
  screens.update(hud);
  screens.pad(navigator.getGamepads?.() ?? []);
  const playing = hud[HUD.SCREEN] === SCREEN.PLAY || hud[HUD.SCREEN] === SCREEN.PAUSED;
  match.update(hud, playing);
  match.lesson(lessons.update(hud, dt));
}

// The player pressed one of KEY_CODES or PAD_BUTTONS.
export function onGameKey(key) {
  if (key === KEY.TURBO) lessons.pressed('turbo');
  if (key === KEY.HANDBRAKE) lessons.pressed('slide');
}

// Called once per cue the game sent. Every one is an event of the match:
// `record.u(0)` is the sim_event_type (layout.js, EVENT), `record.f(1)` its value,
// `record.f(2..4)` where it was, and from f(5) on what GAME_CUE_* says.
// `record` is reused for the next cue, so copy out what you keep.
const EVENT_NAMES = Object.fromEntries(Object.entries(EVENT).map(([name, id]) => [id, name.toLowerCase()]));
const more = new Float32Array(5);

export function onGameCue(record, page) {
  const type = record.u(0);
  const value = record.f(1);
  for (let i = 0; i < more.length; i++) more[i] = record.f(5 + i);
  page.showCue(EVENT_NAMES[type] ?? `cue ${type}`, value);
  match.event(type, value, more);
  if (page.hud) lessons.event(type, more, page.hud[HUD.ME]);
}

// The scene is going away (a reload, or a new app worker): stop anything
// continuous a cue started.
export function onSceneGone() {
  gone = true;
}

// Rows of your own for the stats panel's app group.
export function gameStatsRows(activePoses) {
  return [['driven nodes', `${activePoses}`]];
}
