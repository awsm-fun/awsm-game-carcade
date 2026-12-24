// RUNTIME: shared by every game; your game goes in app/src/game/ and dom/game.js
//
// frame_clock.h — the frame clock (bridge.h, "Frame pacing") as the app's loop
// keeps it: a count of microseconds that never wraps and never goes back. The
// renderer's frame times are its low 32 bits, which start over every 71 minutes. A
// tab can be hidden for longer than that, so they are read with the help of this
// thread's own clock, which tells the same time.

#ifndef FRAME_CLOCK_H
#define FRAME_CLOCK_H

#include <stdint.h>

typedef struct frame_clock {
    int64_t now_us;
    int64_t frame_us; // the latest frame, or 0 before the first
    double period_ms; // the display's frame period, estimated from the frames
    bool period_known;
} frame_clock;

// `own_us`: this thread's clock now.
void frame_clock_advance(frame_clock *clock, int64_t own_us);

// A frame has begun, at the moment whose low 32 bits are `reading_us`.
void frame_clock_frame(frame_clock *clock, uint32_t reading_us, int64_t own_us);

#endif // FRAME_CLOCK_H
