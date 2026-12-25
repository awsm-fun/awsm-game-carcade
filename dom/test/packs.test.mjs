// The scenes' files in packs (tools/pack-scenes.mjs): every file a scene needs is where its
// table says, what scenes share is there once, and the page knows what to download ahead.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { test } from 'node:test';
import { fileURLToPath } from 'node:url';
import { packScenes } from '../../tools/pack-scenes.mjs';
import { packSizes } from '../../renderer/web/early.js';

const scenes = {
  'scene.toml': '[environment.stream]\nskybox = ["sky1"]\n\n[assets.aa]\n[assets.bb]\nfolder = "assets/materials/sea"\n',
  'neon_mile.toml': '[environment.stream]\nskybox = ["sky2"]\n\n[assets.bb]\n[assets.cc]\nfolder = "assets/materials/sea"\nfolder = "assets/materials/seaside"\n',
};
const contents = {
  'assets/aa.glb': 'only the first',
  'assets/bb.glb': 'both of them',
  'assets/cc.ktx2': 'only the second one',
  'assets/materials/sea/material.wgsl': 'the sea',
  'assets/materials/seaside/material.wgsl': 'the seaside',
  'assets/sky1.ktx2': 'a sharp sky',
  'assets/sky2.ktx2': 'another sharp sky',
  'assets/zz.glb': 'nobody needs this',
};
const packed = packScenes(scenes, Object.fromEntries(Object.entries(contents).map(([file, text]) => [file, text.length])));

test('what scenes share is in the first pack, the rest in a pack of its own', () => {
  assert.deepEqual(packed.packs, {
    'assets/pack-0.bin': ['assets/bb.glb', 'assets/materials/sea/material.wgsl'],
    'assets/pack-1.bin': ['assets/aa.glb'],
    'assets/neon_mile.bin': ['assets/cc.ktx2', 'assets/materials/seaside/material.wgsl'],
  });
});

test("a scene's list has what the first scene didn't bring", () => {
  assert.deepEqual(packed.lists, {
    'scene.toml': [],
    'neon_mile.toml': ['neon_mile.toml', 'assets/neon_mile.bin', 'assets/sky2.ktx2'],
  });
});

test("every file is where its scene's table says, and nothing else is left lying around", () => {
  const folder = mkdtempSync(path.join(tmpdir(), 'packs-'));
  try {
    for (const [file, text] of Object.entries({ ...scenes, ...contents })) {
      mkdirSync(path.dirname(path.join(folder, file)), { recursive: true });
      writeFileSync(path.join(folder, file), text);
    }
    execFileSync(process.execPath, [fileURLToPath(new URL('../../tools/pack-scenes.mjs', import.meta.url)), folder]);
    const wanted = {
      'scene.toml': ['pack-1.bin', ['assets/aa.glb', 'assets/bb.glb', 'assets/materials/sea/material.wgsl']],
      'neon_mile.toml': ['neon_mile.bin', ['assets/bb.glb', 'assets/cc.ktx2', 'assets/materials/sea/material.wgsl', 'assets/materials/seaside/material.wgsl']],
    };
    for (const [scene, [own, files]] of Object.entries(wanted)) {
      const text = readFileSync(path.join(folder, scene), 'utf8');
      assert.ok(text.startsWith(scenes[scene].trimEnd()));
      const packs = ['pack-0.bin', own].map((name) => readFileSync(path.join(folder, 'assets', name)));
      assert.deepEqual(packSizes(text), packs.map((pack) => pack.length));
      const places = [...text.matchAll(/^"(.+)" = \[(\d+), (\d+), (\d+)\]$/gm)];
      assert.deepEqual(places.map(([, file]) => file).sort(), files);
      for (const [, file, pack, at, size] of places) {
        assert.equal(packs[pack].subarray(+at, +at + +size).toString(), contents[file]);
        assert.ok(!existsSync(path.join(folder, file)), `${file} is still there`);
      }
    }
    assert.ok(existsSync(path.join(folder, 'assets/sky1.ktx2')) && existsSync(path.join(folder, 'assets/sky2.ktx2')));
  } finally {
    rmSync(folder, { recursive: true });
  }
});
