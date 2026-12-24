// What the sound costs in the browser: the real worklet code plays a recorded match.
// `task audio:cost` records one and runs this.
//
//   node tools/sound-cost.mjs <mixer.wasm> <match.bin> [rounds]
//
// Other programs slow a computer down, but never speed it up. So the match is played a few
// times, and of each block (128 samples) the fastest time counts.
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';

const RATE = 48_000;
const BLOCK_US = (128 / RATE) * 1e6;
// Of one processor core of a fast computer, in a match with four different cars. A phone has
// several times less. On average over the match we aim for AIM at most; LIMIT is for the
// busiest second.
const AIM = 7;
const LIMIT = 25;

// `best`: microseconds for each block. Percent of a core: on average, and in the second
// that costs most.
export function summary(best) {
  const percent = (sum, count) => (100 * sum) / count / BLOCK_US;
  const second = Math.min(RATE / 128, best.length);
  let sum = 0;
  let most = 0;
  let all = 0;
  best.forEach((us, i) => {
    all += us;
    sum += us - (i >= second ? best[i - second] : 0);
    if (i >= second - 1) most = Math.max(most, sum);
  });
  return { average: percent(all, best.length), busiest: percent(most, second) };
}

// Plays all of it once, and says how long each block took. The messages are those of
// dom/audio.js, and count towards the block after them.
function play(module, match) {
  const code = new WebAssembly.Instance(module, {}).exports;
  code.start(RATE);
  const inbox = new Float32Array(code.memory.buffer, code.inbox(), code.inbox_size());
  const FRAME = 0;
  const CUE = 1;
  const CUE_SIZE = 11;
  const words = match[0];
  const times = [];
  let at = 1;
  let done = 0;
  for (let frame = 1; at < match.length; frame++) {
    let before = performance.now();
    inbox[0] = FRAME;
    inbox.set(match.subarray(at, at + words), 1);
    inbox[1] = 1; // somebody plays: the recorded car is a bot's
    code.tell(words + 1);
    at += words;
    for (let left = match[at++]; left > 0; left--, at += CUE_SIZE) {
      inbox[0] = CUE;
      inbox.set(match.subarray(at, at + CUE_SIZE), 1);
      code.tell(CUE_SIZE + 1);
    }
    for (; done < (frame * RATE) / 60; done += 128) {
      code.run();
      const now = performance.now();
      times.push((now - before) * 1000);
      before = now;
    }
  }
  return times;
}

if (import.meta.url === pathToFileURL(process.argv[1] ?? '').href) {
  const [wasm, file, rounds = '7'] = process.argv.slice(2);
  const module = await WebAssembly.compile(readFileSync(wasm));
  const match = new Float32Array(Uint8Array.from(readFileSync(file)).buffer);
  let best = play(module, match);
  for (let round = 1; round < Number(rounds); round++) {
    const times = play(module, match);
    best = best.map((us, i) => Math.min(us, times[i]));
  }
  const { average, busiest } = summary(best);
  console.log(`The sound takes ${average.toFixed(1)}% of a core on average over the match (we aim for ${AIM}% at most),`);
  console.log(`and ${busiest.toFixed(1)}% in its busiest second (limit: ${LIMIT}%).`);
  process.exitCode = busiest > LIMIT ? 1 : 0;
}
