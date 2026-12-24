// A tab that can really be hidden. Playwright tells every page that it is visible
// and in front, and there is no way to turn that off. So this starts a browser of its
// own and speaks to it directly (the Chrome DevTools protocol).
import { spawn } from 'node:child_process';
import { mkdtemp, rm } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { chromium } from '@playwright/test';

// `script` runs in the page before anything else.
export async function openTab(url: string, script = '') {
  const profile = await mkdtemp(join(tmpdir(), 'carcade-e2e-'));
  const browser = spawn(
    chromium.executablePath(),
    ['--headless=new', '--remote-debugging-port=0', `--user-data-dir=${profile}`, '--no-first-run', '--use-mock-keychain', 'about:blank'],
    { stdio: ['ignore', 'ignore', 'pipe'] },
  );
  const gone = new Promise<void>((resolve) => browser.once('exit', () => resolve()));
  const close = async () => {
    browser.kill();
    await gone;
    await rm(profile, { recursive: true, force: true, maxRetries: 5 });
  };
  try {
    const address = await new Promise<string>((resolve, reject) => {
      let said = '';
      browser.once('error', reject);
      browser.once('exit', () => reject(new Error(`the browser didn't start: ${said}`)));
      browser.stderr.on('data', (data) => {
        said += data;
        const found = /ws:\/\/\S+/.exec(said);
        if (found) resolve(found[0]);
      });
    });
    const socket = new WebSocket(address);
    await new Promise((resolve, reject) => {
      socket.onopen = resolve;
      socket.onerror = reject;
    });
    let last = 0;
    const waiting = new Map<number, (answer: any) => void>();
    socket.onmessage = (event) => {
      const answer = JSON.parse(String(event.data));
      waiting.get(answer.id)?.(answer);
      waiting.delete(answer.id);
    };
    const send = async (method: string, params: object = {}, sessionId?: string) => {
      const answer = await new Promise<any>((resolve) => {
        waiting.set(++last, resolve);
        socket.send(JSON.stringify({ id: last, method, params, sessionId }));
      });
      if (answer.error) throw new Error(`${method}: ${answer.error.message}`);
      return answer.result;
    };

    const { targetId } = await send('Target.createTarget', { url: 'about:blank' });
    const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
    if (script) {
      await send('Page.enable', {}, sessionId);
      await send('Page.addScriptToEvaluateOnNewDocument', { source: script }, sessionId);
    }
    await send('Page.navigate', { url }, sessionId);
    // Runs a function in the page, like Playwright's page.evaluate.
    const evaluate = async <T, A>(work: (argument: A) => T | Promise<T>, argument?: A): Promise<T> => {
      const expression = `(${work})(${JSON.stringify(argument)})`;
      const answer = await send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true }, sessionId);
      if (answer.exceptionDetails) throw new Error(answer.exceptionDetails.exception?.description ?? 'an error in the page');
      return answer.result.value;
    };
    let front: string | undefined;
    return {
      evaluate,
      // Another tab in front, and away again.
      hide: async () => {
        front = (await send('Target.createTarget', { url: 'about:blank' })).targetId;
      },
      show: async () => {
        await send('Target.closeTarget', { targetId: front });
        await send('Target.activateTarget', { targetId });
      },
      pressEnter: async () => {
        const enter = { key: 'Enter', code: 'Enter', windowsVirtualKeyCode: 13 };
        await send('Input.dispatchKeyEvent', { type: 'keyDown', text: '\r', ...enter }, sessionId);
        await send('Input.dispatchKeyEvent', { type: 'keyUp', ...enter }, sessionId);
      },
      // The left mouse button goes down there, and stays down.
      pressMouse: (x: number, y: number) =>
        send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', buttons: 1, clickCount: 1 }, sessionId),
      close,
    };
  } catch (error) {
    await close();
    throw error;
  }
}
