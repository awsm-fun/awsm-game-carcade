// audio.js — the game's sound on the page: fetches what audio/ was built into, starts it
// with the player's first key or click (browsers allow no sound before that), and sends
// it the game's numbers and events. What is heard is decided in
// audio/mixer/src/director.rs, on the audio thread.
//
// The game never waits for it. If something here fails, the game goes on without sound.

const PARTS = new URL('./audio/', import.meta.url);
// These two as in audio/mixer/src/mixer.rs, `button` and `message`; a test compares them.
export const BUTTON = { MOVE: 0, CHOOSE: 1, BACK: 2 };
// The first number of every message.
export const MESSAGE = { FRAME: 0, CUE: 1, BUTTON: 2, VOLUMES: 3, FORGET: 4 };

async function loadCode() {
  const response = await fetch(new URL('mixer.wasm', PARTS));
  if (!response.ok) throw new Error(`mixer.wasm: ${response.status}`);
  return WebAssembly.compile(await response.arrayBuffer());
}

// The one node that all sound comes from.
async function makeNode(ctx, module) {
  await ctx.audioWorklet.addModule(new URL('worklet.js', PARTS));
  return new AudioWorkletNode(ctx, 'carcade-mixer', { numberOfInputs: 0, outputChannelCount: [2], processorOptions: { module } });
}

// Whether the browser would let sound start now.
const allowed = () => globalThis.navigator?.userActivation?.isActive ?? true;

export class GameSound {
  #load;
  #context;
  #node;
  #allowed;
  #loading = null;
  #code = null;
  #ctx = null;
  #port = null;
  #building = false;
  #off = false;
  #hidden = false;
  #away = false;
  #volumes = [1, 1, 1, 1];

  // All of it can be replaced, for the tests.
  constructor(parts = {}) {
    this.#load = parts.load ?? loadCode;
    this.#context = parts.context ?? (() => new AudioContext({ latencyHint: 'interactive' }));
    this.#node = parts.node ?? makeNode;
    this.#allowed = parts.allowed ?? allowed;
  }

  get playing() {
    return this.#port !== null && !this.#hidden && this.#ctx.state === 'running';
  }

  // It plays, and what happens in the game is heard.
  get follows() {
    return this.playing && !this.#away;
  }

  // Downloads it, once. Never fails: without it there is no sound.
  load() {
    this.#loading ??= this.#load().then(
      (code) => {
        this.#code = code;
        return this.#build();
      },
      (error) => this.#fail(error),
    );
    return this.#loading;
  }

  // The player pressed something. Any number of times: a browser may also stop the
  // sound by itself, for a phone call, and wants to be asked again.
  wake() {
    if (this.#off || this.#hidden || !this.#allowed()) return;
    try {
      this.#ctx ??= this.#context();
    } catch (error) {
      this.#fail(error);
      return;
    }
    if (this.#ctx.state !== 'running') this.#ctx.resume().catch(() => {});
    this.#build();
  }

  async #build() {
    if (this.#off || this.#building || !this.#code || !this.#ctx) return;
    this.#building = true;
    try {
      const node = await this.#node(this.#ctx, this.#code);
      node.onprocessorerror = () => this.#fail(new Error('the audio worklet stopped'));
      node.connect(this.#ctx.destination);
      this.#port = node.port;
      this.volumes(...this.#volumes);
    } catch (error) {
      this.#fail(error);
    }
  }

  #fail(error) {
    if (this.#off) return;
    this.#off = true;
    this.#port = null;
    this.#ctx?.close?.().catch(() => {});
    console.warn('No sound:', error);
  }

  // While it doesn't run, nobody reads the messages: they would only pile up.
  #tell(...numbers) {
    if (this.playing) this.#port.postMessage(Float32Array.from(numbers));
  }

  // Each 0 .. 1.
  volumes(all, effects, engines, music) {
    this.#volumes = [all, effects, engines, music];
    // These it has to know in any case.
    this.#port?.postMessage(Float32Array.of(MESSAGE.VOLUMES, ...this.#volumes));
  }

  // Once a frame, the game's numbers (layout.js, HUD).
  frame(hud) {
    if (!this.#away) this.#tell(MESSAGE.FRAME, ...hud);
  }

  // An event of the game (layout.js, EVENT and CUE).
  cue(type, value, x, y, z, more) {
    if (!this.#away) this.#tell(MESSAGE.CUE, type, value, x, y, z, ...more);
  }

  button(which) {
    this.#tell(MESSAGE.BUTTON, which);
  }

  // The game's scene is gone, and later there is another. In between the numbers are still
  // those of the old one, where nothing moves any more: it is quiet until the new one is there.
  away(is) {
    this.#away = is;
    if (is) this.forget();
  }

  // The game is gone; another one may come. Also while it doesn't play: it must not go on
  // with the old one afterwards.
  forget() {
    this.#port?.postMessage(Float32Array.of(MESSAGE.FORGET));
  }

  // Nobody looks at the page: no sound, and no work for it. It stops in the middle of
  // everything, so it has to forget that, or it would go on there afterwards.
  hide(hidden) {
    this.#hidden = hidden;
    if (hidden) this.forget();
    if (this.#off || !this.#ctx) return;
    (hidden ? this.#ctx.suspend() : this.#ctx.resume()).catch(() => {});
  }
}
