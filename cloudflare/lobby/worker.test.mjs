// The Worker as Cloudflare would run it (wrangler's local runtime; no account,
// nothing deployed): real sockets, signatures and storage around the C rules,
// which have tests of their own in app/tests/lobby/.
// `task lobby:check` builds lobby.wasm first.
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { createHash, generateKeyPairSync, randomBytes, sign } from 'node:crypto';
import { once } from 'node:events';
import { mkdtemp, rm } from 'node:fs/promises';
import { createServer } from 'node:net';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { after, before, test } from 'node:test';
import { fileURLToPath } from 'node:url';

const config = fileURLToPath(new URL('wrangler.jsonc', import.meta.url));
const wrangler = fileURLToPath(new URL('../../node_modules/wrangler/bin/wrangler.js', import.meta.url));
const PAGE = 'http://127.0.0.1:8000';

// ── The Worker ─────────────────────────────────────────────────────────────

let worker;
let port;
let storage;
let output = '';

async function freePort() {
  const server = createServer().listen(0, '127.0.0.1');
  await once(server, 'listening');
  const free = server.address().port;
  server.close();
  return free;
}

async function start({ local = true } = {}) {
  const args = ['dev', '-c', config, '--local', '--ip', '127.0.0.1', '--port', `${port}`, '--inspector-port', '0'];
  args.push('--persist-to', storage, ...(local ? ['--var', 'LOCAL:1'] : []));
  worker = spawn(process.execPath, [wrangler, ...args], { env: { ...process.env, CI: '1' } });
  worker.stdout.on('data', (chunk) => (output += chunk));
  worker.stderr.on('data', (chunk) => (output += chunk));
  for (let i = 0; i < 120; i++) {
    const up = await fetch(`http://127.0.0.1:${port}/health`).then((r) => r.ok, () => false);
    if (up) return;
    await new Promise((resolve) => setTimeout(resolve, 250));
  }
  throw new Error(`the Worker did not start:\n${output}`);
}

async function stop() {
  if (worker.exitCode !== null) return;
  worker.kill('SIGTERM');
  await once(worker, 'exit');
}

before(async () => {
  port = await freePort();
  storage = await mkdtemp(join(tmpdir(), 'lobby-test-'));
  await start();
});

after(async () => {
  await stop();
  await rm(storage, { recursive: true, force: true });
});

// ── A browser ──────────────────────────────────────────────────────────────
// Written from app/src/lobby/lobby_wire.h, not with its code: a second opinion.

const PING = 1, PONG = 2, SIGNAL = 3;
const HELLO = 16, LINK = 17, SHOW = 18;
const HI = 32, REFUSED = 33, WAIT = 34, MEET = 35, DRAW = 36, GO = 37, OUT = 39, JOIN = 40, CAME = 41, GONE = 42;
const REFUSED_PROTOCOL = 1, REFUSED_PROOF = 3, REFUSED_NONSENSE = 4;
const OUT_NO_MATCH = 4;
const PROTOCOL = 2;

const u32 = (n) => Buffer.from(Uint32Array.of(n).buffer);
const words = (purpose, ...parts) => Buffer.concat([Buffer.from(`${purpose}\0`), ...parts]);

class Player {
  constructor(room) {
    const { publicKey, privateKey } = generateKeyPairSync('ed25519');
    this.privateKey = privateKey;
    this.key = publicKey.export({ format: 'der', type: 'spki' }).subarray(-32);
    this.room = room;
    this.number = randomBytes(16);
  }

  async connect(origin = PAGE) {
    this.heard = [];
    this.wanted = null;
    this.socket = new WebSocket(`ws://127.0.0.1:${port}/lobby`, { headers: { Origin: origin } });
    this.socket.binaryType = 'arraybuffer';
    this.closed = new Promise((resolve) => this.socket.addEventListener('close', (event) => resolve(event.code)));
    this.socket.addEventListener('message', ({ data }) => {
      this.heard.push(Buffer.from(data));
      this.wanted?.();
    });
    const opened = new Promise((resolve) => this.socket.addEventListener('open', () => resolve(true)));
    this.socket.addEventListener('error', () => {});
    return Promise.race([opened, this.closed.then(() => false)]);
  }

  // The next message of this kind, without its first byte. Others before it are skipped.
  async hears(kind) {
    const late = AbortSignal.timeout(15000);
    for (;;) {
      const at = this.heard.findIndex((m) => m[0] === kind);
      if (at >= 0) return this.heard.splice(0, at + 1)[at].subarray(1);
      await new Promise((resolve, reject) => {
        this.wanted = resolve;
        late.onabort = () => reject(new Error(`never heard ${kind}\n${output}`));
      });
    }
  }

  send(kind, ...parts) {
    this.socket.send(Buffer.concat([Buffer.from([kind]), ...parts]));
  }

  sign(data) {
    return sign(null, data, this.privateKey);
  }

  async hello({ lineup, signature } = {}) {
    const hi = await this.hears(HI);
    assert.equal(hi[0], PROTOCOL);
    this.send(
      HELLO,
      Buffer.from([PROTOCOL]),
      this.key,
      signature ?? this.sign(words('carcade lobby 1', hi.subarray(1))),
      Buffer.alloc(16, 'build'),
      this.room,
      u32(7),
      Buffer.from([0, 4]),
      Buffer.from('Dust'),
      lineup ? Buffer.concat([Buffer.from([1]), lineup, Buffer.from([0])]) : Buffer.from([0]),
    );
  }

  async meets() {
    const m = await this.hears(MEET);
    this.match = m.subarray(0, 16);
    this.seat = m[16];
    this.peers = [0, 1, 2, 3].map((i) => m.readUInt32LE(18 + 4 * i));
    this.keys = m.subarray(34, 34 + 128);
  }

  links() {
    const seal = createHash('sha512').update(words('carcade corner 1', this.number)).digest().subarray(0, 32);
    const ms = Buffer.from(Uint16Array.of(20, 20, 20, 20).buffer);
    this.send(LINK, this.match, ms, seal, this.sign(words('carcade line-up 1', this.match, this.keys, seal)));
  }
}

async function everyone(players, work) {
  return Promise.all(players.map(work));
}

// ── The tests ──────────────────────────────────────────────────────────────

test('only a player with the key gets in', async () => {
  const [honest, liar] = [new Player(randomBytes(16)), new Player(randomBytes(16))];
  await everyone([honest, liar], (p) => p.connect());
  await honest.hello();
  assert.equal((await honest.hears(WAIT)).readUInt16LE(0), 1);
  honest.send(PING);
  await honest.hears(PONG);
  honest.socket.close();

  await liar.hello({ signature: randomBytes(64) });
  assert.equal((await liar.hears(REFUSED))[0], REFUSED_PROOF);
  assert.equal(await liar.closed, 1008);
});

test('nonsense closes that socket, and nothing else', async () => {
  const bystander = new Player(randomBytes(16));
  await bystander.connect();
  await bystander.hello();
  for (const nonsense of [new Uint8Array([255]), new Uint8Array(0), 'text', new Uint8Array(100000).fill(PING)]) {
    const player = new Player(randomBytes(16));
    await player.connect();
    player.socket.send(nonsense);
    assert.equal((await player.hears(REFUSED))[0], REFUSED_NONSENSE);
    assert.equal(await player.closed, 1008);
  }
  const old = new Player(randomBytes(16));
  await old.connect();
  old.send(HELLO, Buffer.from([PROTOCOL + 1, 1, 2, 3]));
  assert.equal((await old.hears(REFUSED))[0], REFUSED_PROTOCOL);

  bystander.send(PING);
  await bystander.hears(PONG);
  bystander.socket.close();
  assert.equal((await fetch(`http://127.0.0.1:${port}/health`)).status, 200);
  assert.equal((await fetch(`http://127.0.0.1:${port}/lobby`)).status, 426);
});

test('only pages of the game may connect', async () => {
  const player = new Player(randomBytes(16));
  for (const origin of ['https://cdn.awsm.fun', 'http://localhost:8000', 'http://127.0.0.1:41234']) {
    assert.equal(await player.connect(origin), true, origin);
    player.socket.close();
  }
  const others = ['https://example.com', 'https://cdn.awsm.fun.example.com', 'http://127.0.0.1.example.com', 'null'];
  for (const origin of others) assert.equal(await player.connect(origin), false, origin);
});

test('four meet, and find their match again after the lobby restarts', async () => {
  // A public match, so that it is stored when they first played. All four are new,
  // which takes the lobby 10 seconds to accept.
  const room = Buffer.alloc(16);
  const four = Array.from({ length: 4 }, () => new Player(room));
  await everyone(four, async (p) => {
    await p.connect();
    await p.hello();
    await p.meets();
  });
  for (const p of four) assert.deepEqual(p.keys.subarray(p.seat * 32, p.seat * 32 + 32), p.key);

  // Connection details reach the one they are for, unchanged.
  const [one, two, three] = four;
  const details = randomBytes(3000);
  one.send(SIGNAL, one.match, u32(one.peers[two.seat]), details);
  const signal = await two.hears(SIGNAL);
  assert.equal(signal.readUInt32LE(16), two.peers[one.seat]);
  assert.deepEqual(signal.subarray(20), details);
  assert.ok(!three.heard.some((m) => m[0] === SIGNAL));

  for (const p of four) p.links();
  await everyone(four, (p) => p.hears(DRAW));
  for (const p of four) p.send(SHOW, p.match, p.number);
  const lineups = await everyone(four, (p) => p.hears(GO));
  for (const lineup of lineups) assert.deepEqual(lineup, lineups[0]);
  assert.doesNotMatch(output, /could not|Uncaught/);
  assert.deepEqual(lineups[0].subarray(0, 16), one.match);
  assert.deepEqual(lineups[0].subarray(lineups[0].length - 64 + 16 * one.seat).subarray(0, 16), one.number);

  // The lobby dies and comes back with nothing but its storage.
  await stop();
  await everyone(four, (p) => p.closed);
  await start();
  for (const p of four) {
    await p.connect();
    await p.hello({ lineup: lineups[0] });
    const join = await p.hears(JOIN);
    assert.deepEqual([join[0], join[1]], [p.seat, 1]);
  }
  await one.hears(CAME);

  const stranger = new Player(room);
  await stranger.connect();
  await stranger.hello({ lineup: lineups[0] });
  assert.equal((await stranger.hears(OUT))[0], OUT_NO_MATCH);
  stranger.socket.close();

  two.socket.close();
  const gone = await one.hears(GONE);
  assert.deepEqual([gone.subarray(0, 16), gone[16]], [one.match, two.seat]);
  for (const p of four) p.socket.close();
});

test('deployed, pages on somebody’s own computer are refused too', async () => {
  await stop();
  await start({ local: false });
  const player = new Player(randomBytes(16));
  assert.equal(await player.connect('http://127.0.0.1:8000'), false);
  assert.equal(await player.connect('https://cdn.awsm.fun'), true);
  player.socket.close();
});
