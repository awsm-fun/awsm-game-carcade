---
name: art-direction
description: The look carcade aims for, how to get it without big downloads, and how to judge it. Use before making, changing or reviewing anything a player sees - models, materials, textures, shaders, lighting, effects, camera, interface - and when planning art work.
---

# Art direction

**The goal:** someone opens a link, and a few seconds later can't believe it is
running in a browser. Think of the richness of GTA 6: a warm, dense, sunlit
place with real weather in the air, where every surface answers to the light. We
borrow that ambition, never its assets, names, logos or places.

A big studio gets there with a hundred gigabytes. We have a few megabytes and
a very good renderer, so we get there with light, shaders and good decisions.

## What makes it look expensive

In order. Get each one right before spending effort on the next.

1. **Light.** One clear idea: a time of day, a strong sun, cooler shadows, a sky
   that lights the scene and shows up in the paint. Most of "AAA" is here, and it
   costs almost nothing to download.
2. **Shape.** Cars and landmarks you recognise from their outline alone, with
   bevelled edges that catch the light. Real proportions, real thickness.
3. **Materials.** Car paint with a clear coat and flakes, rubber, dusty glass, worn
   metal, wet asphalt. Vary roughness more than colour: that is what the eye reads
   as real.
4. **Wear and story.** Skid marks, puddles, oil, scraped paint, litter against
   the kerb, a place that existed before the match began.
5. **Motion.** Suspension, body roll, tyre smoke, dust that catches the sun, sparks,
   heat, palm shadows moving on the ground. A still scene looks cheap however
   good the screenshot is.
6. **Finish.** Haze, bloom, exposure and grading, all gentle. If you notice an
   effect, turn it down.

## The game comes first

Players follow their own car from behind, close to the ground, at speed, with up to
three rivals around them. At a glance they must be able to tell:

- which car is theirs, and which rival is which, also for colour-blind players
  (so not by colour alone);
- where missiles, pickups and walls are, and what can be driven through;
- what just hit them, and from where;
- where the road goes: the horizon, landmarks and light lead the eye.

Yellow and black stripes along an edge mean the same in every arena: here it goes
down. Give walls and parapets something else.

Keep the brightest and most saturated colours for these. The world stays a
step quieter. When beauty and reading the game conflict, the game wins.

What is drawn must match what the game simulates: the same walls, the same car
size. Effects never hide a car for longer than a moment.

## Budgets

Starting numbers. Change one if measurements say so, and say why in the pull
request.

| | Budget |
| --- | --- |
| Download before you can play | 12 MB, code included, as sent over the network |
| Download altogether | 25 MB; the rest arrives while playing |
| Frame rate | A steady 60 a second at 1080p on an ordinary laptop |
| GPU time on a fast computer | 8 ms at 1080p, which leaves room for slower ones |
| Texture sizes | A few square power-of-two sizes, 2048 only for what fills the screen |

Measure with the game's Stats panel and the network panel of a release build,
never by guessing. Lower quality settings must still look like the same place.

## A lot from a little

- **Generate instead of downloading.** Noise, dirt, puddles, asphalt grain, paint
  flakes, clouds and heat can all be a few lines of shader (custom WGSL materials).
- **Tile, then break it up.** One small tiling texture, blended by noise, vertex
  colours and world position, covers an arena without visible repeats.
- **Bake what doesn't move.** Occlusion and bounced light in one small shared map.
- **Pack channels.** Occlusion, roughness and metalness share one texture. Masks do too.
- **Trim sheets and decals** give kerbs, walls, signs and markings detail from one
  shared texture.
- **Reuse with variation.** Few meshes, many instances, with different scale,
  rotation, tint and wear. One car body can become four with paint, kit and decals.
- **Spend triangles on outlines** and let normal maps do the rest. The back of your own
  car fills the screen for the whole match, so it deserves the most. Its underside shows
  only when it flips.
- **Three distances.** What you drive past is detailed, what you see across the arena is
  simple, and the skyline is a picture.
- **Fake what is expensive.** Billboards beyond the arena, animated texture
  coordinates for water, a light cone as a mesh.
- **Few materials.** Each different combination of features compiles its own
  shader, which costs loading time. Reuse one with other values.

## How to work

1. **Look first.** Collect what the real thing looks like: photos of places, cars and
   light, described in your notes. Name the three things that make them work.
2. **Block it out** with plain shapes at the right scale, in the game's real
   camera. Settle light and composition before any detail.
3. **For a big choice, make two or three quick studies** and compare them side by side.
   Keep one, and say why.
4. **Finish one corner completely** before spreading out. It sets the standard, and shows
   what the whole will cost.
5. **Judge it in the game, moving,** at the size players see it. An editor
   screenshot proves little.

## Judging it

Take a screenshot from the game and be hard on it:

- Shrink it to a thumbnail. Is it still clear what matters?
- Turn it grey. Do the cars still stand out?
- Would someone stop scrolling for this? If not, what is the weakest thing in it?
- Does anything look like a default: untouched grey, perfectly sharp edges, even
  roughness, repeating texture, flat ambient light?
- Is it the same world everywhere, the menus included?

Fix the weakest thing and look again. Do at least three rounds before calling
anything finished. For a big piece, ask the `tech-lead` agent to look at the
screenshots without telling it what you think of them.

## What we may use

Our own work, or work that is free for any use (CC0). Write where it came from in
`docs/CREDITS.md`, also when no credit is required. No real car makers, brands,
logos or number plates.
