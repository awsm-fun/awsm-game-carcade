// replay.c — see replay.h.

#include "game/replay.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "game/hud.h"
#include "game/said.h"
#include "game/view.h"

// More ticks at once than this isn't movement any more (this browser slept, or is
// catching up): everything is simply somewhere else.
static constexpr uint32_t LEAP = 15;
// What only counts steps (a flash, a tracer) gets at most this many.
static constexpr uint32_t STEPS_MAX = 4;

static struct {
    void *saves[REPLAY_SAVES];
    bool failed;
    uint32_t shown; // the match's tick
    said_state said;
    smooth_state smooth;
} replay;

bool replay_prepare(void) {
    for (int i = 0; i < REPLAY_SAVES; ++i) {
        if (replay.saves[i] == nullptr) {
            replay.saves[i] = malloc(REPLAY_SAVE_BYTES);
        }
        if (replay.saves[i] == nullptr) {
            return false;
        }
    }
    return true;
}

void replay_begin(void) {
    replay.failed = false;
    replay.shown = sim_get()->tick;
    said_begin(&replay.said);
    smooth_begin(&replay.smooth);
}

void replay_step(runtime_state *runtime, const sim_input inputs[SIM_CARS]) {
    sim_events events;
    sim_step(inputs, &events);
    b3Profile profile = sim_profile();
    runtime_report_physics(runtime, &profile);
    said_hear(&replay.said, &events);
    smooth_tick(&replay.smooth);
}

void replay_save(uint32_t slot) {
    if (sim_save(replay.saves[slot], REPLAY_SAVE_BYTES) == 0 && !replay.failed) {
        replay.failed = true;
        fprintf(stderr, "app: the match has outgrown its saves (%zu bytes)\n", sim_save_size());
    }
}

void replay_restore(uint32_t slot) {
    if (replay.failed) {
        return; // it may hold another moment, or nothing at all
    }
    sim_restore(replay.saves[slot]);
    said_rewind(&replay.said, sim_get()->tick);
}

bool replay_failed(void) {
    return replay.failed;
}

float replay_moved(void) {
    const float moved = replay.smooth.moved;
    replay.smooth.moved = 0.0f;
    return moved;
}

uint32_t replay_waiting(void) {
    uint32_t tick = sim_get()->tick;
    return tick > replay.shown ? tick - replay.shown : 0;
}

// A shot's place in the list may have gone to another one since the last picture:
// then it must not glide there. view_step() only notices those of one tick.
static void cut_shots(runtime_state *runtime, const vec3 before[SIM_SHOTS], uint32_t ticks) {
    for (int i = 0; i < SIM_SHOTS; ++i) {
        const sim_shot *shot = &sim_get()->shots[i];
        if (shot->stuck && (shot->on >= 0 || shot->age <= ticks)) {
            continue; // it goes where the car goes, or has just come to rest
        }
        const runtime_slot *slot = runtime_get_slot(runtime, (uint32_t)(SLOT_SHOTS + i));
        float flown = b3Length(shot->velocity) * (float)ticks / (float)SIM_HZ;
        float moved = vec3_length(vec3_sub(slot->position, before[i]));
        if (shot->live && (shot->age <= ticks || moved > 1.0f + 1.5f * flown)) {
            runtime_set_pose(runtime, (uint32_t)(SLOT_SHOTS + i), slot->position, slot->rotation,
                             true);
        }
    }
}

uint32_t replay_show(runtime_state *runtime, game_state *game, uint32_t settled) {
    uint32_t ticks = replay_waiting();
    if (ticks == 0) {
        return 0;
    }
    vec3 shots[SIM_SHOTS];
    for (int i = 0; i < SIM_SHOTS; ++i) {
        shots[i] = runtime_get_slot(runtime, (uint32_t)(SLOT_SHOTS + i))->position;
    }
    constexpr float STEP = 1.0f / (float)SIM_HZ;
    sim_events draw, tell;
    said_take(&replay.said, sim_get()->tick, settled, ticks > LEAP, &draw, &tell);
    hud_send_events(runtime, &tell);
    for (uint32_t i = 0; i < ticks && i < STEPS_MAX; ++i) {
        game->time += STEP;
        view_step(runtime, game, &draw, settled, STEP);
        draw.count = 0;
    }
    cut_shots(runtime, shots, ticks);
    smooth_draw(&replay.smooth, runtime, (float)ticks * STEP);
    if (ticks > LEAP) {
        runtime_cut(runtime);
        game->follow.settled = false;
    }
    replay.shown = sim_get()->tick;
    return ticks;
}

sim_car replay_car(int car) {
    return smooth_car(&replay.smooth, car);
}
