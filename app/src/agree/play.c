// play.c — running the game: with guesses, back when one was wrong, and all
// over again from the last good moment if this browser went astray.

#include <stdint.h>
#include <string.h>

#include "agree/internal.h"
#include "agree/wire.h"

enum {
    START_SLOT = 0,   // the game before its first tick; kept for good
    WAITING_MAX = 2,  // checkpoints kept until the others have answered
    WAITING_LONG = 4, // checkpoints later, stop waiting for an answer
    REPAIRS_MAX = 2,  // one from the last good moment, one from the start
};

// --- Guessing ----------------------------------------------------------------

// What a player does in a tick: settled, or else received, or else a guess.
static agree_input input_at(agree *a, uint32_t player, uint32_t tick) {
    const agree_input nothing = {0};
    const uint32_t block = tick / BLOCK_TICKS;
    const uint32_t place = tick % BLOCK_TICKS;
    if (a->log[block].here)
        return a->log[block].is.value.moves[player].inputs[place];
    // Their moves aren't being counted.
    if (a->tardy[player] ||
        (block >= VOTERS_BLOCKS && agree_is_out(a, player, block - VOTERS_BLOCKS)))
        return nothing;
    const known_moves *k = agree_moves_at(a, player, block);
    if (k != nullptr && (k->moves.mask >> place & 1) != 0)
        return k->moves.inputs[place];
    // Later moves are here, but not this one: they were asleep.
    if (tick < a->newest[player] || player == a->me)
        return nothing;
    // They are probably still pressing the same.
    if (a->newest[player] != 0 && tick - a->newest[player] < GUESS_TICKS)
        return a->newest_input[player];
    return nothing;
}

void agree_play_dirty(agree *a, uint32_t tick) {
    if (tick < a->game_tick && tick < a->dirty)
        a->dirty = tick;
}

void agree_play_check(agree *a, uint32_t from, uint32_t to) {
    if (from + USED_RING < a->game_tick)
        from = a->game_tick - USED_RING;
    for (uint32_t tick = from; tick < to && tick < a->game_tick && tick < a->dirty; ++tick)
        for (uint32_t p = 0; p < PLAYERS; ++p) {
            const agree_input now = input_at(a, p, tick);
            if (memcmp(&now, &a->used[tick % USED_RING][p], sizeof now) != 0) {
                agree_play_dirty(a, tick);
                break;
            }
        }
}

// --- Saves -------------------------------------------------------------------

// The newest save at or before `tick`.
static uint32_t save_before(const agree *a, uint32_t tick) {
    uint32_t best = START_SLOT;
    for (uint32_t i = 0; i < AGREE_SAVES; ++i)
        if (a->saves[i].here && a->saves[i].tick <= tick && a->saves[i].tick > a->saves[best].tick)
            best = i;
    return best;
}

static uint32_t save_at(const agree *a, uint32_t tick) {
    const uint32_t slot = save_before(a, tick);
    return a->saves[slot].tick == tick ? slot : AGREE_SAVES;
}

static bool is_checkpoint(uint32_t tick) {
    return tick % CHECKPOINT_TICKS == 0;
}

// Picks a place for a save of the tick the game is at, giving up the one that
// is missed least. AGREE_SAVES if there is none to give up.
static uint32_t free_slot(agree *a) {
    // A rewind can go back to the settled moves at most, so one save there.
    const uint32_t settled = a->next * BLOCK_TICKS;
    const uint32_t base = save_before(a, settled < a->game_tick ? settled : a->game_tick);
    uint32_t best = AGREE_SAVES;
    uint32_t best_loss = NEVER;
    for (uint32_t i = 0; i < AGREE_SAVES; ++i) {
        const saved_game *s = &a->saves[i];
        if (!s->here)
            return i;
        if (i == START_SLOT || i == a->agreed_slot || i == base || s->waiting ||
            (is_checkpoint(s->tick) && s->tick / CHECKPOINT_TICKS >= a->next_checkpoint))
            continue;
        if (s->tick < a->saves[base].tick)
            return i;
        // Without it, a rewind to just before the save after it starts at the
        // one before it. That matters less the longer ago it is.
        uint32_t before = 0;
        uint32_t after = a->game_tick;
        for (uint32_t k = 0; k < AGREE_SAVES; ++k) {
            const uint32_t tick = a->saves[k].tick;
            if (!a->saves[k].here || k == i)
                continue;
            if (tick < s->tick && tick > before)
                before = tick;
            if (tick > s->tick && tick < after)
                after = tick;
        }
        const uint32_t loss = (after - before) * 64 / (a->game_tick - s->tick + 4);
        if (loss < best_loss) {
            best_loss = loss;
            best = i;
        }
    }
    return best;
}

// Saves the game if this is a moment to come back to.
static void maybe_save(agree *a) {
    const uint32_t tick = a->game_tick;
    const bool checkpoint = is_checkpoint(tick);
    const bool guessing = tick >= a->next * BLOCK_TICKS;
    if (!checkpoint && !(guessing && tick % SAVE_TICKS == 0))
        return;
    if (save_at(a, tick) != AGREE_SAVES)
        return;
    const uint32_t slot = free_slot(a);
    if (slot == AGREE_SAVES)
        return;
    const agree_game *game = &a->setup.game;
    a->saves[slot] = (saved_game){.here = true, .tick = tick};
    if (checkpoint)
        a->saves[slot].hash = game->hash(game->context);
    game->save(game->context, slot);
}

void agree_play_init(agree *a) {
    const agree_game *game = &a->setup.game;
    a->dirty = NEVER;
    a->saves[START_SLOT] = (saved_game){.here = true, .hash = game->hash(game->context)};
    game->save(game->context, START_SLOT);
    a->agreed_slot = START_SLOT;
    a->next_checkpoint = 1;
    for (uint32_t i = 0; i < STATES_RING; ++i)
        a->states[i].checkpoint = NEVER;
}

static void go_back(agree *a, uint32_t slot) {
    const agree_game *game = &a->setup.game;
    game->restore(game->context, slot);
    a->game_tick = a->saves[slot].tick;
    a->dirty = NEVER;
    // Whatever came after it was wrong.
    for (uint32_t i = 0; i < AGREE_SAVES; ++i)
        if (a->saves[i].tick > a->game_tick)
            a->saves[i].here = false;
}

// --- Playing -----------------------------------------------------------------

static void play_tick(agree *a) {
    maybe_save(a);
    agree_tick t = {.tick = a->game_tick};
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        t.inputs[p] = input_at(a, p, t.tick);
        const seating *s = agree_seat_at(a, p, t.tick / BLOCK_TICKS);
        if (s != &a->seats[p].is[0] && s->from * BLOCK_TICKS == t.tick)
            t.newcomers |= (uint8_t)(1u << p);
    }
    memcpy(a->used[t.tick % USED_RING], t.inputs, sizeof t.inputs);
    a->setup.game.step(a->setup.game.context, &t);
    a->game_tick++;
    a->status.played++;
}

void agree_play_due(agree *a) {
    if (a->dirty < a->game_tick) {
        const uint32_t back = a->game_tick - a->dirty;
        if (back > a->status.rewound)
            a->status.rewound = back;
        go_back(a, save_before(a, a->dirty));
    }
    a->dirty = NEVER;

    uint32_t target = a->tick;
    // Far behind (just joined, or slept): there is no point in guessing until
    // the settled moves are here.
    if (target > a->next * BLOCK_TICKS + AHEAD_MAX + 1)
        target = a->next * BLOCK_TICKS;
    if (target > a->setup.last_tick)
        target = a->setup.last_tick;
    for (; a->game_tick < target && a->ticks_left > 0; a->ticks_left--)
        play_tick(a);
    if (a->game_tick == a->setup.last_tick)
        maybe_save(a); // no tick follows that would
}

// --- Is my game the same as everyone's? --------------------------------------

static known_states *states_at(agree *a, uint32_t checkpoint) {
    known_states *s = &a->states[checkpoint % STATES_RING];
    if (s->checkpoint == NEVER || s->checkpoint < checkpoint)
        *s = (known_states){.checkpoint = checkpoint};
    return s->checkpoint == checkpoint ? s : nullptr;
}

void agree_hear_state(agree *a, const signed_state *m) {
    const uint32_t block = m->checkpoint * CHECKPOINT_BLOCKS;
    if (m->who == a->me || m->checkpoint > a->last_block / CHECKPOINT_BLOCKS ||
        block >= a->next + VOTERS_BLOCKS)
        return;
    known_states *s = states_at(a, m->checkpoint);
    if (s == nullptr || ((s->here >> m->who & 1) != 0 && s->attempts[m->who] >= m->attempt))
        return;
    const statement said = agree_state_statement(m->checkpoint, m->who, m->attempt, m->hash);
    if (!agree_is_signed(a, agree_seat_at(a, m->who, block)->key, &said, m->signature))
        return;
    s->here |= (uint8_t)(1u << m->who);
    s->signed_by |= (uint8_t)(1u << m->who);
    s->attempts[m->who] = m->attempt;
    s->hashes[m->who] = m->hash;
    memcpy(s->signatures[m->who], m->signature, SIGNATURE_BYTES);
}

void agree_state_signed(agree *a, const statement *s, const uint8_t signature[SIGNATURE_BYTES]) {
    known_states *states = states_at(a, s->block);
    if (states == nullptr || (states->here >> a->me & 1) == 0)
        return;
    if (states->attempts[a->me] != s->round)
        return; // repaired in the meantime
    memcpy(states->signatures[a->me], signature, SIGNATURE_BYTES);
    states->signed_by |= (uint8_t)(1u << a->me);
    for (uint32_t p = 0; p < PLAYERS; ++p)
        a->peers[p].state_clock = NEVER;
}

// Goes back to the last checkpoint at which the others had the same game as I
// had, and plays the settled moves from there. If that didn't help the last
// time, from the very start. A state is never taken from another player: it
// would be a piece of memory full of pointers, and so a way into this browser.
static void repair(agree *a) {
    if (agree_without(a, WITHOUT_REPAIR) || a->status.broken)
        return;
    if (a->repairs_failed == REPAIRS_MAX) {
        a->status.broken = true; // this browser just computes something else
        return;
    }
    const uint32_t slot = a->repairs_failed == 0 ? a->agreed_slot : (uint32_t)START_SLOT;
    a->repairs_failed++;
    a->status.repairs++;
    go_back(a, slot);
    a->agreed_slot = slot;
    a->agreed_checkpoint = a->game_tick / CHECKPOINT_TICKS;
    a->next_checkpoint = a->agreed_checkpoint + 1;
    for (uint32_t i = 0; i < STATES_RING; ++i)
        if (a->states[i].checkpoint != NEVER && a->states[i].checkpoint > a->agreed_checkpoint) {
            a->states[i].here &= (uint8_t)~(1u << a->me);
            a->states[i].signed_by &= (uint8_t)~(1u << a->me);
        }
}

typedef enum verdict { UNCLEAR, RIGHT, TIED, WRONG } verdict;

static verdict judge(agree *a, const known_states *s) {
    uint8_t voters;
    if ((s->here >> a->me & 1) == 0 ||
        !agree_voters_of(a, s->checkpoint * CHECKPOINT_BLOCKS, &voters))
        return UNCLEAR;
    const uint32_t n = bits_in(voters);
    const uint32_t may_lie = n - quorum(n);
    uint32_t same = 0;
    uint32_t most_other = 0;
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        if (p == a->me || (s->here & voters & 1u << p) == 0)
            continue;
        if (s->hashes[p] == s->hashes[a->me]) {
            same++;
            continue;
        }
        uint32_t alike = 0;
        for (uint32_t q = 0; q < PLAYERS; ++q)
            alike +=
                q != a->me && (s->here & voters & 1u << q) != 0 && s->hashes[q] == s->hashes[p];
        if (alike > most_other)
            most_other = alike;
    }
    // More than could be lying say so.
    if (same > may_lie)
        return RIGHT;
    if (most_other <= may_lie || most_other < same + 1)
        return UNCLEAR;
    return most_other == same + 1 ? TIED : WRONG;
}

// Says what my game looks like at every checkpoint that is now settled.
static void tell_states(agree *a) {
    while (a->next_checkpoint * CHECKPOINT_BLOCKS <= a->next &&
           a->next_checkpoint * CHECKPOINT_TICKS <= a->game_tick && a->dirty == NEVER &&
           a->next_checkpoint * CHECKPOINT_BLOCKS <= a->last_block) {
        const uint32_t checkpoint = a->next_checkpoint++;
        const uint32_t slot = save_at(a, checkpoint * CHECKPOINT_TICKS);
        // Nobody remembers the ones from long ago, while catching up.
        if (slot == AGREE_SAVES || (checkpoint + STATES_RING / 2) * CHECKPOINT_BLOCKS < a->next)
            continue;
        known_states *s = states_at(a, checkpoint);
        if (s == nullptr)
            continue;
        s->here |= (uint8_t)(1u << a->me);
        s->hashes[a->me] = a->saves[slot].hash;
        s->attempts[a->me] = (uint8_t)a->status.repairs;
        const statement said =
            agree_state_statement(checkpoint, (uint8_t)a->me, s->attempts[a->me], s->hashes[a->me]);
        agree_ask_signature(a, &said, nullptr);

        // Keep it until the others have answered, but not too many.
        uint32_t waiting = 0;
        for (uint32_t i = 0; i < AGREE_SAVES; ++i) {
            saved_game *old = &a->saves[i];
            if (!old->here || !old->waiting)
                continue;
            if (old->tick / CHECKPOINT_TICKS + WAITING_LONG <= checkpoint)
                old->waiting = false;
            else
                waiting++;
        }
        a->saves[slot].waiting = waiting < WAITING_MAX;
    }
}

void agree_compare_states(agree *a) {
    tell_states(a);
    for (uint32_t checkpoint = a->agreed_checkpoint + 1; checkpoint < a->next_checkpoint;
         ++checkpoint) {
        const known_states *s = &a->states[checkpoint % STATES_RING];
        if (s->checkpoint != checkpoint)
            continue;
        const verdict is = judge(a, s);
        // Two against two: one of us may be wrong and somebody lying. Going
        // back once does no harm, but it proves nothing either.
        if (is == WRONG || (is == TIED && a->repairs_failed == 0)) {
            repair(a);
            return;
        }
        if (is != RIGHT)
            continue;
        a->repairs_failed = 0;
        const uint32_t slot = save_at(a, checkpoint * CHECKPOINT_TICKS);
        if (slot == AGREE_SAVES || !a->saves[slot].waiting)
            continue; // right, but not kept
        a->agreed_slot = slot;
        a->agreed_checkpoint = checkpoint;
        for (uint32_t i = 0; i < AGREE_SAVES; ++i)
            if (a->saves[i].tick <= a->saves[slot].tick)
                a->saves[i].waiting = false;
    }
}
