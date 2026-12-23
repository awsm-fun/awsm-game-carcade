#!/usr/bin/env node
// lab-test.mjs — runs the reference prototype's own tests (docs/reference/car-combat)
// without its page: the baseline the port has to match.
//
//   node tools/lab-test.mjs            everything, in parallel
//   node tools/lab-test.mjs <part>     one part: match, lobby, or a protection to switch off

import { spawn } from 'node:child_process';
import { createRequire } from 'node:module';
import { fileURLToPath } from 'node:url';

const require = createRequire(import.meta.url);
const Lab = require('../docs/reference/car-combat/public/engine.js');
const Hall = require('../docs/reference/car-combat/public/lobby-sim.js');

// Which match tests must fail with each protection off (measured 2026-12-23).
// A port that has the same switches should break the same tests.
const WITHOUT = {
  sign: 'history forge',
  fair: 'censor gang',
  vote: 'cutoff switch sleep history censor twoblocks liar gang',
  again: 'loss burst halves evening phones switch twoblocks',
  repair: 'glitch maths',
};

function lobby(test) {
  const evening = new Hall.Evening(test, { seed: test.seed });
  while (evening.now < evening.len) evening.tickOnce();
  return evening.judge();
}

function report(name, tests, runTest) {
  const failed = [];
  for (const test of tests) {
    const result = runTest(test);
    if (result.ok) continue;
    failed.push(test.id);
    for (const c of result.checks.filter((c) => !c.ok)) console.log(`  ${test.id}: ${c.name}: ${c.val}`);
  }
  console.log(`${name}: ${tests.length - failed.length} of ${tests.length} pass`);
  return failed.length === 0;
}

function part(name) {
  if (name === 'match') return report('match tests', Lab.TESTS, (t) => Lab.runAll(t));
  if (name === 'lobby') return report('lobby tests', Hall.TESTS, lobby);
  if (!(name in WITHOUT)) throw new Error(`unknown part: ${name}`);
  const failed = Lab.TESTS.filter((t) => !Lab.runAll(t, { off: name }).ok).map((t) => t.id).join(' ');
  const ok = failed === WITHOUT[name];
  console.log(`without "${name}": ${ok ? 'the expected tests fail' : 'MISMATCH'} (${failed})`);
  if (!ok) console.log(`  expected: ${WITHOUT[name]}`);
  return ok;
}

if (process.argv[2]) {
  process.exitCode = part(process.argv[2]) ? 0 : 1;
} else {
  const codes = await Promise.all(
    ['match', 'lobby', ...Object.keys(WITHOUT)].map(
      (name) =>
        new Promise((resolve) => {
          const child = spawn(process.execPath, [fileURLToPath(import.meta.url), name], { stdio: 'inherit' });
          child.on('close', resolve);
        }),
    ),
  );
  process.exitCode = codes.every((code) => code === 0) ? 0 : 1;
}
