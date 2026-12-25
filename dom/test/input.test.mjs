// What the page makes of keys and gamepads (dom/runtime/held.js, gamepad.js).
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { Gamepads, readSticks, stick } from '../runtime/gamepad.js';
import { DRIVING, KEY_CODES, Keys } from '../keys.js';
import { KEY } from '../runtime/bridge.js';
import { Held, KeysDown } from '../runtime/held.js';

const recorder = () => {
  const log = [];
  const held = new Held((action, down) => void log.push(`${action}${down ? '+' : '-'}`));
  return { log, held };
};
const pad = ({ axes = [0, 0, 0, 0], down = [], values = {} } = {}) => ({
  connected: true,
  mapping: 'standard',
  axes,
  buttons: Array.from({ length: 17 }, (_, i) => ({ pressed: down.includes(i), value: values[i] ?? 0 })),
});

test('two keys for one thing: it ends when the last one lets go', () => {
  const { log, held } = recorder();
  held.press('go', 'KeyW');
  held.press('go', 'KeyW'); // a held key repeats
  held.press('go', 'ArrowUp');
  held.release('go', 'KeyW');
  assert.deepEqual(log, ['go+']);
  held.release('go', 'ArrowUp');
  held.release('go', 'ArrowUp');
  assert.deepEqual(log, ['go+', 'go-']);
});

test('a key held while the game loads counts from its next repeat', () => {
  let listening = false;
  const log = [];
  const held = new Held((action, down) => (listening ? void log.push([action, down]) : false));
  held.press('go', 'KeyW');
  listening = true;
  held.press('go', 'KeyW');
  assert.deepEqual(log, [['go', true]]);
});

test('the gas held since the menu counts when the match appears, whatever was pressed after it', () => {
  new Keys({ get: () => null, set: () => {} }); // fills KEY_CODES
  const { log, held } = recorder();
  const keys = new KeysDown();
  for (const code of ['KeyW', 'Space', 'Escape', 'KeyD', 'KeyJ']) keys.down({ code, key: code });
  keys.up({ code: 'KeyD' });
  keys.press(held, KEY_CODES, DRIVING);
  assert.deepEqual(log, [`${KEY.FORWARD}+`], 'and nothing that pressed a button in the menu');
  keys.press(held, KEY_CODES, DRIVING);
  held.release(KEY.FORWARD, 'KeyW');
  assert.deepEqual(log, [`${KEY.FORWARD}+`, `${KEY.FORWARD}-`]);
});

test('a key whose end nobody hears of does not drive for ever', () => {
  new Keys({ get: () => null, set: () => {} });
  const { log, held } = recorder();
  const keys = new KeysDown();
  keys.down({ code: 'KeyW', key: 'w' });
  keys.down({ code: 'MetaLeft', key: 'Meta', metaKey: true });
  keys.press(held, KEY_CODES, DRIVING);
  keys.down({ code: 'KeyW', key: 'w' });
  keys.clear(); // the window lost the focus
  keys.press(held, KEY_CODES, DRIVING);
  assert.deepEqual(log, []);
});

test('losing the focus lets go of everything', () => {
  const { log, held } = recorder();
  held.press('go', 'KeyW');
  held.press('left', 'KeyA');
  held.releaseAll();
  assert.deepEqual(log, ['go+', 'left+', 'go-', 'left-']);
});

test('sticks rest at zero and reach the end', () => {
  assert.equal(stick(0.1), 0);
  assert.equal(stick(NaN), 0);
  assert.equal(stick(1), 1);
  assert.equal(stick(-1), -1);
  const s = readSticks(pad({ axes: [-1, 0, 0, 0], values: { 7: 1, 6: 0.25 } }));
  assert.equal(s.steer, -1);
  assert.equal(s.drive, 0.75);
});

test('a gamepad reports changes only, and lets go when it is unplugged', () => {
  const { log, held } = recorder();
  const sent = [];
  const pads = new Gamepads({ held, buttons: { 0: 'hop' }, send: (s) => void sent.push(s.drive) });
  pads.poll([null, pad({ down: [0], values: { 7: 1 } })], 0);
  pads.poll([null, pad({ down: [0], values: { 7: 1 } })], 16);
  assert.deepEqual(sent, [1]);
  pads.poll([null], 32);
  assert.deepEqual(sent, [1, 0]);
  assert.deepEqual(log, ['hop+', 'hop-']);
});

test('one button, tapped or held', () => {
  const { log, held } = recorder();
  const pads = new Gamepads({ held, buttons: {}, hold: { 11: { tap: 'camera', hold: 'back' } }, send: () => {} });
  const down = pad({ down: [11] });
  pads.poll([down], 0);
  pads.poll([pad()], 100);
  pads.poll([pad()], 116);
  assert.deepEqual(log, ['camera+', 'camera-']);
  log.length = 0;
  pads.poll([down], 1000);
  pads.poll([down], 1300);
  pads.poll([pad()], 1400);
  assert.deepEqual(log, ['back+', 'back-']);
});
