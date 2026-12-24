// worklet.js — the browser's side of the mixer (audio/mixer/): one node, made by
// dom/audio.js. It passes on messages, and copies the samples out.
class Mixer extends AudioWorkletProcessor {
  #code;
  #inbox;
  #output;

  constructor({ processorOptions }) {
    super();
    this.#code = new WebAssembly.Instance(processorOptions.module, {}).exports;
    this.#code.start(sampleRate);
    // Everything there will ever be is made in start(): these stay where they are.
    const { memory, block, inbox, inbox_size, output } = this.#code;
    this.#inbox = new Float32Array(memory.buffer, inbox(), inbox_size());
    this.#output = [0, 1].map((side) => new Float32Array(memory.buffer, output() + side * block() * 4, block()));
    this.port.onmessage = ({ data }) => {
      this.#inbox.set(data);
      this.#code.tell(data.length);
    };
  }

  process(_, [out]) {
    this.#code.run();
    this.#output.forEach((side, i) => out[i]?.set(side));
    return true;
  }
}
registerProcessor('carcade-mixer', Mixer);
