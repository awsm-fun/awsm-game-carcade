// settings.js — what the player chose, remembered in this browser and told to the
// game. The graphics have their own (runtime/kit/settings.js).
import { MENU } from './layout.js';

const DEFAULTS = { skill: 2, camera: 0, wide: 100, shake: 100, calm: 0, large: 0, initials: 'AAA', rumble: 1 };

export class GameSettings {
  #storage;
  #send;
  #values;

  // `storage`: { get(key), set(key, text) }. `send(action, value)` reaches the game.
  constructor(storage, send, wantsCalm = false) {
    this.#storage = storage;
    this.#send = send;
    let stored = {};
    try {
      stored = JSON.parse(storage.get('game_settings') ?? '{}') ?? {};
    } catch {}
    this.#values = { ...DEFAULTS, calm: wantsCalm ? 1 : 0 };
    for (const [key, value] of Object.entries(DEFAULTS)) {
      if (typeof stored[key] === typeof value) this.#values[key] = stored[key];
    }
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
    const { camera, wide, shake, calm, large } = this.#values;
    if (typeof document !== 'undefined') {
      document.body.classList.toggle('calm', calm === 1);
      document.body.classList.toggle('large', large === 1);
    }
    this.#send(MENU.CAMERA, camera);
    this.#send(MENU.WIDE, wide);
    this.#send(MENU.SHAKE, calm === 1 ? 0 : shake);
  }
}
