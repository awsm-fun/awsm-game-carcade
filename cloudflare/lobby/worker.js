// The lobby's Cloudflare side: one Durable Object that every player's
// WebSocket connects to. It introduces players and never sees a game.
//
// It decides nothing. The rules are C (app/src/lobby/), compiled to lobby.wasm
// by `task lobby:build`. This file carries bytes between them and the sockets,
// and gives them what only Cloudflare has: the time, random bytes, roughly where
// a player is, and a place to keep things.
//
//   GET /health   "ok"
//   GET /lobby    WebSocket, from the game's page only; binary messages
//                 (app/src/lobby/lobby_wire.h)

import { DurableObject } from 'cloudflare:workers';
import module from '../../app/build/wasm/lobby.wasm';

const TICK_MS = 500; // lobby_tick, in app/src/lobby/lobby.h
const RANDOM_SIZE = 32;
const LOCAL_PAGE = /^http:\/\/(localhost|127\.0\.0\.1)(:\d+)?$/;

export class LobbyRoom extends DurableObject {
  #sockets = new Map();
  #lastId = 0;
  #timer = null;
  #lobby = new WebAssembly.Instance(module, {
    host: {
      send: (id, at, length) => this.#send(id, this.#bytes(at, length)),
      close: (id) => this.#close(id),
      store: (key, value) => this.#store(this.#keyName(key), value),
      recall: (key) => this.#recall(this.#keyName(key)),
    },
  }).exports;

  // Cloudflare may restart this object at any time, and everyone in it then
  // connects again. All it has to keep is a secret, by which the rules know
  // their own matches when players bring them back, and when each key first played.
  constructor(ctx, env) {
    super(ctx, env);
    let secret = ctx.storage.kv.get('secret');
    if (!secret) {
      secret = crypto.getRandomValues(new Uint8Array(RANDOM_SIZE));
      ctx.storage.kv.put('secret', secret);
    }
    this.#lobby._initialize();
    this.#fillInbox(secret);
    this.#lobby.lobby_web_init();
  }

  // Plain sockets, not hibernating ones: the queue lives in memory and needs a
  // regular tick. One object that is awake all day fits in the free plan, and
  // with nobody connected it has no timer and goes to sleep.
  fetch(request) {
    const { 0: client, 1: server } = new WebSocketPair();
    const id = ++this.#lastId;
    this.#sockets.set(id, server);
    server.accept();
    server.binaryType = 'arraybuffer';
    server.addEventListener('message', ({ data }) => this.#hear(id, data));
    server.addEventListener('close', () => this.#gone(id));
    server.addEventListener('error', () => this.#gone(id));
    this.#timer ??= setInterval(() => this.#lobby.lobby_web_tick(Date.now()), TICK_MS);

    const address = new TextEncoder().encode(request.headers.get('CF-Connecting-IP') ?? '');
    const { latitude, longitude } = request.cf ?? {};
    this.#fillInbox(crypto.getRandomValues(new Uint8Array(RANDOM_SIZE)), address);
    this.#lobby.lobby_web_connect(id, address.length, parseFloat(latitude), parseFloat(longitude), Date.now());
    return new Response(null, { status: 101, webSocket: client });
  }

  // Text, or more than fits: the rules only hear how long it was, and refuse it.
  #hear(id, data) {
    const bytes = data instanceof ArrayBuffer ? new Uint8Array(data) : new Uint8Array(0);
    if (bytes.length <= this.#lobby.lobby_web_inbox_size()) this.#fillInbox(bytes);
    this.#lobby.lobby_web_hear(id, bytes.length, Date.now());
  }

  // These three are called from inside the rules, so they must not throw: that
  // would leave the rules in the middle of something.
  #send(id, bytes) {
    try {
      this.#sockets.get(id)?.send(bytes);
    } catch {
      // It is already closing: `close` follows, and tells the rules.
    }
  }

  #store(name, value) {
    try {
      this.ctx.storage.kv.put(name, value);
    } catch (error) {
      console.error('could not store', error);
    }
  }

  #recall(name) {
    try {
      return this.ctx.storage.kv.get(name) ?? 0;
    } catch (error) {
      console.error('could not look up', error);
      return 0;
    }
  }

  // The rules have already forgotten this one.
  #close(id) {
    const socket = this.#sockets.get(id);
    this.#forget(id);
    socket?.close(1008, 'closed by the lobby');
  }

  #gone(id) {
    if (!this.#sockets.has(id)) return;
    this.#forget(id);
    this.#lobby.lobby_web_leave(id, Date.now());
  }

  #forget(id) {
    this.#sockets.delete(id);
    if (this.#sockets.size > 0) return;
    clearInterval(this.#timer);
    this.#timer = null;
  }

  #keyName(at) {
    return `key:${this.#bytes(at, 32).toHex()}`;
  }

  #fillInbox(...parts) {
    let at = this.#lobby.lobby_web_inbox();
    for (const part of parts) {
      this.#bytes(at, part.length).set(part);
      at += part.length;
    }
  }

  // A view of the wasm's memory, made anew each time: growing it detaches old ones.
  #bytes(at, length) {
    return new Uint8Array(this.#lobby.memory.buffer, at, length);
  }
}

// Only the game's own page may use the lobby (wrangler.jsonc). `task dev` and the
// tests set LOCAL, which lets pages on this computer in as well.
function isOurPage(origin, env) {
  return origin === env.PAGE_ORIGIN || (env.LOCAL === '1' && LOCAL_PAGE.test(origin ?? ''));
}

export default {
  fetch(request, env) {
    const { pathname } = new URL(request.url);
    if (pathname === '/health') return new Response('ok');
    if (pathname !== '/lobby') return new Response('not found', { status: 404 });
    if (request.headers.get('Upgrade') !== 'websocket') return new Response('expected a WebSocket', { status: 426 });
    if (!isOurPage(request.headers.get('Origin'), env)) return new Response('not from the game', { status: 403 });
    return env.LOBBY.get(env.LOBBY.idFromName('main')).fetch(request);
  },
};
