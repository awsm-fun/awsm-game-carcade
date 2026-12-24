// ahead.js — downloads the next arena while one still plays in this one. The files only
// go into the browser's cache: when the game asks for that scene, they are there.
//
// bundle/<scene>.json lists the files a scene needs that the first one didn't
// (tools/list-scenes.mjs).
import { HUD } from './layout.js';
import { ARENAS } from './settings.js';

const AT_ONCE = 3; // the match itself may need the line, too

export class Ahead {
  #base;
  #fetch;
  #asked = new Set();
  #busy = Promise.resolve();

  // `base`: the bundle's address, ending in '/'. `fetchFn` is for the tests.
  constructor(base, fetchFn = (...what) => fetch(...what)) {
    this.#base = base;
    this.#fetch = fetchFn;
  }

  // Any of these ARENA_* may be next. Each is fetched once, one after the other; what
  // fails is fetched again when it is needed.
  want(arenas) {
    for (const id of arenas) {
      const scene = ARENAS.find((a) => a.id === id)?.scene;
      if (!scene || this.#asked.has(scene)) continue;
      this.#asked.add(scene);
      this.#busy = this.#busy.then(() => this.#get(scene)).catch(() => {});
    }
    return this.#busy;
  }

  async #get(scene) {
    const list = await this.#fetch(new URL(`${scene}.json`, this.#base).href);
    if (!list.ok) return;
    const files = await list.json();
    const next = async () => {
      for (let file = files.shift(); file !== undefined; file = files.shift()) {
        const got = await this.#fetch(new URL(file, this.#base).href, { priority: 'low' });
        await got.arrayBuffer(); // only a file that was read to its end stays in the cache
      }
    };
    await Promise.all(Array.from({ length: AT_ONCE }, next));
  }
}

/** Which arenas may be next, by the game's numbers and whether one waits for others. */
export function nextArenas(hud, waiting) {
  if (waiting) return ARENAS.map((a) => a.id); // they are drawn when all are there
  return hud[HUD.NEXT_ARENA] >= 0 ? [hud[HUD.NEXT_ARENA]] : [];
}
