// What the screens get to see of a match with others (dom/online.js).
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { NAME_BYTES, Online, codeOf, shortName } from '../online.js';

const CODE = '0123456789abcdef0123456789abcdef';

function storage() {
  const kept = new Map();
  return { get: (key) => kept.get(key) ?? null, set: (key, text) => kept.set(key, text) };
}

test('an invite link is recognized, and nothing else is', () => {
  assert.equal(codeOf(`https://example.com/game/index.html#join-${CODE}`), CODE);
  assert.equal(codeOf(` ${CODE}\n`), CODE);
  for (const wrong of ['', '#join-', `#join-${CODE}0`, `#join-${CODE.slice(1)}`, `x${CODE}`, null]) {
    assert.equal(codeOf(wrong), null, String(wrong));
  }
});

test('an invite link leads to this page, whatever is in its address', () => {
  const online = new Online(storage(), `https://example.com/game/index.html?x=1#join-${CODE}`);
  assert.equal(codeOf(online.invited), CODE);
  online.invite();
  assert.match(online.state.invite, /^https:\/\/example\.com\/game\/index\.html#join-[0-9a-f]{32}$/);
  assert.notEqual(codeOf(online.state.invite), CODE);
  const friend = new Online(storage(), 'https://example.com/game/index.html');
  assert.equal(friend.invited, null);
  friend.join(online.state.invite);
  assert.equal(friend.state.invite, online.state.invite);
});

test('again looks the same way as before: for strangers, or for the same friends', () => {
  const online = new Online(storage(), 'https://example.com/');
  online.find();
  online.again();
  assert.deepEqual([online.state.stage, online.state.friends, online.state.invite], ['waiting', false, null]);
  online.join(CODE);
  const { invite } = online.state;
  online.again();
  assert.deepEqual([online.state.friends, online.state.invite], [true, invite]);
  online.leave();
  assert.deepEqual([online.state.stage, online.state.friends, online.state.invite], ['offline', false, null]);
});

test('every change is a new object, told to whoever listens', () => {
  const online = new Online(storage(), 'https://example.com/');
  const seen = [];
  const stop = online.onChange((state) => seen.push(state));
  online.join('nonsense');
  assert.equal(seen.at(-1).error, 'That is not an invite link.');
  online.find();
  assert.deepEqual(seen.map((state) => [state.stage, state.error === null]), [['offline', true], ['offline', false], ['waiting', true]]);
  assert.throws(() => (online.state.stage = 'over'), TypeError);
  stop();
  online.leave();
  assert.equal(seen.length, 3);
});

test('a name fits, and no letter of it is cut in half', () => {
  assert.equal(shortName('  Dusty \n Den '), 'Dusty Den');
  const long = shortName('🚗'.repeat(20));
  assert.equal(long, '🚗'.repeat(NAME_BYTES / 4));
  assert.equal(shortName(`a${'🚗'.repeat(20)}`), `a${'🚗'.repeat(7)}`);
  const online = new Online(storage(), 'https://example.com/');
  online.name = 'x'.repeat(50);
  assert.equal(online.name.length, NAME_BYTES);
});
