// The sound's side of the page: when it starts, and that the game runs on without it.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { BUTTON, GameSound, MESSAGE } from '../audio.js';

function parts(over = {}) {
  const said = [];
  const ctx = {
    state: 'suspended',
    destination: {},
    resume: async () => void (ctx.state = 'running'),
    suspend: async () => {
      ctx.state = 'suspended';
      said.push('suspend');
    },
    close: async () => void (ctx.state = 'closed'),
  };
  const node = { connect: () => {}, port: { postMessage: (numbers) => said.push([...numbers]) } };
  let contexts = 0;
  return {
    said,
    ctx,
    node,
    contexts: () => contexts,
    of: {
      load: async () => ({}),
      node: async () => node,
      context: () => (contexts++, ctx),
      allowed: () => true,
      ...over,
    },
  };
}
const settle = () => new Promise((resolve) => setImmediate(resolve));

test('it starts with the first key, once, with the volumes that were set before', async () => {
  const p = parts();
  const sound = new GameSound(p.of);
  sound.volumes(0.5, 1, 0.25, 1);
  sound.frame([1]);
  await sound.load();
  assert.equal(p.contexts(), 0, 'nothing before the player does something');
  sound.wake();
  sound.wake();
  await settle();
  assert.equal(p.contexts(), 1);
  assert.deepEqual(p.said, [[MESSAGE.VOLUMES, 0.5, 1, 0.25, 1]]);
  sound.frame([2]);
  assert.deepEqual(p.said.at(-1), [MESSAGE.FRAME, 2]);
});

test('a key before the download is done is enough', async () => {
  const p = parts();
  const sound = new GameSound(p.of);
  sound.wake();
  await sound.load();
  await settle();
  assert.ok(sound.playing);
});

test('a hidden page is silent, also when something is pressed', async () => {
  const p = parts();
  const sound = new GameSound(p.of);
  await sound.load();
  sound.wake();
  await settle();
  sound.hide(true);
  sound.wake();
  await settle();
  assert.equal(p.ctx.state, 'suspended');
  // It stops in the middle of a match: it forgets that first, or it would go on there.
  assert.deepEqual(p.said.slice(-2), [[MESSAGE.FORGET], 'suspend']);
  // A browser takes a moment to stop.
  p.ctx.state = 'running';
  const before = p.said.length;
  sound.frame([1]);
  sound.cue(1, 2, 3, 4, 5, []);
  sound.button(BUTTON.MOVE);
  assert.equal(p.said.length, before);
  sound.hide(false);
  await settle();
  assert.ok(sound.playing);
});

test('a page that is hidden while the sound has stopped forgets the match too', async () => {
  const p = parts();
  const sound = new GameSound(p.of);
  await sound.load();
  sound.wake();
  await settle();
  p.ctx.state = 'interrupted'; // a phone call
  sound.hide(true);
  assert.deepEqual(p.said.at(-2), [MESSAGE.FORGET]);
});

test('while another scene loads, the numbers of the old one are not heard', async () => {
  const p = parts();
  const sound = new GameSound(p.of);
  await sound.load();
  sound.wake();
  await settle();
  assert.ok(sound.follows);
  sound.away(true);
  assert.ok(sound.playing && !sound.follows);
  assert.deepEqual(p.said.at(-1), [MESSAGE.FORGET]);
  const before = p.said.length;
  sound.frame([1]);
  sound.cue(1, 2, 3, 4, 5, []);
  assert.equal(p.said.length, before);
  sound.button(BUTTON.MOVE);
  assert.deepEqual(p.said.at(-1), [MESSAGE.BUTTON, BUTTON.MOVE]);
  sound.away(false);
  assert.ok(sound.follows);
  sound.frame([2]);
  assert.deepEqual(p.said.at(-1), [MESSAGE.FRAME, 2]);
});

test('the page and the mixer mean the same with their numbers', () => {
  const rust = readFileSync(new URL('../../audio/mixer/src/mixer.rs', import.meta.url), 'utf8');
  const numbers = (name) => {
    const [, block] = rust.match(new RegExp(`pub mod ${name} \\{([^}]*)\\}`));
    return Object.fromEntries([...block.matchAll(/pub const (\w+): u32 = (\d+);/g)].map(([, key, n]) => [key, Number(n)]));
  };
  assert.deepEqual(MESSAGE, numbers('message'));
  assert.deepEqual(BUTTON, numbers('button'));
});

test('without sound the game goes on: no code, no context, or a fault while playing', async (t) => {
  t.mock.method(console, 'warn', () => {});
  const fail = () => {
    throw new Error('no');
  };
  for (const over of [
    { load: async () => fail() },
    { context: fail },
    { node: async () => fail() },
  ]) {
    const sound = new GameSound(parts(over).of);
    await sound.load();
    sound.wake();
    await settle();
    sound.frame([1]);
    sound.button(0);
    sound.hide(true);
    assert.equal(sound.playing, false);
  }
  const p = parts();
  const sound = new GameSound(p.of);
  await sound.load();
  sound.wake();
  await settle();
  assert.ok(sound.playing);
  p.node.onprocessorerror();
  sound.frame([1]);
  assert.equal(sound.playing, false);
  assert.equal(p.ctx.state, 'closed');
});
