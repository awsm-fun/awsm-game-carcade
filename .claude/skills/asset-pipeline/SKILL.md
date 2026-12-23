---
name: asset-pipeline
description: How to make, save, recover and export carcade's assets with Blender, awsm-scene and awsm-audio, and how they get into the game. Use when starting or working in any of these editors, importing models or textures, making sounds, exporting a bundle, or after an editor crash.
---

# From idea to game asset

The game loads what **awsm-scene** and **awsm-audio** export, and nothing else.
Anything may be used on the way there: Blender, ffmpeg, a script, a baker.
Check that a tool exists (`command -v`) before planning around it.

| Stage | Where it lives |
| --- | --- |
| Scripts that make models and textures | `tools/art/`, in git |
| Blender files, textures, sounds | `media/original/` |
| The scene and audio projects | `media/original/scene/`, `media/original/audio/` |
| Backups | `media/original/backups/` |
| What the game loads | `media/live/bundle/` (scene), `media/live/audio/` (audio) |

**`media/` is not in git, and never goes in.** It exists only where you work, so
nothing brings it back except your own backups. Never delete or empty it. A new
worktree doesn't have it: link it from the main checkout
(`ln -s <main checkout>/media media`).

## Which tool

- **Blender** for shape: cars, props, bevels, UVs, baking. A Python script that
  builds the model is the best source, because it can be read, reviewed and run
  again. The tools ending in `_for_cli` run Blender in the background; the others
  need it open with its add-on running.
- **awsm-scene** for everything that depends on the game's own renderer: final
  materials, custom shaders, light, environment, effects, cameras. Blender's
  picture won't match the game's, so don't polish these there.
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

## Exporting

1. Save first.
2. `export_player_bundle` with a `name`, and `out_dir` set to the full path of
   `media/live/bundle`. Keep textures compressed (KTX2) and meshes too (meshopt):
   `set_bundle_options` stores that in the project.
3. Run the game with it and compare with the editor. They can differ, and only the
   game counts.
4. Check the size against the budget in the `art-direction` skill.

Never edit an exported file by hand. Change the project and export again. (The
first scene, a box, was written by hand; the first export replaces it.)

## Sound

The `sound-design` skill says how sounds are made: as Rust worklets, in
`audio/worklets/`. The awsm-audio project (`media/original/audio/`) puts them together:
attach the built modules, route and level them, and arrange music. `save_project` writes
what the `awsm-audio-player` crate plays; copy it to `media/live/audio/`. Check with
`waveform` and `wav_stats` that a sound is neither silent nor clipped.

## Nothing private in the files

- Blender writes the folder path into every picture it renders. Turn off the
  "File" metadata, or strip it: `ffmpeg -i in.png -map_metadata -1 out.png`.
- Use relative paths in `.blend` files, and don't pack files you don't need.
- What the game loads is published with it. `task build` checks the result, pictures
  and compressed Blender files included.
