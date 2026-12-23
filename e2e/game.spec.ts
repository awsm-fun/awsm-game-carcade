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
