// Serves the built game (dist/) to the players of a match, with in-page/player.html
// beside it. Each kind of player has a folder of its own, so that a cheat gets another
// app than the rest. For real, not by catching requests: Safari's engine only gives
// shared memory to pages that came over the network with the right headers.
import { createHash } from 'node:crypto';
import { once } from 'node:events';
import { readFile } from 'node:fs/promises';
import { createServer } from 'node:http';
import { extname, join, normalize } from 'node:path';

const DIST = join(__dirname, '../dist');
const TYPES: Record<string, string> = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm' };

export type Kind =
  | 'fair'
  | 'fast' // the app's clock runs FASTER times as fast
  | 'hacks'; // plays by other rules, and says it is the same game

const FASTER = { chromium: 4, firefox: 2.5, webkit: 2.5 };
export const faster = (browser: string) => FASTER[browser as keyof typeof FASTER];

async function file(kind: Kind, browser: string, path: string) {
  if (path === 'player.html') return readFile(join(__dirname, 'in-page/player.html'));
  const bytes = await readFile(join(DIST, path));
  if (kind === 'fast' && path === 'app/worker.js') {
    // Its clock is performance.timeOrigin + performance.now().
    const clock = `{ const real = performance.now.bind(performance); performance.now = () => real() * ${faster(browser)}; }`;
    return replaced(bytes, 'import createApp', `${clock}\nimport createApp`);
  }
  if (kind === 'hacks' && path === 'app/app.wasm') return otherRules(bytes);
  if (kind === 'hacks' && path === 'app/worker.js') {
    const real = createHash('sha256').update(await readFile(join(DIST, 'app/app.wasm'))).digest();
    return replaced(bytes, "await crypto.subtle.digest('SHA-256', wasmBinary)", JSON.stringify([...real]));
  }
  return bytes;
}

function replaced(bytes: Buffer, from: string, to: string) {
  const text = bytes.toString();
  if (!text.includes(from)) throw new Error(`there is no "${from}" in it any more`);
  return Buffer.from(text.replace(from, to));
}

const f32 = (value: number) => {
  const bytes = Buffer.alloc(5);
  bytes[0] = 0x43; // f32.const
  bytes.writeFloatLE(value, 1);
  return bytes;
};

// The same app with other numbers in it: it jumps higher, and its gun hurts more.
function otherRules(real: Buffer) {
  const hacked = Buffer.from(real);
  for (const [name, from, to] of [['HOP_SPEED', 6.8, 25], ['GUN_DAMAGE', 2.3, 60]] as const) {
    let at = hacked.indexOf(f32(from));
    if (at < 0) throw new Error(`${name} isn't ${from} any more (app/src/sim/tuning.h)`);
    for (; at >= 0; at = hacked.indexOf(f32(from), at)) f32(to).copy(hacked, at);
  }
  return hacked;
}

export class Pages {
  #server = createServer(async (request, response) => {
    const headers = {
      'Cross-Origin-Opener-Policy': 'same-origin',
      'Cross-Origin-Embedder-Policy': 'require-corp',
      'Cache-Control': 'no-store',
    };
    // /<browser>/<kind>/<path>
    const [, browser = '', kind = '', ...rest] = normalize(new URL(request.url!, 'http://x').pathname).split('/');
    const path = rest.join('/');
    try {
      const body = await file(kind as Kind, browser, path);
      response.writeHead(200, { ...headers, 'Content-Type': TYPES[extname(path)] ?? 'application/octet-stream' }).end(body);
    } catch (error) {
      if (!request.url!.endsWith('favicon.ico')) console.error(`  ${request.url}: ${error}`);
      response.writeHead(404, headers).end();
    }
  });

  async start() {
    await once(this.#server.listen(0, '127.0.0.1'), 'listening');
  }

  address(browser: string, kind: Kind) {
    return `http://127.0.0.1:${(this.#server.address() as { port: number }).port}/${browser}/${kind}/player.html`;
  }

  async close() {
    this.#server.closeAllConnections();
    this.#server.close();
  }
}
