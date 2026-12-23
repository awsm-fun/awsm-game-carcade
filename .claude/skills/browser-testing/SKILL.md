---
name: browser-testing
description: How to run carcade in a real browser and check that it works - headless Chrome, several players, performance, screenshots. Use to verify any change a player would notice, to debug something that only happens in the browser, or to take a screenshot of the game.
---

# Testing in the browser

Use the `chrome-headless` tools. It is real Chrome with the real GPU, only without
a window, so WebGPU, threads and 60 frames a second all work.

Fall back to the ordinary `chrome-devtools` tools when headless itself is the
problem: something needs a visible window, fullscreen or sound, or you suspect
that headless behaves differently. Say in your report which one you used.

## The usual round

1. `task dev OPEN=` in the background. It serves the game and the lobby, and
   rebuilds on save. For anything about speed or size use `task serve OPEN=`, a
   release build.
2. Open the page and wait until it says it is playing.
3. **Look at a screenshot.** A page without errors can still be black.
4. Do what a player would do: press keys, start a match, resize, reload.
5. Read the console. An error or a new warning is a finding, even when it looks fine.
6. Close the page and stop the server.

Every page tool takes a `pageId`. Agents share the browser, so open your own page
and leave the others alone.

## Several players

`task e2e` runs four real browsers at once (Chromium, Firefox and WebKit). It tests
what `task build` last built, so build first. Add a test there for every
multiplayer bug you fix.

A hidden or covered tab may stop drawing. Four players in four tabs of one window
don't show what four people would see. Use `task e2e` for that.

## Performance

- The Stats panel in the game shows frame, CPU and GPU times. Let it run for ten
  seconds before reading it.
- Measure with nothing else running: one game, no builds, no Blender.
- Compare before and after on the same view at the same size, and give both
  numbers. One number says little.

## What counts as tested

You saw it work, in this build, after your last change. If you couldn't test
something (a phone, a real network, sound), say so plainly.
