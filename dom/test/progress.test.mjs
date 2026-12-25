import assert from 'node:assert/strict';
import { test } from 'node:test';
import { shareAfter, shareOfBytes } from '../runtime/progress.js';

test('the loading bar only ever goes forward, and is full at the end', () => {
  const lines = [
    'main thread booting',
    'Fetching assets 0/262…',
    'Fetching assets 131/262…',
    'Fetching assets 262/262…',
    'Fetching textures 17/17…',
    'Building materials 451/451…',
    'Uploading meshes 451/451…',
    'Uploading meshes 0/451…', // it counts them twice
    'Uploading textures 0/0…',
    'Compiling pipelines (114)…',
    'starting render loop…',
    'first frames rendered — ready',
  ];
  const shares = [];
  for (const line of lines) shares.push(shareAfter(line, shares.at(-1) ?? 0));
  for (let i = 1; i < shares.length; i++) assert.ok(shares[i] >= shares[i - 1], `${lines[i]}: ${shares[i]}`);
  assert.equal(shares[0], 0);
  assert.ok(shares[2] > shares[1] && shares[3] > shares[2]);
  assert.ok(shares.at(-2) < 1);
  assert.equal(shares.at(-1), 1);
});

test("the files' bytes move the bar between the same two places as their number", () => {
  const start = shareAfter('Fetching assets 0/2…', 0);
  const end = shareAfter('Fetching assets 2/2…', 0);
  assert.equal(shareOfBytes(0, 100, 0), start);
  assert.equal(shareOfBytes(100, 100, 0), end);
  assert.ok(shareOfBytes(50, 100, 0) > start && shareOfBytes(50, 100, 0) < end);
  assert.equal(shareOfBytes(10, 100, 0.9), 0.9);
  assert.equal(shareOfBytes(0, 0, 0.2), 0.2);
});
