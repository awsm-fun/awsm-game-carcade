// RUNTIME: shared by every game; your game goes in app/src/game/ and dom/game.js
//
// progress.js — how far a start has come, read from the lines the loader writes.

// What a line says, and from where to where on the bar that part goes. The network is
// most of it for whoever comes for the first time, so it has most of the bar.
const FILES = [0.06, 0.5];
const PARTS = [
  [/^Fetching assets/, ...FILES],
  [/^Fetching textures/, 0.5, 0.62],
  [/^Building materials/, 0.62, 0.66],
  [/^Uploading meshes/, 0.66, 0.76],
  [/^Uploading textures/, 0.76, 0.82],
  [/^(Preparing materials|Compiling pipelines)/, 0.82, 0.96],
  [/^starting render loop/, 0.96, 0.96],
  [/^first frames rendered/, 1, 1],
];

// 0 .. 1 after this line. It never goes back: the loader counts some things twice.
export function shareAfter(line, before) {
  const part = PARTS.find(([pattern]) => pattern.test(line));
  if (!part) return before;
  const [, from, to] = part;
  const [, done, all] = /(\d+)\/(\d+)/.exec(line) ?? [];
  const share = Number(all) > 0 ? Math.min(1, done / all) : 0;
  return Math.max(before, from + (to - from) * share);
}

// The same, while the scene's few large files come in: by their bytes.
export function shareOfBytes(loaded, total, before) {
  const [from, to] = FILES;
  return total > 0 ? Math.max(before, from + (to - from) * Math.min(1, loaded / total)) : before;
}
