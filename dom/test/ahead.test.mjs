import { test } from 'node:test';
import assert from 'node:assert/strict';
import { Ahead, nextArenas } from '../ahead.js';
import { ARENA, HUD } from '../layout.js';
import { listScenes } from '../../tools/list-scenes.mjs';

const files = ['assets/a.glb', 'assets/b.ktx2', 'assets/c.glb', 'assets/d.glb', 'assets/e.glb'];

function stand(answer = {}) {
  const asked = [];
  let open = 0;
  let most = 0;
  const fetchFn = async (url) => {
    const name = url.slice('http://x/bundle/'.length);
    asked.push(name);
    most = Math.max(most, (open += 1));
    await new Promise((resolve) => setTimeout(resolve, 1));
    open -= 1;
    if (answer[name] === 'fails') throw new Error('no network');
    return { ok: answer[name] !== 404, json: async () => [...files], arrayBuffer: async () => new ArrayBuffer(1) };
  };
  return { asked, most: () => most, ahead: new Ahead('http://x/bundle/', fetchFn) };
}

test('the next arena is fetched once, a few files at a time', async () => {
  const { asked, most, ahead } = stand();
  await ahead.want([ARENA.NEON_MILE]);
  await ahead.want([ARENA.NEON_MILE]); // every frame asks again
  assert.deepEqual(asked, ['neon_mile.json', ...files]);
  assert.equal(most(), 3);
});

test('what fails is left alone, and the next one still comes', async () => {
  const { asked, ahead } = stand({ 'scene.json': 'fails' });
  await ahead.want([ARENA.BOARDWALK, ARENA.NEON_MILE]);
  assert.deepEqual(asked, ['scene.json', 'neon_mile.json', ...files]);
  const none = stand({ 'neon_mile.json': 404 });
  await none.ahead.want([ARENA.NEON_MILE]);
  assert.deepEqual(none.asked, ['neon_mile.json']);
  await none.ahead.want([ARENA.PROVING]); // has no name on the page
  assert.equal(none.asked.length, 1);
});

test('which arena may be next', () => {
  const hud = new Float32Array(254);
  hud[HUD.NEXT_ARENA] = ARENA.NEON_MILE;
  assert.deepEqual(nextArenas(hud, false), [ARENA.NEON_MILE]);
  hud[HUD.NEXT_ARENA] = -1;
  assert.deepEqual(nextArenas(hud, false), []);
  assert.deepEqual(nextArenas(hud, true), [ARENA.BOARDWALK, ARENA.NEON_MILE]);
});

test("a scene's list has what the first scene didn't bring", () => {
  const scenes = {
    'scene.toml': '[assets.aa] [assets.bb] folder = "assets/materials/sea"',
    'neon_mile.toml': '[assets.bb] [assets.cc] folder = "assets/materials/sea" folder = "assets/materials/seaside"',
  };
  const all = ['assets/aa.glb', 'assets/cc.ktx2', 'assets/bb.glb', 'assets/materials/sea/material.wgsl', 'assets/materials/seaside/material.wgsl', 'assets/zz.glb'];
  assert.deepEqual(listScenes(scenes, all), {
    'scene.toml': [],
    'neon_mile.toml': ['neon_mile.toml', 'assets/cc.ktx2', 'assets/materials/seaside/material.wgsl'],
  });
});
