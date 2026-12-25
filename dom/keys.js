// keys.js — which key and which gamepad button does what. The player can change it
// (Settings, Controls), and this browser remembers it.
//
// KEY_CODES and PAD_BUTTONS are read by the runtime at every press, so a change
// counts at once.
import { KEY } from './runtime/bridge.js';

// `keys` are KeyboardEvent.codes: places on the keyboard, not letters. Only the
// first can be changed; the others keep working unless something else takes them.
// `pad` is a button's number in the browser's "standard" layout. The triggers and
// the sticks steer and drive (runtime/gamepad.js) and stay as they are.
const ACTIONS = [
  { id: 'forward', label: 'Drive', key: KEY.FORWARD, keys: ['KeyW', 'ArrowUp'] },
  { id: 'back', label: 'Brake, reverse', key: KEY.BACK, keys: ['KeyS', 'ArrowDown'] },
  { id: 'left', label: 'Left', key: KEY.LEFT, keys: ['KeyA', 'ArrowLeft'] },
  { id: 'right', label: 'Right', key: KEY.RIGHT, keys: ['KeyD', 'ArrowRight'] },
  { id: 'slide', label: 'Slide', key: KEY.HANDBRAKE, keys: ['Space'], pad: 2 },
  { id: 'turbo', label: 'Turbo', key: KEY.TURBO, keys: ['ShiftLeft', 'ShiftRight'], pad: 1 },
  { id: 'hop', label: 'Hop', key: KEY.HOP, keys: ['KeyE'], pad: 0 },
  { id: 'fire', label: 'Gun', key: KEY.FIRE, keys: ['KeyJ'], pad: 5 },
  { id: 'weapon', label: 'Weapon', key: KEY.WEAPON, keys: ['KeyK'], pad: 3 },
  { id: 'special', label: 'Special', key: KEY.SPECIAL, keys: ['KeyR', 'KeyL'], pad: 12 },
  { id: 'parry', label: 'Bumper', key: KEY.PARRY, keys: ['KeyQ'], pad: 4 },
  { id: 'horn', label: 'Horn', key: KEY.HORN, keys: ['KeyH'], pad: 13 },
  { id: 'camera', label: 'Camera', key: KEY.CAMERA, keys: ['KeyC'] },
  { id: 'behind', label: 'Look back', key: KEY.LOOK_BACK, keys: ['KeyV'] },
];
// These always do the same, so that there is always a way out.
const FIXED_KEYS = {
  Escape: KEY.PAUSE,
  KeyP: KEY.PAUSE,
  Digit1: KEY.WEAPON_1,
  Digit2: KEY.WEAPON_2,
  Digit3: KEY.WEAPON_3,
};
const FIXED_PAD = { 9: KEY.PAUSE, 14: KEY.WEAPON_PREVIOUS, 15: KEY.WEAPON_NEXT };
// The browser's own, the menus' own, or already something else on every pad.
const NOT_KEYS = /^(Escape|KeyP|KeyF|Digit[123]|Tab|Enter|ContextMenu|F\d+|(Control|Alt|Meta|OS).*|.*Lock|)$/;
const NOT_PAD = [6, 7, 8, 9, 10, 11, 14, 15, 16];

// What counts at once if it is held when a match appears. Nothing that also presses a
// button in a menu: that press was for the menu.
export const DRIVING = [KEY.FORWARD, KEY.BACK, KEY.LEFT, KEY.RIGHT, KEY.TURBO];

// What the runtime reads: code → KEY, and button → KEY.
export const KEY_CODES = {};
export const PAD_BUTTONS = {};
// A button that does one thing when tapped and another while held: the right stick.
export const PAD_HOLD = { 11: { tap: KEY.CAMERA, hold: KEY.LOOK_BACK } };

const PAD_NAMES = { 0: 'A', 1: 'B', 2: 'X', 3: 'Y', 4: 'LB', 5: 'RB', 12: '↑', 13: '↓' };
const KEY_NAMES = {
  ArrowUp: '↑',
  ArrowDown: '↓',
  ArrowLeft: '←',
  ArrowRight: '→',
  Space: 'Space',
  ShiftLeft: 'Shift',
  ShiftRight: 'Right shift',
  Backquote: '`',
  Minus: '-',
  Equal: '=',
  BracketLeft: '[',
  BracketRight: ']',
  Backslash: '\\',
  Semicolon: ';',
  Quote: "'",
  Comma: ',',
  Period: '.',
  Slash: '/',
};

const defaults = () =>
  new Map(ACTIONS.map(({ id, keys, pad = null }) => [id, { key: keys[0], pad }]));

export class Keys {
  #storage;
  #chosen; // action → { key, pad }
  #layout = null; // what is printed on this keyboard, where the browser says so

  constructor(storage) {
    this.#storage = storage;
    this.#chosen = defaults();
    this.#read();
    this.#write();
    globalThis.navigator?.keyboard
      ?.getLayoutMap?.()
      .then((layout) => {
        this.#layout = layout;
      })
      .catch(() => {}); // not in a frame of another site, say
  }

  // What was stored, as far as it makes sense: one key for one action.
  #read() {
    let stored = null;
    try {
      stored = JSON.parse(this.#storage.get('keys') ?? 'null');
    } catch {}
    if (stored === null || typeof stored !== 'object') return;
    for (const { id, pad } of ACTIONS) {
      const { key, pad: button } = stored[id] ?? {};
      if (typeof key === 'string' && !NOT_KEYS.test(key)) this.#swap(id, 'key', key);
      if (pad !== undefined && Number.isInteger(button) && !NOT_PAD.includes(button)) this.#swap(id, 'pad', button);
    }
  }

  // Whoever had it gets what this one had: nothing is ever left without a key.
  #swap(id, kind, value) {
    const mine = this.#chosen.get(id);
    for (const other of this.#chosen.values()) {
      if (other !== mine && other[kind] === value) other[kind] = mine[kind];
    }
    mine[kind] = value;
  }

  // Tells the runtime.
  #write() {
    for (const code of Object.keys(KEY_CODES)) delete KEY_CODES[code];
    for (const button of Object.keys(PAD_BUTTONS)) delete PAD_BUTTONS[button];
    for (const { key, keys } of ACTIONS) for (const code of keys.slice(1)) KEY_CODES[code] = key;
    for (const { id, key } of ACTIONS) {
      const chosen = this.#chosen.get(id);
      KEY_CODES[chosen.key] = key;
      if (chosen.pad !== null) PAD_BUTTONS[chosen.pad] = key;
    }
    Object.assign(KEY_CODES, FIXED_KEYS);
    Object.assign(PAD_BUTTONS, FIXED_PAD);
  }

  get actions() {
    return ACTIONS.map(({ id, label, pad }) => ({ id, label, pad: pad !== undefined }));
  }

  // The player pressed `value` (a code, or a button's number) for this action.
  // False when it is one that can't be given away.
  choose(id, kind, value) {
    if (kind === 'key' ? NOT_KEYS.test(value) : NOT_PAD.includes(value)) return false;
    this.#swap(id, kind, value);
    this.#write();
    this.#storage.set('keys', JSON.stringify(Object.fromEntries(this.#chosen)));
    return true;
  }

  reset() {
    this.#chosen = defaults();
    this.#write();
    this.#storage.set('keys', 'null');
  }

  // What to call the key of an action, for the player.
  key(id) {
    const code = this.#chosen.get(id).key;
    const printed = this.#layout?.get(code);
    if (printed) return printed.toUpperCase();
    return KEY_NAMES[code] ?? code.replace(/^(Key|Digit)/, '').replace(/^Numpad/, 'Numpad ');
  }

  pad(id) {
    const { pad } = this.#chosen.get(id);
    return pad === null ? '' : (PAD_NAMES[pad] ?? `${pad}`);
  }
}
