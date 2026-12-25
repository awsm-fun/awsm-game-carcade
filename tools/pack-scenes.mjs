// pack-scenes.mjs <bundle folder>: puts the hundreds of files that the scenes need into a
// few packs. They arrive sooner that way, and the publisher can compress them (it does so
// for .bin, and no server does it for .glb or .ktx2).
//
//   assets/pack-0.bin    what scene.toml shares with other scenes: the cars, the effects
//   assets/pack-1.bin    what only scene.toml needs, the arena the page starts with
//   assets/<scene>.bin   what another scene needs on top of pack-0
//
// Each .toml gets a [pack] table at its end that says where in them a file is; the renderer's
// loader reads it. <scene>.json lists what the page downloads ahead of time for that scene
// (dom/ahead.js).
import { readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';

const FIRST = 'scene.toml';

// A file belongs to a scene that names its id, or its material's folder.
function needs(text, file) {
  const material = /^assets\/materials\/[^/]+/.exec(file)?.[0];
  return material ? text.includes(`"${material}"`) : text.includes(path.posix.parse(file).name);
}

// The sharp sky comes when the scene is on the screen already, so it stays a file.
function comesLater(texts, file) {
  const lists = texts.flatMap((text) => [...text.matchAll(/^\[environment\.stream\]\s*\n(?:\w+ = \[[^\]]*\]\s*\n?)*/gm)]);
  return lists.some(([list]) => list.includes(path.posix.parse(file).name));
}

/**
 * `scenes`: { name: text } of the .toml files; `files`: { path: size } of all others.
 * Returns { packs: { path: [files] }, scenes: { name: text with its table },
 * lists: { name: [what to download ahead] } }.
 */
export function packScenes(scenes, files) {
  // Like with like: they compress better next to each other.
  const kind = (file) => path.posix.extname(file);
  const all = Object.keys(files).sort((a, b) => (kind(a) + a < kind(b) + b ? -1 : 1));
  const others = Object.entries(scenes).filter(([name]) => name !== FIRST);
  const loose = all.filter((file) => comesLater(Object.values(scenes), file));
  const first = all.filter((file) => !loose.includes(file) && needs(scenes[FIRST], file));
  const shared = first.filter((file) => others.some(([, text]) => needs(text, file)));

  const packs = { 'assets/pack-0.bin': shared, 'assets/pack-1.bin': first.filter((file) => !shared.includes(file)) };
  const own = { [FIRST]: 'assets/pack-1.bin' };
  const lists = { [FIRST]: [] };
  for (const [name, text] of others) {
    own[name] = `assets/${name.replace(/\.toml$/, '')}.bin`;
    packs[own[name]] = all.filter((file) => !loose.includes(file) && !shared.includes(file) && needs(text, file));
    lists[name] = [name, own[name], ...loose.filter((file) => needs(text, file) && !needs(scenes[FIRST], file))];
  }

  const table = (name) => {
    const mine = [packs['assets/pack-0.bin'], packs[own[name]]];
    const sizes = [];
    const places = mine.flatMap((pack, i) => {
      let at = 0;
      const lines = pack.map((file) => {
        const line = `"${file}" = [${i}, ${at}, ${files[file]}]`;
        at += files[file];
        return line;
      });
      sizes.push(at);
      return lines;
    });
    return `\n[pack]\npacks = [${sizes.join(', ')}]\n\n[pack.files]\n${places.join('\n')}\n`;
  };
  return {
    packs,
    lists,
    scenes: Object.fromEntries(Object.entries(scenes).map(([name, text]) => [name, `${text.trimEnd()}\n${table(name)}`])),
  };
}

if (process.argv[2] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const folder = process.argv[2];
  const inside = (file) => path.join(folder, file);
  const all = readdirSync(folder, { recursive: true, withFileTypes: true })
    .filter((entry) => entry.isFile())
    .map((entry) => path.relative(folder, path.join(entry.parentPath, entry.name)).split(path.sep).join('/'));
  const texts = Object.fromEntries(
    all.filter((file) => /^[^/]+\.toml$/.test(file)).map((file) => [file, readFileSync(inside(file), 'utf8')]),
  );
  if (Object.values(texts).some((text) => /^\[pack\]/m.test(text))) {
    console.log('pack-scenes: an editor packed this bundle already');
    process.exit(0);
  }
  const bytes = Object.fromEntries(all.filter((file) => file.startsWith('assets/')).map((file) => [file, readFileSync(inside(file))]));
  const { packs, lists, scenes } = packScenes(
    texts,
    Object.fromEntries(Object.entries(bytes).map(([file, content]) => [file, content.length])),
  );
  for (const [pack, files] of Object.entries(packs)) writeFileSync(inside(pack), Buffer.concat(files.map((file) => bytes[file])));
  for (const file of new Set(Object.values(packs).flat())) rmSync(inside(file));
  for (const [name, text] of Object.entries(scenes)) writeFileSync(inside(name), text);
  for (const [name, list] of Object.entries(lists)) writeFileSync(inside(name.replace(/\.toml$/, '.json')), `${JSON.stringify(list)}\n`);
}
