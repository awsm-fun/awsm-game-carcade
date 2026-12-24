// touch.js — driving with two thumbs: the left one steers, wherever it lands; the
// right one has the buttons. The car drives by itself, and brakes when the left
// thumb pulls down. Appears with the first touch, and goes when a key is pressed.
import { specialOf } from './hud.js';
import { HUD, SCREEN } from './layout.js';
import { KEY } from './runtime/bridge.js';

const REACH = 56; // CSS pixels from the middle to full steering
const PULL = 0.62; // this far down is the brake

const BUTTONS = [
  { name: 'fire', label: 'Gun', key: KEY.FIRE },
  { name: 'weapon', label: 'Weapon', key: KEY.WEAPON },
  { name: 'turbo', label: 'Turbo', key: KEY.TURBO },
  { name: 'slide', label: 'Slide', key: KEY.HANDBRAKE },
  { name: 'hop', label: 'Hop', key: KEY.HOP },
  { name: 'parry', label: 'Bumper', key: KEY.PARRY },
  { name: 'special', label: 'Special', key: KEY.SPECIAL },
  { name: 'next', label: 'Switch', key: KEY.WEAPON_NEXT },
  { name: 'pause', label: 'Pause', key: KEY.PAUSE },
];

// How far a thumb has moved (CSS pixels, down is positive) → { steer, drive }.
export function thumb(dx, dy, reach = REACH) {
  const clamp = (v) => Math.max(-1, Math.min(1, v));
  const x = clamp(dx / reach);
  // Finer near the middle, where you steer at speed.
  const steer = x * (0.4 + 0.6 * Math.abs(x));
  // Pulling down brakes. Sideways a thumb always slips down a little: that doesn't.
  const drive = dy / reach > PULL && dy > Math.abs(dx) * 0.8 ? -1 : 1;
  return { steer, drive };
}

export class Touch {
  #root;
  #pad;
  #knob;
  #page;
  #stick = null; // { id, x, y } of the thumb that steers
  #sticks = { steer: 0, drive: 0 };
  #sent = '';
  #playing = false;

  // `page`: hold(key, down, source) and sendSticks({ steer, drive }), which is false
  // while nobody listens.
  constructor(parent, page) {
    this.#page = page;
    this.#root = document.createElement('div');
    this.#root.className = 'touch';
    this.#root.hidden = true;
    this.#pad = document.createElement('div');
    this.#pad.className = 'touch-stick';
    this.#knob = document.createElement('i');
    this.#pad.append(this.#knob);
    this.#root.append(this.#pad);
    for (const button of BUTTONS) this.#root.append(this.#button(button));
    parent.append(this.#root);

    this.#pad.addEventListener('pointerdown', (event) => {
      event.preventDefault();
      if (this.#stick) return;
      this.#pad.setPointerCapture?.(event.pointerId);
      this.#stick = { id: event.pointerId, x: event.clientX, y: event.clientY };
      this.#steer(event);
    });
    this.#pad.addEventListener('pointermove', (event) => this.#steer(event));
    for (const type of ['pointerup', 'pointercancel', 'lostpointercapture']) {
      this.#pad.addEventListener(type, (event) => {
        if (event.pointerId !== this.#stick?.id) return;
        this.#stick = null;
        this.#sticks = { steer: 0, drive: 1 };
        this.#knob.hidden = true;
      });
    }

    window.addEventListener('pointerdown', (event) => event.pointerType === 'touch' && this.#use(true), true);
    window.addEventListener('keydown', () => this.#use(false), true);
  }

  get used() {
    return document.body.classList.contains('touched');
  }

  #use(on) {
    if (on === this.used) return;
    document.body.classList.toggle('touched', on);
    if (!on) this.#letGo();
  }

  #button({ name, label, key }) {
    const element = document.createElement('button');
    element.type = 'button';
    element.className = `touch-${name}`;
    element.textContent = label;
    element.tabIndex = -1;
    const source = `touch-${name}`;
    const up = () => {
      element.classList.remove('down');
      this.#page.hold(key, false, source);
    };
    element.addEventListener('pointerdown', (event) => {
      event.preventDefault();
      element.setPointerCapture?.(event.pointerId);
      element.classList.add('down');
      this.#page.hold(key, true, source);
    });
    for (const type of ['pointerup', 'pointercancel', 'lostpointercapture']) element.addEventListener(type, up);
    element.addEventListener('contextmenu', (event) => event.preventDefault());
    return element;
  }

  #steer(event) {
    if (event.pointerId !== this.#stick?.id) return;
    const dx = event.clientX - this.#stick.x;
    const dy = event.clientY - this.#stick.y;
    this.#sticks = thumb(dx, dy);
    this.#knob.hidden = false;
    this.#knob.style.left = `${this.#stick.x}px`;
    this.#knob.style.top = `${this.#stick.y}px`;
    this.#knob.style.setProperty('--x', `${Math.max(-REACH, Math.min(REACH, dx))}px`);
    this.#knob.style.setProperty('--y', `${Math.max(-REACH, Math.min(REACH, dy))}px`);
  }

  #letGo() {
    this.#stick = null;
    this.#knob.hidden = true;
    this.#sticks = { steer: 0, drive: 0 };
    for (const { name, key } of BUTTONS) this.#page.hold(key, false, `touch-${name}`);
  }

  // Once a frame, with the game's numbers.
  update(hud) {
    // A menu can lie over a match that goes on.
    const playing = this.used && hud[HUD.SCREEN] === SCREEN.PLAY && document.body.dataset.screen === 'play';
    if (playing !== this.#playing) {
      this.#playing = playing;
      this.#root.hidden = !playing;
      this.#letGo();
      if (playing) this.#sticks = { steer: 0, drive: 1 };
    }
    if (!playing && this.#sent === '') return;
    this.#root.querySelector('.touch-special').classList.toggle('ready', specialOf(hud).state !== '');
    const sent = `${this.#sticks.steer.toFixed(2)},${this.#sticks.drive}`;
    if (sent !== this.#sent && this.#page.sendSticks(this.#sticks) !== false) this.#sent = playing ? sent : '';
  }

  // A new game knows nothing of what is held.
  reset() {
    this.#sent = '';
    this.#playing = false;
    this.#root.hidden = true;
  }
}
