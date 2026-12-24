// The built game (dist/), in four browsers at once: each draws, at full speed.
import { expect, test } from '@playwright/test';
import { Match, fine, playing, theSame, watching } from './match.ts';
import { GAME } from './playwright.config.ts';
import { openTab } from './tab.ts';

test('four copies of the game run side by side', async ({ playwright, channel }) => {
  const browsers = await Promise.all([0, 1, 2, 3].map(() => playwright.chromium.launch({ channel })));
  try {
    await Promise.all(
      browsers.map(async (browser) => {
        const page = await browser.newPage({ viewport: { width: 480, height: 320 } });
        await page.goto(GAME);
        await expect(page.locator('#hud')).toContainText('playing', { timeout: 45_000 });
        const step = () => page.evaluate(() => (window as any).__awsm.bridge.readStats().latestStep as number);
        // Full speed, once the other three have finished compiling shaders.
        const stepsInASecond = async () => {
          const before = await step();
          await page.waitForTimeout(1000);
          return (await step()) - before;
        };
        await expect.poll(stepsInASecond, { timeout: 20_000 }).toBeGreaterThan(50);
        await expect(page.locator('#error')).toBeHidden();
      }),
    );
  } finally {
    await Promise.all(browsers.map((b) => b.close()));
  }
});

// From the title into a match, with keys only: it counts down, the car drives and
// shoots, a pause stops the clock, and a setting is still there after a reload.
test('a match against bots starts, pauses and goes on', async ({ page }) => {
  const problems: string[] = [];
  page.on('console', (m) => ['error', 'warning'].includes(m.type()) && problems.push(m.text()));
  page.on('pageerror', (e) => problems.push(e.message));
  const screen = (name: string) => expect(page.locator('body')).toHaveAttribute('data-screen', name, { timeout: 45_000 });
  const number = (index: number) => page.evaluate((i) => (window as any).__awsm.hud[i] as number, index);

  await page.goto(GAME);
  // The page's own names for the game's numbers.
  const layout = './layout.js';
  const HUD = await page.evaluate(async (path) => (await import(path)).HUD as { SPEED: number; HEAT: number; CLOCK: number }, layout);
  await screen('title');
  await page.keyboard.press('Enter');
  await screen('play');
  await expect(page.locator('.match-clock')).toHaveText(/4:5\d/, { timeout: 15_000 });
  await page.keyboard.down('KeyW');
  await page.keyboard.down('KeyJ');
  await expect.poll(() => number(HUD.SPEED)).toBeGreaterThan(5);
  await expect.poll(() => number(HUD.HEAT)).toBeGreaterThan(0.1);
  await page.keyboard.up('KeyJ');
  await page.keyboard.up('KeyW');

  await page.keyboard.press('Escape');
  await screen('pause');
  const clock = await number(HUD.CLOCK);
  await page.waitForTimeout(700);
  expect(await number(HUD.CLOCK)).toBe(clock);
  await page.getByRole('button', { name: 'Settings' }).click();
  await screen('settings');
  await expect(page.getByRole('button', { name: /^Camera/ })).toBeFocused(); // the first one
  await page.getByRole('button', { name: 'Less motion' }).click();
  await page.getByRole('button', { name: 'Graphics' }).click();
  await expect(page.locator('#settings')).toBeVisible();
  await page.keyboard.press('Escape'); // closes that one only
  await expect(page.locator('#settings')).toBeHidden();
  await screen('settings');
  await page.keyboard.press('Escape');
  await screen('pause');
  await page.keyboard.press('Escape');
  await screen('play');
  await expect.poll(() => number(HUD.CLOCK)).toBeLessThan(clock);
  expect(problems).toEqual([]);

  await page.reload();
  await screen('title');
  await expect(page.locator('body')).toHaveClass(/calm/);
});

// The game in a tab that can be hidden: then neither the page nor the renderer has frames.
async function openGame(script = '') {
  const tab = await openTab(GAME, script);
  const screen = (name: string) =>
    expect.poll(() => tab.evaluate(() => document.body?.dataset.screen), { timeout: 45_000 }).toBe(name);
  const step = () => tab.evaluate(() => (window as any).__awsm.bridge.readStats().latestStep as number);
  const hide = async () => {
    await tab.hide();
    await expect.poll(() => tab.evaluate(() => document.visibilityState)).toBe('hidden');
  };
  return { tab, screen, step, hide };
}

test('hidden, a match against bots stands still', async () => {
  const { tab, screen, step, hide } = await openGame();
  try {
    await screen('title');
    await tab.pressEnter();
    await screen('play');
    await hide();
    await new Promise((resolve) => setTimeout(resolve, 500));
    const before = await step();
    await new Promise((resolve) => setTimeout(resolve, 3000));
    expect(await step()).toBe(before);
    await tab.show();
    await screen('pause'); // looking away paused it
    // The three seconds are not made up for.
    expect((await step()) - before).toBeLessThan(150);
  } finally {
    await tab.close();
  }
});

// The browser never says that a mouse button came up in another tab. In a match with
// others the gun would go on firing all the while.
test('hidden, the mouse lets go', async () => {
  const { tab, screen, hide } = await openGame();
  try {
    await screen('title');
    await tab.pressEnter();
    await screen('play');
    await tab.evaluate(() => {
      const { bridge } = (window as any).__awsm;
      const ups = ((window as any).ups = [] as number[]);
      const send = bridge.sendPointerUp.bind(bridge);
      bridge.sendPointerUp = (button: number, ...rest: unknown[]) => {
        ups.push(button);
        return send(button, ...rest);
      };
    });
    const heat = () =>
      tab.evaluate(async () => {
        const path = './layout.js';
        const { HUD } = await import(path);
        return (window as any).__awsm.hud[HUD.HEAT] as number;
      });
    const ups = () => tab.evaluate(() => (window as any).ups as number[]);
    await tab.pressMouse(400, 300);
    await expect.poll(heat, { timeout: 15_000 }).toBeGreaterThan(0.1); // it fires, once the match has begun
    expect(await ups()).toEqual([]);
    await hide();
    await expect.poll(ups).toEqual([0xffffffff]); // BUTTON_CANCELLED
  } finally {
    await tab.close();
  }
});

// A match with three others is found, starts and goes on in a hidden tab, without one
// frame. And when the player looks again, it is there.
test('hidden, a match with others goes on', async ({ browser }) => {
  test.setTimeout(150_000);
  const match = new Match([browser]);
  await match.start();
  const { tab, screen, hide } = await openGame(watching(match.lobby));
  try {
    await screen('title');
    await hide();
    await tab.evaluate(() => {
      const { page } = (window as any).__awsm;
      (window as any).frames = 0;
      const count = () => {
        (window as any).frames++;
        requestAnimationFrame(count);
      };
      requestAnimationFrame(count);
      page.online.name = 'Hidden';
      return (window as any).watchPlayer(page).then(() => page.online.find());
    });
    const others = await match.open(3);
    await Promise.all(others.map((p) => p.find()));
    await playing(others);
    const signed = () => tab.evaluate(() => new Set(Object.keys((window as any).seen.blocks).map((key) => key.split('/')[0])).size);
    await expect.poll(signed, { timeout: 20_000 }).toBeGreaterThan(20);
    const before = await signed();
    await new Promise((resolve) => setTimeout(resolve, 6000));
    // Ten blocks a second, and it votes on all of them: the others don't wait for it.
    expect((await signed()) - before).toBeGreaterThan(50);
    expect(await tab.evaluate(() => (window as any).frames)).toBe(0);
    for (const other of others) {
      const { stage, seats } = await other.state();
      expect(stage).toBe('playing');
      expect(seats.find((seat) => seat.name === 'Hidden')).toMatchObject({ here: true, cheated: false, connection: 'good' });
    }

    // Back in front it is there, seen from my car, and wasn't paused.
    await tab.show();
    await screen('play');
    const { me, mine, lost } = await tab.evaluate(async () => {
      const path = './layout.js';
      const { HUD } = await import(path);
      const { hud, bridge, page } = (window as any).__awsm;
      return { me: hud[HUD.ME] as number, mine: page.online.state.seats.findIndex((seat: any) => seat.me), lost: bridge.lostMessages };
    });
    expect(me).toBe(mine);
    expect(lost).toEqual({ dropped: 0, broken: 0 });

    // Going to the garage leaves the match.
    await tab.evaluate(async () => {
      const path = './layout.js';
      const { MENU } = await import(path);
      (window as any).__awsm.page.sendMenu(MENU.GARAGE);
    });
    await screen('garage');
    await expect.poll(() => tab.evaluate(() => (window as any).__awsm.page.online.state.stage)).toBe('offline');
  } finally {
    await tab.close();
    await match.close();
  }
});

// One of the four has the game itself in front of them, and drives.
test('a match with others, with the picture', async ({ playwright, channel, browser }) => {
  test.setTimeout(150_000);
  const seeing = await playwright.chromium.launch({ channel });
  const match = new Match([browser]);
  try {
    await match.start();
    const ada = await match.openGame(seeing);
    const problems: string[] = [];
    ada.page.on('console', (m) => ['error', 'warning'].includes(m.type()) && problems.push(m.text()));
    const others = await match.open(3);
    // Everyone brings a car of their own, the player with the picture the one from the garage.
    const cars = new Map<string, number>();
    for (const [car, player] of [...others, ada].entries()) {
      const garage = player === ada;
      const name = await player.page.evaluate(({ car, garage }) => {
        const { online } = window as any;
        if (!garage) online.car = car;
        return (online.name = `Driver ${car}`) as string;
      }, { car, garage });
      cars.set(name, car);
    }
    await ada.page.getByRole('button', { name: /garage/i }).click();
    for (let i = 0; i < cars.get('Driver 3')!; i++) await ada.page.getByRole('button', { name: 'Next car' }).click();
    await Promise.all([ada, ...others].map((p) => p.find()));
    await expect(ada.page.locator('body')).toHaveAttribute('data-screen', 'play', { timeout: 40_000 });
    await playing([ada, ...others]);
    const layout = './layout.js';
    const HUD = await ada.page.evaluate(async (path) => (await import(path)).HUD as { SPEED: number; ME: number }, layout);
    const number = (index: number) => ada.page.evaluate((i) => (window as any).__awsm.hud[i] as number, index);
    await ada.page.keyboard.down('KeyW');
    await expect.poll(() => number(HUD.SPEED), { timeout: 15_000 }).toBeGreaterThan(5);
    expect((await ada.state()).seats[await number(HUD.ME)]).toMatchObject({ me: true });
    const { seats } = await ada.state();
    const kinds = await ada.page.evaluate(async (path) => {
      const { CAR, HUD } = await import(path);
      const { hud } = (window as any).__awsm;
      return [0, 1, 2, 3].map((i) => hud[HUD.CARS + i * CAR.SIZE + CAR.KIND] as number);
    }, layout);
    expect(kinds).toEqual(seats.map((seat) => cars.get(seat.name)));
    await ada.page.waitForTimeout(10_000);
    if (process.env.SHOT) await ada.page.screenshot({ path: process.env.SHOT });
    await ada.page.keyboard.up('KeyW');
    console.log(`  with the picture: ${await theSame([ada, ...others])}; ${await fine([ada, ...others])}`);
    // Leaving leads back to the title, and the others play on.
    await ada.leave();
    await expect(ada.page.locator('body')).toHaveAttribute('data-screen', 'title');
    await expect.poll(async () => (await others[0]!.state()).stage, { timeout: 15_000 }).toBe('gone');
    expect(problems).toEqual([]);
  } finally {
    await match.close();
    await seeing.close();
  }
});

// A phone, held sideways: two thumbs at once, one steers and one shoots.
test('two thumbs drive and shoot', async ({ playwright, channel }) => {
  const browser = await playwright.chromium.launch({ channel });
  try {
    const context = await browser.newContext({ viewport: { width: 844, height: 390 }, hasTouch: true, isMobile: true });
    const page = await context.newPage();
    const screen = (name: string) => expect(page.locator('body')).toHaveAttribute('data-screen', name, { timeout: 45_000 });
    const number = (index: number) => page.evaluate((i) => (window as any).__awsm.hud[i] as number, index);
    await page.goto(GAME);
    const layout = './layout.js';
    const HUD = await page.evaluate(async (path) => (await import(path)).HUD as { SPEED: number; HEAT: number }, layout);
    await screen('title');
    await page.locator('.choice.main').tap();
    await screen('play');
    await expect(page.locator('.match-clock')).toHaveText(/4:5\d/, { timeout: 15_000 });

    // It drives by itself.
    await expect.poll(() => number(HUD.SPEED)).toBeGreaterThan(5);
    const fingers = await context.newCDPSession(page);
    const touch = (type: string, touchPoints: { x: number; y: number; id: number }[]) =>
      fingers.send('Input.dispatchTouchEvent', { type: type as 'touchStart', touchPoints });
    const box = (await page.locator('.touch-fire').boundingBox())!;
    const fire = { x: box.x + box.width / 2, y: box.y + box.height / 2, id: 2 };
    await touch('touchStart', [{ x: 150, y: 250, id: 1 }]);
    await touch('touchStart', [{ x: 150, y: 250, id: 1 }, fire]);
    await expect.poll(() => number(HUD.HEAT)).toBeGreaterThan(0.1);
    // Pulled down, it brakes and goes back; the gun goes on.
    await touch('touchMove', [{ x: 150, y: 320, id: 1 }, fire]);
    await expect.poll(() => number(HUD.SPEED), { timeout: 10_000, intervals: [30] }).toBeLessThan(1.5);
    await touch('touchEnd', []);
    await expect.poll(() => number(HUD.HEAT), { timeout: 10_000 }).toBe(0);
    await expect.poll(() => number(HUD.SPEED), { timeout: 10_000 }).toBeGreaterThan(5);

    // Every button is on the picture, and none lies on another.
    const boxes = await page.locator('.touch > button').evaluateAll((all) =>
      all.map((e) => {
        const r = e.getBoundingClientRect();
        return { name: e.textContent, x: r.x + r.width / 2, y: r.y + r.height / 2, r: r.width / 2 };
      }),
    );
    for (const a of boxes) {
      expect(a.x - a.r >= 0 && a.x + a.r <= 844 && a.y - a.r >= 0 && a.y + a.r <= 390, `${a.name} is on the picture`).toBe(true);
      for (const b of boxes) {
        if (a !== b) expect(Math.hypot(a.x - b.x, a.y - b.y), `${a.name} and ${b.name}`).toBeGreaterThan(a.r + b.r - 1);
      }
    }
    await page.locator('.touch-pause').tap();
    await screen('pause');
  } finally {
    await browser.close();
  }
});

test('a key the player chose drives the car, also after a reload', async ({ page }) => {
  const screen = (name: string) => expect(page.locator('body')).toHaveAttribute('data-screen', name, { timeout: 45_000 });
  await page.goto(GAME);
  await screen('title');
  await page.getByRole('button', { name: 'Settings' }).click();
  await page.getByRole('button', { name: 'Controls' }).click();
  await page.getByRole('button', { name: /^Drive/ }).click();
  await page.keyboard.press('KeyF'); // fullscreen keeps it
  await expect(page.locator('.screen .tag')).toContainText('taken');
  // Safari gives a clicked button no focus.
  await page.evaluate(() => (document.activeElement as HTMLElement).blur());
  await page.keyboard.press('KeyI');
  await expect(page.getByRole('button', { name: /^Drive/ })).toContainText('I');
  await page.reload();
  await screen('title');
  const layout = './layout.js';
  const speed = await page.evaluate(async (path) => (await import(path)).HUD.SPEED as number, layout);
  await page.keyboard.press('Enter');
  await screen('play');
  await expect(page.locator('.match-clock')).toHaveText(/4:5\d/, { timeout: 15_000 });
  await page.keyboard.down('KeyI');
  await expect.poll(() => page.evaluate((i) => (window as any).__awsm.hud[i] as number, speed)).toBeGreaterThan(5);
  await page.keyboard.up('KeyI');
});

// The browser is muted: this hears nothing, but it knows whether sound is being made.
test('sound starts with the first key, and its volume stays', async ({ page }) => {
  const problems: string[] = [];
  page.on('console', (m) => m.text().includes('No sound') && problems.push(m.text()));
  page.on('pageerror', (e) => problems.push(e.message));
  const screen = (name: string) => expect(page.locator('body')).toHaveAttribute('data-screen', name, { timeout: 45_000 });
  const game = './game.js';
  const plays = () => page.evaluate(async (path) => (await import(path)).soundPlays() as boolean, game);

  await page.goto(GAME);
  await screen('title');
  expect(await plays()).toBe(false);
  await page.keyboard.press('ArrowDown');
  await expect.poll(plays, { timeout: 15_000 }).toBe(true);

  await page.getByRole('button', { name: 'Settings' }).click();
  await page.getByRole('button', { name: 'Sound' }).click();
  const everything = page.getByRole('button', { name: 'Everything' });
  await expect(everything).toContainText('80%');
  await everything.click();
  await expect(everything).toContainText('100%');
  const music = page.getByRole('button', { name: 'Music' });
  await expect(music).toContainText('100%');
  await music.click();
  await expect(music).toContainText('Off');
  await page.keyboard.press('Escape'); // closes that one only
  await screen('settings');

  await page.reload();
  await screen('title');
  await page.getByRole('button', { name: 'Settings' }).click();
  await page.getByRole('button', { name: 'Sound' }).click();
  await expect(everything).toContainText('100%');
  await expect(music).toContainText('Off');
  expect(problems).toEqual([]);
});

// Another arena comes over the network only when it is played, on the same page.
test('Neon Mile is chosen on the title, loaded when a match starts, and remembered', async ({ page }) => {
  const errors: string[] = [];
  page.on('console', (m) => m.type() === 'error' && errors.push(m.text()));
  page.on('pageerror', (e) => errors.push(e.message));
  const asked: string[] = [];
  page.on('request', (r) => asked.push(new URL(r.url()).pathname));
  const screen = (name: string) => expect(page.locator('body')).toHaveAttribute('data-screen', name, { timeout: 45_000 });
  const isAsked = () => asked.some((path) => path.endsWith('/bundle/neon_mile.toml'));
  const heard = () => page.evaluate(async (path) => (await import(path)).soundFollows() as boolean, './game.js');
  const arena = page.getByRole('button', { name: /^Arena/ });

  await page.goto(GAME);
  await expect(page.locator('#loading .subtitle')).toHaveText('The Boardwalk');
  await screen('title');
  await expect(arena).toContainText('The Boardwalk');
  await arena.click();
  await expect(arena).toContainText('Neon Mile');
  await page.reload();
  await screen('title');
  await expect(arena).toContainText('Neon Mile');
  await page.keyboard.press('ArrowDown'); // no sound before that
  await expect.poll(heard, { timeout: 15_000 }).toBe(true);
  await page.waitForTimeout(500);
  expect(isAsked()).toBe(false);

  const before = asked.length;
  await page.getByRole('button', { name: 'Play' }).click();
  await expect(page.locator('#loading')).not.toHaveClass(/done/);
  await expect(page.locator('#loading .subtitle')).toHaveText('Neon Mile');
  expect(await heard()).toBe(false);
  await screen('play');
  await expect(page.locator('#loading')).toHaveClass(/done/, { timeout: 45_000 });
  expect(isAsked()).toBe(true);
  await expect.poll(heard).toBe(true); // the sound is back, too
  // The Boardwalk's own things stay where they are.
  expect(asked.slice(before).filter((path) => path.endsWith('/bundle/scene.toml'))).toEqual([]);
  await expect(page.locator('.match-clock')).toHaveText(/4:5\d/, { timeout: 15_000 });
  expect(errors).toEqual([]);
});

// An old browser may not know all instructions in the sound's code.
test('sound that does not load is only missing', async ({ page }) => {
  const said: string[] = [];
  page.on('console', (m) => ['error', 'warning'].includes(m.type()) && said.push(m.text()));
  page.on('pageerror', (e) => said.push(e.message));
  await page.route('**/mixer.wasm', (route) => route.fulfill({ body: 'no code', contentType: 'application/wasm' }));
  const screen = (name: string) => expect(page.locator('body')).toHaveAttribute('data-screen', name, { timeout: 45_000 });
  await page.goto(GAME);
  await screen('title');
  await page.keyboard.press('Enter');
  await screen('play');
  await expect(page.locator('.match-clock')).toHaveText(/4:5\d/, { timeout: 15_000 });
  expect(said).toEqual([expect.stringContaining('No sound: CompileError')]);
});

// Choosing a car with the keys and with the mouse, driving it, and finding it again later.
test('the garage: another car, and it is remembered', async ({ page }) => {
  const problems: string[] = [];
  page.on('console', (m) => ['error', 'warning'].includes(m.type()) && problems.push(m.text()));
  page.on('pageerror', (e) => problems.push(e.message));
  const screen = (name: string) => expect(page.locator('body')).toHaveAttribute('data-screen', name, { timeout: 45_000 });
  const name = page.locator('.screen .heading');

  await page.goto(GAME);
  await screen('title');
  await page.getByRole('button', { name: 'Garage Marlin' }).click();
  await screen('garage');
  await expect(name).toHaveText('Marlin');
  await expect(page.getByRole('img', { name: 'Armour: 3 of 5' })).toBeVisible();
  await page.keyboard.press('ArrowLeft'); // round to the last one
  await expect(name).toHaveText('Riptide');
  await page.keyboard.press('KeyD');
  await expect(name).toHaveText('Marlin');
  await page.getByRole('button', { name: 'Next car' }).click();
  await expect(name).toHaveText('Zest');
  await expect(page.getByRole('img', { name: 'Armour: 1 of 5' })).toBeVisible();
  await page.keyboard.press('Escape');
  await screen('title');

  await page.reload();
  await screen('title');
  await page.getByRole('button', { name: 'Garage Zest' }).click();
  await screen('garage');
  await expect(name).toHaveText('Zest');
  await page.keyboard.press('Enter'); // drive it
  await screen('play');
  const mine = await page.evaluate(async (path) => {
    const { HUD, CAR } = await import(path);
    const { hud } = (window as any).__awsm;
    return hud[HUD.CARS + hud[HUD.ME] * CAR.SIZE + CAR.KIND] as number;
  }, './layout.js');
  expect(mine).toBe(1);
  expect(problems).toEqual([]);
});

// The results with a new high score: the initials come first, so that Enter keeps them.
test('a high score is signed before the next match', async ({ page }) => {
  await page.goto(GAME);
  await expect(page.locator('body')).toHaveAttribute('data-screen', 'title', { timeout: 45_000 });
  await page.evaluate(async (paths) => {
    const [{ Screens }, { HUD, CAR, SCREEN }] = await Promise.all(paths.map((path) => import(path)));
    const root = document.createElement('div');
    root.id = 'mine';
    document.body.append(root);
    const hud = new Float32Array(200);
    hud[HUD.SCREEN] = SCREEN.RESULTS;
    hud[HUD.CARS + CAR.SCORE] = 500;
    const { page } = (window as any).__awsm;
    new Screens(root, page, { get: () => 'AAA', set() {} }, null, () => ({ text: '' }), () => {}).update(hud);
  }, ['./screens.js', './layout.js']);
  const initials = page.locator('#mine input');
  await expect(initials).toBeFocused();
  await initials.fill('zap');
  await page.keyboard.press('Enter');
  await expect(page.locator('#mine')).toContainText('ZAP');
  await expect(page.locator('#mine')).toContainText('500');
});
