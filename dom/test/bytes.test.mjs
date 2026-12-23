// The page's end of the byte rings (dom/runtime/bridge.js, ByteRing). The C end
// has the same tests in app/tests/runtime/test_bridge.c.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { Bridge, ByteRing, LAYOUT } from '../runtime/bridge.js';

const { bytes: BYTES, message: MESSAGE, size: SIZE } = LAYOUT;
const CAPACITY = 256 * 1024;
const BEFORE = 1024; // memory around the ring, which must stay as it is
const AFTER = 1024;

function ring({ start = 0 } = {}) {
  const memory = new SharedArrayBuffer(BEFORE + SIZE.bytes + CAPACITY + AFTER);
  const all = new Uint8Array(memory).fill(0xaa);
  const words = new Uint32Array(memory, BEFORE, SIZE.bytes / 4).fill(0);
  words[BYTES.capacity / 4] = CAPACITY;
  words[BYTES.head / 4] = words[BYTES.tail / 4] = start;
  const data = new Uint8Array(memory, BEFORE + SIZE.bytes, CAPACITY).fill(0);
  const outside = () =>
    all.subarray(0, BEFORE).every((b) => b === 0xaa) && all.subarray(BEFORE + SIZE.bytes + CAPACITY).every((b) => b === 0xaa);
  return { ring: new ByteRing(memory, BEFORE, SIZE.bytes, SIZE.bytes + CAPACITY), words, data, outside, memory };
}
const filled = (length, seed) => Uint8Array.from({ length }, (_, i) => seed * 31 + i * 7);

test('messages of every length come out whole and in order', () => {
  const { ring: r, words, outside } = ring({ start: 2 ** 32 - 3 * CAPACITY }); // the counters wrap on the way
  let next = 0;
  const lengthOf = (i) => (i < 40 ? i : i === 40 ? MESSAGE.max : (i * 7919) % 1101);
  for (let i = 0; i < 3000; i++) {
    assert.ok(r.write(i, i ^ 5, ~i >>> 0, filled(lengthOf(i), i)));
    if (i % 10 !== 9) continue;
    r.read((type, a, b, bytes) => {
      assert.deepEqual([type, a, b, bytes.length], [next, next ^ 5, ~next >>> 0, lengthOf(next)]);
      assert.deepEqual(new Uint8Array(bytes), filled(lengthOf(next), next));
      next++;
    });
  }
  assert.equal(next, 3000);
  assert.ok(words[BYTES.head / 4] < 2 ** 31);
  assert.deepEqual([r.dropped, r.broken, outside()], [0, 0, true]);
});

test('a flood of packets leaves room for answers', () => {
  const { ring: r } = ring();
  const packet = filled(1000, 1);
  let packets = 0;
  while (r.write(1, 0, 0, packet, true)) packets++;
  assert.ok(packets * 1016 > CAPACITY - BYTES.kept - 1016);
  assert.equal(r.dropped, 1);
  let answers = 0;
  while (r.write(2, 0, 0, filled(64, 2))) answers++;
  assert.ok(answers >= Math.floor(BYTES.kept / 80));
  const seen = [0, 0, 0];
  r.read((type) => seen[type]++);
  assert.deepEqual(seen, [0, packets, answers]);
  assert.equal(r.write(1, 0, 0, new Uint8Array(MESSAGE.max + 1)), false);
});

test('lengths and counters that make no sense lead nowhere', () => {
  const cases = [
    [0, 16, 4], // tail, bytes waiting, the length it claims
    [0, 64, 2 ** 32 - 1],
    [0, 64, 2 ** 32 - 16],
    [0, CAPACITY, MESSAGE.max + 1],
    [0, CAPACITY + 4, 8],
    [0, 2 ** 32 - 4, 8],
    [0, 8, 0],
    [0, 30, 4],
    [2, 64, 4],
    [CAPACITY - 4, 16, 1],
  ];
  for (const [tail, waiting, length] of cases) {
    const { ring: r, words, data, outside } = ring({ start: tail });
    for (let i = 0; i < 4; i++) data[tail + i] = length / 2 ** (8 * i);
    words[BYTES.head / 4] = tail + waiting;
    r.read(() => assert.fail(`read a message: ${[tail, waiting, length]}`));
    assert.deepEqual([r.broken, words[BYTES.tail / 4]], [1, words[BYTES.head / 4]]);
    words[BYTES.head / 4] = words[BYTES.tail / 4] = 0;
    assert.ok(r.write(7, 0, 0, filled(5, 1)));
    let got = 0;
    r.read((type) => (got = type));
    assert.deepEqual([got, outside()], [7, true]);
  }
  const { ring: r, words, outside } = ring();
  words[BYTES.tail / 4] = 4; // the reader claims to be ahead
  assert.equal(r.write(1, 0, 0, filled(5, 1)), false);
  assert.ok(outside());
});

test('a ring that reaches out of the block is refused', () => {
  const { memory, words } = ring();
  assert.throws(() => new ByteRing(memory, BEFORE, SIZE.bytes, CAPACITY));
  words[BYTES.capacity / 4] = 3 * 1024;
  assert.throws(() => new ByteRing(memory, BEFORE, SIZE.bytes, SIZE.bytes + CAPACITY));
});

// A block with little in it but the header and the rings.
function bridge() {
  const { header: HEADER, handshake, ring: RING } = LAYOUT;
  const at = 1024;
  const memory = new SharedArrayBuffer(1024 * 1024);
  const u32 = new Uint32Array(memory, at);
  const set = (offset, value) => (u32[offset / 4] = value);
  set(HEADER.magic, handshake.magic);
  set(HEADER.version, handshake.version);
  set(HEADER.total_size, memory.byteLength - at);
  set(HEADER.header_size, 4096);
  set(HEADER.ring_header_size, SIZE.ring);
  set(HEADER.record_size, SIZE.record);
  set(HEADER.bytes_header_size, SIZE.bytes);
  for (let which = 0; which < 4; which++) {
    const offset = 8192 + which * 1024;
    set(HEADER.ring_offset + 4 * which, offset);
    set(offset + RING.capacity, 4);
  }
  for (let which = 0; which < 2; which++) {
    const offset = 65536 + which * (SIZE.bytes + CAPACITY);
    set(HEADER.bytes_offset + 4 * which, offset);
    set(offset + BYTES.capacity, CAPACITY);
  }
  return { bridge: new Bridge(memory, at), wake: new Int32Array(memory, at + HEADER.wake, 1) };
}

test('a message wakes the sleeping app', async () => {
  const { bridge: b, wake } = bridge();
  const asleep = Atomics.waitAsync(wake, 0, 0, 5000);
  assert.ok(asleep.async);
  assert.equal(b.sendMessage(2, 1, 0, filled(100, 1), true), true);
  assert.equal(await asleep.value, 'ok');
  assert.equal(Atomics.load(wake, 0), 1);
  // One that doesn't fit wakes nobody.
  assert.equal(b.sendMessage(2, 1, 0, new Uint8Array(MESSAGE.max + 1)), false);
  assert.equal(Atomics.load(wake, 0), 1);
  assert.deepEqual(b.lostMessages, { dropped: 1, broken: 0 });
});
