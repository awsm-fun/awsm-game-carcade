// The wires between the game and the world (dom/net.js), with a pretended app: what it is
// told when the player wants something, and what the screens see of its answers.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { NET, NET_ERROR, NET_GO, NET_QUALITY, NET_SEAT, NET_STAGE, NET_VIEW, NET_VIEW_SEAT } from '../layout.js';
import { Net, readView, writeGo } from '../net.js';
import { Online } from '../online.js';

const ROOM = '0123456789abcdef0123456789abcdef';
const BUILD = new Uint8Array(16).fill(4);

function newPage() {
  const kept = new Map();
  const page = {
    sent: [],
    sendMessage(type, a, b, bytes) {
      page.sent.push({ type, a, b, bytes });
      return true;
    },
    online: new Online({ get: (key) => kept.get(key) ?? null, set: (key, text) => kept.set(key, text) }, 'https://example.com/'),
    // The newest net_go, once it is there.
    async go(count = 1) {
      for (let i = 0; i < 3000 && page.sent.filter(({ type }) => type === NET.GO).length < count; i++) await sleep(5);
      const go = page.sent.filter(({ type }) => type === NET.GO);
      assert.equal(go.length, count);
      return new DataView(go.at(-1).bytes.buffer);
    },
  };
  page.net = new Net(page);
  return page;
}
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

function view({ stage = NET_STAGE.WAITING, turn = 0, error = NET_ERROR.FINE, waiting = 0, seconds = 0, room = null, me = 0, seats = [] }) {
  const bytes = new Uint8Array(NET_VIEW.SIZE);
  const words = new DataView(bytes.buffer);
  const put = (at, value) => words.setUint32(at, value, true);
  put(NET_VIEW.STAGE, stage);
  put(NET_VIEW.TURN, turn);
  put(NET_VIEW.ERROR, error);
  put(NET_VIEW.WAITING, waiting);
  put(NET_VIEW.SECONDS, seconds);
  put(NET_VIEW.ME, me);
  put(NET_VIEW.COUNT, seats.length);
  if (room) bytes.set(Uint8Array.from(room.match(/../g), (byte) => parseInt(byte, 16)), NET_VIEW.ROOM);
  seats.forEach(({ name, flags = 0, delay = 0, quality = NET_QUALITY.GOOD }, i) => {
    const at = NET_VIEW.SEATS + i * NET_VIEW_SEAT.SIZE;
    const text = new TextEncoder().encode(name);
    put(at + NET_VIEW_SEAT.FLAGS, flags);
    put(at + NET_VIEW_SEAT.DELAY, delay);
    put(at + NET_VIEW_SEAT.QUALITY, quality);
    put(at + NET_VIEW_SEAT.NAME_LENGTH, text.length);
    bytes.set(text, at + NET_VIEW_SEAT.NAME);
  });
  return bytes;
}

test('the screens see who is there, by car', () => {
  const { change, room, turn } = readView(
    view({
      stage: NET_STAGE.PAUSED,
      turn: 7,
      seconds: 12,
      room: ROOM,
      me: 1,
      seats: [
        { name: 'Zoë <b>', flags: NET_SEAT.READY | NET_SEAT.HERE, delay: 34, quality: NET_QUALITY.FAIR },
        { name: 'Me', flags: NET_SEAT.HERE | NET_SEAT.SIGNED },
        { name: '', flags: NET_SEAT.CHEATED, delay: NET.NO_DELAY, quality: NET_QUALITY.NO_LINK },
      ],
    }),
  );
  assert.deepEqual([turn, room, change.stage, change.secondsLeft, change.error], [7, ROOM, 'paused', 12, null]);
  const no = { me: false, ready: false, here: false, cheated: false, signed: false };
  assert.deepEqual(change.seats, [
    { ...no, name: 'Zoë <b>', ready: true, here: true, delay: 34, connection: 'fair' },
    { ...no, name: 'Me', me: true, here: true, signed: true, delay: 0, connection: 'good' },
    { ...no, name: '', cheated: true, delay: null, connection: 'none' },
  ]);
});

test('every stage and every error has its words', () => {
  const stages = Object.values(NET_STAGE).map((stage) => readView(view({ stage })).change.stage);
  assert.equal(new Set(stages).size, stages.length);
  assert.equal(readView(view({ stage: NET_STAGE.PLAYING })).change.secondsLeft, null);
  for (const [name, error] of Object.entries(NET_ERROR)) {
    const words = readView(view({ error })).change.error;
    if (error === NET_ERROR.FINE) assert.equal(words, null);
    else assert.match(words, /\.$/, name);
    assert.notEqual(words, 'Something went wrong.', name);
  }
});

test('the app is told who wants to play, and with what', () => {
  const bytes = writeGo({
    key: new Uint8Array(32).fill(1),
    room: ROOM,
    build: BUILD,
    boot: 0xfffffffe,
    strict: true,
    car: 3,
    signedBefore: 70,
    name: 'Zoë',
    turn: 9,
    record: new Uint8Array([5, 6]),
  });
  const words = new DataView(bytes.buffer);
  const number = (at) => words.getUint32(at, true);
  assert.equal(bytes.length, NET_GO.SIZE + 2);
  assert.deepEqual([...bytes.slice(NET_GO.KEY, NET_GO.KEY + 32)], Array(32).fill(1));
  assert.deepEqual([...bytes.slice(NET_GO.ROOM, NET_GO.ROOM + 3)], [0x01, 0x23, 0x45]);
  assert.deepEqual([...bytes.slice(NET_GO.BUILD, NET_GO.BUILD + 16)], [...BUILD]);
  assert.deepEqual([number(NET_GO.BOOT), number(NET_GO.STRICT), number(NET_GO.CHOICE)], [0xfffffffe, 1, 3]);
  assert.deepEqual([number(NET_GO.SIGNED_BEFORE), number(NET_GO.TURN), number(NET_GO.NAME_LENGTH)], [70, 9, 4]);
  assert.deepEqual([...bytes.slice(-2)], [5, 6]);
});

test('it waits for the app, and news about an older wish is ignored', async () => {
  const page = newPage();
  page.online.join(ROOM);
  await sleep(50);
  assert.equal(page.sent.length, 0);
  page.onApp(BUILD);
  const first = (await page.go()).getUint32(NET_GO.TURN, true);
  page.onMessage(NET.VIEW, 0, 0, view({ turn: first, waiting: 3, room: ROOM }));
  assert.deepEqual([page.online.state.waiting, page.online.state.friends], [3, true]);
  assert.equal(page.online.state.invite, `https://example.com/#join-${ROOM}`);

  page.online.leave();
  assert.equal(page.sent.at(-1).type, NET.LEAVE);
  page.onMessage(NET.VIEW, 0, 0, view({ turn: first, waiting: 4 }));
  assert.equal(page.online.state.stage, 'offline');

  page.online.find();
  const second = await page.go(2);
  assert.notEqual(second.getUint32(NET_GO.TURN, true), first);
  assert.equal(second.getUint32(NET_GO.ROOM, true), 0);
  page.online.leave();
});

test('a wish is not lost when the app gets ready at the same time', async () => {
  const page = newPage();
  page.online.join(ROOM);
  page.onApp(BUILD); // the key isn't even open yet
  const go = new Uint8Array((await page.go()).buffer);
  assert.equal(Buffer.from(go.slice(NET_GO.ROOM, NET_GO.ROOM + 16)).toString('hex'), ROOM);
  page.online.leave();
});

test('another app in place of a broken one finds its match again', async () => {
  const page = newPage();
  page.onApp(BUILD);
  await sleep(50);
  assert.equal(page.sent.length, 0); // there is nothing to go back to
  page.online.find();
  const turn = (await page.go()).getUint32(NET_GO.TURN, true);
  page.onMessage(NET.VIEW, 0, 0, view({ turn, stage: NET_STAGE.PLAYING }));
  page.onMessage(NET.KEEP, 1, 0, new Uint8Array([1, 2, 3]));
  page.onMessage(NET.SIGN, 5, 20, new Uint8Array([9]));
  for (let i = 0; i < 3000 && page.sent.at(-1).type !== NET.SIGNED; i++) await sleep(5);
  assert.deepEqual([page.sent.at(-1).a, page.sent.at(-1).bytes.length], [5, 64]);
  page.onApp(BUILD);
  const back = await page.go(2);
  assert.equal(back.byteLength, NET_GO.SIZE + 3);
  assert.ok(back.getUint32(NET_GO.SIGNED_BEFORE, true) > 20);
  page.online.leave();
});
