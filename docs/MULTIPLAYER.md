# Multiplayer

Four players, no game server. Every browser runs the whole match, and together they
make sure they all run the same one.

> **Status:** all of this is in the code, and four browsers on one computer play whole
> matches with it, with delay and loss added. It hasn't been tried yet between homes, over
> the real internet, and the screens for it are still missing.

## The idea in three sentences

If everyone starts from the same state and applies the same inputs in the same order,
everyone gets the same game. So nobody ever sends positions, health or hits: only which
buttons they pressed. All that is left to agree on is *which inputs arrived in time*, and
the players vote on that.

That is also why most cheats don't work. A speed hack changes only the cheater's own
screen, because everyone else works out for themselves where that car is.

## Who talks to whom

```mermaid
flowchart LR
    lobby["<b>Lobby</b><br/>Cloudflare Worker"]
    subgraph match["The match, straight between browsers (WebRTC)"]
        direction LR
        a(["Player 1"]) <--> all{{"everyone to<br/>everyone"}}
        b(["Player 2"]) <--> all
        all <--> c(["Player 3"])
        all <--> d(["Player 4"])
    end
    lobby -. "introduces them, then steps aside" .-> match
```

The lobby never sees a move or a score, and a match carries on if it restarts. If two
players can't reach each other directly, the others pass on what they say.

**Your address.** To connect directly, browsers have to know each other's internet
address. A browser behind a router doesn't know its own, so when you play with others it
asks two public servers for it, one of Cloudflare and one of Google (STUN). So those two see
your address, and so do the lobby and the other three players. The lobby passes it on to
them. Nothing about the match goes to those servers.

## What you feel: rollback

Your own car can't wait for the others, so it doesn't.

1. **Your input counts at once** on your screen.
2. For the others, your browser **guesses**: they probably still hold the same keys.
3. When their real input arrives, a moment old, it goes **back to that moment**, puts in
   the truth and plays forward to now, all within one frame.

```mermaid
sequenceDiagram
    participant Y as Your browser
    participant T as Their browser
    Note over Y: tick 100: you turn, at once
    Note over Y: ticks 100 to 103: guess that they drive straight on
    T->>Y: "I braked at tick 100"
    Note over Y: back to tick 100, with their brake
    Note over Y: play 100 to 103 again, then draw
```

If the guess was right, which it usually is, nothing changes. If it was wrong, their car
is a little off, and the drawing smooths that out. In the prototype, with 60 ms of extra
delay and 3% of packets lost, a usual rewind was 100 ms, and a usual correction too small
to notice.

How the physics can be rewound is in
[ARCHITECTURE.md](ARCHITECTURE.md#the-game-step).

## What makes it one game: agreement

Guesses are fine for the screen. The result needs certainty, also when someone cheats or
drops out. So the inputs are settled in **blocks** of a tenth of a second.

```mermaid
sequenceDiagram
    participant K as Timekeeper
    participant O as The other three
    Note over K,O: a block of 6 ticks is over
    Note over K,O: 300 ms for late inputs
    K->>O: "these inputs arrived in time"
    O->>K: first vote
    K->>O: first vote
    Note over K,O: three of four agree
    O->>K: second vote
    K->>O: second vote
    Note over K,O: three of four again: settled for good
```

- **The timekeeper** only makes a proposal, and the role moves on every second. If they
  are gone or unfair, the next one takes over.
- **Three of four** must agree. So one cheater or one lost connection can neither change a
  result nor stop the match.
- **No favourites:** a player refuses a list that leaves out an input they received well
  before the deadline, and shows it to the others.
- **Several blocks at once** are being voted on, so this never holds the game up. With
  60 ms between players, a block is settled a little over half a second after it was
  played.

The voting follows [Tendermint](https://arxiv.org/abs/1807.04938), a well-studied way for a
group to agree although some of them may lie. There is no blockchain here.

## Starting a match

```mermaid
sequenceDiagram
    participant P as Each player
    participant L as Lobby
    participant Q as The other three
    P->>L: here is my key, and proof that it is mine
    L->>P: a suggestion: these four
    P->>Q: connect directly, and measure the delay
    P->>Q: signed line-up, and a sealed random number
    P->>Q: open the seal
    Note over P,Q: the four numbers together decide the starting places
    Note over P,Q: everyone checks everything, then it starts
```

- The lobby can suggest a match but can't start one. Each browser checks all four
  signatures itself.
- Players are matched by who has waited longest, and at most 150 ms apart one way.
- Everyone commits to their random number before seeing the others', so nobody can choose
  a lucky one. Its first byte isn't random: it says which car that player brings, so all four
  agree on the cars too. That leaves 15 random bytes, which is plenty. A byte that is no car
  means the Marlin, for everyone.
- The four numbers together also choose the arena, the same for all.
- Friends play as a full four, through an invite link. A pair can't join strangers,
  because two of four can block every vote.
- At most one account in a match with strangers is new (its first such match was less than
  a day ago), until someone has waited 10 seconds.
- Only players with the same version of the game meet.

**If the lobby restarts**, it forgets everyone, and running matches don't notice. The
players connect again and bring their signed line-up. The match's id in it carries a mark
that only this lobby can make, so it recognizes its own matches, and nobody can invent one.
Someone who took an open seat later gets a pass with the same kind of mark. So everyone
proves their own seat, and nobody has to be believed about someone else's.

## Who you are

A signing key, made by your browser and kept there. It can't be read out, not even by the
page. There is no account and no password. Every message is signed with it, for this one
match, and nothing unsigned reaches the game.

After a reload the game no longer knows what it signed, and signing something else about
the same moment would look like cheating. So the browser stores *signed up to block N*
before it signs, about a second ahead, and stays silent about all of that when it comes
back. Two tabs would contradict each other too, so only one plays at a time.

## When things go wrong

```mermaid
stateDiagram-v2
    state "Playing" as Playing
    state "Playing with an open seat" as Open
    state "Paused" as Paused
    state "Over, with a signed result" as Done
    state "Over, without a result" as Void
    [*] --> Playing
    Playing --> Open: someone is gone for 3 seconds
    Open --> Playing: the others vote a newcomer in
    Playing --> Paused: only two are left
    Open --> Paused: another one leaves
    Paused --> Playing: enough are back
    Paused --> Void: still too few after 30 seconds
    Playing --> Done: five minutes
    Open --> Done: five minutes
```

| What happens | What we do |
| --- | --- |
| Someone's connection is bad | Their late inputs don't count. The others don't notice much |
| The connections are too full for a moment | What can't be sent soon is dropped, not queued: it would come too late. Only the vote that everyone waits for is repeated quickly, so the match finds its pace again |
| Someone leaves | The match goes on, and the seat is offered to someone who is waiting |
| Someone is away for a few seconds | They come back to their seat. If it is on offer by then, the vote decides, and they are told at once if it is gone |
| Someone joins late | They get the settled inputs, check the votes, and replay the match so far |
| One browser works out a different game | It notices from a checksum, goes back to the last moment all agreed on, and replays from there. It never loads a state from another player |
| Someone signs two different stories | Both signatures together are the proof. They are thrown out, and the others' browsers remember them |
| The lobby restarts, is replaced by a newer version, or sends a player away | The match goes on without it. Only an open seat may stay empty |
| Too few are left to agree | The match pauses. It never splits into two versions |

At the end, all four sign the result.

**An open seat** is given away by the match, not by the lobby. Two players have to say that
it is open. The lobby then picks somebody who waits, and the others vote on them. From then
on only two things count: two players say who was voted in, or 12 seconds pass. Until then
the lobby gives the seat to nobody else, not even to its owner. The vote may already be
over, and then the lobby and the match would each put somebody else in that seat. The others
propose the newcomer for 8 seconds and vote for them for 10, by a clock that also counts
sleep and pauses. After that they are only voted on if the lobby picks them again.

Nobody gets a second seat in the same match. The lobby remembers the last 16 who lost theirs,
and a browser turns down an offer for a match it has played in. It stays in the queue then.

If the lobby restarts meanwhile and forgets the offer, the match still decides: whoever two
players name has the seat, and gets their pass when they call the lobby again. Nobody
drops the connection to a player because the lobby names somebody else for that seat. The
match has to say that the other one has it, or that it is open.

## Rules that must never break

1. Two honest browsers never settle different inputs for the same block. When unsure,
   pause.
2. Nothing unsigned reaches the game. Every signature includes the match it is for.
3. Who may vote depends only on what is already settled, never on what one browser
   happens to see. It is everyone who has moved lately, except those thrown out. Only
   moments in which at least three played count as "lately": if all four computers sleep,
   the voters stay the same, and the match goes on when they wake.
4. A browser that was reloaded doesn't vote on anything it may have voted on before.
5. No browser starts a match without checking the signed line-up itself.
6. Nobody may be bound to a list that the others don't accept any more, or the match would
   stop. So once a list has the first votes of enough players to bind somebody, only what
   can never change is held against it: these votes go with it, and convince everyone.
   Before that, one answer may turn from yes to no: whether a newcomer was picked by the
   lobby *lately*.
   Everyone checks everything in a list, also what they know already, and a copy with
   anything wrong in it doesn't count at all. That goes for the signatures and proofs that
   come with a list, too. They aren't part of what is voted on, so whoever passes a list on
   can change them. A copy is only kept if they are right for that block, and the vote then
   looks at nothing but the list itself.
7. Whoever is thrown out stays out, even when their seat goes to somebody else. The
   newcomer starts with nothing: no vote until they have moved, and no old proofs or
   moves against them.

## What it doesn't do

- It can't stop a program from playing for someone: perfect aim looks like good aim.
- Every browser knows the whole match, so there are no secrets to hide from a modified
  one.
- It holds against one cheat, not against two who work together. Two of four can stop the
  match. If they also vote both ways, they can get the two honest players to settle
  different things.
- An empty seat goes to whoever the lobby picks, and to nobody else. It tells everyone in
  the match, and they neither propose nor vote for anyone it didn't name. So a cheat can't
  hand the seat to a second key of its own. But it can have a second browser waiting in the
  queue like anyone else, and it can help its luck: while only three are left, all of them
  have to agree, so it can turn down everyone else until its own is picked. Each one costs it
  12 seconds, and seats are only filled in a match's first five minutes.
- The lobby can't change a match or end it, and can't put anyone in a seat that isn't free.
  But one that lies can get in the way: name nobody for an empty seat, or somebody who never
  comes. It also passes on the calls with which two browsers connect, so with false ones it
  can make them connect again.
- A lobby that is away for more than about 5 seconds while a seat is being filled may not
  hear who got it. The match goes on with the newcomer all the same. But the lobby still
  thinks that the seat is its old owner's, so the newcomer has no pass, and can't come back
  after a reload.
- A player who has lost the lobby doesn't know whom it picked, and votes against them. If only
  three are left, the seat stays empty until that player has the lobby back.
- It can't lose two at once. A newcomer gets a vote only some seconds after the seat was
  empty. If someone else leaves for good before that, the match stays paused. A player
  whose connection comes back can end a pause, but one who reloaded can't: they may not
  vote on what they could have voted on before.
- A browser forgets which matches it has played in when the page is reloaded. After that it
  still finds itself in a line-up, but not if it came in later. If it then left, and the
  lobby has restarted or lies, it can be sent into the same match again. It is out of the
  queue then, or may sign something else than before.
- On a busy computer, a match in Firefox can slow down and end early. We saw it in the
  browser test that plays a whole match, 2.5 times as fast there. At such a moment the
  connections carry less than that takes, which explains much of it, but not all. We haven't
  seen it at normal speed, but only 11 matches were played to check that, three of them
  before the last fix.

## In the code

| | |
| --- | --- |
| `app/src/agree/` | The agreement and the rollback. `agree.h` is all the rest of the app sees |
| `app/src/net/` | Meeting the others and staying connected: the talk with the lobby, the links, every check before a match starts, and all timers. `net.h` has the messages between it and the page |
| `app/tests/net/` | Six simulated browsers with the real lobby: reloads, newcomers, broken links, cheats, a lobby that restarts or lies |
| `app/src/game/connect.c`, `online.h`, `replay.h` | What joins the two to the game, and the running match |
| `app/tests/game/test_online.c` | The game with three simulated rivals, a slow network, a hidden page |
| `dom/net.js`, `links.js`, `keyring.js` | What only a page can do: the socket, the direct connections, the key and what is stored |
| `dom/online.js` | All that the screens need to know about it |
| `app/tests/agree/` | Four simulated players, their network, the cheats, and what has to come out right |
| `app/src/lobby/`, `cloudflare/lobby/` | The lobby's rules and messages (`lobby_wire.h`), and the Worker that runs them |
| `app/tests/lobby/` | The rules one by one, except how the lobby picks between several good groups, and 19 evenings with a simulated crowd: bad routers, quitters, cheats, a lobby that restarts |
| `app/vendored/monocypher/` | Checking signatures |
| `e2e/online.spec.ts`, `match.ts` | Whole matches between four real browsers, in Chromium, Firefox and WebKit, with the real lobby |
| `e2e/platform.spec.ts` | What it needs from a browser: keys that can't be read out, direct connections |
| `app/tests/golden/` | Matches from the prototype, tick by tick, to test against |
