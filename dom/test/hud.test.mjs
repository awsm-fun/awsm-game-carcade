import assert from 'node:assert/strict';
import { test } from 'node:test';
import { ARENA } from '../layout.js';
import { BOSSES, boltLine, howLine, Stuck } from '../hud.js';

test('whoever gets nowhere with a boss gets a hint, also after a countdown', () => {
  const stuck = new Stuck();
  for (let left = 3; left >= 0; left -= 0.5) assert.equal(stuck.after(false, left, 0), false);
  const shown = [];
  for (let left = 120; left > 0; left -= 1) shown.push(stuck.after(true, left, left > 60 ? 0 : 1));
  const first = 120 - shown.indexOf(true);
  assert.ok(first < 100 && first > 85, `at ${first}`);
  // A hit takes it away, for as long again.
  assert.equal(shown[120 - 60], false);
  assert.equal(shown[120 - 50], false);
  assert.equal(shown.at(-1), true);
});

test('whoever the lightning is on hears what to do while there is time', () => {
  assert.equal(boltLine(0), '');
  assert.equal(boltLine(2.6), 'Lightning in 3: get down');
  assert.equal(boltLine(0.6), 'Lightning in 1: get down');
  assert.equal(boltLine(0.4), 'Hold on');
});

test('one falls into the deep, but into the mud at the airfield', () => {
  const falls = [...Array(40).keys()].filter((by) => howLine(by, ARENA.BOARDWALK) !== howLine(by, ARENA.GLADEPORT));
  assert.equal(falls.length, 1);
  assert.equal(howLine(falls[0], ARENA.DRYDOCK), 'into the deep');
  assert.equal(howLine(falls[0], ARENA.GLADEPORT), 'into the mud');
});

test('every boss has a name, a hint, and words for each hit', () => {
  assert.equal(BOSSES.length, 4); // SIM_BOSS_*
  for (const boss of BOSSES.slice(1)) {
    for (const word of ['name', 'small', 'hit', 'beaten', 'hint']) assert.ok(boss[word], `${boss.name}: ${word}`);
    assert.equal(boss.times, 3); // BOSS_LIVES
  }
});
