// together.js — the screens for playing with others: a name, an invite link, the four
// who meet, a match with too few left, and the menu over a match that nobody can pause.
// online.js knows how it stands; screens.js shows one of these when wanted() says so.
//
// While you wait for players you drive against bots. Names were typed by somebody
// else: they only ever go through textContent.
import { MENU } from './layout.js';
import { mark } from './hud.js';

const IN_MATCH = ['playing', 'gone', 'paused'];
const SOME_NAMES = ['Dusty', 'Clutch', 'Biscuit', 'Sparky', 'Rusty', 'Pepper', 'Turnip', 'Diesel', 'Waffles', 'Gravel'];

const count = (n, one, many) => `${n} ${n === 1 ? one : many}`;

// Which of these screens has to be open now, or null. `playing`: the game shows a match
// and no screen of its own. `side`: a screen the player opened here ('invite', 'menu').
export function wanted({ stage, friends }, playing, side) {
  if (stage === 'meeting' || stage === 'returning') return 'meeting';
  if (stage === 'paused') return 'few';
  if (side === 'invite' && stage === 'waiting' && friends) return 'invite';
  if (side === 'menu' && IN_MATCH.includes(stage) && playing) return 'menu';
  return null;
}

// The line at the top of a running match, or ''.
export function bannerText(state) {
  const { stage, waiting, friends, seats, error } = state;
  if (stage === 'waiting') {
    if (error) return error; // no lobby: it goes on trying
    const others = Math.max(0, waiting - 1);
    if (friends) return waiting === 0 ? 'Opening your match' : `Waiting for ${count(4 - Math.min(3, waiting), 'more friend', 'more friends')}`;
    return waiting === 0 ? 'Finding players' : others === 0 ? 'Finding players. You are the first' : `Finding players. ${count(others, 'other is', 'others are')} waiting`;
  }
  if (stage === 'gone') {
    const left = seats.filter((seat) => !seat.here && !seat.me);
    const cheat = left.find((seat) => seat.cheated);
    if (cheat) return `${cheat.name || 'Someone'} cheated, and is out. The match goes on`;
    if (left.length > 0) return `${left.map((seat) => seat.name || 'Someone').join(' and ')} left. Finding someone new`;
  }
  return stage === 'offline' ? (error ?? '') : '';
}

export function signedText(seats) {
  const signed = seats.filter((seat) => seat.signed).length;
  if (signed === 4) return 'Signed by all four players';
  return signed > 0 ? `Signed by ${signed} of four players` : 'Waiting for the others to sign the result';
}

// What the others are called, by car, while they drive; or null.
export function namesOf({ stage, seats }) {
  if (![...IN_MATCH, 'over'].includes(stage) || seats.length !== 4) return null;
  return seats.map((seat, i) => seat.name || `Car ${i + 1}`);
}

export class Together {
  #page;
  #side = null;
  #tools;
  #next = null; // what to do once there is a name
  #goesAgain = false; // as soon as the result is signed
  #over = null; // since when the match is over, ms
  #met = false; // others were found; if they fall through, the search goes on

  // `tools`, from screens.js: add(tag, className, text), button(label, action, className),
  // show(name), and play(), which starts a match against bots.
  constructor(page, tools) {
    this.#page = page;
    this.#tools = tools;
    // Not in update(): a hidden page has no frames, but what happens online goes on.
    page.online.onChange(({ stage }) => {
      if (stage === 'meeting' || stage === 'returning') this.#met = true;
      else if (stage !== 'waiting') this.#met = false;
    });
  }

  get online() {
    return this.#page.online;
  }

  get inMatch() {
    return IN_MATCH.includes(this.online.state.stage);
  }

  // The results are those of a match with others. They come up before it is `over`: the
  // last seconds have to be agreed on.
  get hasResult() {
    return this.inMatch || this.online.state.stage === 'over';
  }

  get canInvite() {
    const { stage, friends } = this.online.state;
    return stage === 'waiting' && friends;
  }

  wanted(playing) {
    const { stage } = this.online.state;
    if (this.#side === 'menu' && !this.inMatch) this.#side = null;
    if (this.#side === 'invite' && stage !== 'waiting') this.#side = null;
    return wanted(this.online.state, playing, this.#side);
  }

  // Escape in a match with others: nothing stands still, so this only opens a menu.
  // False when this isn't such a match.
  menu() {
    if (!this.inMatch) return false;
    this.#side = 'menu';
    return true;
  }

  back() {
    // Whoever left the window to send the link has paused the bots by that.
    if (this.#side === 'invite') this.#page.sendMenu(MENU.RESUME);
    this.#side = null;
  }

  // The link once more, for whoever closed it too early.
  showInvite() {
    this.#side = 'invite';
  }

  // The address got an invite link while the game was open. A match with others isn't
  // given up for it, anything else is.
  invited() {
    if (this.inMatch || ['meeting', 'returning'].includes(this.online.state.stage)) return;
    this.leave();
  }

  // The name alone, from the settings.
  rename() {
    this.#next = null;
    this.#tools.show('name');
  }

  // Everything starts with a name, asked for once.
  #named(next) {
    this.#next = next;
    if (this.online.name) this.go();
    else this.#tools.show('name');
  }

  find() {
    this.#named('find');
  }

  friends() {
    this.#named('invite');
  }

  join() {
    this.#named('join');
  }

  go() {
    const next = this.#next;
    this.#next = null;
    if (next === null) {
      this.#tools.show('settings');
      return;
    }
    if (next === 'find') this.online.find();
    else if (next === 'invite') this.online.invite();
    else this.online.join(this.online.invited);
    this.#side = next === 'invite' ? 'invite' : null;
    // Meanwhile there are bots to drive against.
    this.#tools.play();
  }

  // The same way as before; until it starts, against bots.
  again() {
    // Whoever goes too early takes their signature along.
    this.#goesAgain = this.hasResult && !this.#signed();
    if (this.#goesAgain) return;
    this.online.again();
    this.#side = null;
    this.#tools.play();
  }

  // The others have the result with this player's signature: theirs are here, and what was
  // sent has had a moment to arrive. Somebody who left doesn't hold it up for long.
  #signed() {
    if (this.#over === null) return false;
    const since = performance.now() - this.#over;
    return since > 2000 || (since > 400 && this.online.state.seats.every((seat) => seat.signed));
  }

  leave() {
    this.#side = null;
    this.#goesAgain = false;
    this.online.leave();
    this.#page.sendMenu(MENU.TITLE);
  }

  // ── What the screens hold ──

  _name() {
    const { add, button } = this.#tools;
    const joins = this.#next === 'join';
    add('h2', 'heading', joins ? 'You are invited' : 'Your name');
    add('p', 'tag', joins ? 'A match among friends. What do they call you?' : 'What do the others call you?');
    const form = add('form', 'initials');
    const input = document.createElement('input');
    input.className = 'name';
    input.maxLength = 20;
    input.autocomplete = 'off';
    input.spellcheck = false;
    input.ariaLabel = 'Your name';
    input.value = this.online.name || SOME_NAMES[Math.floor(Math.random() * SOME_NAMES.length)];
    form.append(input, button(this.#next === null ? 'Keep it' : joins ? 'Join' : 'Go', () => form.requestSubmit(), 'main small'));
    form.addEventListener('submit', (event) => {
      event.preventDefault();
      this.online.name = input.value;
      if (this.online.name) this.go();
      else input.focus();
    });
    input.select();
    add('nav', 'choices').append(button('Back', () => {
      const to = this.#next === null ? 'settings' : 'title';
      this.#next = null;
      this.#tools.show(to);
    }, 'back'));
  }

  _invite() {
    const { add, button } = this.#tools;
    add('h2', 'heading', 'With friends');
    add('p', 'tag', 'Send this link to three friends. It starts by itself at four.');
    const row = add('div', 'link');
    const field = document.createElement('input');
    field.readOnly = true;
    field.ariaLabel = 'The invite link';
    field.value = this.online.state.invite ?? '';
    field.addEventListener('focus', () => field.select());
    const copy = button('Copy', async () => {
      try {
        await navigator.clipboard.writeText(field.value);
        copy.textContent = 'Copied';
      } catch {
        field.focus(); // selected: the player can copy it by hand
      }
    }, 'small main');
    row.append(field, copy);
    add('p', 'waiting').setAttribute('aria-live', 'polite');
    add('nav', 'choices').append(
      button('Drive while you wait', () => this.back()),
      button('Cancel', () => this.leave(), 'back'),
    );
  }

  _meeting() {
    const { add, button } = this.#tools;
    const back = this.online.state.stage === 'returning';
    // Somebody's own seat after a reload, or one that has become free.
    add('h2', 'heading', back ? 'Joining the match' : 'Match found');
    add('div', 'seats');
    add('p', 'tag', back ? 'The match goes on meanwhile.' : 'Starts when all four are ready.');
    add('nav', 'choices').append(button('Leave', () => this.leave(), 'back'));
  }

  _few() {
    const { add, button } = this.#tools;
    add('h2', 'heading', 'Match paused');
    add('p', 'tag');
    add('p', 'waiting').setAttribute('role', 'timer');
    add('nav', 'choices').append(button('Leave', () => this.leave(), 'back'));
  }

  _menu() {
    const { add, button, show } = this.#tools;
    add('h2', 'heading', 'Still running');
    add('p', 'tag', 'Nobody can stop the others. Your car rolls on.');
    add('nav', 'choices').append(
      button('Go on', () => this.back(), 'main'),
      button('Settings', () => show('settings')),
      button('Leave the match', () => this.leave(), 'back'),
    );
  }

  // Once a frame, for what changes while one of them is open.
  update(root, name) {
    const { state } = this.online;
    // The others took somebody else, and the game is back on its title. The search goes on,
    // so the bots do, too.
    if (state.stage === 'waiting' && this.#met && name === 'title') {
      this.#met = false;
      this.#tools.play();
    }
    this.#over = state.stage === 'over' ? (this.#over ?? performance.now()) : null;
    if (name !== 'results') this.#goesAgain = false;
    if (this.#goesAgain && (!this.hasResult || this.#signed())) this.again();
    const say = (selector, text) => {
      const element = root.querySelector(selector);
      if (element && element.textContent !== text) element.textContent = text;
    };
    if (name === 'invite') say('.waiting', bannerText(state));
    if (name === 'few') {
      say('.tag', `${state.seats.filter((seat) => seat.here).length} of 4 players connected`);
      say('.waiting', state.secondsLeft === null ? '' : `Ends in ${Math.ceil(state.secondsLeft)} s if nobody returns`);
    }
    // The others sign a moment later.
    if (name === 'results') say('.signed', this.#goesAgain ? 'One moment, the result is being signed' : signedText(state.seats));
    if (name !== 'meeting') return;
    const list = root.querySelector('.seats');
    if (list.childElementCount !== 4) {
      list.innerHTML = [0, 1, 2, 3].map((i) => `<div class="seat seat-${i + 1}">${mark(i)}<b></b><span></span></div>`).join('');
    }
    [...list.children].forEach((element, i) => {
      const seat = state.seats[i];
      element.classList.toggle('ready', seat?.ready === true);
      element.classList.toggle('me', seat?.me === true);
      const name = element.querySelector('b');
      const text = seat ? (seat.me ? 'You' : seat.name || `Car ${i + 1}`) : '…';
      if (name.textContent !== text) name.textContent = text;
      const status = element.querySelector('span');
      const word = !seat ? '' : seat.ready ? 'Ready' : 'Connecting';
      if (status.textContent !== word) status.textContent = word;
    });
  }
}
