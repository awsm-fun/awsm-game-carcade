// Which screen is open while playing with others, and what it says.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { bannerText, namesOf, signedText, wanted } from '../together.js';

const seat = (name, more = {}) => ({ name, me: false, ready: true, here: true, delay: 20, connection: 'good', cheated: false, signed: false, ...more });
const state = (stage, more = {}) => ({ stage, waiting: 0, friends: false, invite: null, secondsLeft: null, seats: [], error: null, ...more });
const four = [seat('Dusty', { me: true }), seat('Mika'), seat(''), seat('<b>Tarn</b>')];

test('the meeting and the pause come by themselves, the rest is opened', () => {
  assert.equal(wanted(state('meeting'), true, null), 'meeting');
  assert.equal(wanted(state('meeting'), false, 'invite'), 'meeting');
  assert.equal(wanted(state('paused'), true, null), 'few');
  assert.equal(wanted(state('waiting', { friends: true }), true, 'invite'), 'invite');
  assert.equal(wanted(state('waiting', { friends: true }), true, null), null); // driving meanwhile
  assert.equal(wanted(state('playing'), true, 'menu'), 'menu');
  assert.equal(wanted(state('playing'), true, null), null);
  assert.equal(wanted(state('playing'), false, 'menu'), null); // the results are on
  assert.equal(wanted(state('offline'), true, 'menu'), null);
});

test('the banner says who is looked for, and who left', () => {
  assert.equal(bannerText(state('offline')), '');
  assert.equal(bannerText(state('offline', { error: 'The lobby is full.' })), 'The lobby is full.');
  assert.equal(bannerText(state('waiting')), 'Finding players');
  assert.equal(bannerText(state('waiting', { waiting: 1 })), 'Finding players. You are the first');
  assert.equal(bannerText(state('waiting', { waiting: 2 })), 'Finding players. 1 other is waiting');
  assert.equal(bannerText(state('waiting', { waiting: 12 })), 'Finding players. 11 others are waiting');
  assert.equal(bannerText(state('waiting', { error: 'No lobby.' })), 'No lobby.'); // among strangers
  assert.equal(bannerText(state('waiting', { error: 'No lobby.', friends: true })), 'No lobby.');
  assert.equal(bannerText(state('waiting', { waiting: 1, friends: true })), 'Waiting for 3 more friends');
  assert.equal(bannerText(state('waiting', { waiting: 3, friends: true })), 'Waiting for 1 more friend');
  const gone = (more) => state('gone', { seats: [four[0], seat('Mika', { here: false, ...more }), four[2], four[3]] });
  assert.equal(bannerText(gone()), 'Mika left. Finding someone new');
  assert.equal(bannerText(gone({ cheated: true })), 'Mika cheated, and is out. The match goes on');
  assert.equal(bannerText(state('playing', { seats: four })), '');
});

test('the others go by their own names, but only once they drive', () => {
  assert.equal(namesOf(state('meeting', { seats: four })), null); // still against bots
  assert.deepEqual(namesOf(state('playing', { seats: four })), ['Dusty', 'Mika', 'Car 3', '<b>Tarn</b>']);
  assert.equal(namesOf(state('offline')), null);
});

test('the result says who signed it', () => {
  assert.match(signedText(four), /Waiting/);
  assert.equal(signedText(four.map((s, i) => ({ ...s, signed: i < 3 }))), 'Signed by 3 of four players');
  assert.equal(signedText(four.map((s) => ({ ...s, signed: true }))), 'Signed by all four players');
});
