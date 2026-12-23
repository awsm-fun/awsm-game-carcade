// The sound's side of the page: when it starts, and that the game runs on without it.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { GameSound, MESSAGE } from '../audio.js';

function parts(over = {}) {
  const said = [];
  const ctx = {
    state: 'suspended',
    destination: {},
    resume: async () => void (ctx.state = 'running'),
    suspend: async () => void (ctx.state = 'suspended'),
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
  const before = p.said.length;
  sound.frame([1]);
  assert.equal(p.said.length, before);
  sound.hide(false);
  await settle();
  assert.ok(sound.playing);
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
