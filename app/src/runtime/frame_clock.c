// RUNTIME: shared by every game; your game goes in app/src/game/ and dom/game.js
//
// frame_clock.c — see frame_clock.h.

#include "runtime/frame_clock.h"

void frame_clock_advance(frame_clock *clock, int64_t own_us) {
    if (own_us > clock->now_us) {
        clock->now_us = own_us;
    }
}

void frame_clock_frame(frame_clock *clock, uint32_t reading_us, int64_t own_us) {
    // The moment nearest to now with these low bits.
    int64_t frame_us = own_us + (int32_t)(reading_us - (uint32_t)own_us);
    if (clock->frame_us != 0) {
        // Frame period: follows a shorter interval quickly (a faster display, or the
        // first estimate) and a longer one only slowly, so a dropped frame does not
        // double it.
        double interval_ms = (double)(frame_us - clock->frame_us) / 1000.0;
        if (interval_ms > 0.0) {
            if (!clock->period_known) {
                clock->period_ms = interval_ms;
                clock->period_known = true;
            } else if (interval_ms < clock->period_ms) {
                clock->period_ms += (interval_ms - clock->period_ms) * 0.5;
            } else if (interval_ms < clock->period_ms * 1.5) {
                clock->period_ms += (interval_ms - clock->period_ms) * 0.05;
            }
        }
    }
    clock->frame_us = frame_us;
    frame_clock_advance(clock, frame_us);
}
