// Runs in every page of a match before anything else (match.ts): makes the network as
// bad as the test wants, counts what is sent, and writes down what this browser signs.
// None of it is in the game itself.

window.seen = {
  sent: 0, // bytes to the other players, with what the network adds
  packets: 0,
  states: {}, // by checkpoint: the hash of the game there
  blocks: {}, // by block and round of voting: the list of moves this browser voted for
  health: [], // every net_health
  errors: [],
};
addEventListener('error', (event) => window.seen.errors.push(event.message));
addEventListener('unhandledrejection', (event) => window.seen.errors.push(String(event.reason)));

(() => {
  const { seen } = window;
  const { lobby, delay = 0, jitter = 0, loss = 0, cheats = false } = window.wanted;

  // The lobby on this computer, whatever the page was built for, and nobody from outside.
  window.WebSocket = class extends WebSocket {
    constructor() {
      super(lobby);
    }
  };
  window.RTCPeerConnection = class extends RTCPeerConnection {
    constructor() {
      super({ iceServers: [] });
    }
  };

  const HEADERS = 60; // IP, UDP, DTLS and SCTP, for each packet
  const channels = new Set();
  const send = RTCDataChannel.prototype.send;
  RTCDataChannel.prototype.send = function (data) {
    channels.add(this);
    seen.sent += data.byteLength + HEADERS;
    seen.packets++;
    if (delay === 0 && loss === 0) return send.call(this, data);
    if (Math.random() < loss) return;
    const later = data.slice();
    setTimeout(() => this.readyState === 'open' && send.call(this, later), delay * (1 + jitter * Math.random()));
  };

  // A statement of agree's, as it is signed (app/src/agree/wire.h): 8 bytes say what
  // it is for, 16 are the match, and then:
  const AT = { KIND: 24, WHO: 25, PHASE: 26, ROUND: 27, MASK: 29, BLOCK: 30, BODY: 34 };
  const MOVES = 1, VOTE = 3, STATE = 4;
  const hex = (bytes) => Array.from(bytes, (byte) => byte.toString(16).padStart(2, '0')).join('');

  // Tells one of the others that it did something else in this block.
  async function contradict(bytes) {
    const said = bytes.slice();
    said[AT.MASK] = 1; // the first tick only
    said.fill(0, AT.BODY);
    said[AT.BODY] = 77; // steering
    const db = await new Promise((resolve) => {
      const open = indexedDB.open('carcade', 1);
      open.onsuccess = () => resolve(open.result);
    });
    const pair = await new Promise((resolve) => {
      const get = db.transaction('online').objectStore('online').get('key');
      get.onsuccess = () => resolve(get.result);
    });
    db.close();
    const signature = new Uint8Array(await crypto.subtle.sign('Ed25519', pair.privateKey, said));
    const block = [];
    let number = new DataView(said.buffer).getUint32(AT.BLOCK, true);
    for (; number > 127; number >>>= 7) block.push((number & 127) | 128);
    block.push(number);
    // A packet of the match, with one message in it: moves, and one byte that isn't zero.
    const packet = new Uint8Array([0, 2, said[AT.WHO], ...block, 1, 1, 77, ...signature]);
    const [victim] = channels;
    if (victim?.readyState === 'open') send.call(victim, packet);
  }

  // `page`: main.js's, or the one in player.html.
  window.watchPlayer = async (page) => {
    const { NET, NET_HEALTH } = await import(new URL('./layout.js', location.href));
    window.online = page.online;
    const hear = page.onMessage;
    page.onMessage = (type, a, b, bytes) => {
      const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
      if (type === NET.SIGN && b !== NET.NO_BLOCK) {
        const kind = bytes[AT.KIND];
        const block = view.getUint32(AT.BLOCK, true);
        const body = bytes.slice(AT.BODY);
        if (kind === STATE) seen.states[block] = hex(body.slice(0, 8));
        if (kind === VOTE && bytes[AT.PHASE] === 1 && body.some((byte) => byte !== 0)) seen.blocks[`${block}/${bytes[AT.ROUND]}`] = hex(body);
        if (kind === MOVES && cheats && seen.states[4]) contradict(bytes);
      }
      if (type === NET.HEALTH) {
        const number = (at) => view.getUint32(at, true);
        seen.health.push({
          tick: number(NET_HEALTH.TICK),
          settled: number(NET_HEALTH.SETTLED),
          rewound: number(NET_HEALTH.REWOUND),
          waited: number(NET_HEALTH.WAITED),
          repairs: number(NET_HEALTH.REPAIRS),
          usual: number(NET_HEALTH.USUAL),
          jump: number(NET_HEALTH.JUMP),
        });
      }
      hear(type, a, b, bytes);
    };
  };
})();
