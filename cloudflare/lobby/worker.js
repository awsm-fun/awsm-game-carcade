// The lobby's Cloudflare side: one Durable Object that every player's
// WebSocket connects to. It introduces players and never sees a game.
//
// It decides nothing. The rules are C (app/src/lobby/), compiled to lobby.wasm
// by `task lobby:build`; this file carries bytes between that and the sockets.
//
//   GET /health   "ok"
//   GET /lobby    WebSocket; binary messages (app/src/lobby/lobby.h)

import { DurableObject } from 'cloudflare:workers';
import module from '../../app/build/wasm/lobby.wasm';

export class LobbyRoom extends DurableObject {
  #sockets = new Map();
  #lastId = 0;
  #lobby = new WebAssembly.Instance(module, {
    host: { send: (id, at, length) => this.#sockets.get(id)?.send(this.#bytes(at, length)) },
  }).exports;

  constructor(ctx, env) {
    super(ctx, env);
    this.#lobby._initialize();
  }

  // Plain sockets, not hibernating ones: the lobby lives in memory. Losing
  // that is allowed for (players reconnect with their signed line-up).
  fetch() {
    const { 0: client, 1: server } = new WebSocketPair();
    const id = ++this.#lastId;
    const forget = () => this.#sockets.delete(id);
    this.#sockets.set(id, server);
    server.accept();
    server.binaryType = 'arraybuffer';
    server.addEventListener('close', forget);
    server.addEventListener('error', forget);
    server.addEventListener('message', ({ data }) => {
      if (this.#hear(id, data)) return;
      forget();
      server.close(1008, 'not understood');
    });
    return new Response(null, { status: 101, webSocket: client });
  }

  #hear(id, data) {
    if (!(data instanceof ArrayBuffer) || data.byteLength > this.#lobby.lobby_web_inbox_size()) return false;
    this.#bytes(this.#lobby.lobby_web_inbox(), data.byteLength).set(new Uint8Array(data));
    return this.#lobby.lobby_web_hear(id, data.byteLength) !== 0;
  }

  // A view of the wasm's memory, made anew each time: growing it detaches old ones.
  #bytes(at, length) {
    return new Uint8Array(this.#lobby.memory.buffer, at, length);
  }
}

export default {
  fetch(request, env) {
    const { pathname } = new URL(request.url);
    if (pathname === '/health') return new Response('ok');
    if (pathname !== '/lobby') return new Response('not found', { status: 404 });
    if (request.headers.get('Upgrade') !== 'websocket') return new Response('expected a WebSocket', { status: 426 });
    return env.LOBBY.get(env.LOBBY.idFromName('main')).fetch(request);
  },
};
