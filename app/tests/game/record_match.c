// record_match.c — a match of four bots as the page's sound is told of it, written to a
// file: `record_match <file> <seconds> <seed> <arena> <cars> [boss]`, where the arena is its
// number, and the cars are four: 0123. With `boss` it is the fight at the end of a stage: the
// first car then belongs to somebody who turns left and right. `task audio:mix` makes the whole mix of it, without a
// browser. No test: nothing here checks anything.
//
// The file: how many numbers a frame has; then for every step those numbers, how many
// events it had, and eleven numbers for each (what, value, where, GAME_CUE_*).

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game/game.h"
#include "game/hud.h"
#include "runtime/bridge.h"
#include "runtime/headless.h"
#include "runtime/runtime.h"

static void put(FILE *file, const float *values, size_t count) {
    if (fwrite(values, sizeof *values, count, file) != count) {
        perror("record_match");
        exit(1);
    }
}

static void step(runtime_state *runtime, bridge_header *bridge) {
    bridge_record record;
    runtime_step(runtime, 1.0f / (float)APP_STEP_HZ);
    while (bridge_ring_pop(bridge_get_ring(bridge, BRIDGE_RING_APP_TO_RENDERER), &record)) {
    }
}

int main(int argc, char **argv) {
    const bool boss = argc == 7 && strcmp(argv[6], "boss") == 0;
    if ((argc != 6 && !boss) || strlen(argv[5]) != SIM_CARS) {
        fprintf(stderr, "usage: record_match <file> <seconds> <seed> <arena> <cars> [boss]\n");
        return 2;
    }
    FILE *file = fopen(argv[1], "wb");
    if (file == nullptr) {
        perror(argv[1]);
        return 1;
    }
    bridge_header *bridge = bridge_create((float)APP_STEP_HZ);
    static runtime_state runtime;
    runtime_init(&runtime, bridge);
    game_headless_scene(bridge, false);
    step(&runtime, bridge);
    headless_menu(bridge, GAME_MENU_PLAY, 2);
    step(&runtime, bridge);
    uint8_t kinds[SIM_CARS];
    for (int i = 0; i < SIM_CARS; ++i) {
        kinds[i] = (uint8_t)(argv[5][i] - '0');
        if (kinds[i] >= CAR_KINDS) {
            fprintf(stderr, "there is no car %c\n", argv[5][i]);
            return 2;
        }
    }
    game_state *game = &runtime.game;
    if (boss) { // which one it is, the game knows
        game->run.stages = 1;
        game->run.arenas[0] = (uint8_t)atoi(argv[4]);
        game->run.boss = true;
        headless_key(bridge, BRIDGE_KEY_FORWARD, true);
    }
    sim_start(&(sim_setup){.arena = (uint8_t)atoi(argv[4]),
                           .cars = {kinds[0], kinds[1], kinds[2], kinds[3]},
                           .seed = (uint32_t)strtoul(argv[3], nullptr, 10),
                           .bots = {boss ? 0 : 3, 2, 3, 2},
                           .boss = (uint8_t)(boss ? game_boss(game) : SIM_BOSS_NONE),
                           .length = 2 * 60 * SIM_HZ}); // so that the last minute is in it

    const float words = (float)GAME_HUD_COUNT;
    put(file, &words, 1);
    const bridge_hud *hud = (const void *)((const unsigned char *)bridge + bridge->hud_offset);
    int steps = atoi(argv[2]) * APP_STEP_HZ;
    for (int i = 0; i < steps; ++i) {
        bridge_record record;
        float cues[256][11];
        int count = 0;
        if (boss && i % 90 == 0) { // for a third of the time to one side
            headless_key(bridge, BRIDGE_KEY_LEFT, i / 90 % 3 == 1);
            headless_key(bridge, BRIDGE_KEY_RIGHT, i / 90 % 3 == 2);
        }
        step(&runtime, bridge);
        while (bridge_ring_pop(bridge_get_ring(bridge, BRIDGE_RING_APP_TO_DOM), &record)) {
            if (record.type == BRIDGE_CUE && count < 256) {
                cues[count][0] = (float)record.u[0];
                memcpy(&cues[count][1], &record.f[1], 10 * sizeof(float));
                count += 1;
            }
        }
        float numbers[GAME_HUD_COUNT];
        for (int n = 0; n < GAME_HUD_COUNT; ++n) {
            uint32_t bits = atomic_load(&hud->words[n]);
            memcpy(&numbers[n], &bits, sizeof bits);
        }
        put(file, numbers, GAME_HUD_COUNT);
        const float many = (float)count;
        put(file, &many, 1);
        put(file, &cues[0][0], 11 * (size_t)count);
    }
    fclose(file);
    return 0;
}
