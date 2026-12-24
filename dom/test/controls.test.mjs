// Which key does what, driving with two thumbs, and what is felt in the hands.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { KEY_CODES, Keys, PAD_BUTTONS } from '../keys.js';
import { CUE, EVENT, HUD, PHASE, SCREEN } from '../layout.js';
import { Lessons } from '../lessons.js';
import { feel } from '../rumble.js';
import { KEY } from '../runtime/bridge.js';
import { thumb } from '../touch.js';

function storage(start = {}) {
  const kept = new Map(Object.entries(start));
  return { get: (key) => kept.get(key) ?? null, set: (key, text) => kept.set(key, text), kept };
}

test('a new key counts at once, and is remembered', () => {
  const s = storage();
  const keys = new Keys(s);
  assert.equal(KEY_CODES.KeyE, KEY.HOP);
  assert.equal(keys.choose('hop', 'key', 'KeyX'), true);
  assert.equal(KEY_CODES.KeyX, KEY.HOP);
  assert.equal(KEY_CODES.KeyE, undefined);
  assert.equal(keys.key('hop'), 'X');
  assert.equal(new Keys(s).key('hop'), 'X');
  keys.reset();
  assert.equal(KEY_CODES.KeyE, KEY.HOP);
  assert.equal(new Keys(s).key('hop'), 'E');
});

test('a key that was taken is swapped, so nothing is left without one', () => {
  const keys = new Keys(storage());
  keys.choose('hop', 'key', 'KeyQ');
  assert.equal(KEY_CODES.KeyQ, KEY.HOP);
  assert.equal(KEY_CODES.KeyE, KEY.PARRY);
  keys.choose('hop', 'pad', 4);
  assert.equal(PAD_BUTTONS[4], KEY.HOP);
  assert.equal(PAD_BUTTONS[0], KEY.PARRY);
});

test('an arrow key can be given away, and drives again afterwards', () => {
  const keys = new Keys(storage());
  keys.choose('horn', 'key', 'ArrowUp');
  assert.equal(KEY_CODES.ArrowUp, KEY.HORN);
  assert.equal(KEY_CODES.KeyW, KEY.FORWARD);
  keys.reset();
  assert.equal(KEY_CODES.ArrowUp, KEY.FORWARD);
});

test('pause, fullscreen and the browser keep their keys', () => {
  const keys = new Keys(storage());
  for (const code of ['Escape', 'KeyP', 'KeyF', 'Tab', 'F5', 'ControlLeft', 'MetaRight', 'CapsLock', '']) {
    assert.equal(keys.choose('hop', 'key', code), false, code);
  }
  assert.equal(keys.choose('hop', 'pad', 9), false);
  assert.equal(KEY_CODES.Escape, KEY.PAUSE);
  assert.equal(KEY_CODES.KeyE, KEY.HOP);
});

test('nonsense in the storage changes nothing', () => {
  for (const text of ['{', '7', 'null', '[]', '{"hop":7}', '{"hop":{"key":"Escape","pad":9}}', '{"hop":{"key":5,"pad":"x"}}']) {
    const keys = new Keys(storage({ keys: text }));
    assert.equal(keys.key('hop'), 'E', text);
    assert.equal(keys.pad('hop'), 'A', text);
  }
});

test('a thumb steers, and the car drives by itself until it is pulled down', () => {
  assert.deepEqual(thumb(0, 0), { steer: 0, drive: 1 });
  assert.equal(thumb(500, 0).steer, 1);
  assert.equal(thumb(-500, 0).steer, -1);
  assert.ok(thumb(20, 0).steer > 0 && thumb(20, 0).steer < 20 / 56); // fine near the middle
  assert.equal(thumb(0, 50).drive, -1);
  assert.equal(thumb(90, 40).drive, 1); // slipped a little in a turn
  assert.equal(thumb(0, -50).drive, 1);
});

test('only what happens to my car is felt', () => {
  const more = (car, other) => {
    const list = [];
    list[CUE.CAR] = car;
    list[CUE.OTHER] = other;
    return list;
  };
  assert.ok(feel(EVENT.HURT, 20, more(1, 0), 1).strong > 0);
  assert.equal(feel(EVENT.HURT, 20, more(0, 1), 1), null);
  assert.equal(feel(EVENT.HURT, 1, more(1, 0), 1), null); // a bullet's scratch
  assert.ok(feel(EVENT.WRECK, 0, more(1, 0), 1).ms > feel(EVENT.WRECK, 0, more(0, 1), 1).ms);
});

test('a lesson names the key you chose, the button you hold, or the thumb', () => {
  const keys = new Keys(storage());
  keys.choose('left', 'key', 'KeyZ');
  const first = (inputs) => {
    const lessons = new Lessons(storage(), inputs);
    const hud = new Float32Array(126);
    hud[HUD.SCREEN] = SCREEN.PLAY;
    hud[HUD.PHASE] = PHASE.PLAY;
    let text = '';
    for (let i = 0; i < 40; i++) text = lessons.update(hud, 0.1);
    return text;
  };
  assert.equal(first((id) => ({ pad: false, name: keys.key(id) })), 'W to drive, Z and D to steer');
  assert.match(first((id) => ({ pad: true, name: keys.pad(id) })), /trigger/);
  assert.match(first(() => null), /thumb/);
});
