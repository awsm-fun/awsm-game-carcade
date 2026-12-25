// Four browsers in a match, and what each of them saw.
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { type Browser, type BrowserContext, type Page, expect } from '@playwright/test';
import { Lobby } from './lobby.ts';
import { type Kind, Pages } from './pages.ts';
import { GAME } from './playwright.config.ts';

const inPage = (name: string) => readFileSync(join(__dirname, 'in-page', name), 'utf8');
const WATCH = inPage('watch.js');

export type Health = { tick: number; settled: number; rewound: number; waited: number; repairs: number; usual: number; jump: number };
type Seen = {
  sent: number;
  packets: number;
  states: Record<string, string>;
  blocks: Record<string, string>;
  health: Health[];
  errors: string[];
};
type Seat = { name: string; me: boolean; here: boolean; cheated: boolean; signed: boolean; connection: string; delay: number | null };
export type State = { stage: string; waiting: number; seats: Seat[]; error: string | null; secondsLeft: number | null; invite: string | null };

export type Wanted = {
  delay?: number; // ms, one way
  jitter?: number; // up to this much more of it
  loss?: number; // 0 to 1
  cheats?: boolean; // signs two different moves
  kind?: Kind;
};

// What has to run in a page before anything else.
export const watching = (lobby: Lobby, wanted: Wanted = {}) =>
  `window.wanted = ${JSON.stringify({ ...wanted, lobby: lobby.address })};\n${WATCH}`;

export class Player {
  readonly page: Page;
  readonly context: BrowserContext;

  constructor(page: Page, context: BrowserContext) {
    this.page = page;
    this.context = context;
  }

  state = () => this.page.evaluate(() => ({ ...(window as any).online.state }) as State);
  seen = () => this.page.evaluate(() => (window as any).seen as Seen);
  find = () => this.page.evaluate(() => (window as any).online.find());
  leave = () => this.page.evaluate(() => (window as any).online.leave());
  invite = () => this.page.evaluate(() => (window as any).online.invite());
  join = (link: string) => this.page.evaluate((link) => (window as any).online.join(link), link);
  close = () => this.context.close();

  async ready() {
    await expect(this.page.locator('body')).toHaveAttribute('data-ready', 'yes', { timeout: 30_000 });
  }

  // How far it has settled, in ticks. It says so once a second.
  async settled() {
    return (await this.seen()).health.at(-1)?.settled ?? 0;
  }

  // The same, from the next time it says so.
  async settledNow() {
    const before = (await this.seen()).health.length;
    await expect.poll(async () => (await this.seen()).health.length, { intervals: [50] }).toBeGreaterThan(before);
    return this.settled();
  }
}

export class Match {
  readonly lobby = new Lobby();
  readonly pages = new Pages();
  readonly players: Player[] = [];
  readonly browsers: Browser[];

  // Everyone in a browser context of their own, so with a key of their own. `browsers`
  // take turns.
  constructor(browsers: Browser[]) {
    this.browsers = browsers;
  }

  async start() {
    await Promise.all([this.lobby.start(), this.pages.start()]);
  }

  async close() {
    await Promise.all(this.players.map((player) => player.close().catch(() => {})));
    await Promise.all([this.lobby.close(), this.pages.close()]);
  }

  async open(count: number, wanted: Wanted = {}) {
    const opened = await Promise.all(Array.from({ length: count }, (_, i) => this.#open(this.players.length + i, wanted)));
    this.players.push(...opened);
    return opened;
  }

  // The game itself, with its picture, and somebody at the keys (the test).
  async openGame(browser: Browser) {
    const context = await browser.newContext({ viewport: { width: 960, height: 540 } });
    const page = await context.newPage();
    await page.addInitScript({ content: watching(this.lobby) });
    await page.goto(GAME);
    await expect(page.locator('body')).toHaveAttribute('data-screen', 'title', { timeout: 45_000 });
    await page.evaluate(() => (window as any).watchPlayer((window as any).__awsm.page));
    const player = new Player(page, context);
    this.players.push(player);
    return player;
  }

  async #open(number: number, wanted: Wanted) {
    const browser = this.browsers[number % this.browsers.length]!;
    return this.#visit(await browser.newContext(), number, wanted);
  }

  // One more tab of the same browser: the same key.
  another = (player: Player) => this.#visit(player.context, this.players.indexOf(player), {});

  async #visit(context: BrowserContext, number: number, wanted: Wanted) {
    const page = await context.newPage();
    if (process.env.LOG) page.on('console', (message) => console.log(`  ${number}: ${message.text()}`));
    await page.addInitScript({ content: watching(this.lobby, wanted) });
    const browser = context.browser()!.browserType().name();
    await page.goto(this.pages.address(browser, wanted.kind ?? 'fair'));
    const player = new Player(page, context);
    await player.ready();
    return player;
  }
}

// ── What has to be true ────────────────────────────────────────────────────

export async function atStage(players: Player[], stage: string, timeout: number) {
  await expect.poll(async () => (await Promise.all(players.map((p) => p.state()))).map((s) => s.stage + (s.error ? ` (${s.error})` : '')), { timeout }).toEqual(
    players.map(() => stage),
  );
}

// They play, and everyone has moves settled.
export async function playing(players: Player[], timeout = 40_000) {
  await atStage(players, 'playing', timeout);
  await expect.poll(async () => Math.min(...(await Promise.all(players.map((p) => p.settled())))), { timeout }).toBeGreaterThan(30);
}

export async function theSame(players: Player[]) {
  const all = await Promise.all(players.map((p) => p.seen()));
  const compare = (what: 'states' | 'blocks') => {
    const known = new Map<string, string>();
    let compared = 0;
    let wrong = 0;
    for (const seen of all) {
      for (const [at, value] of Object.entries(seen[what])) {
        if (!known.has(at)) known.set(at, value);
        else {
          compared++;
          if (known.get(at) !== value) wrong++;
        }
      }
    }
    return { compared, wrong };
  };
  // The votes are compared round by round. What at least three voted for is settled, and that
  // has to be one list for each block, whatever the round.
  const votes = new Map<string, number>();
  for (const seen of all)
    for (const [at, list] of Object.entries(seen.blocks)) votes.set(`${at}/${list}`, (votes.get(`${at}/${list}`) ?? 0) + 1);
  const settled = new Map<string, Set<string>>();
  for (const [vote, count] of votes) {
    const [block, , list] = vote.split('/') as [string, string, string];
    if (count >= 3) settled.set(block, (settled.get(block) ?? new Set()).add(list));
  }
  const twice = [...settled.values()].filter((lists) => lists.size > 1).length;
  const states = compare('states');
  const moves = compare('blocks');
  expect(states.compared, 'game states to compare').toBeGreaterThanOrEqual(10);
  expect(moves.compared, 'lists of moves to compare').toBeGreaterThanOrEqual(50);
  if (all.length >= 3) expect(settled.size, 'settled lists').toBeGreaterThanOrEqual(10); // two pages don't show enough votes
  expect({ states: states.wrong, moves: moves.wrong, twice }, 'differences between browsers').toEqual({ states: 0, moves: 0, twice: 0 });
  return `${states.compared} states and ${moves.compared} lists of moves match`;
}

const CAR_LENGTH = 300; // cm: the smallest one's

// The prototype's limits. The first second is left out, as there: that is when the
// clocks find each other. `rewind` is the usual one: 95 of 100 ticks of the match stay
// within it. One long rewind, when somebody has left, is how it has to be. In as many
// ticks, a correction moves no car further than its own length.
export async function fine(players: Player[], limits: { rewind: number; wait: number } = { rewind: 250, wait: 1000 }) {
  const all = await Promise.all(players.map((p) => p.seen()));
  const health = all.flatMap((seen) => seen.health.slice(1));
  const ms = (ticks: number[]) => Math.round((Math.max(...ticks) * 1000) / 60);
  const rewind = ms(all.map((seen) => seen.health.at(-1)!.usual));
  const worst = ms(health.map((h) => h.rewound));
  const jump = Math.max(...all.map((seen) => seen.health.at(-1)!.jump));
  const wait = Math.max(...health.map((h) => h.waited));
  const repairs = Math.max(...health.map((h) => h.repairs));
  const upload = Math.round(Math.max(...all.map((seen) => (seen.sent * 8) / seen.health.length / 1000)));
  const packets = Math.round(Math.max(...all.map((seen) => seen.packets / seen.health.length)));
  const text = `rewind ${rewind} ms (worst ${worst}), jump ${jump} cm, longest wait ${wait} ms, upload ${upload} kbit/s in ${packets} packets/s`;
  expect(all.flatMap((seen) => seen.errors)).toEqual([]);
  expect(repairs, 'repairs').toBe(0);
  expect(rewind, text).toBeLessThanOrEqual(limits.rewind);
  expect(jump, text).toBeLessThanOrEqual(CAR_LENGTH);
  expect(wait, text).toBeLessThanOrEqual(limits.wait);
  return text;
}
