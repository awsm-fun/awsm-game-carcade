// hud.js — what lies over the picture during a match: health, turbo, weapons,
// scores, the clock, marks on the rivals, and short loud words for what just
// happened. It reads the game's numbers (layout.js) and never decides anything.
import { ARENA, BOSS, CAR, CUE, EVENT, HUD, PHASE, PICKUP, WHEEL } from './layout.js';
import { arenaName } from './settings.js';

// Who sits where: a colour and a shape, so that nobody depends on colour alone.
export const SEATS = [
  { shape: 'M12 3a9 9 0 1 0 0 18a9 9 0 1 0 0-18z' }, // a circle
  { shape: 'M12 2.5L22 20.5H2z' }, // a triangle
  { shape: 'M4 4h16v16H4z' }, // a square
  { shape: 'M12 1.5L22.5 12L12 22.5L1.5 12z' }, // a diamond
];
const BOT_NAMES = ['Rook', 'Mika', 'Tarn', 'Bruna']; // by temper
const PICKUP_NAMES = ['Rocket', 'Seeker', 'Pinball', 'Gum', 'Zapper', 'Remote', 'Skyrocket', 'Repair', 'Turbo', 'Shield', 'Jackpot'];
const WEAPON_ICONS = [
  'M4 14l9-9c3-2 6-2 7-1s1 4-1 7l-9 9-2-4z M4 20l3-3',
  'M3 12h6m6 0h6M12 3v6m0 6v6 M12 7a5 5 0 1 0 0 10a5 5 0 1 0 0-10',
  'M12 5a7 7 0 1 0 0 14a7 7 0 1 0 0-14 M9 10a3 3 0 0 1 3-2',
  'M3 17c1-3 4-2 5-5s3-6 6-4s1 4 4 5s4 4 2 5s-18 2-17-1z',
  'M14 2L5 13h6l-2 9l10-12h-6z',
  'M5 19v-6h14v6z M12 13V9 M8 6a5.6 5.6 0 0 1 8 0 M12 16h.01',
  'M12 21v-7 M9 14V7l3-4l3 4v7z M4 6l2 2 M20 6l-2 2 M3 12h2 M21 12h-2',
];
// How a rival was wrecked (sim_how).
const HOW = ['shot down', 'rocketed', 'hunted down', 'pinballed', 'gummed up', 'zapped', 'remote-controlled', 'fireworked', 'blown up', 'rammed', 'into the wall', 'into the deep', 'pipped', 'hooked', 'flattened', 'fried', 'wheeled away', 'met the tram', 'wiped out', 'pulled under', 'celebrated', 'compacted', 'struck down'];
const FELL = HOW.indexOf('into the deep');

// What happened to a car, and in Gladeport there is no deep to fall into.
export function howLine(by, arena) {
  return by === FELL && arena === ARENA.GLADEPORT ? 'into the mud' : (HOW[by] ?? 'wrecked');
}
// Who waits at the end of an arena, in the order of SIM_BOSS_*: how often it must be
// hit, what to say then, and what helps whoever doesn't find out how.
export const BOSSES = [
  null,
  { name: 'The Claw', small: 'it wants your car', times: 3, hit: 'Button pressed', beaten: 'Tilt', hint: 'Stand on a big button in the deck, and let the claw hit it instead of you' },
  { name: 'The Last Tram', small: 'it has left the rails', times: 3, hit: 'Into the wall', beaten: 'Out of service', hint: 'Stand in front of a big target, and be gone when it charges' },
  { name: 'The Big Lift', small: 'three lamps, and it sees you', times: 3, hit: 'Lamp out', beaten: 'Lights out', opens: 'Lamps on', rides: 'Shoot a lamp', hint: 'When its lamps are lit, let it pick you up, and shoot one out. Tap to turn' },
];
const HINT_AFTER = 25; // seconds without a hit
// The special moves, in the order of CAR_SPECIAL_*.
// By CAR_SPECIAL_* (app/src/sim/cars.h): the name, and what it does.
export const SPECIALS = [
  { name: 'Harpoon', does: 'Hooks a rival on a rope.' },
  { name: 'Pips', does: 'Six little rockets that find someone by themselves.' },
  { name: 'Wrecking ball', does: 'Swings on a chain. Keep turning.' },
  { name: 'Afterburn', does: 'A burst of speed that leaves the road on fire.' },
  { name: 'Wipeout', does: 'A wave through the ground throws everyone near you.' },
  { name: 'Undertow', does: 'A whirlpool pulls everyone in, then bursts.' },
  { name: 'Sunroof', does: 'Fireworks in every direction.' },
  { name: 'Compactor', does: 'Swallows the car in front, chews, and spits it out.' },
];

// How full the meter is, and whether the move is '', 'ready' or running 'now'.
export function specialOf(hud) {
  const value = hud[HUD.SPECIAL];
  return { full: value > 1 ? value - 1 : value, state: value < 1 ? '' : value > 1 ? 'now' : 'ready' };
}

export const car = (hud, index, what) => hud[HUD.CARS + index * CAR.SIZE + what];

// What the players in the other cars call themselves; null when they are bots. Somebody
// else typed these: only for textContent.
let others = null;
export function callThem(names) {
  others = names;
}

export function nameOf(hud, index) {
  if (index === hud[HUD.ME]) return 'You';
  return others?.[index] ?? (BOT_NAMES[car(hud, index, CAR.TEMPER)] ?? `Car ${index + 1}`);
}

// Best first; between equals the one with fewer wrecks of its own.
export function standings(hud) {
  return [0, 1, 2, 3].sort(
    (a, b) => car(hud, b, CAR.SCORE) - car(hud, a, CAR.SCORE) || car(hud, a, CAR.DEATHS) - car(hud, b, CAR.DEATHS) || a - b,
  );
}

/** The weapons in your car, in the order of the keys 1 to 3: which, and how many rounds.
 * A remote that is out there comes with `out`: the next press sets it off. */
export function carried(hud) {
  return WEAPON_ICONS.map((_, weapon) => {
    const count = hud[HUD.AMMO + weapon];
    return { weapon, count: count < 0 ? -1 - count : count, out: count < 0 };
  }).filter(({ count, out }) => count > 0 || out);
}

// What the slot machine can say, in the order of sim_jackpot.
export const JACKPOTS = [
  null,
  { icon: 'M15 3a9 9 0 1 0 6 13a8 8 0 0 1-6-13z', name: 'Low gravity', small: 'mind the sea' },
  { icon: 'M4 8h13l-3-4 M20 16H7l3 4', name: 'Swap', small: "someone else's weapons are yours now" },
  { icon: 'M4 5l7 7l-7 7z M12 5l7 7l-7 7z', name: 'Endless turbo', small: 'for everyone' },
  { icon: 'M12 3l2.6 5.8l6.4.7l-4.8 4.3l1.4 6.2L12 16.8L6.4 20l1.4-6.2L3 9.5l6.4-.7z', name: 'Full arsenal', small: 'for everyone' },
  { icon: 'M12 3l7 8h-4v10H9V11H5z', name: 'TILT', small: 'wheels down before you land' },
];
const REEL = 12; // pictures on one reel

/** The pictures of reel `nth`, top to bottom: it stops at the last one, the result. */
export function reel(result, nth) {
  return Array.from({ length: REEL }, (_, i) => (i === REEL - 1 ? result : 1 + ((i * 2 + nth * 3) % (JACKPOTS.length - 1))));
}

export function clockText(seconds) {
  const whole = Math.max(0, Math.ceil(seconds));
  return `${Math.floor(whole / 60)}:${String(whole % 60).padStart(2, '0')}`;
}

/** The line in the results about your best moment: `row` wrecks in a row, 0 for helping. */
export function bestText(points, row) {
  if (row < 0) return `${points} points off a boss`;
  if (row > 1) return `${row} wrecks in a row, +${points}`;
  return row === 1 ? `One wreck worth ${points}` : `Helped with a wreck, +${points}`;
}

export const mark = (seat) =>
  `<svg class="mark seat-${seat + 1}" viewBox="0 0 24 24" aria-hidden="true"><path d="${SEATS[seat].shape}"/></svg>`;

function make(parent, className, html = '') {
  const element = document.createElement('div');
  element.className = className;
  element.innerHTML = html;
  parent.append(element);
  return element;
}

// What to do about the lightning that is on you, `left` seconds before it strikes. In its
// last half second it goes nowhere else (STORM_SETTLES in app/src/sim/tuning.h).
export function boltLine(left) {
  if (!(left > 0)) return '';
  return left > 0.5 ? `Lightning in ${Math.ceil(left)}: get down` : 'Hold on';
}

// Whether somebody gets nowhere with a boss: HINT_AFTER seconds of play without a hit.
export class Stuck {
  #since = null; // what the clock said at the last hit, or when the play began
  #hits = 0;

  after(plays, left, hits) {
    // The countdown has a clock of its own.
    if (!plays) this.#since = null;
    else if (this.#since === null || hits !== this.#hits) this.#since = left;
    this.#hits = hits;
    return plays && this.#since - left > HINT_AFTER;
  }
}

export class MatchHud {
  #root;
  #parts = {};
  #texts = new Map(); // element → what it says, to touch the page only on a change
  #last = null; // the latest numbers
  #words = [];
  #best = { points: 0, text: '' };
  #match = -1;

  constructor(parent) {
    const root = make(parent, 'match');
    root.hidden = true;
    this.#root = root;
    const p = this.#parts;
    p.hurt = make(root, 'match-hurt');
    p.table = make(root, 'match-table');
    p.rows = [0, 1, 2, 3].map((i) =>
      make(p.table, `match-row seat-${i + 1}`, `${mark(i)}<span class="who"></span><b class="score">0</b><i class="life"><i></i></i>`),
    );
    p.clock = make(root, 'match-clock');
    p.boss = make(root, 'match-boss', '<span></span><b></b>');
    p.bolt = make(root, 'match-bolt');
    p.feed = make(root, 'match-feed');
    p.banner = make(root, 'match-banner');
    p.banner.setAttribute('aria-live', 'polite');
    p.marks = [0, 1, 2, 3].map((i) =>
      make(root, `match-rival seat-${i + 1}`, `<span class="point">${mark(i)}</span><span class="who"></span><i class="life"><i></i></i>`),
    );
    p.threat = make(root, 'match-threat', '<span></span>');
    p.goal = make(root, 'match-threat goal', '<span></span>');
    p.words = make(root, 'match-words');
    p.words.setAttribute('aria-live', 'polite');
    p.lesson = make(root, 'match-lesson');
    p.status = make(
      root,
      'match-status',
      `<div class="bar health"><i></i><span>Health</span></div>
       <div class="bar turbo"><i></i><span>Turbo</span></div>
       <div class="bar special"><i></i><span></span></div>
       <div class="chips"><span class="chip parry">Bumper</span><span class="chip shield">Shield</span></div>`,
    );
    p.arms = make(
      root,
      'match-arms',
      // Three kinds, and a remote that is out there.
      '<div class="arm"><svg viewBox="0 0 24 24" aria-hidden="true"><path/></svg><b></b></div>'.repeat(4) + '<div class="bar heat"><i></i><span>Gun</span></div>',
    );
    p.arm = [...p.arms.querySelectorAll('.arm')];
  }

  // The best thing you did in this match, for the results.
  get best() {
    return this.#best;
  }

  #say(element, text) {
    if (this.#texts.get(element) === text) return;
    this.#texts.set(element, text);
    element.textContent = text;
  }

  #fill(element, amount) {
    element.style.setProperty('--fill', Math.max(0, Math.min(1, amount)).toFixed(3));
  }

  // Once a frame, with the game's numbers.
  update(hud, showing) {
    this.#last = hud;
    this.#root.hidden = !showing;
    if (hud[HUD.MATCH] !== this.#match) {
      this.#match = hud[HUD.MATCH];
      this.#best = { points: 0, text: '' };
      this.#parts.words.replaceChildren();
      this.#parts.feed.replaceChildren();
    }
    if (!showing) return;
    const p = this.#parts;
    const me = hud[HUD.ME];
    const order = standings(hud);

    for (let i = 0; i < 4; i++) {
      const row = p.rows[i];
      row.style.order = order.indexOf(i);
      row.classList.toggle('me', i === me);
      row.classList.toggle('leads', i === hud[HUD.LEADER]);
      this.#say(row.querySelector('.who'), nameOf(hud, i));
      this.#say(row.querySelector('.score'), String(car(hud, i, CAR.SCORE)));
      this.#fill(row.querySelector('.life'), car(hud, i, CAR.HEALTH));

      const tag = p.marks[i];
      const alive = i !== me && car(hud, i, CAR.HEALTH) > 0;
      const seen = car(hud, i, CAR.SEEN) === 1;
      tag.hidden = !alive || hud[HUD.WRECKED] > 0;
      if (tag.hidden) continue;
      tag.classList.toggle('beside', !seen);
      if (seen) {
        tag.style.left = `${(50 + 50 * car(hud, i, CAR.X)).toFixed(2)}%`;
        tag.style.top = `${(50 - 50 * car(hud, i, CAR.Y)).toFixed(2)}%`;
        this.#say(tag.querySelector('.who'), nameOf(hud, i));
        this.#fill(tag.querySelector('.life'), car(hud, i, CAR.HEALTH));
      } else {
        this.#placeAround(tag, car(hud, i, CAR.ANGLE), 0.92);
      }
    }

    const phase = hud[HUD.PHASE];
    const seconds = hud[HUD.CLOCK];
    this.#say(p.clock, phase === PHASE.PLAY ? clockText(seconds) : phase === PHASE.OVER ? '0:00' : '');
    this.#boss(hud);
    p.clock.classList.toggle('last', phase === PHASE.PLAY && seconds <= 60);
    if (phase === PHASE.COUNTDOWN) {
      if (this.#counted === 0) this.#announce(hud);
      this.#count(Math.ceil(seconds));
    }
    else this.#counted = 0;

    this.#fill(p.status.querySelector('.health'), hud[HUD.HEALTH]);
    p.status.querySelector('.health').classList.toggle('low', hud[HUD.HEALTH] < 0.3);
    this.#fill(p.status.querySelector('.turbo'), hud[HUD.TURBO]);
    const special = p.status.querySelector('.special');
    const { full, state } = specialOf(hud);
    this.#fill(special, full);
    special.classList.toggle('ready', state === 'ready');
    special.classList.toggle('now', state === 'now');
    this.#say(special.querySelector('span'), SPECIALS[hud[HUD.SPECIAL_KIND]]?.name ?? '');
    p.status.querySelector('.parry').classList.toggle('on', hud[HUD.PARRY] >= 1);
    p.status.querySelector('.shield').classList.toggle('on', hud[HUD.SHIELD] > 0);
    const arms = carried(hud);
    p.arm.forEach((arm, i) => {
      const held = arms[i];
      arm.hidden = !held && i > 2;
      arm.classList.toggle('has', !!held);
      arm.classList.toggle('chosen', !!held && hud[HUD.WEAPON] === held.weapon);
      arm.classList.toggle('out', !!held?.out);
      if (arm.dataset.weapon !== String(held?.weapon)) {
        arm.dataset.weapon = held?.weapon;
        arm.querySelector('path').setAttribute('d', held ? WEAPON_ICONS[held.weapon] : '');
      }
      this.#say(arm.querySelector('b'), !held ? '' : held.out ? '!' : String(held.count));
    });
    const heat = p.arms.querySelector('.heat');
    this.#fill(heat, hud[HUD.HEAT]);
    heat.classList.toggle('jammed', hud[HUD.JAMMED] === 1);

    const bolt = boltLine(hud[HUD.BOLT]);
    p.bolt.hidden = bolt === '';
    this.#say(p.bolt, bolt);

    p.threat.hidden = hud[HUD.THREAT] !== 1;
    if (!p.threat.hidden) this.#placeAround(p.threat, hud[HUD.THREAT_AT], 0.62);
    // Where the lamps are, until one looks at them.
    p.goal.hidden = hud[HUD.LAMP] !== 1 || Math.abs(hud[HUD.LAMP_AT]) < 0.17; // LIFT_CONE
    if (!p.goal.hidden) this.#placeAround(p.goal, hud[HUD.LAMP_AT], 0.62);

    const now = performance.now();
    while (this.#words.length > 0 && this.#words[0].until < now) this.#words.shift().element.remove();
  }

  // On an oval around the middle: up is ahead. `far` is 1 at the edge of the picture.
  #placeAround(element, angle, far) {
    element.style.left = `${(50 + 50 * far * Math.sin(angle)).toFixed(2)}%`;
    // Two thumbs need the bottom: there, what is behind stays closer to the car.
    const down = Math.cos(angle) < 0 && document.body.classList.contains('touched') ? 0.35 : 1;
    element.style.top = `${(48 - 46 * far * down * Math.cos(angle)).toFixed(2)}%`;
    element.style.setProperty('--turn', `${angle.toFixed(3)}rad`);
  }

  // How far it is with the boss, and after a while what to do about it.
  #stuck = new Stuck();
  #boss(hud) {
    const boss = hud[HUD.BOSS_HERE] === 1 ? BOSSES[hud[HUD.BOSS]] : null;
    this.#parts.boss.hidden = !boss;
    if (!boss) return;
    const hits = hud[HUD.BOSS_HIT];
    const left = hud[HUD.CLOCK];
    const stuck = this.#stuck.after(hud[HUD.PHASE] === PHASE.PLAY, left, hits);
    this.#say(this.#parts.boss.querySelector('span'), boss.name);
    this.#say(this.#parts.boss.querySelector('b'), '●'.repeat(hits) + '○'.repeat(Math.max(0, boss.times - hits)));
    this.#hint = hits < boss.times && stuck ? boss.hint : '';
  }
  #hint = '';

  // Where one is, before it begins.
  #announce(hud) {
    const boss = hud[HUD.BOSS_HERE] === 1 ? BOSSES[hud[HUD.BOSS]] : null;
    if (boss) {
      this.shout(boss.name, 'place boss', 2600, boss.small);
      return;
    }
    const stage = hud[HUD.STAGES] > 1 ? `Stage ${hud[HUD.STAGE]} of ${hud[HUD.STAGES]}` : '';
    this.shout(arenaName(hud[HUD.ARENA]), 'place', 2600, stage);
  }

  #counted = 0;
  #count(left) {
    if (left === this.#counted) return;
    this.#counted = left;
    if (left > 0 && left <= 3) this.shout(String(left), 'count', 900);
  }

  // Short, loud words in the middle. At most three at a time.
  // Three reels that stop one after the other, `seconds` until the last one does.
  #spin(who, result, seconds) {
    const machine = make(this.#parts.words, 'reels');
    machine.style.setProperty('--turn', `${seconds.toFixed(2)}s`);
    for (let nth = 0; nth < 3; nth++) {
      const strip = make(make(machine, 'reel'), 'strip');
      strip.style.setProperty('--stop', (0.6 + 0.2 * nth).toFixed(1));
      strip.innerHTML = reel(result, nth)
        .map((kind) => `<svg viewBox="0 0 24 24" aria-hidden="true"><path d="${JACKPOTS[kind].icon}"/></svg>`)
        .join('');
    }
    make(machine, 'small').textContent = `${who} pulled the lever`;
    this.#words.push({ element: machine, until: performance.now() + seconds * 1000 + 250 });
    if (this.#words.length > 3) this.#words.shift().element.remove();
  }

  shout(text, kind = '', ms = 1700, small = '') {
    const element = make(this.#parts.words, `shout ${kind}`);
    element.append(text);
    if (small) make(element, 'small').textContent = small;
    this.#words.push({ element, until: performance.now() + ms });
    if (this.#words.length > 3) this.#words.shift().element.remove();
  }

  #tell(text) {
    const line = make(this.#parts.feed, 'line');
    line.textContent = text;
    while (this.#parts.feed.childElementCount > 4) this.#parts.feed.firstElementChild.remove();
    setTimeout(() => line.remove(), 5000);
  }

  // How it stands with the others: a line at the top, or '', and how well each is
  // connected (online.js, seats; empty against bots).
  online(text, seats) {
    this.#say(this.#parts.banner, text);
    this.#parts.banner.hidden = text === '';
    this.#parts.rows.forEach((row, i) => {
      const link = seats[i]?.me ? 'good' : (seats[i]?.connection ?? 'good');
      if (row.dataset.link !== link) row.dataset.link = link;
      row.classList.toggle('away', seats[i]?.here === false);
    });
  }

  // The line that asks for something you haven't done yet, or ''.
  lesson(line) {
    const text = (!this.#parts.boss.hidden && this.#hint) || line;
    this.#say(this.#parts.lesson, text);
    this.#parts.lesson.hidden = text === '';
  }

  // Something happened in the match. `more` is what GAME_CUE_* says.
  event(type, value, more) {
    const hud = this.#last;
    if (!hud || this.#root.hidden) return;
    const me = hud[HUD.ME];
    const who = more[CUE.CAR];
    const other = more[CUE.OTHER];
    switch (type) {
      case EVENT.PHASE:
        if (value === PHASE.PLAY) this.shout('Insert mayhem', 'go', 1300);
        if (value === PHASE.OVER) {
          if (hud[HUD.BOSS] > 0 && hud[HUD.BOSS_HERE] !== 1) this.shout('Not over yet', 'go', 2600, 'something is coming');
          else if (hud[HUD.BOSS_HIT] !== BOSSES[hud[HUD.BOSS]]?.times) this.shout('Game over', 'go', 2600);
        }
        break;
      case EVENT.WRECK: {
        const how = howLine(value, hud[HUD.ARENA]);
        if (who === me) {
          this.shout('Wrecked', 'bad', 2200, other >= 0 ? `by ${nameOf(hud, other)}` : how);
        } else if (other === me) {
          this.shout(`${nameOf(hud, who)} ${how}`, 'good', 1900);
        } else {
          this.#tell(other >= 0 ? `${nameOf(hud, other)} wrecked ${nameOf(hud, who)}` : `${nameOf(hud, who)} ${how}`);
        }
        break;
      }
      case EVENT.POINTS:
        if (who !== me) break;
        if (value > this.#best.points) {
          this.#best = { points: value, text: bestText(value, other) };
        }
        this.shout(value > 0 ? `+${value}` : `−${-value}`, value > 0 ? 'points' : 'bad', 1500, other > 1 ? `×${other}` : other === 0 && value > 0 ? 'for helping' : '');
        break;
      case EVENT.PICKUP:
        if (who === me) this.shout(PICKUP_NAMES[other] ?? '', other < PICKUP.REPAIR ? 'took' : 'took good', 1000);
        break;
      case EVENT.JAM:
        if (who === me) this.shout('Overheated', 'took', 900);
        break;
      case EVENT.REELS:
        this.#spin(nameOf(hud, who), other, value);
        break;
      case EVENT.JACKPOT:
        if (JACKPOTS[other]) this.shout(JACKPOTS[other].name, 'jackpot', 2600, JACKPOTS[other].small);
        break;
      case EVENT.WHEEL:
        if (other === WHEEL.BREAKS) {
          this.shout('Wheel on the loose', 'jackpot', 2600, who >= 0 ? `${nameOf(hud, who)} shot it down` : 'get out of its way');
        }
        break;
      case EVENT.BOSS: {
        const boss = BOSSES[hud[HUD.BOSS]];
        if (!boss) break;
        if (other === BOSS.SLAMS && who === me) {
          if (boss.rides && value > 0) this.shout(boss.rides, 'good', 1900, 'steer to turn');
          else this.shout('Caught', 'bad', 1500);
        }
        if (other === BOSS.OPENS) this.shout(boss.opens, 'good', 1900, 'let it pick you up');
        if (other === BOSS.HURT && value < boss.times) this.shout(boss.hit, 'good', 1900, `${boss.times - value} to go`);
        if (other === BOSS.FALLS) this.shout(boss.beaten, 'jackpot', 2600, `${boss.name} is beaten`);
        break;
      }
      case EVENT.STORM:
        this.shout('Here comes the wind', 'jackpot', 2600, 'mind your jumps, and stay low');
        break;
      case EVENT.BOLT:
        if (who === me) this.shout('Struck', 'bad', 1600, 'and charged');
        break;
      case EVENT.HOOK:
        if (other === me) this.shout('Hooked', 'bad', 1200, `by ${nameOf(hud, who)}`);
        else if (who === me && other >= 0) this.shout('Got you', 'good', 1100, 'again to let go');
        break;
      case EVENT.THROWN:
        if (who === me) this.shout('Wiped out', 'bad', 1200, `by ${nameOf(hud, other)}`);
        break;
      case EVENT.STICK:
        // On your car, or passed on to someone.
        if (value === PICKUP.REMOTE && other === me) this.shout('Bomb on board', 'bad', 1800, 'ram someone to pass it on');
        if (value === PICKUP.GUM && other === me) this.shout('Stuck', 'bad', 1100, 'hop to get loose');
        break;
      case EVENT.PARRY:
        if (who === me && value > 0) this.shout('Return to sender', 'good', 1200);
        break;
      case EVENT.CLOSE:
        if (who === me) this.shout('Close', 'good', 800, 'turbo');
        break;
      case EVENT.HURT:
        if (who !== me) break;
        this.#parts.hurt.style.setProperty('--much', Math.min(1, 0.25 + value / 40).toFixed(2));
        this.#parts.hurt.classList.remove('now');
        void this.#parts.hurt.offsetWidth; // starts the animation again
        this.#parts.hurt.classList.add('now');
        break;
      default:
        break;
    }
  }
}
