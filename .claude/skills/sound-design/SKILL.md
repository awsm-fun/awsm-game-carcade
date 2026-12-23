---
name: sound-design
description: How carcade's sounds are designed, built as Rust audio worklets, placed in the world, mixed and checked without ears. Use before making, changing or reviewing any sound - engines, tyres, crashes, weapons, explosions, ambience, interface, music - or the audio code around them.
---

# Sound design

**The goal:** with your eyes closed, you know what you are driving, how fast, on what,
who is behind you, and that the last hit really hurt.

## Where a sound comes from

**The feel of a sound is made in a Rust audio worklet, sample by sample.** Its material,
weight, grain, attack and how it answers to force are DSP that we write. Don't try to
reach a timbre by stacking oscillators, noise buffers, filters and wave shapers from
Web Audio. That road ends in something that sounds like Web Audio.

**Nodes do what they are for:**

| Web Audio node | Use it for | Not for |
| --- | --- | --- |
| Gain | Levels, fades, ducking, buses | Shaping an attack |
| Panner | Placing a sound in the world | |
| Convolver | The space around it: garage, street, open air | |
| Compressor | A limiter at the very end | Making things punchy |
| Biquad filter | A mix decision: muffled while paused | The colour of a material |
| Oscillator | A plain, predictable signal: a slow wobble, a test tone | An engine |
| Buffer source | Playing something already rendered | |

If you are choosing node settings to make something *sound like* metal, stop and
write the worklet.

## Design from the physics

Before any code, write down:

1. **What makes the energy?** Combustion pulses, rubber slipping, a blow, escaping gas.
2. **What rings?** Thin sheet metal, a heavy chassis, glass, a concrete wall. How big,
   how damped, which partials die first?
3. **What changes when it is stronger?** Never only the level. A harder hit is shorter,
   brighter and denser, then lower and longer in the body. A faster slip is brighter.
4. **What does the game know about it?** Speed, load, slip, throttle, impact speed, the
   surface. These become the worklet's parameters.
5. **What is it like to be in the way of it?** That is the feeling you are after.

Techniques that fit: modal synthesis for anything struck; pulses through a waveguide
for engines and exhausts; filtered noise with a stick-slip model for tyres; many small
random events for debris, glass and gravel; layered noise bursts with a falling low
sweep for explosions; FM or physical models for the interface and music.

### What carcade needs

- **Engines.** The sound you hear most, so the first to get right. Combustion pulses in
  the engine's real firing order, through its exhaust and intake. Load changes the
  timbre: pulling hard, coasting and lifting off are different sounds at the same
  revs. Gear changes, turbo flutter, crackle. Every car is recognisable.
- **Tyres.** Rolling, scrubbing, sliding and spinning, on each surface, driven by the
  real slip and load of each wheel.
- **Impacts.** Metal on metal, on concrete, on glass, on water. Scraping that lasts as
  long as the contact does. Suspension hitting its stops.
- **Weapons and explosions.** Each weapon known by its first tenth of a second. An
  incoming missile must be heard before it is seen. A close explosion takes the rest of
  the mix down for a moment.
- **The place.** Sea, wind, neon hum, a distant fair, passing under a bridge.
- **Interface and music.** The same world as the rest, never louder than the game. A tune
  may use samples rendered from our own instruments.

## In the world

- The listener follows the camera, but sits near the car, not at the camera's distance.
  Otherwise everything collapses to the middle.
- **Short, sudden sounds use the equal-power panner.** HRTF crossfades when a source
  jumps, which smears an attack. Continuous sounds that move smoothly, such as engines,
  can use HRTF on a desktop.
- Distance is level *and* tone: far is duller, and behind you duller still. Give the
  worklet an `air` parameter for it.
- Web Audio has no Doppler effect. Do it in the worklet, from the speed towards the
  listener. For passing cars and missiles it is half the thrill.
- Send positions slightly ahead (position + velocity × the smoothing time), so that fast
  things don't lag behind themselves.

## How it is built

- One crate per family of sounds in `audio/worklets/`, on `awsm-audio-worklet`, built as
  both `cdylib` (the module) and `rlib` (for rendering it to a file on your own
  computer). The awsm-audio project attaches the modules; the player crate plays them.
- **Voices are persistent.** Start a small pool once. To play, set the parameters and
  change `trigger` last. Don't build a graph for each hit.
- Silence is free: an idle voice returns at once.
- In `process`: no allocation, no locks, no panics, nothing that can become NaN. Work out
  slow things (coefficients, envelopes) once every 16 samples.
- Optimize for speed, not size.
- The C game says what happened, with how much force and where. The page passes it on. The
  sound decides what that sounds like. Nothing in the audio ever feeds back into the
  game.
- Multiplayer rewinds: the game may play the same moment again. A sound starts once per
  event, not once per replay.
- Choose what to play when there is too much: your own car, what threatens you, then what
  is loudest where you are.

## Checking a sound without hearing it

1. **Write its targets first:** peak and average level against its neighbours, how long
   the attack takes and the tail lasts, where its energy lies, how these move from weak to
   strong.
2. **Render it** with the crate's `examples/render.rs`: a WAV per case, weak, medium and
   strong, and one long scene with the real sequence of forces (a lap, a skid, a crash).
3. **Look at it.** `ffmpeg -i x.wav -lavfi showspectrumpic=s=1200x600 x.png` draws a
   spectrogram, which you can open and read: attacks, partials, tails, steps that would
   click, energy where there should be none. `ffmpeg -i x.wav -af ebur128 -f null -` gives
   loudness.
4. **Compare** weak with strong (more than louder?), car with car (tell them apart?), and
   the sound with recordings of the real thing if you can find free ones.
5. **Then the mix:** render the busiest ten seconds of a match. Nothing clips, your own
   engine doesn't bury a warning, and quiet moments stay quiet.

Usual mistakes: everything too loud and bright; noise through ringing filters, which
sounds like tin; one pitch repeating exactly, so vary each hit a little; a loop you can
hear repeat; a click where a parameter jumped.

Keep the renders in `media/original/audio/renders/`, named by date, for the maintainer
to listen to. Say plainly in the pull request that nobody has heard it yet.

## Budget

- All sound code and data together: 1.5 MB as sent over the network.
- The busiest moment: under a quarter of the audio thread's time on a fast computer,
  because a phone has several times less.
