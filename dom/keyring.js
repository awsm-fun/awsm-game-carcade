// keyring.js — what this browser has to remember to play with others: its key, which
// match it is in, how far it has signed there, and whom it caught cheating.
//
// The key can sign, but nobody can read it, not even this page. Signing two different
// things about the same moment counts as cheating, and after a reload the game no longer
// knows what it said. So it is stored how far it may have signed, before it signs.

const DATABASE = 'carcade';
const STORE = 'online';
const CHEATS = 200;

// Signed further ahead than needed, so that it isn't stored for every block: ten blocks
// are a second.
const AHEAD = 10;
const RENEW = 5; // when so many are left, without anyone waiting for it

const done = (request) =>
  new Promise((resolve, reject) => {
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
  });

// What the browser forgets with the page, where it doesn't let us store anything.
class Memory {
  #values = new Map();
  async get(name) {
    return this.#values.get(name);
  }
  async put(values) {
    for (const [name, value] of Object.entries(values)) this.#values.set(name, value);
  }
}

class Database {
  #db;
  constructor(db) {
    this.#db = db;
  }

  static async open() {
    const request = indexedDB.open(DATABASE, 1);
    request.onupgradeneeded = () => request.result.createObjectStore(STORE);
    return new Database(await done(request));
  }

  get(name) {
    return done(this.#db.transaction(STORE).objectStore(STORE).get(name));
  }

  // All of them or none, and on the disk when this is done.
  put(values) {
    return new Promise((resolve, reject) => {
      const transaction = this.#db.transaction(STORE, 'readwrite', { durability: 'strict' });
      transaction.oncomplete = () => resolve();
      transaction.onabort = () => reject(transaction.error);
      const store = transaction.objectStore(STORE);
      for (const [name, value] of Object.entries(values)) store.put(value, name);
    });
  }
}

export class Keyring {
  #store;
  #pair;
  #opened = null;
  #sure = 0; // every block below this is stored as signed
  #asked = 0; // or is about to be
  #writing = null;
  #match = 0; // counts the matches, so that what was meant for the last one is told apart

  key = null; // the public one, 32 bytes
  record = null; // what net/ wants back after a reload
  cheats = []; // keys

  // `store` is for the tests.
  constructor(store = null) {
    this.#store = store;
  }

  // Once; later calls wait for the first. Fails if this browser can't sign.
  open() {
    this.#opened ??= this.#open().catch((error) => {
      this.#opened = null;
      throw error;
    });
    return this.#opened;
  }

  async #open() {
    this.#store ??= await Database.open().catch(() => new Memory());
    const store = this.#store;
    this.#pair = await store.get('key');
    if (!this.#pair) {
      this.#pair = await crypto.subtle.generateKey('Ed25519', false, ['sign', 'verify']);
      try {
        await store.put({ key: this.#pair });
      } catch {
        this.#store = new Memory();
      }
    }
    this.key = new Uint8Array(await crypto.subtle.exportKey('raw', this.#pair.publicKey));
    await this.reread();
  }

  // Another tab may have played since.
  async reread() {
    this.record = (await this.#store.get('record')) ?? null;
    this.#sure = this.#asked = (await this.#store.get('signed')) ?? 0;
    this.cheats = (await this.#store.get('cheats')) ?? [];
  }

  // 1 + the last block that may have been signed in the match of `record`.
  get signedBefore() {
    return this.#sure;
  }

  // The signature of `bytes`. `block`: which block of the match they are about, or null.
  async sign(block, bytes) {
    if (block !== null) {
      const match = this.#match;
      while (block >= this.#sure) {
        if (block >= this.#asked) this.#reserve(block);
        await this.#writing;
        if (match !== this.#match) throw new Error('that match is over');
      }
      if (block + RENEW >= this.#asked) this.#reserve(block).catch(() => {}); // it is tried again when it is needed
    }
    return new Uint8Array(await crypto.subtle.sign('Ed25519', this.#pair.privateKey, bytes));
  }

  #reserve(block) {
    const match = this.#match;
    const upTo = block + 1 + AHEAD;
    this.#asked = upTo;
    this.#writing = this.#store.put({ signed: upTo }).then(
      () => {
        if (match === this.#match) this.#sure = Math.max(this.#sure, upTo);
      },
      (error) => {
        if (match === this.#match) this.#asked = this.#sure;
        throw error;
      },
    );
    return this.#writing;
  }

  // `record`: bytes, or null when there is nothing to go back to. `another`: it is about
  // another match, in which nothing is signed yet.
  async keep(record, another) {
    this.record = record;
    if (!another) return this.#store.put({ record });
    this.#match++;
    this.#sure = this.#asked = 0;
    return this.#store.put({ record, signed: 0 });
  }

  async caught(key) {
    this.cheats = [...this.cheats, key].slice(-CHEATS);
    return this.#store.put({ cheats: this.cheats });
  }
}

// Only one tab plays with this key at a time: two would contradict each other. Resolves
// to a function that lets go, or to null if another tab still has it after `patience` ms
// (one that was just closed takes a moment).
export function takeTurn(patience) {
  return new Promise((resolve) => {
    navigator.locks
      .request('carcade-online', { signal: AbortSignal.timeout(patience) }, () => new Promise((letGo) => resolve(letGo)))
      .catch(() => resolve(null));
  });
}
