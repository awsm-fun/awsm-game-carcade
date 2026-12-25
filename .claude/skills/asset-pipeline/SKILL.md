---
name: asset-pipeline
description: How carcade's scene and other assets are made - by scripts in tools/art run with Blender, with awsm-scene and awsm-audio to try things out - and how they get into the game. Use when starting or working in any of these editors, importing models or textures, making sounds, exporting a bundle, or after an editor crash.
---

# From idea to game asset

**Scripts make the scene.** `tools/art/` works out everything one sees and writes
`media/live/bundle/`, the same format that awsm-scene exports. Never edit that folder by
hand, and don't export into it: change the script and run it again. A script can be read,
reviewed and repeated, and it knows the pieces the game collides with.

| To change | Run |
| --- | --- |
| Textures and liveries (`textures.py`, `livery.py`) | `task media:surfaces` |
| The skies and their light (`sky.py`, `blue_sky.py`, `white_sky.py`, `storm_sky.py`) | `task media:sky` |
| Anything else: the arenas (`pier.py`, `strip.py`, `port.py`, `airfield.py`), cars, props, effects, shaders, light | `task media:scene` |
| What an arena's walls and ramps are for the match (`boardwalk.py`, `neon_mile.py`, `drydock.py`, `gladeport.py`) | `python3 tools/art/<name>.py`, then `task media:scene` |

Then `task build`, and look at it in the game. Use the editors, Blender's window, ffmpeg
or anything else to try out an idea; what you keep goes into a script. Check that a tool
exists (`command -v`) before planning around it.

| Stage | Where it lives |
| --- | --- |
| Scripts that make models and textures | `tools/art/`, in git |
| Blender files, textures, sounds | `media/original/` |
| Editor projects, to try things out | `media/original/scene/`, `media/original/audio/` |
| Sounds written to files, to listen to | `media/original/audio/renders/` |
| Backups | `media/original/backups/` |
| What the game loads | `media/live/bundle/`. Sound is code: `audio/` |

**`media/` is not in git, and never goes in.** It exists only where you work, so
nothing brings it back except your own backups. Never delete or empty it. A new
worktree doesn't have it: link it from the main checkout
(`ln -s <main checkout>/media media`).

## Which tool

- **Blender**, run by the scripts, for shape: bevels, lettering, shade in the corners.
  The tools ending in `_for_cli` run it in the background; the others need it open
  with its add-on running.
- **The game itself** to judge materials, light, shaders and effects: Blender's picture
  won't match it. Build into another folder and compare before you replace the scene.
- **awsm-scene** to try out what depends on the renderer, such as a new shader: it
  shows at once what a rebuild shows in a minute.
- If one of them fights you, try the other. A polished result matters more than
  where it was made.

## Starting the editors

`awsm-scene` and `awsm-audio` each need two things: their server, and one browser
tab with the editor in it.

1. `task editors` runs both servers (ports 9086 and 9171). Claude Code connects to
   them when it starts, so they should be running before that.
2. Open the editor with the `chrome-headless` tools:
   - `https://scene.awsm.fun/?mcp=http://127.0.0.1:9086`
   - `https://audio.awsm.fun/?mcp=127.0.0.1:9171`
3. Call `pairing_status` until it says `editor_connected: true`. The editor's own
   "MCP connected" label can be wrong.

In a normal browser, Chrome first asks a person to allow connecting to this
computer. `chrome-headless` is set up not to, so don't use it to visit other sites.

If the `awsm-scene` or `awsm-audio` tools are missing or stop answering, make sure
the servers run and use `node tools/editor.mjs scene <tool> '<arguments>'` (or
`audio`). It reaches the same tools without Claude Code's connection.

Each server works with one tab. Only one agent at a time may use an editor.

Read the renderer's own guides before you start:
[building scenes](https://github.com/awsm-fun/awsm-renderer/blob/main/docs/AGENT_GUIDE.md),
[assets](https://github.com/awsm-fun/awsm-renderer/blob/main/docs/ASSET_WORKFLOWS.md),
[every tool](https://github.com/awsm-fun/awsm-renderer/blob/main/docs/MCP.md).

## Save often

**The scene editor can crash, and everything since the last save is gone.** Save:

- after every step you wouldn't want to do again, and at least every ten minutes;
- before anything heavy: importing a model, a new shader, changing the
  environment, exporting, `verify_roundtrip`.

How: `save_project` with `out_dir` set to the full path of `media/original/scene` (in
the audio editor, `path` set to that of `media/original/audio`). Without `out_dir`,
the scene is only saved to a temporary folder.

Saving replaces the last save, so a broken scene can overwrite a good one. Look
at it first, and **back up each good state**:

```sh
cd media/original && mkdir -p backups && cp -R scene backups/scene-$(date +%m%d-%H%M)
```

Do the same with `media/live/` before an export replaces it. Git can't undo any
of this.

### After a crash

1. Open the editor in a new tab, and restart the server if it is gone too.
2. Wait for `pairing_status`, then `load_project_from_path` (audio: `open_project`).
3. `wait_render_settled`, then compare a screenshot with the last good one.
4. If the save is broken, copy the last good backup over `scene/` and load that.
5. If the same step crashes it twice, do it another way: smaller, or in Blender.
   Write down what happened.

## Working in the scene editor

- After every change: `wait_render_settled`, then a screenshot. Earlier, you see a
  half-finished frame.
- Files come in by URL. Serve the folder locally, with CORS allowed.
- Call `get_material_contract` before writing a shader and
  `get_material_diagnostics` after. A black mesh usually means it didn't compile.
- The game finds nodes by name. Give them clear names, and change one only
  together with the code that uses it.
- 1 unit is 1 metre, +Y is up. Apply scale and rotation in Blender before export.
- `purge_unused` before exporting, `get_memory_stats` to see what it costs.

## The scene's format

`bundle.py` writes `scene.toml`, the models and the shaders for the version of
awsm-renderer in `renderer/Cargo.toml`. The renderer skips keys it doesn't know without a
word, so `tools/art/pack/` looks for them and stops. After an upgrade, change the version in
its `Cargo.toml` too, run `task media:scene`, and compare pictures from before and after:
a value can also change its meaning. `app/src/game/view.c` finds nodes by name; change one only together
with it.

Models are packed by `tools/art/pack/`, which also works out the tangents of what wears a
normal map: left to the renderer, that takes most of the start. `task media:build` then
puts models and textures together into a few `.bin` files, and the site compresses those.
So what counts for the budget in the `art-direction` skill is a pack's size after `brotli
-q 11`.

## Sound

All of it is code, in `audio/`, and none of it is media: see the `sound-design` skill.
`task audio:render` and `task audio:mix` write files to listen to into
`media/original/audio/renders/`. awsm-audio is there to try things out, and for music.

## Nothing private in the files

- Blender writes the folder path into every picture it renders. Turn off the
  "File" metadata, or strip it: `ffmpeg -i in.png -map_metadata -1 out.png`.
- Use relative paths in `.blend` files, and don't pack files you don't need.
- What the game loads is published with it. `task build` checks the result, pictures
  and compressed Blender files included.
