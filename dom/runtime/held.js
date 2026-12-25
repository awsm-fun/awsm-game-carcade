// RUNTIME: shared by every game; your game goes in app/src/game/ and dom/game.js
//
// held.js — what the player holds. Two keys, or a key and a gamepad's button,
// can ask for the same thing: it stays held until the last of them lets go.
// And which keys are down at all, whoever they are for at the moment.

export class Held {
  #by = new Map(); // action → the sources that hold it
  #changed;

  // `changed(action, down)` returns false when nobody is listening yet; then
  // nothing is remembered, and the next press or repeat tries again.
  constructor(changed) {
    this.#changed = changed;
  }

  press(action, source) {
    const sources = this.#by.get(action);
    if (sources) {
      sources.add(source);
    } else if (this.#changed(action, true) !== false) {
      this.#by.set(action, new Set([source]));
    }
  }

  release(action, source) {
    const sources = this.#by.get(action);
    if (!sources?.delete(source) || sources.size > 0) return;
    this.#by.delete(action);
    this.#changed(action, false);
  }

  // Lets go of everything, or of what the matching sources hold.
  releaseAll(matches = () => true) {
    for (const [action, sources] of [...this.#by]) {
      for (const source of [...sources]) if (matches(source)) this.release(action, source);
    }
  }

  // Forgets everything without telling anyone (a new app starts from nothing).
  clear() {
    this.#by.clear();
  }
}

// The keyboard's own state. Only the key pressed last repeats, so whoever holds two
// while a menu or a loading screen is up would lose the first one afterwards.
export class KeysDown {
  #codes = new Set();

  down(event) {
    // While Command is down, macOS doesn't say when another key goes up.
    if (event.metaKey || event.key === 'Meta') this.#codes.clear();
    else this.#codes.add(event.code);
  }

  up(event) {
    this.#codes.delete(event.code);
  }

  clear() {
    this.#codes.clear();
  }

  // Presses those of `actions` that a key is down for now; `keys`: code → action.
  press(held, keys, actions) {
    for (const code of this.#codes) if (actions.includes(keys[code])) held.press(keys[code], code);
  }
}
