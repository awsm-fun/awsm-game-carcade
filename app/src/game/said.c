// said.c — see said.h.

#include "game/said.h"

#include <string.h>

// Ticks after which nobody wants to hear of it any more. What waits until it is
// settled gets longer: that can take three seconds, on a bad connection.
static constexpr uint32_t OLD = SIM_HZ, OLD_LEAP = 6, OLD_SETTLED = 5 * SIM_HZ;

// How many ticks apart two reports can be and still mean the same event. More for
// what is loud and rare, and less than half of the time between two shots of the
// gun.
static constexpr uint32_t APART = 3, APART_RARE = 10, APART_SHOT = 2;

static uint32_t most_apart(const sim_event *event) {
    switch (event->type) {
    case SIM_EVENT_SHOT:
        return APART_SHOT;
    case SIM_EVENT_WHEEL: // its hub is hit as often as the gun shoots
        return event->other == SIM_WHEEL_HURT ? APART_SHOT : APART_RARE;
    case SIM_EVENT_HIT:
    case SIM_EVENT_PROP:
    case SIM_EVENT_HURT:
    case SIM_EVENT_SAVED:
    case SIM_EVENT_BOUNCE:
        return APART;
    default:
        return APART_RARE;
    }
}

static bool waits(const sim_event *event) {
    return event->type == SIM_EVENT_WRECK || event->type == SIM_EVENT_POINTS;
}

static bool same(const sim_event *a, const sim_event *b) {
    if (a->type != b->type || a->car != b->car) {
        return false;
    }
    switch (a->type) {
    case SIM_EVENT_SHOT: // it may have hit somebody else
    case SIM_EVENT_HURT:
    case SIM_EVENT_SAVED:
    case SIM_EVENT_WRECK:
        return true;
    case SIM_EVENT_PHASE:
    case SIM_EVENT_POINTS:
        return a->value == b->value;
    default:
        return a->other == b->other;
    }
}

static uint32_t apart(uint32_t a, uint32_t b) {
    return a > b ? a - b : b - a;
}

void said_begin(said_state *said) {
    said->count = said->gone = 0;
    said->forgotten = 0;
}

void said_rewind(said_state *said, uint32_t tick) {
    for (int i = 0; i < said->count; ++i) {
        said_event *one = &said->list[i];
        if (one->here && one->event.tick > tick) {
            one->here = false;
            said->gone += 1;
        }
    }
}

// The nearest one like it that this replay hasn't reported yet.
static said_event *find(said_state *said, const sim_event *event) {
    said_event *best = nullptr;
    uint32_t nearest = most_apart(event) + 1u;
    for (int i = 0; i < said->count && said->gone > 0; ++i) {
        said_event *one = &said->list[i];
        uint32_t far = apart(one->event.tick, event->tick);
        if (!one->here && far < nearest && same(&one->event, event)) {
            nearest = far;
            best = one;
        }
    }
    return best;
}

// Forgets all that happened before `tick`.
static void forget(said_state *said, uint32_t tick) {
    int kept = 0;
    said->gone = 0;
    for (int i = 0; i < said->count; ++i) {
        if (said->list[i].event.tick >= tick) {
            said->gone += said->list[i].here ? 0 : 1;
            said->list[kept++] = said->list[i];
        }
    }
    said->count = kept;
    said->forgotten = tick > said->forgotten ? tick : said->forgotten;
}

void said_hear(said_state *said, const sim_events *events) {
    for (int i = 0; i < events->count; ++i) {
        const sim_event *event = &events->list[i];
        said_event *one = find(said, event);
        if (one != nullptr) {
            one->event = *event;
            one->here = true;
            said->gone -= 1;
            continue;
        }
        if (event->tick < said->forgotten) {
            continue; // a repair goes back this far, and it was all said the first time
        }
        if (said->count == SAID_MAX) {
            // Many ticks at once, catching up: the first quarter is old news.
            memmove(said->list, said->list + SAID_MAX / 4,
                    (SAID_MAX - SAID_MAX / 4) * sizeof said->list[0]);
            said->count -= SAID_MAX / 4;
            forget(said, 0); // counts anew
        }
        said->list[said->count++] = (said_event){.event = *event, .here = true};
    }
}

// Adds `event` where its tick belongs. False if the list is full.
static bool add(sim_events *to, const sim_event *event) {
    if (to->count == SIM_EVENTS) {
        return false;
    }
    int at = to->count++;
    for (; at > 0 && to->list[at - 1].tick > event->tick; --at) {
        to->list[at] = to->list[at - 1];
    }
    to->list[at] = *event;
    return true;
}

void said_take(said_state *said, uint32_t now, uint32_t settled, bool leap, sim_events *draw,
               sim_events *tell) {
    draw->count = tell->count = 0;
    for (int i = 0; i < said->count; ++i) {
        said_event *one = &said->list[i];
        const sim_event *event = &one->event;
        if (!one->here) {
            continue; // it never happened. It may again
        }
        bool old = event->tick + (leap ? OLD_LEAP : OLD) < now;
        if (!one->drawn) {
            one->drawn = old || add(draw, event);
        }
        if (!one->told && waits(event)) {
            one->told =
                event->tick + OLD_SETTLED < now || (event->tick <= settled && add(tell, event));
        } else if (!one->told) {
            one->told = old || add(tell, event);
        }
    }
    // Nothing is played again from before the settled tick, but an event from just
    // before it may have moved.
    uint32_t last = settled < now ? settled : now;
    forget(said, last > OLD ? last - OLD : 0);
}
