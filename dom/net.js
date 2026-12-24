// net.js — the wires between the game and the world: the WebSocket to the lobby, the
// links to the other three, the key and what is stored. All decisions are made in
// app/src/net/ (net.h says what each message means); this does what it is told, and shows
// how it stands in page.online.

import { LOBBY, STUN } from './address.js';
import { Keyring, takeTurn } from './keyring.js';
import { NET, NET_ERROR, NET_GO, NET_HEALTH, NET_QUALITY, NET_SEAT, NET_STAGE, NET_VIEW, NET_VIEW_SEAT } from './layout.js';
import { isStrictRouter, Links } from './links.js';

const STAGES = {
  [NET_STAGE.OFFLINE]: 'offline',
  [NET_STAGE.WAITING]: 'waiting',
  [NET_STAGE.MEETING]: 'meeting',
  [NET_STAGE.RETURNING]: 'returning',
  [NET_STAGE.PLAYING]: 'playing',
  [NET_STAGE.SHORT]: 'gone',
  [NET_STAGE.PAUSED]: 'paused',
  [NET_STAGE.OVER]: 'over',
};

const ERRORS = {
  [NET_ERROR.OLD]: 'There is a newer version of the game. Reload the page.',
  [NET_ERROR.FULL]: 'Too many people are playing right now. Try again in a while.',
  [NET_ERROR.REFUSED]: 'That did not work. Reload the page and try again.',
  [NET_ERROR.LOST]: 'No connection to the lobby. Still trying.',
  [NET_ERROR.SLOW]: 'Your browser was too slow to answer. Try again.',
  [NET_ERROR.REPLACED]: 'You are playing in another window now.',
  [NET_ERROR.GONE]: 'That match is over, or somebody else has your seat.',
  [NET_ERROR.LINEUP]: 'Something was wrong with that match, so it was not started.',
  [NET_ERROR.FEW]: 'Too few players were left. The match ended without a result.',
  [NET_ERROR.OUT]: 'The others threw you out of the match.',
  [NET_ERROR.BROKEN]: 'This browser works out the match differently from the others, so it had to stop.',
  [NET_ERROR.SIGN]: 'Your browser could not sign.',
};
const ANOTHER_TAB = 'You are already playing with others in another tab.';
const TOO_OLD = 'This browser is too old for playing with others.';

const QUALITIES = {
  [NET_QUALITY.NO_LINK]: 'none',
  [NET_QUALITY.POOR]: 'poor',
  [NET_QUALITY.FAIR]: 'fair',
  [NET_QUALITY.GOOD]: 'good',
};

const NOTHING = new Uint8Array(0);
const ROOM_BYTES = NET_GO.BUILD - NET_GO.ROOM;
const decoder = new TextDecoder();

const hex = (bytes) => Array.from(bytes, (byte) => byte.toString(16).padStart(2, '0')).join('');

// A net_view, as page.online.show() takes it.
export function readView(bytes) {
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const number = (at) => view.getUint32(at, true);
  const stage = STAGES[number(NET_VIEW.STAGE)] ?? 'offline';
  const seats = [];
  for (let i = 0; i < number(NET_VIEW.COUNT); i++) {
    const at = NET_VIEW.SEATS + i * NET_VIEW_SEAT.SIZE;
    const flags = number(at + NET_VIEW_SEAT.FLAGS);
    const delay = number(at + NET_VIEW_SEAT.DELAY);
    const name = at + NET_VIEW_SEAT.NAME;
    seats.push(
      Object.freeze({
        name: decoder.decode(bytes.slice(name, name + number(at + NET_VIEW_SEAT.NAME_LENGTH))),
        me: i === number(NET_VIEW.ME),
        ready: (flags & NET_SEAT.READY) !== 0,
        here: (flags & NET_SEAT.HERE) !== 0,
        delay: delay === NET.NO_DELAY ? null : delay,
        connection: QUALITIES[number(at + NET_VIEW_SEAT.QUALITY)] ?? 'none',
        cheated: (flags & NET_SEAT.CHEATED) !== 0,
        signed: (flags & NET_SEAT.SIGNED) !== 0,
      }),
    );
  }
  const error = number(NET_VIEW.ERROR);
  const change = {
    stage,
    waiting: number(NET_VIEW.WAITING),
    secondsLeft: stage === 'paused' ? number(NET_VIEW.SECONDS) : null,
    seats: Object.freeze(seats),
    error: error === NET_ERROR.FINE ? null : (ERRORS[error] ?? 'Something went wrong.'),
  };
  const room = bytes.slice(NET_VIEW.ROOM, NET_VIEW.ROOM + ROOM_BYTES);
  return { turn: number(NET_VIEW.TURN), change, room: room.some((byte) => byte !== 0) ? hex(room) : null };
}

// The net_go for a player who wants to play.
export function writeGo({ key, room, build, boot, strict, car, signedBefore, name, turn, record }) {
  const bytes = new Uint8Array(NET_GO.SIZE + (record?.length ?? 0));
  const view = new DataView(bytes.buffer);
  bytes.set(key, NET_GO.KEY);
  if (room) for (let i = 0; i < ROOM_BYTES; i++) bytes[NET_GO.ROOM + i] = parseInt(room.slice(2 * i, 2 * i + 2), 16);
  bytes.set(build, NET_GO.BUILD);
  view.setUint32(NET_GO.BOOT, boot, true);
  view.setUint32(NET_GO.STRICT, strict ? 1 : 0, true);
  view.setUint32(NET_GO.CHOICE, car & 255, true);
  view.setUint32(NET_GO.SIGNED_BEFORE, signedBefore, true);
  const text = new TextEncoder().encode(name);
  view.setUint32(NET_GO.NAME_LENGTH, text.length, true);
  bytes.set(text, NET_GO.NAME);
  view.setUint32(NET_GO.TURN, turn, true);
  if (record) bytes.set(record, NET_GO.SIZE);
  return bytes;
}

export class Net {
  #page;
  #online;
  #keyring = new Keyring();
  #boot = crypto.getRandomValues(new Uint32Array(1))[0] || 1;
  #build = null; // of the app that is running; null: there is none yet
  #socket = null;
  #links;
  #strict = null;
  #turn = 0; // counts what the player asked for: news about anything older is ignored
  #starting = null; // the #turn of a wish that isn't with the app yet, nor in #waiting
  #letGo = null; // while this tab is the one that plays
  #waiting = null; // for the app: what to do once it is there

  health = null; // the newest net_health, for the stats panel

  constructor(page) {
    this.#page = page;
    this.#online = page.online;
    this.#links = new Links(
      {
        opened: (seat, attempt) => this.#say(NET.LINK_OPENED, seat, attempt),
        closed: (seat, attempt) => this.#say(NET.LINK_CLOSED, seat, attempt),
        signal: (seat, attempt, bytes) => this.#say(NET.LINK_SIGNAL, seat, attempt, bytes),
        heard: (seat, attempt, bytes) => this.#say(NET.LINK_HEARD, seat, attempt, bytes, true),
      },
      STUN,
    );
    page.onMessage = (type, a, b, bytes) => this.#hear(type, a, b, bytes);
    page.onApp = (build) => this.#appIsThere(build);
    this.#online.network = this;
  }

  // ── What the player wants ──

  // `room`: the code of an invite link, or null for strangers.
  async go(room) {
    const turn = ++this.#turn;
    this.#strict ??= isStrictRouter(STUN);
    this.#starting = turn;
    await this.#start(turn, room, 3000, false);
    if (this.#starting === turn) this.#starting = null;
  }

  leave() {
    this.#turn++;
    this.#waiting = null;
    this.#say(NET.LEAVE);
    this.#rest();
  }

  // Into the match this page was in before it was loaded again, if there was one.
  async #goBack() {
    const turn = ++this.#turn;
    try {
      await this.#keyring.open();
    } catch {
      return; // the player will hear of it when they want to play
    }
    if (turn !== this.#turn || !this.#keyring.record) return;
    this.#strict = Promise.resolve(false); // the lobby doesn't choose anyone now
    await this.#start(turn, null, 1000, true);
  }

  async #start(turn, room, patience, back) {
    const fail = (error) => turn === this.#turn && !back && this.#online.show({ stage: 'offline', error });
    try {
      await this.#keyring.open();
    } catch {
      fail(TOO_OLD);
      return;
    }
    if (!this.#letGo) {
      const letGo = await takeTurn(patience);
      if (letGo && this.#letGo) letGo();
      else this.#letGo = letGo ?? this.#letGo;
      if (!this.#letGo) {
        fail(ANOTHER_TAB);
        return;
      }
      await this.#keyring.reread();
    }
    const strict = await this.#strict;
    if (turn !== this.#turn) {
      if (this.#online.state.stage === 'offline') this.#rest();
      return;
    }
    const keyring = this.#keyring;
    if (back && !keyring.record) {
      this.#rest(); // it was over in another tab
      return;
    }
    const send = () => {
      if (keyring.cheats.length > 0) this.#say(NET.CHEATER, 0, 0, joined(keyring.cheats));
      const go = {
        key: keyring.key,
        room,
        build: this.#build,
        boot: this.#boot,
        strict,
        car: this.#online.car,
        signedBefore: back ? keyring.signedBefore : 0,
        name: this.#online.name,
        turn,
        record: back ? keyring.record : null,
      };
      this.#say(NET.GO, 0, 0, writeGo(go));
    };
    if (this.#build) send();
    else this.#waiting = send;
  }

  // Nothing is going on: another tab may play.
  #rest() {
    this.#letGo?.();
    this.#letGo = null;
  }

  // ── The app ──

  // It has just started: at first, or in place of another one, which knew nothing of it.
  #appIsThere(build) {
    const first = this.#build === null;
    this.#build = build;
    this.#socket?.close();
    this.#socket = null;
    this.#links.shutAll();
    if (this.#waiting) {
      this.#waiting();
      this.#waiting = null;
    } else if (this.#starting !== this.#turn && (first || this.#letGo)) {
      this.#goBack(); // not if the player wants something else already
    }
  }

  #say(type, a = 0, b = 0, bytes = NOTHING, mayBeLost = false) {
    return this.#page.sendMessage(type, a, b, bytes, mayBeLost);
  }

  #hear(type, a, b, bytes) {
    switch (type) {
      case NET.LINK_SEND:
        this.#links.send(a, b, bytes);
        break;
      case NET.SIGN:
        this.#sign(a, b === NET.NO_BLOCK ? null : b, bytes.slice());
        break;
      case NET.LOBBY_OPEN:
        this.#call();
        break;
      case NET.LOBBY_SHUT:
        this.#socket?.close();
        this.#socket = null;
        break;
      case NET.LOBBY_SAY:
        if (this.#socket?.readyState === WebSocket.OPEN) this.#socket.send(bytes);
        break;
      case NET.LINK_DIAL:
        this.#links.dial(a, b & 0x7fffffff, b >>> 31 !== 0);
        break;
      case NET.LINK_SHUT:
        this.#links.shut(a);
        break;
      case NET.LINK_TOLD:
        this.#links.told(a, b, bytes);
        break;
      case NET.KEEP:
        this.#keyring.keep(bytes.length > 0 ? bytes.slice() : null, a === 1).catch(cannotStore);
        break;
      case NET.CAUGHT:
        this.#keyring.caught(bytes.slice()).catch(cannotStore);
        break;
      case NET.VIEW:
        this.#show(readView(bytes));
        break;
      case NET.HEALTH: {
        const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
        this.health = Object.fromEntries(
          ['tick', 'settled', 'rewound', 'waited', 'repairs', 'usual', 'jump'].map((name) => [name, view.getUint32(NET_HEALTH[name.toUpperCase()], true)]),
        );
        break;
      }
    }
  }

  #show({ turn, change, room }) {
    if (turn !== this.#turn) return;
    if (change.stage === 'offline') {
      this.#rest();
      this.health = null;
    } else {
      change.invite = room && this.#online.linkTo(room);
      change.friends = room !== null;
    }
    this.#online.show(change);
  }

  async #sign(ticket, block, bytes) {
    let signature = NOTHING;
    try {
      signature = await this.#keyring.sign(block, bytes);
    } catch (error) {
      console.warn('[net] not signed:', String(error));
    }
    this.#say(NET.SIGNED, ticket, 0, signature);
  }

  #call() {
    this.#socket?.close();
    let socket;
    const mine = () => this.#socket === socket;
    try {
      socket = new WebSocket(LOBBY);
    } catch {
      this.#say(NET.LOBBY_CLOSED);
      return;
    }
    this.#socket = socket;
    socket.binaryType = 'arraybuffer';
    socket.onopen = () => mine() && this.#say(NET.LOBBY_OPENED);
    socket.onmessage = ({ data }) => mine() && data instanceof ArrayBuffer && this.#say(NET.LOBBY_HEARD, 0, 0, new Uint8Array(data));
    socket.onclose = () => {
      if (!mine()) return;
      this.#socket = null;
      this.#say(NET.LOBBY_CLOSED);
    };
  }
}

function cannotStore(error) {
  console.warn('[net] could not be stored:', String(error));
}

function joined(keys) {
  const all = new Uint8Array(keys.length * 32);
  keys.forEach((key, i) => all.set(key, 32 * i));
  return all;
}
