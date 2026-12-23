// scores.js — the high score list of this browser: the best eight, best first.
const MOST = 8;
const KEY = 'scores';

// Whatever is stored there may be old, broken or someone else's.
export function readScores(storage) {
  let list;
  try {
    list = JSON.parse(storage.get(KEY) ?? '[]');
  } catch {
    return [];
  }
  if (!Array.isArray(list)) return [];
  return list
    .filter((e) => typeof e?.name === 'string' && /^[A-Z0-9]{3}$/.test(e.name) && Number.isSafeInteger(e.score))
    .map((e, i) => ({ name: e.name, score: e.score, id: e.id ?? i }))
    .sort((a, b) => b.score - a.score)
    .slice(0, MOST);
}

export function addScore(storage, name, score) {
  const scores = readScores(storage);
  const entry = { name, score, id: Math.max(0, ...scores.map((e) => Number(e.id) || 0)) + 1 };
  // A new one goes below an equal older one.
  scores.push(entry);
  scores.sort((a, b) => b.score - a.score);
  storage.set(KEY, JSON.stringify(scores.slice(0, MOST)));
  return entry;
}
