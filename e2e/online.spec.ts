// Whole matches between real browsers, with the real lobby: the prototype's ten checks,
// on the game's own network code. They run without a picture (in-page/player.html), so
// that Firefox and Safari's engine can take part.
import { expect, test as base } from '@playwright/test';
import { Match, type Player, atStage, fine, playing, theSame } from './match.ts';
import { faster } from './pages.ts';

const test = base.extend<{ match: Match; say: (...lines: string[]) => void }>({
  match: async ({ playwright, browser }, use, info) => {
    const mixed = info.project.name === 'mixed';
    const own = mixed ? await Promise.all([playwright.firefox.launch(), playwright.webkit.launch()]) : [];
    const match = new Match([browser, ...own]);
    try {
      await match.start();
      await use(match);
    } finally {
      await match.close();
      await Promise.all(own.map((b) => b.close()));
    }
  },
  say: async ({}, use, info) => {
    await use((...lines) => console.log(`  ${info.project.name}, ${info.title}: ${lines.join('; ')}`));
  },
});
test.setTimeout(150_000);

const sleep = (ms: number) => new Promise((resolve) => setTimeout(resolve, ms));

async function four(match: Match, wanted = {}) {
  const players = await match.open(4, wanted);
  await Promise.all(players.map((p) => p.find()));
  await playing(players);
  return players;
}

// All of them see four who take part.
async function complete(players: Player[], timeout: number) {
  await expect
    .poll(async () => (await Promise.all(players.map((p) => p.state()))).map((s) => `${s.stage} ${s.seats.filter((seat) => seat.here).length}`), { timeout })
    .toEqual(players.map(() => 'playing 4'));
}

// Two browsers are at the same point of the match, give or take a second.
async function together(a: Player, b: Player) {
  await expect.poll(async () => Math.abs((await a.settled()) - (await b.settled())), { timeout: 10_000 }).toBeLessThan(120);
}

test('four browsers play a match', async ({ match, say }) => {
  const players = await four(match);
  await sleep(12_000);
  say(await theSame(players), await fine(players));
});

test('with 60 ms delay, 50% variation and 3% loss', async ({ match, say }) => {
  const players = await four(match, { delay: 60, jitter: 0.5, loss: 0.03 });
  await sleep(15_000);
  say(await theSame(players), await fine(players));
});

// Five minutes and a bit, on a faster clock.
test('a match ends, and all four sign the result', async ({ match, say, browserName }) => {
  const minutes = 5.5 / faster(browserName);
  test.setTimeout(60_000 * (minutes + 2));
  const players = await match.open(4, { kind: 'fast' });
  await Promise.all(players.map((p) => p.find()));
  await playing(players);
  await atStage(players, 'over', 60_000 * minutes + 30_000);
  await expect
    .poll(async () => (await Promise.all(players.map((p) => p.state()))).every((s) => s.seats.every((seat) => seat.signed)), { timeout: 15_000 })
    .toBe(true);
  say(await theSame(players), 'signed by all four');
});

test('a player leaves, and somebody new gets the seat', async ({ match, say }) => {
  const players = await four(match);
  await sleep(3000);
  await players[1]!.close();
  const rest = [players[0]!, players[2]!, players[3]!];
  const [eve] = (await match.open(1)) as [Player];
  const began = Date.now();
  await eve.find();
  await complete([...rest, eve], 45_000);
  const seconds = ((Date.now() - began) / 1000).toFixed(0);
  await together(rest[0]!, eve);
  await sleep(4000);
  say(`complete ${seconds} s after the newcomer began to look`, await theSame([...rest, eve]), await fine(rest, { rewind: 250, wait: 1500 }));
});

test('a player reloads the page, and is back', async ({ match, say }) => {
  const players = await four(match);
  await sleep(3000);
  const back = players[2]!;
  const began = Date.now();
  await back.page.reload();
  await back.ready();
  await complete(players, 30_000);
  const seconds = ((Date.now() - began) / 1000).toFixed(0);
  await together(players[0]!, back);
  await sleep(8000);
  for (const player of players) {
    const { stage, seats } = await player.state();
    expect(stage).toBe('playing');
    expect(seats.map((seat) => seat.here && !seat.cheated)).toEqual([true, true, true, true]);
  }
  say(`complete after ${seconds} s`, await theSame(players));
});

test('a cheat tells different players different moves', async ({ match, say }) => {
  const honest = await match.open(3);
  const [cheat] = (await match.open(1, { cheats: true })) as [Player];
  await Promise.all([...honest, cheat].map((p) => p.find()));
  await atStage(honest, 'playing', 40_000);
  const began = Date.now();
  await expect
    .poll(async () => (await Promise.all(honest.map((p) => p.state()))).map((s) => s.seats.filter((seat) => seat.cheated).length), { timeout: 20_000 })
    .toEqual([1, 1, 1]);
  const seconds = ((Date.now() - began) / 1000).toFixed(0);
  await sleep(4000);
  await atStage([cheat], 'offline (The others threw you out of the match.)', 5000);
  say(`thrown out after ${seconds} s`, await theSame(honest));
});

test('a cheat hacks jumps and damage', async ({ match, say }) => {
  const honest = await match.open(3);
  const [cheat] = (await match.open(1, { kind: 'hacks' })) as [Player];
  await Promise.all([...honest, cheat].map((p) => p.find()));
  await playing(honest);
  await sleep(8000);
  // It got another match than the others, and that is all it got.
  const theirs = (await cheat.seen()).states;
  const ours = (await honest[0]!.seen()).states;
  expect(Object.entries(theirs).some(([at, hash]) => ours[at] !== undefined && ours[at] !== hash)).toBe(true);
  say(await theSame(honest), await fine(honest));
});

test('the lobby restarts during a match', async ({ match, say }) => {
  const players = await four(match);
  await sleep(3000);
  const before = await players[0]!.settledNow();
  await match.lobby.stop();
  await sleep(4000);
  expect((await players[0]!.settledNow()) - before).toBeGreaterThan(180); // three of four seconds or more
  await match.lobby.start();
  await expect.poll(async () => (await fetch(`http://127.0.0.1:${match.lobby.port}/health`)).ok).toBe(true);
  await sleep(18_000); // the most that anyone waits before calling again
  await players[3]!.close();
  const rest = players.slice(0, 3);
  const [eve] = (await match.open(1)) as [Player];
  await eve.find();
  await atStage([eve], 'playing', 45_000);
  await complete([...rest, eve], 45_000);
  await together(rest[0]!, eve);
  await sleep(3000);
  say(await theSame([...rest, eve]));
});

test('friends meet with an invite link', async ({ match, say }) => {
  const [ada, ...friends] = (await match.open(4)) as [Player, ...Player[]];
  const [stranger] = (await match.open(1)) as [Player];
  await stranger.find();
  await ada.invite();
  const { invite } = await ada.state();
  await Promise.all(friends.map((p) => p.join(invite!)));
  await playing([ada, ...friends]);
  expect((await stranger.state()).stage).toBe('waiting');
  await sleep(6000);
  say(await theSame([ada, ...friends]));
});

test('half the players leave: it pauses, ends, and never splits', async ({ match, say }) => {
  const players = await four(match);
  await sleep(7000);
  await Promise.all([players[2]!.close(), players[3]!.close()]);
  const rest = players.slice(0, 2);
  await atStage(rest, 'paused', 15_000);
  const same = await theSame(rest);
  await expect.poll(async () => (await Promise.all(rest.map((p) => p.state()))).map((s) => s.stage), { timeout: 40_000 }).toEqual(['offline', 'offline']);
  expect((await rest[0]!.state()).error).toContain('ended without a result');
  say(same);
});

test('a second tab does not play with the same key', async ({ match }) => {
  const [ada] = (await match.open(1)) as [Player];
  await ada.find();
  await atStage([ada], 'waiting', 10_000);
  const second = await match.another(ada);
  await second.find();
  await expect.poll(async () => (await second.state()).error, { timeout: 10_000 }).toContain('another tab');
  expect((await second.state()).stage).toBe('offline');
  await expect.poll(async () => (await ada.state()).waiting).toBe(1);
  // Until the first one is done.
  await ada.leave();
  await second.find();
  await expect.poll(async () => (await second.state()).waiting, { timeout: 10_000 }).toBe(1);
});
