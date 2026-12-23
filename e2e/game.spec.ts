// The built game (dist/), in four browsers at once: each draws, at full speed.
import { expect, test } from '@playwright/test';
import { GAME } from './playwright.config.ts';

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
