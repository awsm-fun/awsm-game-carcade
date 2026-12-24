// said.h — what the player has already seen and heard of a match that is being
// played again and again.
//
// After a wrong guess the last ticks are played once more, and their events are
// reported once more: most of them the same, some a few ticks earlier or later,
// some new, some gone. Here each is matched with what was said before, so that
// nothing is said twice.
//
// What is drawn, and most sounds, can't wait for certainty: they are said when they
// are first guessed. A wreck and its points are told to the page only once their
// tick is settled, so nobody reads of one that never was.

#ifndef GAME_SAID_H
#define GAME_SAID_H

#include <stdint.h>

#include "sim/sim.h"

enum { SAID_MAX = 1024 }; // events remembered at a time

typedef struct said_event {
    sim_event event; // as it was reported last
    bool here;       // it happened when its tick was played last
    bool drawn, told;
} said_event;

typedef struct said_state {
    int count;
    int gone;           // how many of them aren't `here`
    uint32_t forgotten; // everything before this tick: it was said, and is forgotten
    said_event list[SAID_MAX];
} said_state;

void said_begin(said_state *said);

// The match went back: everything after `tick` will be played again.
void said_rewind(said_state *said, uint32_t tick);

// After every tick that is played, for the first time or again.
void said_hear(said_state *said, const sim_events *events);

// What is new, in the order it happened: for the drawing, and for the page. `now`
// is the match's tick, and everything up to `settled` is final. What doesn't fit
// comes with the next call. Something from long ago is left out; after a `leap` (a
// sleep, a hidden page) all but the last moment is long ago.
void said_take(said_state *said, uint32_t now, uint32_t settled, bool leap, sim_events *draw,
               sim_events *tell);

#endif // GAME_SAID_H
