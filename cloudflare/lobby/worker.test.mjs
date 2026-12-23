// The Worker as Cloudflare would run it (wrangler's local runtime; no account,
// nothing deployed): it starts, and a WebSocket reaches the C lobby.
// `task lobby:check` builds lobby.wasm first.
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { createServer } from 'node:net';
import { after, before, test } from 'node:test';
import { fileURLToPath } from 'node:url';

const PING = 1; // app/src/lobby/lobby.h
const PONG = 2;

const config = fileURLToPath(new URL('wrangler.jsonc', import.meta.url));
const wrangler = fileURLToPath(new URL('../../node_modules/wrangler/bin/wrangler.js', import.meta.url));

let worker;
let origin = '';
let output = '';

async function freePort() {
  const server = createServer().listen(0, '127.0.0.1');
  await once(server, 'listening');
  const { port } = server.address();
  server.close();
  return port;
}

async function connect() {
  const socket = new WebSocket(`ws://${origin}/lobby`);
  socket.binaryType = 'arraybuffer';
  await once(socket, 'open');
  return socket;
}

async function closeCode(socket) {
  const [event] = await once(socket, 'close');
  return event.code;
}

before(async () => {
  const port = await freePort();
  origin = `127.0.0.1:${port}`;
  worker = spawn(process.execPath, [wrangler, 'dev', '-c', config, '--local', '--ip', '127.0.0.1', '--port', `${port}`, '--inspector-port', '0'], {
    env: { ...process.env, CI: '1' },
  });
  worker.stdout.on('data', (chunk) => (output += chunk));
  worker.stderr.on('data', (chunk) => (output += chunk));
  for (let i = 0; i < 120; i++) {
    const up = await fetch(`http://${origin}/health`).then((r) => r.ok, () => false);
    if (up) return;
    await new Promise((resolve) => setTimeout(resolve, 250));
  }
  throw new Error(`the Worker did not start:\n${output}`);
});

after(async () => {
  if (worker.exitCode !== null) return;
  worker.kill('SIGTERM');
  await once(worker, 'exit');
});

test('a message reaches the lobby, and its answer comes back', async () => {
  const [one, two] = await Promise.all([connect(), connect()]);
  two.addEventListener('message', () => assert.fail('the other player heard it'));
  one.send(new Uint8Array([PING]));
  const [event] = await once(one, 'message');
  assert.deepEqual([...new Uint8Array(event.data)], [PONG]);
  one.close();
  two.close();
});

test('nonsense closes that socket, and nothing else', async () => {
  for (const nonsense of [new Uint8Array([255]), new Uint8Array(0), 'text', new Uint8Array(16385).fill(PING)]) {
    const socket = await connect();
    socket.send(nonsense);
    assert.equal(await closeCode(socket), 1008);
  }
  assert.equal((await fetch(`http://${origin}/health`)).status, 200);
  assert.equal((await fetch(`http://${origin}/lobby`)).status, 426);
});
