// Keeps private details out of this public repository: folder paths, names and
// addresses of the computer it is worked on, and the secrets in `.env`.
//
//   node tools/check-public.mjs                 every tracked file, as it is now
//   node tools/check-public.mjs --folder dist   a folder, such as a build to publish
//   node tools/check-public.mjs --pre-push      the commits being pushed (.githooks/pre-push)
//   node tools/check-public.mjs --text <file>   one text, such as a PR description
//
// It looks inside binary files too: Blender writes folder paths into its
// renders and its .blend files.
import { execFileSync } from 'node:child_process';
import { existsSync, lstatSync, readdirSync, readFileSync } from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { zstdDecompressSync } from 'node:zlib';

const git = (...args) => execFileSync('git', args, { maxBuffer: 1 << 30, stdio: ['ignore', 'pipe', 'pipe'] });
const lines = (buffer) => buffer.toString().split('\n').filter(Boolean);

/** What must not appear, as [what to call it, pattern]. */
function patterns() {
  const found = [
    ['a home folder path', /(?<![\w.])\/(?:Users|home)\/(?!runner\b)\w[\w.-]*/],
    ['a home folder path', /[A-Za-z]:\\{1,2}Users\\{1,2}\w/],
    ['a temporary folder path', /\/private\/(?:tmp|var)\/|\/var\/folders\/\w/],
  ];
  const escape = (value) => value.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
  const literal = (name, value) => found.push([name, new RegExp(`(?<![\\w.])${escape(value)}(?!\\w)`, 'i')]);
  const home = os.homedir();
  if (home.length > 5) found.push(['your home folder', new RegExp(escape(home), 'i')]);
  const host = os.hostname().split('.')[0];
  if (host.length > 5 && host !== 'localhost') literal("this computer's name", host);
  for (const address of Object.values(os.networkInterfaces()).flat()) {
    if (!address.internal) literal("this computer's network address", address.address);
  }
  for (const [name, value] of secrets()) literal(`the value of ${name} from .env`, value);
  return found;
}

/** The values in `.env`; a worktree reads the main checkout's. */
function secrets() {
  let file;
  try {
    file = path.join(path.dirname(git('rev-parse', '--path-format=absolute', '--git-common-dir').toString().trim()), '.env');
  } catch {
    return [];
  }
  if (!existsSync(file)) return [];
  return readFileSync(file, 'utf8')
    .split('\n')
    .map((line) => line.match(/^\s*(?:export\s+)?(\w+)\s*=\s*(.*?)\s*$/))
    .filter(Boolean)
    .map(([, name, value]) => [name, value.replace(/^(['"])(.*)\1$/, '$2')])
    .filter(([, value]) => value.length >= 12);
}

/** The problems in one file or text. Never repeats the private value itself. */
export function check(where, bytes, rules) {
  let text = bytes.toString('latin1');
  if (bytes.length > 4 && bytes.readUInt32LE(0) === 0xfd2fb528) {
    try {
      text = zstdDecompressSync(bytes).toString('latin1');
    } catch {
      return [`${where}: compressed in a way this check can't read; save it uncompressed`];
    }
  }
  const binary = text.includes('\0');
  const problems = new Set();
  for (const [name, pattern] of rules) {
    // In a binary file, any byte can come right before a path.
    const match = (binary ? new RegExp(pattern.source.replace('(?<![\\w.])', ''), pattern.flags) : pattern).exec(text);
    if (!match) continue;
    const line = text.slice(0, match.index).split('\n').length;
    problems.add(binary ? `${where}: contains ${name}` : `${where}:${line}: contains ${name}`);
  }
  return [...problems];
}

/** Files that stay out of git: private notes, secrets, and media (it is too big). */
const unwanted = (file) => /^(docs\/reference|notes|media)\/|(^|\/)\.(env|dev\.vars)(\.(?!example$)[^/]*)?$/.test(file);

function checkCommits(commits, rules) {
  const problems = [];
  const seen = new Set();
  for (const commit of commits) {
    const short = commit.slice(0, 8);
    problems.push(...check(`message of ${short}`, git('log', '-1', '--format=%B', commit), rules));
    const changes = git('diff-tree', '-r', '-m', '--root', '--no-commit-id', '-z', '--diff-filter=d', commit).toString().split('\0');
    for (let i = 0; i + 1 < changes.length; i += 2) {
      const [, mode, , blob] = changes[i].split(' ');
      const file = changes[i + 1];
      if (mode === '160000' || seen.has(blob + file)) continue;
      seen.add(blob + file);
      if (unwanted(file)) problems.push(`${file} (${short}): this file stays out of git`);
      problems.push(...check(`${file} (${short})`, git('cat-file', 'blob', blob), rules));
    }
  }
  return problems;
}

/** git tells a pre-push hook what it pushes: `<ref> <commit> <remote ref> <remote commit>`. */
function pushedCommits() {
  const commits = new Set();
  for (const line of lines(readFileSync(0))) {
    const [, local, , remote] = line.split(' ');
    if (/^0+$/.test(local)) continue; // deletes a branch
    const known = /^0+$/.test(remote) ? [] : [`^${remote}`];
    let list;
    try {
      list = git('rev-list', local, ...known, '--not', '--remotes');
    } catch {
      list = git('rev-list', local, '--not', '--remotes'); // the remote's commit isn't here
    }
    for (const commit of lines(list)) commits.add(commit);
  }
  return commits;
}

function checkTree(rules) {
  const problems = [];
  for (const file of git('ls-files', '-z').toString().split('\0').filter(Boolean)) {
    if (unwanted(file)) problems.push(`${file}: this file stays out of git`);
    const stat = lstatSync(file, { throwIfNoEntry: false });
    if (stat?.isFile()) problems.push(...check(file, readFileSync(file), rules));
  }
  return problems;
}

function checkFolder(folder, rules) {
  return readdirSync(folder, { recursive: true, withFileTypes: true })
    .filter((entry) => entry.isFile())
    .map((entry) => path.join(entry.parentPath, entry.name))
    .flatMap((file) => [
      ...(/\.test\.\w+$/.test(file) ? [`${file}: a test, which players don't need`] : []),
      ...check(file, readFileSync(file), rules),
    ]);
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const [mode, file] = process.argv.slice(2);
  const rules = patterns();
  let problems;
  if (mode === '--pre-push') problems = checkCommits(pushedCommits(), rules);
  else if (mode === '--folder') problems = checkFolder(file, rules);
  else if (mode === '--text') problems = check(path.basename(file), readFileSync(file), rules);
  else {
    process.chdir(git('rev-parse', '--show-toplevel').toString().trim());
    problems = checkTree(rules);
  }
  if (problems.length) {
    console.error(`These must not be published:\n  ${problems.join('\n  ')}`);
    if (mode === '--pre-push') console.error('Nothing was pushed. Remove them from the commits themselves: a later commit still leaves them in the history.');
    process.exit(1);
  }
}
