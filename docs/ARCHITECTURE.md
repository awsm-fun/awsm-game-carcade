# Architecture

How carcade is put together, and why. How players agree on one game without a
server is in [MULTIPLAYER.md](MULTIPLAYER.md), and why the game is the way it is in
[GAME.md](GAME.md). The runtime's finer points are in
[TEMPLATE.md](TEMPLATE.md), the document of the template it grew from.

The game is a match against three bots or three other people, with eight cars and four
arenas.

## The idea

The game must never wait for the drawing, and the drawing never for the page. So
each has a thread of its own, written in the language that suits it, and they share
one block of memory instead of sending each other messages.

```mermaid
flowchart LR
    subgraph browser["One player's browser"]
        page["<b>Page</b><br/>JavaScript, dom/<br/>input, HUD, menus, network sockets"]
        app["<b>App worker</b><br/>C, app/<br/>the game, 60 steps a second"]
        render["<b>Render worker</b><br/>Rust, renderer/<br/>awsm-renderer on WebGPU"]
        audio["<b>Audio thread</b><br/>Rust, audio/<br/>every sound, made as you hear it"]
        bridge[("<b>Bridge block</b><br/>shared memory")]
    end
    page -- "keys, gamepad, pointer" --> bridge
    bridge -- "score, events" --> page
    bridge <--> app
    bridge -- "poses, commands" --> render
    render -- "frame tick, what the scene holds" --> bridge
    page -- "what happened, where, how hard" --> audio
```

| Part | Decides | Never does |
| --- | --- | --- |
| App worker (C) | Everything that happens in the game | Wait for a frame to be drawn, or for the network |
| Render worker (Rust) | How it looks | Change the game |
| Audio thread (Rust) | How it sounds | Change the game |
| Page (JavaScript) | Nothing. It passes on what only a page can reach | Hold rules or game state |

## The bridge

One block inside the C program's own memory, described in one file:
[`app/src/runtime/bridge.h`](../app/src/runtime/bridge.h). The C code uses it
through plain pointers. The other two threads read and write it through views on the
same memory. Nothing is turned into JSON.

| In it | From → to | What for |
| --- | --- | --- |
| Input state | page → app | What the player holds, pointer, canvas size |
| Snapshots | app → renderer | The camera and up to 1024 poses for each of the last 32 steps |
| Four queues | between all three | Things that happen once: a key press, a new object, a sound |
| Two rings of bytes | page → app, app → page | Messages of any length: packets, signatures |
| Counters | all → page | The Stats panel |

- A reader never sees a half-written snapshot: each has a version number that is odd
  while it is being written, and readers check it before and after.
- Each queue has one writer and one reader, so none needs a lock.
- A full ring of bytes leaves new messages out, and counts them. Packets are left out
  first, because they may get lost anyway, so there is still room for a signature.
  Neither side trusts a length it finds there.
- The layout is mirrored in `renderer/src/bridge.rs` and `dom/runtime/bridge.js`.
  `task app:check` compares all three, so they can't drift apart unnoticed.

## One frame

The screen sets the pace. The game always moves in steps of 1/60 second, whatever the
screen does, and the renderer blends between the two newest steps.

```mermaid
sequenceDiagram
    participant P as Page
    participant B as Bridge
    participant A as App worker (C)
    participant R as Render worker (Rust)
    P->>B: this frame's input
    R->>B: the frame's time, and a tick
    B-->>A: wakes up
    A->>A: as many 1/60 s steps as the time asks for
    A->>B: one snapshot per step
    R->>B: waits a moment for them, then reads two
    R->>R: blends, draws
    B-->>P: score, events
```

Because the renderer waits a moment for the app, a key press shows in the very frame
it belongs to. If the app is late, the renderer draws the newest thing it has and
counts it, so you can see it in the Stats panel.

## A match with others

Against bots the match goes with the frames, and stands still while nobody looks. With
others it can't: they would wait. So the app then also wakes up when the page has
written something, and after 25 ms at the latest, and goes on whether there is a frame
or not. What time it is comes from [`agree`](MULTIPLAYER.md), which stays with the other
players: its clock runs a little faster or slower, and leaps ahead after a sleep.

```mermaid
flowchart LR
    others(["Lobby and<br/>the other three"]) <--> page["Page<br/>connections, key"]
    page <-- "rings of bytes" --> net["<b>net/</b><br/>who is there"]
    net <-- "packets,<br/>signatures" --> online["<b>online.c</b>"]
    online <--> agree["<b>agree/</b><br/>which moves count,<br/>and what time it is"]
    agree -- "step, save, go back" --> replay["<b>replay.c</b>"]
    replay --> sim["<b>sim/</b><br/>the match"]
    replay -- "once a frame:<br/>what is new" --> draw["Camera, effects,<br/>HUD, sound"]
```

- **The past changes, the picture doesn't jump.** The last ticks are played again
  whenever a guess was wrong. A frame shows only the newest state. What was corrected
  glides to its new place within a tenth of a second (`smooth.c`).
- **Nothing is said twice.** An event that comes again, even a few ticks earlier or
  later, is recognized (`said.c`). What was guessed wrong can't be taken back, so a hit
  may be heard that never was. A wreck and its points are only told to the page once they
  are settled, a little over half a second later. The car is seen exploding at once.
- **The page decides nothing.** It opens the connections that `net/` asks for, passes on
  bytes and signs. So all rules and timers are in C, and can be tested without a browser.
- **A hidden page** gets no picture and no sounds, but packets still go in and out. The
  app calls `postMessage` to say that something is there, because a hidden page has no
  frames in which it could look.
- **The screens for it** are the page's own (`dom/together.js`): your name, the invite
  link, the four who meet, a match with too few left. They follow `page.online.state`, not
  the game. While you wait you drive against bots. Escape only opens a menu, since nobody
  can stop the others. Names are typed by strangers, so they only ever go through
  `textContent`.
- The 16 saves are 24 MB, taken when the first such match starts. A match against bots
  has none of this.

## The game step

The code is in [`app/src/sim/`](../app/src/sim/sim.h). `drive.c` moves the cars, `fight.c`
has weapons, damage and points, and `bots.c` drives whoever has no player, by a map of
the arena that `nav.c` works out from its shapes. `special.c` has each car's special
move, `jackpot.c` the slot machine, `wheel.c` the Ferris wheel once it is loose, and
`boss.c` what the bosses share, `claw.c` the Boardwalk's, `runaway.c` Neon Mile's and
`lift.c` the Drydock's.

Everything that decides a match happens in one function: the old state and the players'
inputs go in, the new state and a list of events come out.

```mermaid
flowchart LR
    old["State at tick n"] --> step
    inputs["Every player's input"] --> step
    step["<b>step()</b><br/>cars, physics, weapons,<br/>damage, bots, score"] --> new["State at tick n + 1"]
    step --> events["Events<br/>a hit, a shot, a wreck"]
    new --> draw["Camera, effects, HUD"]
    events --> draw
    events --> sound["Sound"]
```

It must give **exactly** the same result in every browser, and it must be possible to
go back and play it again. That is what makes a game without a server possible. So:

- It uses `+ - * /`, square root and Box3D's own maths, and nothing else. No clock, no
  `sinf` from a C library. Random numbers are part of the state.
- Cameras, effects and sound are outside it. They look at the state, and never change
  it.

**Rewinding the physics.** [Box3D](https://github.com/erincatto/box3d) can't go back to
an earlier moment by itself. But it lets us provide its memory, so all of it is kept
in one block, and restoring a copy of that block restores the world. That is also why
the physics run on one thread, and why there is only ever one match in a program.

We tested this before building on it: a five-minute match with four cars, loose
boxes, rockets and explosions, rewound 1,171 times by up to half a second. All 18,000
replayed ticks were identical to the last bit, and the browser build gave the same
result as the native one.

| Measured in wasm, on one fast laptop | |
| --- | --: |
| One tick of physics | 0.08 ms |
| Saving or restoring everything (0.7 MB, at most 1 MB) | 0.016 ms |
| Going back half a second and playing it again | about 2.5 ms |

## Driving

A car is one solid body on four wheels. Each wheel is a ray downwards, and where it
meets the ground a Box3D tyre joint holds the car up and keeps it from slipping
sideways. On top of that comes help, because a real car is hard to drive with four keys:
the nose follows the steering, a slide opens to an angle and stays there, a car in the
air can be turned, and one on its roof gets up again. One that can't get
away from where it is comes back somewhere else, like one that fell in the sea.

## Fighting

- **Points** are for wrecks: more for a ram or a push into the sea than for a shot, more
  again for several in a row, and double in the last minute. Whoever did a third of the
  damage gets some too. Wrecking yourself costs points. If a rival hit you just before you
  fell, it counts as theirs.
- **Turbo** comes back by sliding, by flying, and at once for a near miss: two cars that race
  past each other with less than a car's width between them both get some.
- **The gun** never runs out, but it overheats, and it bends its aim a little towards what
  is in front. Weapons lie around the arena, the good ones where fetching them is risky.
  Whoever is far behind the leader sometimes finds a good one in an ordinary place, too.
- **What you pick up** goes in one of three places, keys 1 to 3. A fourth kind takes the
  place of the one with the fewest rounds left, never the one in your hand.

  | Weapon | What it does |
  | --- | --- |
  | Rocket | Straight and fast |
  | Seeker | Follows a rival |
  | Pinball | Bounces off walls, and hits harder after a bounce |
  | Gum | A sticky patch behind you. It holds a car for a moment; a hop gets it loose sooner |
  | Zapper | Lightning that jumps on to cars close to the first |
  | Remote | Sticks to what it hits and goes off when you press again. Whoever carries it can ram someone to pass it on |
  | Skyrocket | Fireworks that come down behind walls |

- **Each car has a special move** (R). It is ready every 25 seconds, sooner if you are being
  hit.

  | Car | Special |
  | --- | --- |
  | Marlin | A harpoon: it ties a rival to you with a rope, and off you go |
  | Zest | Six pips that each look for somebody to hit |
  | Repo | A wrecking ball on a chain. How hard it hits is up to your driving |
  | Comet | Afterburn: a burst of speed that leaves the road on fire |
  | Big Kahuna | Wipeout: a wave rolls out all around and throws every car it meets. Hop over it |
  | Riptide | Undertow: a whirlpool that pulls everyone in, and then bursts. A turbo gets out in time |
  | Stretch | Sunroof: it slides open, and twenty fireworks leave in every direction |
  | Mulch | Compactor: it swallows the car in front of it, chews, and spits it at somebody |

- **The slot machine** turns up among the good things. Whoever takes it pulls the lever for
  all four: low gravity, endless turbo, a full rack each, everyone's weapons swapped, or
  everyone goes flying. The reels turn for a moment first, so everyone sees it coming.

- **The Ferris wheel** has a target on its hub. Shoot it often enough, and the wheel drops
  onto the pier, rolls to the shore and back, and leaves through the lower deck into the
  sea. It wrecks what it hits, and whoever shot it loose gets the points. If nobody does, it
  goes by itself when the last minute begins. It follows a fixed route, not the physics: so
  it never gets stuck, and nobody gets crushed between it and a wall.

- **The bumper** (Q) sends a rocket back if you hit the key just before it arrives.
- **Bots** press the same buttons as a player. They know where everyone is, as the marks
  on your screen tell you too, but shoot only at what is in plain view. They are worse on
  purpose: slow to shoot and careless at the wheel, less so on Hard. Each has its own
  temper.

`test_bots` plays 24 whole matches at each skill in each arena, and fails if the bots stop
wrecking each other, stand around, or drive into the sea by themselves too often. Each bot
drives another car, and the test also fails if one of the cars wins far too often, or gets
far fewer points than the others. `test_bots 200` plays enough of them to balance the cars
by: no car should win more than 35%.

## Between the game and the page

The screens belong to the game: it knows whether this is the title, the garage, a match, a pause
or the results, and the page only shows it. It also knows how far one is in Arcade, the way
through all arenas (`game_run`): each stage is a match of its own, and only the points go
along. Each step the game writes about a hundred
numbers into the bridge (health, scores, where to draw the marks on rivals), and the page
turns them into the HUD. What happened goes over as cues, one for each event of the match.
Buttons go the other way, as a menu action and a number.

In the garage a car shows its special move, and that is a real match too: `garage.c` puts
rivals in its way and presses the button. Change what a move does, and look there as well.

The numbers' order is in `app/src/game/hud.h` and `dom/layout.js`; a test compares them.

What a car can do is a list of numbers in `cars.c`. The `drive` test measures the result
(how fast, how tight, how high) and fails when a change makes it bad.

The arena is written down once, in `tools/art/`. From that come the shapes the match
collides with, as C data in the build, and the meshes that are drawn.

Each arena has a scene file of its own, next to the others in `media/live/bundle/`. They
share one `assets/` folder. `task media:build` puts its hundreds of files into a few packs
(`tools/pack-scenes.mjs`), which arrive sooner and compress well: one with what the first
arena shares with others, so a browser gets the cars and effects once, and one for each
arena. The page starts with `scene.toml`, the Boardwalk. While
you play, it fetches the next arena into the browser's cache, and all of them while you wait
for other players (`dom/ahead.js`). When it is time to play there, the game asks the renderer
for that scene, waits, and then starts the match. If it doesn't arrive, the page says why and
the game goes back to the Boardwalk.

To add an arena: its shapes (`tools/art/<name>.py`), an `ARENA_*` with its numbers in
`arena.c`, its scene's name and its place among the stages in `game.c`, what moves in it in `view.c`, and a line in
`ARENAS` in `dom/settings.js` so that players can choose it.

Neon Mile has a tram. Where it is follows from the match's tick and nothing else
(`tram.c`), so every browser agrees and going back needs no care. It is a body that nothing
can push: it wrecks the car it meets, or throws it if that has a shield, and the points go
to whoever last hit that car, as for a fall. Four seconds before it comes in there is an
event, and from then on the lamps along the rails flash and the gates open. Bots know the
timetable, and the good ones look at it sooner.

The Drydock has a crane (`crane.c`), and when it does what follows from the tick as well.
Every twenty seconds it looks where the most cars are, goes to the mark nearest to them,
grabs what stands on it, cars and crates, carries it across the port and lets go, three
times in seven over the empty dock. The mark lights up four seconds before. Which mark it
is belongs to the match, so it is saved and goes back with everything else. What it holds hangs on ropes in the physics: whoever is carried can swing, aim and
shoot, and can be shot. A car that it drops into the dock has fallen, and the points go to
whoever hit that car last.

Gladeport has a storm (`storm.c`). When it blows, and where to, follows from the tick. The
wind carries off whoever is in the air, and no one else. Before it is over, lightning crackles
around the highest car for three seconds and then strikes it: it goes on to another one that is
higher, until it settles half a second before the end, so whoever gets down in time is spared.
If nobody is up high it strikes the tower. Whom it is on belongs to the match, so it is saved
and goes back with everything else, and the page asks every step. In the garage neither the
crane nor the storm does anything.

An arena can have a boss, which comes in Arcade when its three minutes are over: two more
minutes in the same place, with the same rivals and everyone's points. A boss is a short match
of its own (`sim_setup.boss`), so online matches never meet one. Shooting at it from the
street does nothing: one has to find out how its own machine can be turned against it. On the
Boardwalk that is a prize claw as big as a truck. It follows whoever plays, its ring turns
red, it comes down, and the car in it is dropped into the sea. But three buttons lie in the
deck that only the claw can press, so stand on one and be gone in time. Nobody has to win:
when the clock runs out, the run goes on. After 25 seconds without a hit a line says what to
do.

Neon Mile's is the front car of its own tram, off its rails. It hunts whoever plays through
the streets, stops when it sees them, and charges in a straight line. Three big targets
hang on the walls of the strip: stand in front of one, be gone when it charges, and it hurts itself.
From half a second before it charges it aims no more, and its way is drawn on the street.
Cars don't collide with it as with other things: `runaway.c` pushes them out of it, so
nobody gets stuck, and it backs off after each charge.

The Drydock's is its crane, which now waits for nobody. Its light follows whoever plays,
turns red and stands still, and the magnet comes down. Whoever it lifts hangs as high as its
cab, and that has three big lamps to see by. On the ropes one can turn and shoot: break one,
and it sets you down on the quay; break none, and it drops you into the dock. Before the
first lamp and after each, the shutters are down and there is nothing to win up there, so
get away until it says "Lamps on". Three things make the aiming fair: the ropes stop turning
when you stop steering, turn more slowly while a lamp is nearly in your sights, and the gun
only has to point the right way, not up or down. A bot in it is set down unhurt, and
can't break a lamp. After the third the magnet falls into its own dock.
While a car hangs on the ropes the camera stays behind its nose, not behind the way it is
carried, because that is where it shoots.

## Controls

Keys, gamepad buttons and touches all end up as the same few actions, so the game never
knows which it was. `dom/runtime/held.js` keeps an action down until the last thing that
holds it lets go. The sticks and the triggers go through as numbers.

The player can change every key and button. Taking one from another action swaps the two,
so nothing is left without one; pausing always stays where it is. The lines that explain
the game use the key that was chosen, or the button when a gamepad is connected.

On a touch screen the left thumb steers from wherever it lands, and the car drives by
itself: pulling down brakes. It appears with the first touch and goes with the first key.

## The camera

It follows the car from behind, and it is part of the drawing, not of the match. It looks
where the car is going rather than where it points, so you see your own slide. It opens up
with speed, leans into a turn, and comes closer when something solid is in the way. If that
would put it inside the car, it looks over the wall instead. The
renderer blends it between two steps, like everything else.

## Drawing

[awsm-renderer](https://github.com/awsm-fun/awsm-renderer) draws the scene from its own
worker, on an `OffscreenCanvas`. The game finds things in the scene by name and moves
them. It can also show, hide, copy, scale and light them, and set the values of a shader.

The scene is made by scripts, in `tools/art/`. They work out the sky, the surfaces and the
meshes, shade the corners, pack it all small and write `media/live/bundle/`. Scripts can
be read, reviewed and run again, and nothing has to be downloaded or licensed. Each
arena is drawn around the very pieces the match collides with, so what looks solid is solid.

Effects are small clouds of flat pieces in one mesh. Their shader moves each piece by its
age and turns it to the camera, so the game only says what happened, where and how long
ago. Tyre marks are strips, laid down where a wheel slides; the oldest go first.

A car has a second body, dented and scraped, for when it is below half its health. What
comes off then, or when it is wrecked, bounces off the arena and lies about for a while
(`bits.c`). It is only drawn, so nobody can drive into it. That is also why it tells the sound
itself when it bounces: there is no event for it.

Anti-aliasing, automatic resolution, the Settings window and the Stats panel come from
[awsm-renderer-kit](https://github.com/awsm-fun/awsm-renderer-kit).

## Sound

Every sound is made sample by sample in Rust, from what the physics says: throttle, tyre
slip, the speed of an impact. There are no recordings. The game reports what happened, and
the sound code decides what that sounds like.

```mermaid
flowchart LR
    game["<b>Game</b>, C<br/>sound.c"] -- "each frame: every car's<br/>throttle, slip, load, what it scrapes" --> page["<b>Page</b><br/>audio.js"]
    game -- "events: who hit what, how hard" --> page
    page --> director
    subgraph worklet["One audio worklet, audio/mixer/"]
        director["<b>Director</b><br/>which voice does what,<br/>how loud, how far"] --> voices["<b>Voices</b><br/>audio/sounds/"]
        voices --> mix["<b>Mix</b><br/>left and right, volumes, limiter"]
    end
```

- **Voices are never made or thrown away.** There are 49 from the start: an engine, tyres, a
  gun and water for each car, and a few for blows, explosions, rockets, the Ferris wheel, the tram, the crane, the
  bosses, the place, the menus and the music. A silent one costs next to nothing. When too much happens at once, what is quiet
  or nearly over gives way.
- **All of them share one node.** A node of its own for each voice costs the browser more
  than making the sound does: about a quarter of a core, even in silence. Together
  they take about a twentieth.
- **We aim for 7% of a core at most, on average over a match**, on a fast computer: a phone
  has several times less. The busiest moment may take more, but never over a quarter.
  `task audio:cost` measures the average, and prints the busiest second beside it. What nobody
  can hear should cost nothing: a voice that is silent isn't mixed, and the tyres and the
  scraping of a car over 60 m away aren't made. Its landings are.
- **You hear from close to your car**, turned as the camera is. What is far away or behind
  is quieter and duller, and what comes nearer sounds higher.
- **An event sounds once.** The match may compute the same steps again; only the events that
  reach the page make a sound. What can't wait hangs on nothing that has to be agreed on: the
  bang of a wreck is its explosion, the splash of a fall is the car itself, in the sea. Only the
  crowd waits for the wreck itself: people need a moment anyway.
- **Without sound the game goes on.** It starts with the first key or click, as browsers want
  it, and a failure is one line in the console.

`sound.h` lists the numbers the game sends and `layout.rs` repeats them; `task app:check`
compares the two. The page's own messages are in `mixer.rs` and `audio.js`, and `task
dom:check` compares those.

**A new sound** is a kind in one of the crates in `audio/sounds/`, or a crate beside them.
Write down in its `examples/render.rs` what it should measure, render it, compare. Then
say in `voices.rs` how many can sound at once, and in `director.rs` what sets it off. A new
weapon is a line in `launch_of` there, and one in `flight_of` if it is heard in the air. It is
silent until then. If it makes no sound in the air, leave it out in `is_heard` in
`app/src/game/sound.c`, so that it doesn't take the place of something that does.
**A new car** is a row of numbers in `SPECS` (`audio/sounds/engine/`: how it fires, its gears,
its pipes, its horn) and one in `BODIES` (`audio/sounds/road/`: its tyres and how it lands). A
test counts the rows, and others say if two cars sound too much alike. The
music is a voice as well (`audio/sounds/music/`): `score.rs` makes it up as it goes, from the
match's own dice, and the director tells it how long the last minute is still away.

## The lobby

The only part that runs on a server: a
[Cloudflare Worker](https://developers.cloudflare.com/workers/) that introduces players
to each other. Its rules are C as well, compiled to `lobby.wasm`, so the same tests cover
them. `worker.js` only moves bytes between that and the sockets, and hands the rules what
they can't get themselves: the time, random bytes, a player's rough location, and storage.

- **One object holds the whole lobby**, in memory of a fixed size: 1,024 players, at most
  32 from one address. When it is full it says so, and keeps working.
- **It may be restarted at any time.** All it stores is a secret, to recognize its own
  matches when players bring them back, and when each key first played.
- **It is awake only while someone is connected.** Its sockets don't hibernate, because
  the queue needs a tick twice a second. One object that is awake all day stays within
  Cloudflare's free plan.
- **It only lets in the game's own page**, `https://cdn.awsm.fun`, and when it runs on your
  computer, pages from there too.

The messages are binary, described in
[`lobby_wire.h`](../app/src/lobby/lobby_wire.h). The game uses the same C code for its end.
While you work on it, the page uses a lobby on your own computer, which `task dev` starts.
`task build` puts in the public one, from `taskfile/config.yml`.

```mermaid
flowchart LR
    csrc["app/src/lobby/<br/>the rules, in C"] --> wasm["lobby.wasm"]
    csrc --> tests["tests, native and wasm"]
    wasm --> worker["cloudflare/lobby/<br/>Worker and Durable Object"]
```

## From source to browser

```mermaid
flowchart LR
    c["app/ (C)"] -- Emscripten --> dist
    rust["renderer/ (Rust)"] -- "cargo, wasm-bindgen, wasm-opt" --> dist
    dom["dom/ (JavaScript)"] -- "copied as it is" --> dist
    media["media/live/<br/>(not in git)"] -- copied --> dist
    dist["<b>dist/</b><br/>any static host"]
```

`task dev` rebuilds only what changed. A changed C file is swapped into the running
page, while the renderer keeps its scene.

Release builds are optimized for speed, not size. Shared memory needs two HTTP headers
(COOP and COEP). For hosts that can't send them, `task build` adds a small service worker
that does.

## Why it is this way

| Choice | Because |
| --- | --- |
| Three threads and shared memory | A slow frame can't slow the game, and a busy page can't do either |
| C for the game | Small, quick to build, close to Box3D, and exactly the same in every browser |
| Rust for drawing and sound | awsm-renderer and awsm-audio are Rust, and it is fast enough to make sound as you hear it |
| No page framework, no build step | The page does little, and should load at once |
| The same C code natively and as wasm | Tests run in seconds without a browser, with memory checks on |
