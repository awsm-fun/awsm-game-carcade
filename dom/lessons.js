// lessons.js — no tutorial: one line at a time asks for something you haven't done
// yet, and never comes back once you have.
import { CUE, EVENT, HUD, PHASE, SCREEN } from './layout.js';

const LESSONS = [
  { id: 'drive', text: 'W to drive, A and D to steer' },
  { id: 'gun', text: 'Left mouse button or J: your gun. It helps you aim' },
  { id: 'pickup', text: 'Drive over anything that glows' },
  { id: 'weapon', text: 'Right mouse button or K: use what you picked up' },
  { id: 'turbo', text: 'Shift: turbo. Ram someone with it' },
  { id: 'slide', text: 'Space in a turn: slide. It fills your turbo' },
  { id: 'parry', text: 'Q just before a rocket hits: send it back' },
];
const PAUSE = 2.5; // seconds between two of them

export class Lessons {
  #storage;
  #done;
  #wait = PAUSE;
  #time = 0;

  constructor(storage) {
    this.#storage = storage;
    this.#done = new Set((storage.get('lessons') ?? '').split(',').filter(Boolean));
  }

  did(id) {
    if (this.#done.has(id)) return;
    this.#done.add(id);
    this.#wait = PAUSE;
    this.#storage.set('lessons', [...this.#done].join());
  }

  event(type, more, me) {
    if (more[CUE.CAR] !== me) return;
    if (type === EVENT.SHOT) this.did('gun');
    if (type === EVENT.LAUNCH) this.did('weapon');
    if (type === EVENT.PICKUP) this.did('pickup');
    if (type === EVENT.PARRY) this.did('parry');
  }

  // A key or button of this name went down.
  pressed(name) {
    if (name === 'turbo' || name === 'slide') this.did(name);
  }

  // The line to show now, or ''.
  update(hud, dt) {
    if (hud[HUD.SCREEN] !== SCREEN.PLAY || hud[HUD.PHASE] !== PHASE.PLAY || hud[HUD.WRECKED] > 0) return '';
    if (hud[HUD.SPEED] > 9) this.did('drive');
    this.#wait -= dt;
    this.#time += dt;
    const next = LESSONS.find(({ id }) => !this.#done.has(id));
    if (!next || this.#wait > 0) return '';
    // What you carry decides whether a weapon can be asked for.
    if (next.id === 'weapon' && hud[HUD.WEAPON] < 0) return '';
    return next.text;
  }
}
