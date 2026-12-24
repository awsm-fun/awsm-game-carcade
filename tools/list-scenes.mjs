// list-scenes.mjs <bundle folder>: writes <scene>.json next to each <scene>.toml, a list
// of the files that scene needs on top of scene.toml's. The page starts with scene.toml
// and downloads another arena ahead of time by its list (dom/ahead.js).
import { readdirSync, readFileSync, writeFileSync } from 'node:fs';
import path from 'node:path';

const FIRST = 'scene.toml';

/** `scenes`: { name: text } of the .toml files; `files`: all others, relative to the bundle. */
export function listScenes(scenes, files) {
  // A file belongs to a scene that names its id, or its material's folder.
  const needs = (text, file) => {
    const material = /^assets\/materials\/[^/]+/.exec(file)?.[0];
    return material ? text.includes(`"${material}"`) : text.includes(path.posix.parse(file).name);
  };
  return Object.fromEntries(
    Object.entries(scenes).map(([name, text]) => [
      name,
      name === FIRST ? [] : [name, ...files.filter((file) => needs(text, file) && !needs(scenes[FIRST], file)).sort()],
    ]),
  );
}

if (process.argv[1] && import.meta.url.endsWith(path.basename(process.argv[1])) && process.argv[2]) {
  const folder = process.argv[2];
  const all = readdirSync(folder, { recursive: true, withFileTypes: true })
    .filter((entry) => entry.isFile())
    .map((entry) => path.relative(folder, path.join(entry.parentPath, entry.name)).split(path.sep).join('/'));
  const scenes = Object.fromEntries(
    all.filter((file) => /^[^/]+\.toml$/.test(file)).map((file) => [file, readFileSync(path.join(folder, file), 'utf8')]),
  );
  const lists = listScenes(scenes, all.filter((file) => file.startsWith('assets/')));
  for (const [name, files] of Object.entries(lists)) {
    writeFileSync(path.join(folder, name.replace(/\.toml$/, '.json')), JSON.stringify(files) + '\n');
  }
}
