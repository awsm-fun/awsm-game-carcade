// What the page keeps and works out by itself: settings, high scores, lessons
// and the order in the table.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { bestText, carried, clockText, JACKPOTS, reel, specialOf, standings } from '../hud.js';
import { ARENA, CAR, CUE, EVENT, HUD, MENU, PHASE, PICKUP, SCREEN } from '../layout.js';
import { Lessons } from '../lessons.js';
import { addScore, readScores } from '../scores.js';
import { ARENAS, GameSettings } from '../settings.js';

const named = (id) => ({ pad: false, name: id });

function storage(start = {}) {
  const kept = new Map(Object.entries(start));
  return { get: (key) => kept.get(key) ?? null, set: (key, text) => kept.set(key, text), kept };
}

test('high scores: the best eight, the older one first when equal', () => {
  const s = storage();
  for (const score of [100, 300, 200, 300, 50, 60, 70, 80, 90]) addScore(s, 'ABC', score);
  const list = readScores(s);
  assert.deepEqual(list.map((e) => e.score), [300, 300, 200, 100, 90, 80, 70, 60]);
  assert.ok(list[0].id < list[1].id);
});

test('a broken high score list is an empty one, and a broken line is left out', () => {
  assert.deepEqual(readScores(storage({ scores: '{not json' })), []);
  assert.deepEqual(readScores(storage({ scores: '7' })), []);
  const mixed = JSON.stringify([null, { name: '<b>', score: 9 }, { name: 'OK1', score: 'x' }, { name: 'OK2', score: 5 }]);
  assert.deepEqual(readScores(storage({ scores: mixed })).map((e) => e.name), ['OK2']);
});

test('helping with a wreck is not called a wreck', () => {
  assert.equal(bestText(100, 1), 'One wreck worth 100');
  assert.equal(bestText(400, 3), '3 wrecks in a row, +400');
  assert.equal(bestText(40, 0), 'Helped with a wreck, +40');
});

test('what you carry has the order of the keys, and a remote that is out says so', () => {
  const hud = new Float32Array(126);
  assert.deepEqual(carried(hud), []);
  hud[HUD.AMMO + PICKUP.ZAPPER] = 2;
  hud[HUD.AMMO + PICKUP.SEEKER] = 1;
  assert.deepEqual(carried(hud).map((held) => held.weapon), [PICKUP.SEEKER, PICKUP.ZAPPER]);
  hud[HUD.AMMO + PICKUP.REMOTE] = -1;
  assert.deepEqual(carried(hud).at(-1), { weapon: PICKUP.REMOTE, count: 0, out: true });
});

test('every reel stops at the result, and the three are not in step', () => {
  for (let result = 1; result < JACKPOTS.length; result++) {
    const reels = [0, 1, 2].map((nth) => reel(result, nth));
    for (const pictures of reels) {
      assert.equal(pictures.at(-1), result);
      assert.ok(pictures.every((kind) => JACKPOTS[kind]));
    }
    assert.notDeepEqual(reels[0], reels[1]);
  }
});

test('settings are remembered, told to the game, and survive nonsense', () => {
  const s = storage();
  const sent = [];
  const settings = new GameSettings(s, (action, value) => sent.push([action, value]));
  settings.set('shake', 50);
  assert.deepEqual(sent.at(-1), [MENU.SHAKE, 50]);
  settings.set('car', 2);
  assert.ok(sent.some(([action, value]) => action === MENU.CAR && value === 2));
  assert.equal(new GameSettings(s, () => {}).get('car'), 2);
  for (const [name, action, value] of [['distance', MENU.DISTANCE, 140], ['height', MENU.HEIGHT, 80], ['steady', MENU.STEADY, 1], ['reversed', MENU.REVERSED, 1]]) {
    settings.set(name, value);
    assert.ok(sent.some(([a, v]) => a === action && v === value), name);
    assert.equal(new GameSettings(s, () => {}).get(name), value);
  }
  settings.set('calm', 1); // less motion: no shake at all, whatever its setting
  assert.deepEqual(sent.at(-1), [MENU.SHAKE, 0]);
  assert.equal(new GameSettings(s, () => {}).get('shake'), 50);
  assert.equal(new GameSettings(storage({ game_settings: 'null' }), () => {}).get('shake'), 100);
  assert.equal(new GameSettings(storage({ game_settings: '{"shake":"lots"}' }), () => {}).get('shake'), 100);
  assert.equal(new GameSettings(storage(), () => {}, true).get('calm'), 1);
});

test('the sound is told its volumes, at the start and with every change', () => {
  const heard = [];
  const s = storage({ game_settings: '{"engines":40}' });
  const settings = new GameSettings(s, () => {}, false, (...volumes) => heard.push(volumes));
  settings.apply();
  assert.deepEqual(heard.at(-1), [0.8, 1, 0.4, 1]);
  settings.set('volume', 0);
  assert.deepEqual(heard.at(-1), [0, 1, 0.4, 1]);
});

test('the arena is remembered and told to the game, and one that is gone is forgotten', () => {
  const s = storage({ game_settings: '{"arena":77}' });
  const sent = new Map();
  const settings = new GameSettings(s, (action, value) => sent.set(action, value));
  assert.equal(settings.get('arena'), ARENAS[0].id);
  settings.apply();
  assert.equal(sent.get(MENU.ARENA), ARENAS[0].id);
  assert.equal(ARENAS[0].scene, 'scene'); // what the page loads first
  settings.set('arena', ARENA.NEON_MILE);
  assert.equal(sent.get(MENU.ARENA), ARENA.NEON_MILE);
  assert.equal(new GameSettings(s, () => {}).get('arena'), ARENA.NEON_MILE);
  assert.equal(new Set(ARENAS.map((a) => a.scene)).size, ARENAS.length);
});

test('a lesson comes until it is done, and never again', () => {
  const s = storage();
  const hud = new Float32Array(126);
  hud[HUD.SCREEN] = SCREEN.PLAY;
  hud[HUD.PHASE] = PHASE.PLAY;
  hud[HUD.WEAPON] = -1;
  const lessons = new Lessons(s, named);
  const line = () => {
    let text = '';
    for (let i = 0; i < 40; i++) text = lessons.update(hud, 0.1);
    return text;
  };
  assert.match(line(), /to drive/);
  hud[HUD.SPEED] = 20;
  lessons.update(hud, 0.1);
  assert.match(line(), /gun/);
  const by = (car) => Object.assign(new Float32Array(5), { [CUE.CAR]: car });
  lessons.event(EVENT.SHOT, by(1), 0); // a rival's shot teaches nothing
  assert.match(line(), /gun/);
  lessons.event(EVENT.SHOT, by(0), 0);
  assert.match(line(), /glows/);
  hud[HUD.PHASE] = PHASE.COUNTDOWN;
  assert.equal(line(), '');
  assert.deepEqual(s.kept.get('lessons').split(','), ['drive', 'gun']);
});

test('the special fills, is ready, and runs down', () => {
  const hud = new Float32Array(126);
  const at = (value) => {
    hud[HUD.SPECIAL] = value;
    return specialOf(hud);
  };
  assert.deepEqual(at(0.5), { full: 0.5, state: '' });
  assert.deepEqual(at(1), { full: 1, state: 'ready' });
  assert.deepEqual(at(1.25), { full: 0.25, state: 'now' });
});

test('the lesson about the special waits until it is ready', () => {
  const s = storage();
  s.kept.set('lessons', 'drive,gun,pickup,weapon,turbo,slide');
  const hud = new Float32Array(126);
  hud[HUD.SCREEN] = SCREEN.PLAY;
  hud[HUD.PHASE] = PHASE.PLAY;
  const lessons = new Lessons(s, named);
  const line = (value) => {
    hud[HUD.SPECIAL] = value;
    let text = '';
    for (let i = 0; i < 40; i++) text = lessons.update(hud, 0.1);
    return text;
  };
  assert.equal(line(0.9), '');
  assert.match(line(1), /special/);
  assert.equal(line(1.5), '');
});

test('the table goes by points, then by who lost fewer cars', () => {
  const hud = new Float32Array(126);
  const set = (car, score, deaths) => {
    hud[HUD.CARS + car * CAR.SIZE + CAR.SCORE] = score;
    hud[HUD.CARS + car * CAR.SIZE + CAR.DEATHS] = deaths;
  };
  set(0, 100, 2);
  set(1, 100, 1);
  set(2, -50, 0);
  set(3, 400, 5);
  assert.deepEqual(standings(hud), [3, 1, 0, 2]);
});

test('the clock says 0:00 only when it is over', () => {
  assert.deepEqual([300, 61.2, 9.01, 0.1, 0, -1].map(clockText), ['5:00', '1:02', '0:10', '0:01', '0:00', '0:00']);
});
