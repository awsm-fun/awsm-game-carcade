// online.js — playing with others, for the screens: a few things to do, and one
// object that says how it stands. It draws nothing. main.js has it as `page.online`,
// and net.js is behind it.
//
//   online.find()          look for three strangers
//   online.invite()        a match among friends; state.invite is the link to send them
//   online.join(link)      the same, with somebody else's link (or just its code)
//   online.leave()         stop looking, or leave the match
//   online.again()         leave, and look again the same way: strangers, or the same friends
//   online.name = 'Dusty'  what the others see. Kept in this browser
//   online.car = 2         CAR_*: which car to bring. Kept too; counts from the next match on
//   online.invited         the link this page was opened with, or null
//   online.opened(href)    the address changed: true if it is an invite link now
//
//   online.state           how it stands (STATE below). A new object for every change
//   online.onChange(f)     calls f(state) now and after each change. Returns a function
//                          that stops it
//
// Everyone's `name` was typed by somebody else, and may be empty or odd: put it on
// the page with textContent, never as HTML.

export const NAME_BYTES = 32;

const STATE = Object.freeze({
  // 'offline'    not playing with others
  // 'waiting'    looking for players
  // 'meeting'    four were found: they connect, and check each other
  // 'returning'  going back to a match this page was in, or into an open seat of one
  // 'playing'
  // 'gone'       playing, but somebody left: `here` says who. The match goes on, and
  //              somebody new can come in
  // 'paused'     too few are left. `secondsLeft` until it ends without a result
  // 'over'       the match is over. `signed` says who has signed the same result
  stage: 'offline',

  // While 'waiting': how many are here, you included. 0 until the lobby has answered.
  waiting: 0,

  friends: false, // a match by invite link
  invite: null, // the link to send them

  secondsLeft: null, // while 'paused'

  // From 'meeting' on, the four players; before that an empty list. While 'meeting' in the
  // lobby's order, then by car: seats[i] drives car i.
  //   name        what they call themselves. Plain text only
  //   me          that's you
  //   ready       connected; while 'meeting', also done with the checks
  //   here        takes part in the match
  //   delay       one way, in ms; null if unknown
  //   connection  'good', 'fair', 'poor' or 'none'
  //   cheated     was caught, and thrown out
  //   signed      has signed the same result as you
  seats: Object.freeze([]),

  // What went wrong, in words for the player, or null. It stays until the next thing you do.
  error: null,
});

const NO_INVITE = 'That invite link is not complete. Ask for it again.';

const CODE = /(?:^|#join-)([0-9a-f]{32})$/;

// The code in an invite link, or null.
export function codeOf(link) {
  return CODE.exec(String(link).trim())?.[1] ?? null;
}

// At most NAME_BYTES of UTF-8, without cutting a character in half.
export function shortName(text) {
  let name = '';
  let left = NAME_BYTES;
  for (const character of String(text).replace(/\s+/g, ' ').trim()) {
    left -= new TextEncoder().encode(character).length;
    if (left < 0) break;
    name += character;
  }
  return name.trim();
}

export class Online {
  #storage;
  #href;
  #listeners = new Set();
  #room = null; // the code of the invite link, among friends
  state = STATE;
  network = null; // net.js: go(room) and leave()

  // `storage`: main.js, page.storage. `href`: this page's address.
  constructor(storage, href = location.href) {
    this.#storage = storage;
    this.#href = href;
    this.opened(href);
  }

  // A link that was cut short on its way must not look as if it had worked.
  opened(href) {
    this.invited = codeOf(href) ? href : null;
    if (!this.invited && /#join/.test(href) && this.state.stage === 'offline') this.show({ error: NO_INVITE });
    return this.invited !== null;
  }

  get name() {
    return shortName(this.#storage.get('online_name') ?? '');
  }

  set name(text) {
    this.#storage.set('online_name', shortName(text));
  }

  get car() {
    return Number(this.#storage.get('online_car')) || 0;
  }

  set car(kind) {
    this.#storage.set('online_car', String(kind));
  }

  onChange(listener) {
    this.#listeners.add(listener);
    listener(this.state);
    return () => this.#listeners.delete(listener);
  }

  find() {
    this.#look(null);
  }

  invite() {
    const code = crypto.getRandomValues(new Uint8Array(16));
    this.#look(Array.from(code, (byte) => byte.toString(16).padStart(2, '0')).join(''));
  }

  join(link) {
    const code = codeOf(link);
    if (code) this.#look(code);
    else this.show({ ...STATE, error: NO_INVITE });
  }

  leave() {
    this.#room = null;
    this.show(STATE);
    this.network?.leave();
  }

  again() {
    this.#look(this.#room);
  }

  linkTo(room) {
    return new URL(`#join-${room}`, this.#href.replace(/[?#].*$/s, '')).href;
  }

  // Says how it stands: whatever is left out stays as it is.
  show(change) {
    if ('invite' in change) this.#room = change.invite && codeOf(change.invite);
    this.state = Object.freeze({ ...this.state, ...change });
    for (const listener of this.#listeners) listener(this.state);
  }

  #look(room) {
    this.#room = room;
    this.show({ ...STATE, stage: 'waiting', friends: room !== null, invite: room && this.linkTo(room) });
    this.network?.go(room);
  }
}
