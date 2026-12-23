// RUNTIME: shared by every game; your game goes in app/src/game/ and dom/game.js
//
// held.js — what the player holds. Two keys, or a key and a gamepad's button,
// can ask for the same thing: it stays held until the last of them lets go.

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
