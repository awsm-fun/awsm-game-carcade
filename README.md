# carcade

Four-player top-down car combat, straight between browsers. So far there is one
box, loaded from a GLB, that you push around an arena.

## Run it

```sh
git submodule update --init   # Box3D (after a fresh clone)
task setup                    # checks the toolchain, with install hints
task dev                      # http://127.0.0.1:8000, rebuilds on every save
```

Saving a C file swaps the new build into the running page. `task` lists the
rest: `task test` (native tests), `task check` (everything CI runs),
`task e2e` (four real browsers at once), `task lobby:deploy` (the lobby),
`task build` (a release in `dist/`, for any static host), `task fmt`.

## How it fits together

Three threads share one block of memory, the bridge block
(`app/src/runtime/bridge.h`):

| Thread | Code | Does |
| --- | --- | --- |
| app worker | `app/`, C23 | the game, at 60 fixed steps a second |
| render worker | `renderer/`, Rust | draws with [awsm-renderer](https://github.com/awsm-fun/awsm-renderer) (WebGPU), blending between steps |
| page | `dom/`, plain JS | input, HUD, settings, stats |

The structure is dreidel-derby's, which began as the template described in
[docs/TEMPLATE.md](docs/TEMPLATE.md). That document covers the runtime in
depth; its game, sound and numbers are the template's, not carcade's.

## Where things are

- `app/src/game/`: the game. `game.h` has the tuning numbers, `game.c` the loop.
- `app/tests/game/`: its tests, without a browser.
- `dom/game.js`: which keys reach the game, and the HUD's words.
- `media/bundle/scene.toml`: the scene. The box is `media/bundle/assets/…a1.glb`.
- `app/src/lobby/`: the lobby that will introduce players, in C. A skeleton so far.
- `cloudflare/lobby/`: the Cloudflare Worker that runs it, as `lobby.wasm`.
- `taskfile/config.yml`: ports, names and addresses. Secrets are in `.env` (`.env.example`).
- `e2e/`: browser tests.
- `app/src/runtime/`, `dom/runtime/`, `renderer/`: the runtime, not game-specific.

## Rules to keep

- The renderer is Rust, in one worker; everything else is C, in the other. The
  JavaScript in `dom/` and `cloudflare/` only passes on what a browser or
  Cloudflare gives to nothing else.
- The step uses only `+ - * /` and square root, so every browser computes the
  same match.
- `bridge.h` is mirrored in `renderer/src/bridge.rs` and `dom/runtime/bridge.js`;
  a test compares them.

## Dependencies

`renderer/vendored/awsm-renderer-kit` is a copy of the kit's v0.1.9 crates set to
awsm-renderer 0.49, because no kit release supports that yet. Remove it when one
does (see its README). `glam` stays at the version awsm-renderer uses.

`app/vendored/monocypher` is [Monocypher](https://monocypher.org) 4.0.2's
Ed25519, unmodified, to check other players' signatures.

`package.json` holds dev tools only (wrangler, TypeScript, Playwright): the page
has no build step and no npm dependencies.

## Deploying

There are two parts, and neither has been deployed yet.

- **The game:** `main-site` publishes it like its siblings. `task cdn:publish -- carcade`
  there builds this repo and uploads `dist/`, with the card in `meta.json`, to
  `cdn.awsm.fun/games/carcade/`.
- **The lobby:** `task lobby:deploy` here, to `carcade-lobby.awsm.fun`. It needs the
  same `.env` as the other AWSM repos (`.env.example`).

The GitHub Pages workflow (`.github/workflows/deploy.yml`) only runs when
started by hand.

Licensed under [MIT](LICENSE-MIT) or [Apache-2.0](LICENSE-APACHE).
