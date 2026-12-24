// links.js — the direct connections to the other three browsers. app/src/net/ says when
// to make one and when to give it up; this only does it.

// Safari loses the connection details of all but the last when several start at once: the
// others gather for good. So there they take turns.
const TAKES_TURNS = /apple/i.test(navigator.vendor ?? '');
const TURN_TIME = 1500;
// More than this waiting to be sent, and the line is full. What waits longer than about
// 0.3 s comes too late for the vote it is about, and this is what a line that can just
// carry a match sends in that time. All of it is said again anyway.
const FULL = 4 * 1024;

const encoder = new TextEncoder();
const decoder = new TextDecoder();

const gathered = (pc, patience) =>
  new Promise((resolve) => {
    const look = () => (pc.iceGatheringState === 'complete' || pc.connectionState === 'closed') && resolve();
    pc.addEventListener('icegatheringstatechange', look);
    setTimeout(resolve, patience);
    look();
  });

export class Links {
  #tell;
  #ice;
  #links = new Map(); // by seat
  #turn = Promise.resolve();

  // `tell`: { opened(seat, attempt), closed(…), signal(…, bytes), heard(…, bytes) }
  constructor(tell, stun) {
    this.#tell = tell;
    this.#ice = { iceServers: stun.map((urls) => ({ urls })) };
  }

  dial(seat, attempt, offers) {
    this.shut(seat);
    const pc = new RTCPeerConnection(this.#ice);
    // Nothing is sent twice by the browser: the game knows better what is still needed.
    const channel = pc.createDataChannel('match', { negotiated: true, id: 0, ordered: false, maxRetransmits: 0 });
    channel.binaryType = 'arraybuffer';
    const link = { pc, channel, attempt, work: Promise.resolve() };
    this.#links.set(seat, link);
    const mine = () => this.#links.get(seat) === link;
    const say = (what) => mine() && this.#tell.signal(seat, attempt, encoder.encode(JSON.stringify(what)));
    const lost = () => {
      if (!mine()) return;
      this.shut(seat);
      this.#tell.closed(seat, attempt);
    };
    channel.onopen = () => mine() && this.#tell.opened(seat, attempt);
    channel.onmessage = ({ data }) => mine() && data instanceof ArrayBuffer && this.#tell.heard(seat, attempt, new Uint8Array(data));
    channel.onclose = lost;
    pc.onconnectionstatechange = () => pc.connectionState === 'failed' && lost();
    pc.onicecandidate = ({ candidate }) => candidate && say({ candidate });
    link.describe = async () => {
      await this.#inTurn(pc);
      say({ description: pc.localDescription });
    };
    if (offers) this.#next(link, link.describe);
  }

  // What the other browser's `signal` said, in the order it said it.
  told(seat, attempt, bytes) {
    const link = this.#links.get(seat);
    if (link?.attempt !== attempt) return;
    let words;
    try {
      words = JSON.parse(decoder.decode(bytes));
    } catch {
      return;
    }
    this.#next(link, async () => {
      if (words?.description) {
        await link.pc.setRemoteDescription(words.description);
        if (words.description.type === 'offer') await link.describe();
      } else if (words?.candidate) {
        await link.pc.addIceCandidate(words.candidate);
      }
    });
  }

  send(seat, attempt, bytes) {
    const link = this.#links.get(seat);
    if (link?.attempt !== attempt || link.channel.readyState !== 'open' || link.channel.bufferedAmount > FULL) return;
    try {
      link.channel.send(bytes);
    } catch {} // it is closing
  }

  shut(seat) {
    const link = this.#links.get(seat);
    this.#links.delete(seat);
    link?.pc.close();
  }

  shutAll() {
    for (const seat of [...this.#links.keys()]) this.shut(seat);
  }

  // A link that doesn't come about, whatever the reason, is given up and dialled again.
  #next(link, work) {
    link.work = link.work.then(work).catch((error) => console.debug('[links]', String(error)));
  }

  async #inTurn(pc) {
    if (!TAKES_TURNS) return pc.setLocalDescription();
    const before = this.#turn;
    let over;
    this.#turn = new Promise((resolve) => (over = resolve));
    await before;
    try {
      await pc.setLocalDescription();
      gathered(pc, TURN_TIME).then(over);
    } catch (error) {
      over();
      throw error;
    }
  }
}

// Some routers show a different port to everyone they talk to. Two players behind such
// routers can't connect, and the lobby keeps them apart if it knows.
export async function isStrictRouter(stun, patience = 1500) {
  if (stun.length < 2) return false;
  let pc;
  try {
    pc = new RTCPeerConnection({ iceServers: stun.map((urls) => ({ urls })) });
    pc.createDataChannel('test');
    const ports = new Map();
    let strict = false;
    pc.onicecandidate = ({ candidate: c }) => {
      if (c?.type !== 'srflx' || c.protocol !== 'udp') return;
      const from = `${c.relatedAddress} ${c.relatedPort} ${c.address}`;
      strict ||= ports.has(from) && ports.get(from) !== c.port;
      ports.set(from, c.port);
    };
    await pc.setLocalDescription();
    await gathered(pc, patience);
    return strict;
  } catch {
    return false;
  } finally {
    pc?.close();
  }
}
