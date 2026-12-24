// The connections to the other browsers (../links.js), with a made-up browser under them.
import assert from 'node:assert/strict';
import { test } from 'node:test';

import { Links } from '../links.js';

class Channel {
  readyState = 'open';
  bufferedAmount = 0;
  sent = [];
  send(bytes) {
    this.sent.push(bytes);
  }
}

class Connection {
  static last;
  connectionState = 'connected';
  channel = new Channel();
  constructor() {
    Connection.last = this;
  }
  createDataChannel = () => this.channel;
  close() {}
}

test('a line that is full gets nothing more until it has room', () => {
  globalThis.RTCPeerConnection = Connection;
  const links = new Links({}, []);
  links.dial(1, 7, false);
  const { channel } = Connection.last;
  const packet = new Uint8Array(1100);

  links.send(1, 7, packet);
  assert.equal(channel.sent.length, 1);

  // What waits for longer than about 0.3 s comes too late, and 5 KB can take that long.
  channel.bufferedAmount = 5 * 1024;
  links.send(1, 7, packet);
  assert.equal(channel.sent.length, 1);

  // Two or three packets at once are fine.
  channel.bufferedAmount = 3 * 1024;
  links.send(1, 7, packet);
  assert.equal(channel.sent.length, 2);
});
