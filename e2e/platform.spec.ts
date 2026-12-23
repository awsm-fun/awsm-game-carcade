// What the match protocol asks of a browser, checked on its own before the
// game relies on it: a signing key that is kept but cannot be taken out, and
// direct links between four browsers. Same page headers as the game.
import { type Browser, type Page, chromium, expect, firefox, test, webkit } from '@playwright/test';
import { PLAIN } from './playwright.config.ts';

test('a private key is kept across a reload, and cannot be exported', async ({ page, browserName }) => {
  await page.goto(PLAIN);
  expect(await page.evaluate(() => crossOriginIsolated)).toBe(true);
  const store = (mode: 'write' | 'read') =>
    page.evaluate(async (mode) => {
      const db = await new Promise<IDBDatabase>((resolve, reject) => {
        const open = indexedDB.open('identity', 1);
        open.onupgradeneeded = () => open.result.createObjectStore('keys');
        open.onsuccess = () => resolve(open.result);
        open.onerror = () => reject(open.error);
      });
      const run = <T>(request: IDBRequest<T>) =>
        new Promise<T>((resolve, reject) => {
          request.onsuccess = () => resolve(request.result);
          request.onerror = () => reject(request.error);
        });
      if (mode === 'write') {
        const pair = (await crypto.subtle.generateKey('Ed25519', false, ['sign', 'verify'])) as CryptoKeyPair;
        await run(db.transaction('keys', 'readwrite').objectStore('keys').put(pair, 'me'));
        db.close();
        return null;
      }
      const pair: CryptoKeyPair = await run(db.transaction('keys').objectStore('keys').get('me'));
      const exported = await crypto.subtle.exportKey('pkcs8', pair.privateKey).then(() => true, () => false);
      const data = new Uint8Array(200);
      const signature = await crypto.subtle.sign('Ed25519', pair.privateKey, data);
      const good = await crypto.subtle.verify('Ed25519', pair.publicKey, signature, data);
      data[0] = 1;
      const tampered = await crypto.subtle.verify('Ed25519', pair.publicKey, signature, data);
      // One at a time: what a packet waits for, not the most a CPU can do.
      const time = async (n: number, work: () => Promise<unknown>) => {
        const start = performance.now();
        for (let i = 0; i < n; i++) await work();
        return (performance.now() - start) / n;
      };
      const signMs = await time(500, () => crypto.subtle.sign('Ed25519', pair.privateKey, data));
      const verifyMs = await time(500, () => crypto.subtle.verify('Ed25519', pair.publicKey, signature, data));
      return { exported, good, tampered, bytes: signature.byteLength, signMs, verifyMs };
    }, mode);
  await store('write');
  await page.reload();
  const result = await store('read');
  expect(result).toMatchObject({ exported: false, good: true, tampered: false, bytes: 64 });
  console.log(`  ${browserName}: sign ${result?.signMs.toFixed(3)} ms, verify ${result?.verifyMs.toFixed(3)} ms`);
});

// Four browsers, each its own process, all linked directly. The test passes
// the connection details on, as the lobby will.
async function mesh(browsers: Browser[]): Promise<number> {
  const pages: Page[] = await Promise.all(browsers.map((b) => b.newPage()));
  await Promise.all(pages.map((p) => p.goto(PLAIN)));
  await Promise.all(
    pages.map((p) =>
      p.evaluate(() => {
        const links: Record<number, { pc: RTCPeerConnection; channels: RTCDataChannel[]; got: number[] }> = {};
        const gathered = (pc: RTCPeerConnection) =>
          new Promise<string>((resolve) => {
            const done = () => pc.iceGatheringState === 'complete' && resolve(JSON.stringify(pc.localDescription));
            pc.addEventListener('icegatheringstatechange', done);
            done();
          });
        // One connection at a time. WebKit 27.2 loses the connection details of
        // all but the last when several start together: the others stay in
        // `gathering` for good (`?together` shows it).
        let turn: Promise<unknown> = Promise.resolve();
        const describe = (pc: RTCPeerConnection) => {
          const work = async () => {
            await pc.setLocalDescription();
            return gathered(pc);
          };
          if (location.search.includes('together')) return work();
          const mine = turn.then(work);
          turn = mine.catch(() => {});
          return mine;
        };
        const make = (to: number) => {
          const pc = new RTCPeerConnection();
          // Both ends open the same two channels: moves (may be lost or
          // overtake each other) and the few things that must arrive.
          const channels = [
            pc.createDataChannel('game', { negotiated: true, id: 0, ordered: false, maxRetransmits: 0 }),
            pc.createDataChannel('sure', { negotiated: true, id: 1 }),
          ];
          const got: number[] = [];
          const link = { pc, channels, got };
          for (const channel of channels) {
            channel.binaryType = 'arraybuffer';
            channel.onmessage = ({ data }) => {
              const bytes = new Uint8Array(data);
              if (bytes[0] === 0) channel.send(new Uint8Array([1, bytes[1]!]));
              else got.push(bytes[1]!);
            };
          }
          links[to] = link;
          return link;
        };
        Object.assign(window, {
          offer: async (to: number) => {
            return describe(make(to).pc);
          },
          answer: async (to: number, sdp: string) => {
            const { pc } = make(to);
            await pc.setRemoteDescription(JSON.parse(sdp));
            return describe(pc);
          },
          accept: (to: number, sdp: string) => links[to]!.pc.setRemoteDescription(JSON.parse(sdp)),
          // Round trip on both channels of every link; the slowest first reply.
          ping: async () => {
            const until = async (ok: () => boolean) => {
              const end = performance.now() + 20_000;
              while (!ok()) {
                if (performance.now() > end) throw new Error('timed out');
                await new Promise((resolve) => setTimeout(resolve, 5));
              }
            };
            const all = Object.values(links);
            await until(() => all.every((l) => l.channels.every((c) => c.readyState === 'open')));
            const start = performance.now();
            for (const link of all) link.channels.forEach((c, i) => c.send(new Uint8Array([0, i])));
            await until(() => all.every((l) => l.got.includes(0) && l.got.includes(1)));
            return performance.now() - start;
          },
        });
      }),
    ),
  );
  type Api = { offer(to: number): Promise<string>; answer(to: number, sdp: string): Promise<string>; accept(to: number, sdp: string): Promise<void>; ping(): Promise<number> };
  const pairs = pages.flatMap((_, a) => pages.map((_, b) => [a, b] as const)).filter(([a, b]) => a < b);
  await Promise.all(
    pairs.map(async ([a, b]) => {
      const offer = await pages[a]!.evaluate((to) => (window as unknown as Api).offer(to), b);
      const answer = await pages[b]!.evaluate(([to, sdp]) => (window as unknown as Api).answer(to, sdp), [a, offer] as const);
      await pages[a]!.evaluate(([to, sdp]) => (window as unknown as Api).accept(to, sdp), [b, answer] as const);
    }),
  );
  return Math.max(...(await Promise.all(pages.map((p) => p.evaluate(() => (window as unknown as Api).ping())))));
}

test('mesh: four browsers of one kind link up directly', async ({ playwright, browserName, channel }) => {
  const browsers = await Promise.all([0, 1, 2, 3].map(() => playwright[browserName].launch({ channel })));
  try {
    console.log(`  4 x ${browserName}: slowest round trip ${(await mesh(browsers)).toFixed(0)} ms`);
  } finally {
    await Promise.all(browsers.map((b) => b.close()));
  }
});

// Its own project (playwright.config.ts): the runner applies a project's
// `channel` to every launch.
test('mixed mesh: Chromium, Firefox and WebKit in one match', async () => {
  const browsers = await Promise.all([chromium, chromium, firefox, webkit].map((kind) => kind.launch()));
  try {
    console.log(`  mixed: slowest round trip ${(await mesh(browsers)).toFixed(0)} ms`);
  } finally {
    await Promise.all(browsers.map((b) => b.close()));
  }
});
