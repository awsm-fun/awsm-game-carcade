# carcade

Eight ridiculous cars, big weapons, and no game server: a car combat game for the
browser, played straight between the players. [Play it](https://awsm.fun/games/carcade/).

Play Arcade, against three bots: three minutes on a pier at golden hour, three in a
container port in the morning haze, where a crane picks up whoever stands on its marks, three
on an airfield in the swamp, where the lightning looks for whoever is highest, and three on a
hotel strip after the rain with a tram that doesn't stop. The pier and the strip
have a boss at the end. Or play five minutes against whoever is online, or friends you send
a link.

Every car has a special move of its own: the Marlin, a muscle car; Zest, a furious city car;
Repo, a rusty tow truck; Comet, a supercar with a rocket at its back; Big Kahuna, a surfers'
van that brings its own wave; Riptide, a lifeguard's buggy that pulls you under; Stretch, a
limousine with fireworks under its roof; and Mulch, a dustcart that swallows cars. There is a
machine gun, seven weapons to pick up, a slot machine that turns the match upside down, and
water to push each other into. A band plays along.

Under it is what that needs: C game code, WebGPU drawing in a thread of its own, sound made
while you play, and physics that every browser computes the same way and can rewind.

| Read | About |
| --- | --- |
| [docs/GAME.md](docs/GAME.md) | What makes it fun, and the rules of thumb behind it |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | The threads, the memory they share, and what happens in a frame |
| [docs/MULTIPLAYER.md](docs/MULTIPLAYER.md) | How four browsers agree on one match without a server |
| [docs/TEMPLATE.md](docs/TEMPLATE.md) | The runtime in depth, from the template this grew from. Its game and numbers aren't carcade's |

## Run it

```sh
git submodule update --init   # Box3D (after a fresh clone)
                              # media/ isn't in git: see below
task setup                    # checks the toolchain, with install hints
task dev                      # http://127.0.0.1:8000, rebuilds on every save
```

Saving a C file swaps the new build into the running page. `task` lists the
rest: `task test` (native tests), `task check` (everything CI runs),
`task e2e` (four real browsers at once), `task lobby:deploy` (the lobby),
`task build` (a release in `dist/`, for any static host), `task fmt`.

## How it fits together

```mermaid
flowchart LR
    page["Page<br/>JavaScript: input, HUD"] <--> bridge[("Shared memory")]
    app["App worker<br/>C: the game"] <--> bridge
    bridge <--> render["Render worker<br/>Rust: WebGPU"]
    page -- "what happens" --> audio["Audio thread<br/>Rust: every sound"]
    page -. "to meet other players" .-> lobby["Lobby<br/>Cloudflare Worker, C"]
```

## Where things are

- `app/src/sim/`: the match. Everything that decides who wins, and nothing else:
  `sim.h` is how to use it, `cars.c` and `tuning.h` are the numbers to play with.
- `app/src/game/`: the game around the match: input, camera, what is drawn where.
- `app/tests/`: tests without a browser. `test_drive` prints how each car handles,
  `test_bots 200` how often each one wins.
- `tools/art/`: scripts that make the arenas, for the match and for the drawing alike.
  `boardwalk.py`, `neon_mile.py`, `drydock.py` and `gladeport.py` write the shapes the match
  uses (`python3 tools/art/gladeport.py`). `task media:scene` builds everything one sees, with Blender:
  `pier.py` the Boardwalk, `strip.py` Neon Mile, `port.py` the Drydock, `airfield.py` Gladeport, `marlin.py`, `zest.py`, `repo.py`,
  `comet.py`, `kahuna.py`, `riptide.py`, `stretch.py` and `mulch.py` the cars, `coach.py`
  what they share, `things.py` props and effects, `shaders.py` what glows, burns and
  shimmers.
- `audio/`: the sound. `sounds/` has a crate for each kind (engine, tyres, blows, weapons,
  music), `mixer/` decides what is heard and from where: how loud everything is stands at
  the top of `director.rs`. `task audio:render` writes every sound to a file,
  `task audio:mix` a whole match, with levels and costs.
- `dom/`: the page. `keys.js` says which key and button does what, `touch.js` is for two
  thumbs, `hud.js` draws what lies over the match, `screens.js` the title, garage, pause,
  settings and results, `game.css` their look, `audio.js` starts the sound.
- `media/live/bundle/`: what the renderer loads: a scene file for each arena, and
  `assets/`. What it is made from is in `media/original/`. Media is too big for git, so
  all of `media/` is ignored. Without a scene the tests run, but the game doesn't: copy `media/live/`
  from another checkout, or make it: `task media:surfaces`, `task media:sky` and
  `task media:scene`, in that order.
- `app/src/agree/`: how four browsers agree on one match, with rollback.
  `app/tests/agree/` tries it on simulated bad networks and cheats.
- `app/src/net/`: how the four find each other and stay connected. `connect.c` and
  `online.c` in `app/src/game/` play a match with both. On the page, `dom/net.js` does what
  they say, and `dom/online.js` is what the screens use.
- `app/src/lobby/`: the lobby that introduces players, in C. `lobby.c` has the rules,
  `lobby_wire.h` every message between browser and lobby.
- `cloudflare/lobby/`: the Cloudflare Worker that runs it, as `lobby.wasm`.
- `taskfile/config.yml`: ports, names and addresses. Secrets are in `.env` (`.env.example`).
- `e2e/`: browser tests.
- `CLAUDE.md` and `.claude/`: how [Claude Code](https://claude.com/claude-code) works in this repo.
- `app/src/runtime/`, `dom/runtime/`, `renderer/`: the runtime, not game-specific.

## Rules to keep

- The renderer is Rust, in one worker; the game is C, in the other. The
  sound is Rust, in an audio worklet. The JavaScript in `dom/` and `cloudflare/` only passes on what
  a browser or Cloudflare gives to nothing else.
- The step must come out the same in every browser. It uses `+ - * /`, square root and
  Box3D's own maths, and nothing else: no `sinf` from a C library, no clock, no
  random numbers that aren't part of the game's state. `test_rewind` fails when a
  replay, or another compiler, gives anything else.
- Speed comes first: release builds of the renderer and the app are optimized for
  speed (`opt-level = 3`, `-O3`), not size. Measure on a release build (`task serve`).
- `bridge.h` is mirrored in `renderer/src/bridge.rs` and `dom/runtime/bridge.js`;
  a test compares them.

## Dependencies

awsm-renderer and awsm-renderer-kit go up together: each kit release is built for
one renderer. `glam` stays at the version awsm-renderer uses.

`app/vendored/monocypher` is [Monocypher](https://monocypher.org) 4.0.2's
Ed25519, unmodified, to check other players' signatures.

`package.json` holds dev tools only (wrangler, TypeScript, Playwright): the page
has no build step and no npm dependencies.

## Deploying

There are two parts. If both change, the lobby goes first.

- **The game:** `main-site` publishes it like its siblings. `task cdn:publish -- carcade`
  there builds this repo and uploads `dist/`, with the card in `meta.json`, to
  `cdn.awsm.fun/games/carcade/`.
- **The lobby:** `task lobby:deploy` here, to `carcade-lobby.awsm.fun`. It needs the
  same `.env` as the other AWSM repos (`.env.example`).

To show the game to somebody before that, `task preview` puts a build online at an
address of its own and prints the link. Previews are deleted after about two weeks. They
play against bots only: the lobby lets nobody in but the page on `cdn.awsm.fun`.

The GitHub Pages workflow (`.github/workflows/deploy.yml`) only runs when
started by hand, and can't build until it has somewhere to get `media/` from.

Licensed under [MIT](LICENSE-MIT) or [Apache-2.0](LICENSE-APACHE).
