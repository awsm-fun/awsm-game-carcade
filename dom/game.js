// YOUR GAME: start here
//
// game.js — the game's side of the page: its name, the keys it listens to,
// its HUD and screens, and what the page does with the game's cues. The runtime
// (dom/runtime/main.js) owns the canvas, the workers, the input plumbing and
// the panels, and reads what it needs from the exports below.

import { Ahead, nextArenas } from './ahead.js';
import { GameSound } from './audio.js';
import { MatchHud, callThem } from './hud.js';
import { Keys } from './keys.js';
import { EVENT, HUD, MENU, PHASE, SCREEN } from './layout.js';
import { Lessons } from './lessons.js';
import { Net } from './net.js';
import { Online } from './online.js';
import { feel, rumble } from './rumble.js';
import { KEY } from './runtime/bridge.js';
import { Screens } from './screens.js';
import { ARENAS, GameSettings } from './settings.js';
import { bannerText, namesOf } from './together.js';
import { Touch } from './touch.js';

// The name the HUD and the "cannot start" screen go by.
export const GAME_NAME = 'carcade';

// localStorage keys start with this (shared origin with other projects).
export const STORAGE_PREFIX = 'carcade_';

// Which keys and gamepad buttons reach the game, and as what; app/src/game/game.c
// decides what they do. The player can change them (keys.js).
export { KEY_CODES, PAD_BUTTONS, PAD_HOLD } from './keys.js';

// The status line, for the console's readers and the browser tests; players see
// the game's own screens.
export const HUD_CONTROLS = '';
export const PLAYING_STATUS = 'playing';

// ── The HUD and the screens ───────────────────────────────────────────────

let match = null;
let screens = null;
let settings = null;
let lessons = null;
let touch = null;
let sound = null;
let online = null;
let net = null;
let ahead = null;
let gone = true; // no game yet, or a new one that knows no settings
let lastFrame = 0;

// Once, before anything runs. `page.ui` holds all that lies over the picture,
// `page.sendMenu(action, value)` reaches game_menu() in C, `page.storage` remembers
// things in this browser, `page.hold()` and `page.sendSticks()` are for input the page
// makes itself, and `page.online` is for playing with others.
export function installGame(page) {
  page.online = new Online(page.storage);
  net = new Net(page);
  sound = new GameSound();
  ahead = new Ahead(new URL('./bundle/', import.meta.url).href);
  const tell = (action, value) => {
    if (action === MENU.CAR) page.online.car = value; // the one from the garage, there too
    page.sendMenu(action, value);
  };
  settings = new GameSettings(page.storage, tell, matchMedia('(prefers-reduced-motion: reduce)').matches, (...volumes) =>
    sound.volumes(...volumes),
  );
  const keys = new Keys(page.storage);
  touch = new Touch(page.ui, page);
  lessons = new Lessons(page.storage, (id) => nameOfInput(id, keys));
  match = new MatchHud(page.ui);
  screens = new Screens(page.ui, page, settings, keys, () => match.best, (which) => sound.button(which));
  // Looking away stops a match against bots, and opens the menu in one with others.
  const pause = () => screens.menu() || page.sendMenu(MENU.PAUSE);
  online = page.online;
  online.onChange((state) => callThem(namesOf(state)));
  // An invite link opened in this tab: the page stays, only its address changes.
  window.addEventListener('hashchange', () => online.opened(location.href) && screens.invited());
  window.addEventListener('blur', pause);
  document.addEventListener('visibilitychange', () => {
    sound.hide(document.hidden);
    if (document.hidden) pause();
  });
  // Browsers let a page make sound once the player has done something.
  for (const type of ['pointerdown', 'pointerup', 'keydown']) {
    window.addEventListener(type, () => sound.wake(), { capture: true, passive: true });
  }
}

// What the player has in hand calls it: a key, a gamepad's button or a touch button.
function nameOfInput(id, keys) {
  if (touch.used) return null;
  const pad = [...(navigator.getGamepads?.() ?? [])].some((p) => p?.connected && p.mapping === 'standard');
  return pad ? { pad: true, name: keys.pad(id) } : { pad: false, name: keys.key(id) };
}

// Once a frame: `hud` is what runtime_set_hud() said last (layout.js, HUD).
export function onGameFrame(hud) {
  if (gone) {
    gone = false;
    settings.apply();
    sound.load(); // now that the picture is there
  }
  const now = performance.now();
  const dt = Math.min(0.1, (now - lastFrame) / 1000);
  lastFrame = now;
  screens.update(hud);
  touch.update(hud);
  screens.pad(navigator.getGamepads?.() ?? []);
  const playing = hud[HUD.SCREEN] === SCREEN.PLAY || hud[HUD.SCREEN] === SCREEN.PAUSED;
  match.update(hud, playing);
  const { state } = online;
  match.online(bannerText(state), namesOf(state) ? state.seats : []);
  match.lesson(lessons.update(hud, dt));
  sound.frame(hud);
  // Not while it counts down: the start should be smooth.
  if (playing && hud[HUD.PHASE] === PHASE.PLAY) ahead.want(nextArenas(hud, state.stage === 'waiting'));
}

// The player pressed one of KEY_CODES or PAD_BUTTONS.
export function onGameKey(key) {
  sound.wake();
  if (key === KEY.PAUSE) screens.menu();
  if (key === KEY.TURBO) lessons.pressed('turbo');
  if (key === KEY.HANDBRAKE) lessons.pressed('slide');
}

// Called once per cue the game sent. Every one is an event of the match, but for GAME_CUE_BOUNCE
// (hud.h), which only the sound cares about:
// `record.u(0)` is the sim_event_type (layout.js, EVENT), `record.f(1)` its value,
// `record.f(2..4)` where it was, and from f(5) on what GAME_CUE_* says.
// `record` is reused for the next cue, so copy out what you keep.
const EVENT_NAMES = Object.fromEntries(Object.entries(EVENT).map(([name, id]) => [id, name.toLowerCase()]));
const more = new Float32Array(6);

export function onGameCue(record, page) {
  const type = record.u(0);
  const value = record.f(1);
  for (let i = 0; i < more.length; i++) more[i] = record.f(5 + i);
  page.showCue(EVENT_NAMES[type] ?? `cue ${type}`, value);
  match.event(type, value, more);
  sound.cue(type, value, record.f(2), record.f(3), record.f(4), more);
  if (!page.hud) return;
  if (page.hud[HUD.SCREEN] !== SCREEN.PLAY) return; // only shown: nobody learns or feels it
  lessons.event(type, more, page.hud[HUD.ME]);
  const felt = settings.get('rumble') === 1 ? feel(type, value, more, page.hud[HUD.ME]) : null;
  if (felt) rumble(felt, touch.used);
}

// The scene is going away (another one, or a new app worker): stop anything
// continuous a cue started. `scene`: the name of the one that is loading now; the
// loading screen says which arena that is.
export function onSceneGone(page, scene) {
  gone = true;
  touch?.reset();
  sound?.away(true);
  if (scene === undefined) return;
  const loading = document.getElementById('loading');
  loading.dataset.scene = scene; // each arena has its own sky (game.css)
  loading.querySelector('.subtitle').textContent = ARENAS.find((a) => a.scene === scene)?.name ?? '';
}

// The scene is on screen: the first one, and every one after onSceneGone().
export function onSceneReady() {
  sound?.away(false);
}

// For the browser tests.
export const soundPlays = () => sound?.playing ?? false;
export const soundFollows = () => sound?.follows ?? false;

// Rows of your own for the stats panel's app group.
export function gameStatsRows(activePoses) {
  const rows = [['driven nodes', `${activePoses}`]];
  const { health } = net;
  if (health) {
    const ms = (ticks) => `${Math.round((ticks * 1000) / 60)} ms`;
    rows.push(
      ['others: played again', `${ms(health.usual)}, up to ${ms(health.rewound)}`],
      ['others: agreed until', `${ms(health.tick - health.settled)} ago`],
    );
  }
  return rows;
}
