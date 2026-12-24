// What this browser remembers to play with others (dom/keyring.js). Signing two things
// about the same moment counts as cheating, so how far it has signed must be stored
// before it signs, whatever happens to the page in between.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { Keyring } from '../keyring.js';

// A disk that writes when it is told to.
class Disk {
  values = new Map();
  writes = 0;
  waits = null; // while set, writes wait for it
  broken = false;

  get = async (name) => this.values.get(name);
  put = async (values) => {
    this.writes++;
    await this.waits;
    if (this.broken) throw new Error('the disk is full');
    for (const [name, value] of Object.entries(values)) this.values.set(name, value);
  };
}

const WORDS = new Uint8Array([1, 2, 3]);
const RECORD = new Uint8Array([7]);

async function playing(disk = new Disk()) {
  const keyring = new Keyring(disk);
  await keyring.open();
  await keyring.keep(RECORD, true);
  return { disk, keyring };
}

test('the key stays the same, and nobody can read it', async () => {
  const { disk, keyring } = await playing();
  assert.equal(keyring.key.length, 32);
  const { privateKey, publicKey } = disk.values.get('key');
  assert.equal(privateKey.extractable, false);
  await assert.rejects(crypto.subtle.exportKey('pkcs8', privateKey));
  assert.ok(await crypto.subtle.verify('Ed25519', publicKey, await keyring.sign(null, WORDS), WORDS));
  const again = new Keyring(disk);
  await again.open();
  assert.deepEqual(again.key, keyring.key);
});

test('how far it signs is stored before it signs', async () => {
  const { disk, keyring } = await playing();
  let write;
  disk.waits = new Promise((resolve) => (write = resolve));
  let signed = false;
  const signature = keyring.sign(0, WORDS).then(() => (signed = true));
  await new Promise((resolve) => setTimeout(resolve, 50));
  assert.equal(signed, false);
  write();
  await signature;
  for (let block = 0; block < 60; block++) {
    await keyring.sign(block, WORDS);
    assert.ok(disk.values.get('signed') > block, `${block}`);
  }
  assert.ok(disk.writes < 20, `${disk.writes} writes for 60 blocks`);
});

test('what could not be stored is not signed, and is tried again', async () => {
  const { disk, keyring } = await playing();
  disk.broken = true;
  await assert.rejects(keyring.sign(3, WORDS));
  await assert.rejects(keyring.sign(3, WORDS));
  disk.broken = false;
  await keyring.sign(3, WORDS);
  assert.ok(disk.values.get('signed') > 3);
});

test('a page that is loaded again knows its match, and how far it may have signed', async () => {
  const { disk, keyring } = await playing();
  await keyring.sign(41, WORDS);
  await keyring.keep(new Uint8Array([8]), false); // the same match, with a pass
  await keyring.caught(new Uint8Array(32).fill(5));
  const again = new Keyring(disk);
  await again.open();
  assert.deepEqual(again.record, new Uint8Array([8]));
  assert.ok(again.signedBefore > 41);
  assert.deepEqual(again.cheats, [new Uint8Array(32).fill(5)]);
});

test('another match begins with nothing signed, also while something is being stored', async () => {
  const { disk, keyring } = await playing();
  let write;
  disk.waits = new Promise((resolve) => (write = resolve));
  const late = keyring.sign(500, WORDS);
  const next = keyring.keep(new Uint8Array([9]), true);
  write();
  await assert.rejects(late);
  await next;
  assert.equal(keyring.signedBefore, 0);
  assert.equal(disk.values.get('signed'), 0);
  await keyring.sign(0, WORDS);
  assert.ok(disk.values.get('signed') < 100);
});

test('it remembers the last 200 cheats', async () => {
  const { disk, keyring } = await playing();
  for (let i = 0; i < 203; i++) await keyring.caught(new Uint8Array(32).fill(i));
  assert.equal(disk.values.get('cheats').length, 200);
  assert.equal(disk.values.get('cheats')[0][0], 3);
});
