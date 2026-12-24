// tempo.c — see tempo.h.

#include "game/tempo.h"

static constexpr float HARD = 18.0f;         // damage at once; the gun's is far less
static constexpr float HELD = 0.25f;         // rate
static constexpr int HIT = 1, WRECK = 3;     // steps, each of four times its length
static constexpr int AGAIN = 24;             // steps between two hits that hold it
static constexpr uint32_t LAST = 4 * SIM_HZ; // ticks before the end in which a wreck is the last
static constexpr float SLOW = 0.35f;         // rate
static constexpr int SLOW_STEPS = 36;        // 1.7 s
static constexpr float NEAR = 70.0f;         // m, or else one wouldn't see it

float tempo_step(game_state *game, const sim_events *events) {
    const sim_match *match = sim_get();
    game_tempo *tempo = &game->tempo;
    if (match->phase == SIM_PHASE_COUNTDOWN || game->shake <= 0.0f) { // no shake: no jolts at all
        *tempo = (game_tempo){0};
        return 1.0f;
    }
    tempo->hold -= tempo->hold > 0 ? 1 : 0;
    tempo->slow -= tempo->slow > 0 ? 1 : 0;
    tempo->since += tempo->since < AGAIN ? 1 : 0;
    for (int i = 0; i < events->count; ++i) {
        const sim_event *event = &events->list[i];
        bool mine = event->car == game->me || event->other == game->me;
        if (event->type == SIM_EVENT_WRECK) {
            float far = b3Distance(event->where, match->cars[game->me].position);
            if (match->length > 0 && match->clock <= LAST && far < NEAR) {
                tempo->slow = SLOW_STEPS;
            }
            tempo->hold = mine ? WRECK : tempo->hold;
        } else if (event->type == SIM_EVENT_BOSS && event->other == SIM_BOSS_FALLS) {
            tempo->slow = SLOW_STEPS;
        } else if (event->type == SIM_EVENT_HURT && mine && event->value >= HARD &&
                   tempo->since >= AGAIN) {
            tempo->hold = tempo->hold > HIT ? tempo->hold : HIT;
            tempo->since = 0;
        }
    }
    return tempo->hold > 0 ? HELD : tempo->slow > 0 ? SLOW : 1.0f;
}
