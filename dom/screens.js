// screens.js — the title, the pause, the settings and the results: which is open
// is the game's to say (layout.js, SCREEN); this shows it and passes the buttons
// on. Works with a mouse, a keyboard and a gamepad.
import { BUTTON } from './audio.js';
import { HUD, CAR, MENU, SCREEN } from './layout.js';
import { car, mark, nameOf, standings } from './hud.js';
import { isFullscreen, toggleFullscreen } from './runtime/kit/fullscreen.js';
import { addScore, readScores } from './scores.js';
import { ARENAS } from './settings.js';

const SKILLS = ['Easy', 'Normal', 'Hard'];
// By CAR_* (app/src/sim/cars.h): the name, and what whoever drives it has to say.
const CARS = [
  { name: 'Marlin', line: 'Lovely evening for a crash.' },
  { name: 'Zest', line: 'Small car. Enormous grudge.' },
  { name: 'Repo', line: 'Park anywhere. I will find you.' },
  { name: 'Comet', line: 'Too fast to say sorry.' },
  { name: 'Big Kahuna', line: 'Relax. This will only hurt you.' },
  { name: 'Riptide', line: 'On duty. Nobody leaves the water.' },
];
const CAMERAS = ['Near', 'Far', 'Bonnet', 'Overview'];

function button(label, action, className = '') {
  const element = document.createElement('button');
  element.type = 'button';
  element.className = `choice ${className}`;
  element.textContent = label;
  element.addEventListener('click', action);
  return element;
}

// A row that steps through a few values.
function stepper(label, values, index, changed) {
  const element = button('', () => {
    at = (at + 1) % values.length;
    write();
    changed(at);
  });
  let at = index;
  const write = () => {
    element.replaceChildren(label, Object.assign(document.createElement('b'), { textContent: values[at] }));
  };
  write();
  return element;
}

// The graphics settings or About lie over everything: keys are for them.
export const windowOpen = () =>
  document.querySelector('.settings-overlay:not([hidden]), .about-overlay:not([hidden])') !== null;

export class Screens {
  #root;
  #page;
  #settings;
  #keys;
  #waits = null; // the row in Controls that waits for a key: { id, name, element }
  #open = null; // the name of what is shown
  #screen = SCREEN.TITLE;
  #hud = null;
  #hudOf;
  #pad = '';
  #sound;
  #garageShows = -1; // the car that is described

  // `settings`: settings.js. `keys`: keys.js. `best()`: the best thing you did in the match.
  // `sound(which)` makes a button heard (audio.js, BUTTON).
  constructor(parent, page, settings, keys, best, sound = () => {}) {
    this.#page = page;
    this.#settings = settings;
    this.#keys = keys;
    this.#hudOf = best;
    this.#sound = sound;
    this.#root = document.createElement('div');
    this.#root.className = 'screen';
    this.#root.hidden = true;
    parent.append(this.#root);
    this.#root.addEventListener('keydown', (event) => this.#key(event));
    // Wherever the focus is: Safari gives a clicked button none.
    window.addEventListener('keydown', (event) => this.#newKey(event), true);
    this.#root.addEventListener('click', (event) => {
      const pressed = event.target.closest?.('button');
      if (pressed) this.#sound(pressed.classList.contains('back') ? BUTTON.BACK : BUTTON.CHOOSE);
    }, { capture: true });
  }

  // Once a frame, with the game's numbers.
  update(hud) {
    this.#hud = hud;
    this.#screen = hud[HUD.SCREEN];
    const wanted = { [SCREEN.TITLE]: 'title', [SCREEN.PAUSED]: 'pause', [SCREEN.RESULTS]: 'results', [SCREEN.GARAGE]: 'garage' }[this.#screen] ?? null;
    // The settings lie over the title or the pause until they are left.
    const over = ['settings', 'controls', 'sound'].includes(this.#open);
    if (over && (wanted === 'title' || wanted === 'pause')) return;
    if (this.#open !== wanted) this.#show(wanted);
    if (wanted === 'garage') this.#describe(hud);
  }

  #show(name) {
    this.#waits = null;
    this.#open = name;
    document.body.dataset.screen = name ?? 'play';
    this.#root.hidden = name === null;
    this.#root.dataset.name = name ?? '';
    this.#root.replaceChildren();
    if (name === null) {
      document.getElementById('view').focus({ preventScroll: true });
      return;
    }
    this[`_${name}`]();
    // In the garage not on an arrow, but on what comes next.
    this.#root.querySelector(name === 'garage' ? '.main' : 'button, input')?.focus({ preventScroll: true });
  }

  #add(tag, className, text = '') {
    const element = document.createElement(tag);
    element.className = className;
    element.textContent = text;
    this.#root.append(element);
    return element;
  }

  #send(action, value = 0) {
    this.#page.sendMenu(action, value);
  }

  #skill() {
    return stepper('Bots', SKILLS, this.#settings.get('skill') - 1, (i) => this.#settings.set('skill', i + 1));
  }

  // Nothing to choose while there is only one.
  #arena() {
    if (ARENAS.length < 2) return [];
    const at = ARENAS.findIndex((a) => a.id === this.#settings.get('arena'));
    return [stepper('Arena', ARENAS.map((a) => a.name), at, (i) => this.#settings.set('arena', ARENAS[i].id))];
  }

  _title() {
    this.#add('h1', 'logo', 'Carcade');
    this.#add('p', 'tag', 'Insert car. Wreck everyone.');
    const list = this.#add('nav', 'choices');
    list.append(
      button('Play', () => this.#play(), 'main'),
      this.#garageButton(),
      ...this.#arena(),
      this.#skill(),
      button('Settings', () => this.#show('settings')),
    );
    const top = readScores(this.#page.storage)[0];
    if (top) this.#add('p', 'high', `High score ${top.name} ${top.score}`);
    const k = (id) => this.#keys.key(id);
    const drive = ['forward', 'left', 'back', 'right'].map(k).join(' ');
    this.#add(
      'p',
      'keys',
      `${drive} drive · ${k('slide')} slide · ${k('turbo')} turbo · ${k('hop')} hop · Mouse or ${k('fire')} ${k('weapon')} shoot · ${k('parry')} bumper`,
    );
  }

  // A phone's browser bars take a third of the picture. Only a press may ask for
  // fullscreen, so it is asked for in this one.
  #play() {
    if (document.body.classList.contains('touched') && !isFullscreen()) {
      toggleFullscreen()
        .then(() => screen.orientation?.lock?.('landscape'))
        .catch(() => {});
    }
    this.#send(MENU.PLAY, this.#settings.get('skill'));
  }

  #garageButton() {
    const element = button('Garage', () => this.#send(MENU.GARAGE));
    element.append(Object.assign(document.createElement('b'), { textContent: CARS[this.#settings.get('car')]?.name ?? '' }));
    return element;
  }

  // The car itself turns behind this. #describe() fills in what depends on which it is.
  _garage() {
    this.#garageShows = -1;
    const pick = this.#add('div', 'pick');
    pick.append(
      button('‹', () => this.#nextCar(-1), 'small'),
      Object.assign(document.createElement('h2'), { className: 'heading' }),
      button('›', () => this.#nextCar(1), 'small'),
    );
    pick.firstChild.ariaLabel = 'Previous car';
    pick.lastChild.ariaLabel = 'Next car';
    pick.children[1].setAttribute('aria-live', 'polite');
    this.#add('p', 'tag');
    this.#add('div', 'marks');
    const list = this.#add('nav', 'choices');
    list.append(
      button('Drive it', () => this.#play(), 'main'),
      button('Back', () => this.#send(MENU.TITLE), 'back'),
    );
  }

  #nextCar(by) {
    this.#settings.set('car', (this.#settings.get('car') + by + CARS.length) % CARS.length);
  }

  // Which car it is, and how good at what, as the game says.
  #describe(hud) {
    const kind = car(hud, hud[HUD.ME], CAR.KIND);
    if (kind === this.#garageShows) return;
    this.#garageShows = kind;
    this.#root.querySelector('.heading').textContent = CARS[kind].name;
    this.#root.querySelector('.tag').textContent = CARS[kind].line;
    const marks = [['Speed', HUD.SPEED_MARKS], ['Armour', HUD.ARMOUR_MARKS], ['Grip', HUD.GRIP_MARKS]];
    this.#root.querySelector('.marks').innerHTML = marks
      .map(([name, at]) => {
        const steps = [1, 2, 3, 4, 5].map((i) => `<i class="${i <= hud[at] ? 'on' : ''}"></i>`).join('');
        return `<div role="img" aria-label="${name}: ${hud[at]} of 5"><span>${name}</span>${steps}</div>`;
      })
      .join('');
  }

  _pause() {
    this.#add('h2', 'heading', 'Paused');
    const list = this.#add('nav', 'choices');
    list.append(
      button('Continue', () => this.#send(MENU.RESUME), 'main'),
      button('Settings', () => this.#show('settings')),
      button('Start again', () => this.#send(MENU.RESTART)),
      button('Leave', () => this.#send(MENU.TITLE)),
    );
  }

  _settings() {
    const s = this.#settings;
    const percent = (name, values) =>
      [values.map((v) => `${v}%`), Math.max(0, values.indexOf(s.get(name))), (i) => s.set(name, values[i])];
    this.#add('h2', 'heading', 'Settings');
    const list = this.#add('nav', 'choices');
    list.append(
      stepper('Camera', CAMERAS, s.get('camera'), (i) => s.set('camera', i)),
      stepper('Field of view', ...percent('wide', [85, 100, 115])),
      stepper('Shake', ...percent('shake', [0, 50, 100])),
      stepper('Less motion', ['Off', 'On'], s.get('calm'), (i) => s.set('calm', i)),
      stepper('Larger text', ['Off', 'On'], s.get('large'), (i) => s.set('large', i)),
      stepper('Rumble', ['Off', 'On'], s.get('rumble'), (i) => s.set('rumble', i)),
      button('Controls', () => this.#show('controls')),
      button('Sound', () => this.#show('sound')),
      button('Graphics', () => document.getElementById('settings-btn').click()),
      button('Back', () => this.#back(), 'main back'),
    );
  }

  _sound() {
    const s = this.#settings;
    const steps = [0, 20, 40, 60, 80, 100];
    const volume = (label, name) =>
      stepper(label, steps.map((v) => (v ? `${v}%` : 'Off')), Math.max(0, steps.indexOf(s.get(name))), (i) => s.set(name, steps[i]));
    this.#add('h2', 'heading', 'Sound');
    const list = this.#add('nav', 'choices');
    list.append(
      volume('Everything', 'volume'),
      volume('Effects', 'effects'),
      volume('Engines', 'engines'),
      volume('Music', 'music'),
      button('Back', () => this.#show('settings'), 'main back'),
    );
  }

  // Every action with its key and its gamepad button. Pick one, then press the new one.
  _controls() {
    this.#add('h2', 'heading', 'Controls');
    const hint = this.#add('p', 'tag', 'Pick one, then press the new key or button.');
    hint.setAttribute('aria-live', 'polite');
    const list = this.#add('nav', 'choices two');
    for (const { id, label, pad } of this.#keys.actions) {
      const names = () => [this.#keys.key(id), pad ? this.#keys.pad(id) : ''].filter(Boolean).join(' · ');
      const element = button(label, () => this.#wait({ id, label, pad, element, names }), 'small');
      element.append(Object.assign(document.createElement('b'), { textContent: names() }));
      list.append(element);
    }
    const end = this.#add('nav', 'choices');
    end.append(
      button('Back', () => this.#show('settings'), 'main back'),
      button('As they were', () => {
        this.#keys.reset();
        this.#page.letGo();
        this.#show('controls');
      }),
    );
  }

  #hint(text) {
    this.#root.querySelector('.tag').textContent = text;
  }

  #wait(row) {
    this.#waits = row;
    row.element.querySelector('b').textContent = '…';
    this.#hint(`${row.label}: press the new key${row.pad ? ' or button' : ''}. Escape leaves it as it is.`);
  }

  // While a row waits, the next key is for it, whatever it does otherwise.
  #newKey(event) {
    if (!this.#waits) return;
    event.preventDefault();
    event.stopPropagation();
    if (event.repeat) return;
    if (event.code === 'Escape') this.#chosen(null);
    else this.#chosen('key', event.code);
  }

  // `kind` is 'key' or 'pad'; without one, nothing changes.
  #chosen(kind, value) {
    const row = this.#waits;
    if (kind && !(kind === 'pad' && !row.pad) && !this.#keys.choose(row.id, kind, value)) {
      this.#hint('That one is taken. Try another.');
      return;
    }
    this.#page.letGo();
    this.#waits = null;
    // Another action may have changed too: they swap.
    this.#show('controls');
    [...this.#root.querySelectorAll('.two .choice')]
      .find((element) => element.firstChild.textContent === row.label)
      ?.focus({ preventScroll: true });
  }

  _results() {
    const hud = this.#hud;
    const me = hud[HUD.ME];
    const order = standings(hud);
    const place = order.indexOf(me);
    this.#add('h2', 'heading', place === 0 ? 'You win' : `${['', 'Second', 'Third', 'Fourth'][place]} place`);
    const best = this.#hudOf();
    if (best.text) this.#add('p', 'tag', `Best moment: ${best.text}`);
    const table = this.#add('table', 'results');
    table.innerHTML = '<tr><th></th><th></th><th>Wrecks</th><th>Lost</th><th>Points</th></tr>';
    for (const i of order) {
      const row = table.insertRow();
      row.className = `seat-${i + 1}${i === me ? ' me' : ''}`;
      row.insertCell().innerHTML = mark(i);
      for (const text of [nameOf(hud, i), car(hud, i, CAR.WRECKS), car(hud, i, CAR.DEATHS), car(hud, i, CAR.SCORE)]) {
        row.insertCell().textContent = String(text);
      }
    }
    const list = document.createElement('nav');
    list.className = 'choices';
    list.append(
      button('Play again', () => this.#send(MENU.RESTART), 'main'),
      button('Leave', () => this.#send(MENU.TITLE)),
    );
    const score = car(hud, me, CAR.SCORE);
    const scores = readScores(this.#page.storage);
    if (score > 0 && (scores.length < 8 || score > scores.at(-1).score)) this.#initials(score);
    else this.#highScores(null);
    this.#root.append(list);
  }

  // Three letters for the high score list, as on any arcade machine.
  #initials(score) {
    const form = this.#add('form', 'initials');
    form.innerHTML = '<label>New high score. Your initials: <input maxlength="3" size="3" autocomplete="off" spellcheck="false" /></label>';
    const input = form.querySelector('input');
    input.value = this.#settings.get('initials');
    form.append(button('Enter', () => form.requestSubmit(), 'small'));
    form.addEventListener('submit', (event) => {
      event.preventDefault();
      const name = input.value.toUpperCase().replace(/[^A-Z0-9]/g, '').padEnd(3, 'A').slice(0, 3);
      this.#settings.set('initials', name);
      const entry = addScore(this.#page.storage, name, score);
      this.#highScores(entry, form);
      this.#root.querySelector('.choice.main')?.focus();
    });
  }

  #highScores(mine, instead = null) {
    const list = document.createElement('ol');
    list.className = 'highscores';
    for (const entry of readScores(this.#page.storage)) {
      const line = document.createElement('li');
      line.textContent = `${entry.name} ${entry.score}`;
      line.classList.toggle('mine', mine !== null && entry.id === mine.id);
      list.append(line);
    }
    if (instead) instead.replaceWith(list);
    else this.#root.append(list);
  }

  #back() {
    this.#open = null;
    if (this.#hud) this.update(this.#hud);
  }

  // Escape goes one step back; on the title there is nowhere to go.
  #escape() {
    if (this.#open === 'title' || this.#open === null) return;
    this.#sound(BUTTON.BACK);
    if (this.#open === 'sound' || this.#open === 'controls') this.#show('settings');
    else if (this.#open === 'settings') this.#back();
    else if (this.#open === 'pause') this.#send(MENU.RESUME);
    else if (this.#open === 'garage') this.#send(MENU.TITLE);
  }

  #move(by) {
    const all = [...this.#root.querySelectorAll('button, input')];
    const at = all.indexOf(document.activeElement);
    all[(at + by + all.length) % all.length]?.focus();
    this.#sound(BUTTON.MOVE);
  }

  // While a screen is open, its keys are its own and not the game's.
  #key(event) {
    if (event.ctrlKey || event.metaKey || event.altKey || windowOpen()) return;
    const typing = event.target instanceof HTMLInputElement;
    if (event.key === 'Escape' || (event.code === 'KeyP' && !typing)) {
      event.preventDefault();
      if (!event.repeat) this.#escape();
    } else if (event.key === 'ArrowDown' || (event.code === 'KeyS' && !typing)) {
      event.preventDefault();
      this.#move(1);
    } else if (event.key === 'ArrowUp' || (event.code === 'KeyW' && !typing)) {
      event.preventDefault();
      this.#move(-1);
    } else if (this.#open === 'garage' && ['ArrowLeft', 'KeyA', 'ArrowRight', 'KeyD'].includes(event.code)) {
      event.preventDefault();
      this.#nextCar(event.code === 'ArrowLeft' || event.code === 'KeyA' ? -1 : 1);
      this.#sound(BUTTON.MOVE);
    } else if (event.code === 'KeyF' && !typing) {
      return; // fullscreen
    }
    event.stopPropagation();
  }

  // A gamepad: up and down, A to choose, B to go back, and in the garage left and right.
  // Once a frame.
  pad(pads) {
    const pad = [...pads].find((p) => p?.connected && p.mapping === 'standard');
    if (!pad) return;
    const [x = 0, y = 0] = pad.axes;
    const down = (i) => pad.buttons[i]?.pressed;
    const now =
      down(12) || y < -0.6 ? 'up'
      : down(13) || y > 0.6 ? 'down'
      : down(14) || x < -0.6 ? 'left'
      : down(15) || x > 0.6 ? 'right'
      : down(0) ? 'choose'
      : down(1) ? 'back'
      : '';
    const pressed = pad.buttons.findIndex((b) => b?.pressed);
    if (this.#waits) {
      // The press that picked the row has to end first.
      if (pressed < 0) this.#waits.ready = true;
      else if (this.#waits.ready) this.#chosen('pad', pressed);
      this.#pad = now;
      return;
    }
    const before = this.#pad;
    this.#pad = now;
    if (this.#open === null || now === before || windowOpen()) return;
    if (now === 'up') this.#move(-1);
    else if (now === 'down') this.#move(1);
    else if (this.#open === 'garage' && (now === 'left' || now === 'right')) {
      this.#nextCar(now === 'left' ? -1 : 1);
      this.#sound(BUTTON.MOVE);
    } else if (now === 'choose') document.activeElement?.closest?.('.screen button')?.click();
    else if (now === 'back') this.#escape();
  }
}
