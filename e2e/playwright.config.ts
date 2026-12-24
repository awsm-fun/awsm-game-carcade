// Browser tests: four real browsers at a time, on this computer.
// `task e2e`; one of them: `task e2e -- -g mesh --project=firefox`.
import { defineConfig } from '@playwright/test';

export const PLAIN = 'http://127.0.0.1:8101'; // an empty page (e2e/pages)
export const GAME = 'http://127.0.0.1:8102'; // the built game (dist)

const serve = (root: string, url: string) => ({
  command: `node ../tools/dev-server.mjs --root ${root} --port ${new URL(url).port}`,
  url,
  reuseExistingServer: false,
});

export default defineConfig({
  testDir: '.',
  outputDir: '../node_modules/.cache/e2e',
  timeout: 60_000,
  // Every test starts four browsers: a few at once is plenty.
  workers: 2,
  fullyParallel: true,
  reporter: 'list',
  webServer: [serve('../e2e/pages', PLAIN), serve('../dist', GAME)],
  projects: [
    // The full browser rather than the headless shell, which has no WebGPU.
    { name: 'chromium', use: { browserName: 'chromium', channel: 'chromium' }, grepInvert: /mixed mesh/ },
    { name: 'firefox', use: { browserName: 'firefox' }, testIgnore: /game\.spec/, grepInvert: /mixed mesh/ },
    { name: 'webkit', use: { browserName: 'webkit' }, testIgnore: /game\.spec/, grepInvert: /mixed mesh/ },
    // Chromium, Firefox and WebKit in one match.
    {
      name: 'mixed',
      grep: /mixed mesh|four browsers play|50% variation|reloads the page/,
    },
  ],
});
