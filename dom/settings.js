// settings.js — what the player chose, remembered in this browser and told to the
// game. The graphics have their own (runtime/kit/settings.js).
import { ARENA, MENU } from './layout.js';

// The arenas one can choose. `scene`: the name of its file in the bundle.
export const ARENAS = [
  { id: ARENA.BOARDWALK, name: 'The Boardwalk', scene: 'scene' },
  { id: ARENA.NEON_MILE, name: 'Neon Mile', scene: 'neon_mile' },
  { id: ARENA.DRYDOCK, name: 'The Drydock', scene: 'drydock' },
  { id: ARENA.GLADEPORT, name: 'Gladeport', scene: 'gladeport' },
];
export const arenaName = (id) => ARENAS.find((a) => a.id === id)?.name ?? '';

const DEFAULTS = {
  skill: 2,
  arena: ARENAS[0].id,
  car: 0,
  camera: 0,
  wide: 100,
  distance: 100,
  height: 100,
  steady: 0,
  reversed: 0,
  shake: 100,
  calm: 0,
  large: 0,
  initials: 'AAA',
  rumble: 1,
  // Percent.
  volume: 80,
  effects: 100,
  engines: 100,
  music: 100,
};

export class GameSettings {
  #storage;
  #send;
  #loud;
  #values;

  // `storage`: { get(key), set(key, text) }. `send(action, value)` reaches the game,
  // `loud(all, effects, engines, music)` the sound: each 0 .. 1.
  constructor(storage, send, wantsCalm = false, loud = () => {}) {
    this.#storage = storage;
    this.#send = send;
    this.#loud = loud;
    let stored = {};
    try {
      stored = JSON.parse(storage.get('game_settings') ?? '{}') ?? {};
    } catch {}
    this.#values = { ...DEFAULTS, calm: wantsCalm ? 1 : 0 };
    for (const [key, value] of Object.entries(DEFAULTS)) {
      if (typeof stored[key] === typeof value) this.#values[key] = stored[key];
    }
    if (!ARENAS.some((a) => a.id === this.#values.arena)) this.#values.arena = DEFAULTS.arena;
  }

  get(name) {
    return this.#values[name];
  }

  set(name, value) {
    if (this.#values[name] === value) return;
    this.#values[name] = value;
    this.#storage.set('game_settings', JSON.stringify(this.#values));
    this.apply();
  }

  // Tells the page and the game everything: after a change, and to a new game.
  apply() {
    const { arena, car, camera, wide, distance, height, steady, reversed, shake, calm, large, volume, effects, engines, music } = this.#values;
    if (typeof document !== 'undefined') {
      document.body.classList.toggle('calm', calm === 1);
      document.body.classList.toggle('large', large === 1);
    }
    this.#loud(volume / 100, effects / 100, engines / 100, music / 100);
    this.#send(MENU.ARENA, arena);
    this.#send(MENU.CAR, car);
    this.#send(MENU.CAMERA, camera);
    this.#send(MENU.WIDE, wide);
    this.#send(MENU.DISTANCE, distance);
    this.#send(MENU.HEIGHT, height);
    this.#send(MENU.STEADY, steady);
    this.#send(MENU.REVERSED, reversed);
    this.#send(MENU.SHAKE, calm === 1 ? 0 : shake);
  }
}
