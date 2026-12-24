// lessons.js — no tutorial: one line at a time asks for something you haven't done
// yet, and never comes back once you have.
import { specialOf } from './hud.js';
import { CUE, EVENT, HUD, PHASE, SCREEN } from './layout.js';

// `text` gets the names of keys or buttons; `touch` is for two thumbs.
const LESSONS = [
  {
    id: 'drive',
    text: (n) => (n('left').pad ? 'Right trigger to drive, left stick to steer' : `${n('forward').name} to drive, ${n('left').name} and ${n('right').name} to steer`),
    touch: 'Left thumb steers. Pull it down to brake',
  },
  {
    id: 'gun',
    text: (n) => `${mouse(n('fire'), 'Left')}: your gun. It helps you aim`,
    touch: 'Hold Gun. It helps you aim',
  },
  { id: 'pickup', text: () => 'Drive over anything that glows', touch: 'Drive over anything that glows' },
  { id: 'weapon', text: (n) => `${mouse(n('weapon'), 'Right')}: use what you picked up`, touch: 'Weapon: use what you picked up' },
  { id: 'turbo', text: (n) => `${n('turbo').name}: turbo. Ram someone with it`, touch: 'Turbo: ram someone with it' },
  { id: 'slide', text: (n) => `${n('slide').name} in a turn: slide. It fills your turbo`, touch: 'Slide in a turn. It fills your turbo' },
  { id: 'special', text: (n) => `${n('special').name}: your special move. It is ready`, touch: 'Special: your special move. It is ready' },
  { id: 'parry', text: (n) => `${n('parry').name} just before a rocket hits: send it back`, touch: 'Bumper just before a rocket hits: send it back' },
];
const PAUSE = 2.5; // seconds between two of them

const mouse = ({ pad, name }, side) => (pad ? name : `${side} mouse button or ${name}`);

export class Lessons {
  #storage;
  #inputs;
  #done;
  #wait = PAUSE;
  #time = 0;

  // `inputs(action)`: { name, pad } of the key or button for it (keys.js), or null
  // when the player uses a touch screen.
  constructor(storage, inputs) {
    this.#storage = storage;
    this.#inputs = inputs;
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
    if (type === EVENT.SPECIAL) this.did('special');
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
    if (next.id === 'special' && specialOf(hud).state !== 'ready') return '';
    return this.#inputs('fire') === null ? next.touch : next.text(this.#inputs);
  }
}
