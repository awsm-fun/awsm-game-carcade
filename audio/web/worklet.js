// worklet.js — the browser's side of the mixer (audio/mixer/): one node, made by
// dom/audio.js. It passes on messages, and copies samples in and out.
class Mixer extends AudioWorkletProcessor {
  #code;
  #inbox;
  #input;
  #output;

  constructor({ processorOptions }) {
    super();
    this.#code = new WebAssembly.Instance(processorOptions.module, {}).exports;
    this.#code.start(sampleRate);
    // Everything there will ever be is made in start(): these stay where they are.
    const { memory, block, inbox, inbox_size, input, output } = this.#code;
    const sides = (at) => [0, 1].map((side) => new Float32Array(memory.buffer, at + side * block() * 4, block()));
    this.#inbox = new Float32Array(memory.buffer, inbox(), inbox_size());
    this.#input = sides(input());
    this.#output = sides(output());
    this.port.onmessage = ({ data }) => {
      this.#inbox.set(data);
      this.#code.tell(data.length);
    };
  }

  // `music`: whatever is connected to the node, or nothing.
  process([music], [out]) {
    this.#input.forEach((side, i) => (music.length > 0 ? side.set(music[i] ?? music[0]) : side.fill(0)));
    this.#code.run();
    this.#output.forEach((side, i) => out[i]?.set(side));
    return true;
  }
}
registerProcessor('carcade-mixer', Mixer);
