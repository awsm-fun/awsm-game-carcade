// RUNTIME: shared by every game; your game goes in app/src/game/ and dom/game.js
//
// gamepad.js — reads a gamepad once a frame: sticks and triggers as they are,
// buttons as the actions game.js gives them. The browser has no events for this.

// A stick at rest is never exactly 0.
const DEAD = 0.14;

export function stick(value) {
  const size = Math.abs(value);
  if (!(size > DEAD)) return 0;
  return Math.sign(value) * Math.min(1, (size - DEAD) / (0.97 - DEAD));
}

// A gamepad in the browser's "standard" layout → { steer, drive, lookX, lookY }.
export function readSticks(pad) {
  const trigger = (i) => pad.buttons[i]?.value ?? 0;
  // Finer near the middle, where you steer at speed.
  const steer = stick(pad.axes[0] ?? 0);
  return {
    steer: steer * (0.45 + 0.55 * Math.abs(steer)),
    drive: trigger(7) - trigger(6),
    lookX: stick(pad.axes[2] ?? 0),
    lookY: -stick(pad.axes[3] ?? 0),
  };
}

export class Gamepads {
  #held;
  #buttons;
  #hold;
  #send;
  #last = '0,0,0,0';
  #down = new Map(); // button → since when

  // `buttons`: button number → action. `hold`: button number → { tap, hold }, a
  // button that does one thing when tapped and another while held.
  // `send(sticks)` hears about every change of the sticks; false means that
  // nobody is listening yet.
  constructor({ held, buttons, hold = {}, send }) {
    this.#held = held;
    this.#buttons = buttons;
    this.#hold = hold;
    this.#send = send;
  }

  // `pads` is navigator.getGamepads(); the first standard one that is connected
  // is the one in use.
  poll(pads, now) {
    const pad = [...pads].find((p) => p?.connected && p.mapping === 'standard');
    const sticks = pad ? readSticks(pad) : { steer: 0, drive: 0, lookX: 0, lookY: 0 };
    const key = Object.values(sticks).map((v) => v.toFixed(3) * 1).join();
    if (key !== this.#last && this.#send(sticks) !== false) this.#last = key;

    for (const [i, action] of Object.entries(this.#buttons)) {
      if (pad?.buttons[i]?.pressed) this.#held.press(action, `pad${i}`);
      else this.#held.release(action, `pad${i}`);
    }
    for (const [i, { tap, hold }] of Object.entries(this.#hold)) {
      const source = `pad${i}`;
      this.#held.release(tap, source);
      if (pad?.buttons[i]?.pressed) {
        if (!this.#down.has(i)) this.#down.set(i, now);
        if (now - this.#down.get(i) > 220) this.#held.press(hold, source);
      } else if (this.#down.has(i)) {
        if (now - this.#down.get(i) <= 220) this.#held.press(tap, source);
        this.#held.release(hold, source);
        this.#down.delete(i);
      }
    }
  }

  // A new app starts from nothing: tell it about the sticks again.
  reset() {
    this.#last = '0,0,0,0';
    this.#down.clear();
  }
}
