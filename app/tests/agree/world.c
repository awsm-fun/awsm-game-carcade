// world.c — see world.h.

#include "agree/world.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "monocypher-ed25519.h"

enum {
    LENGTH = 900,         // 15 seconds
    PACKET_OVERHEAD = 60, // what the layers below add, about
    WARM_UP = 120,        // ticks before anything counts
};

// What still counts as playable.
constexpr double LIMIT_MOVES = 0.95;
constexpr double LIMIT_REWIND_MS = 250.0;
constexpr double LIMIT_JUMP = 40.0; // one car length
constexpr double LIMIT_WAIT_MS = 1000.0;
constexpr double LIMIT_UPLOAD_KBIT = 700.0;
constexpr double TIMES = WORLD_TIMES;
constexpr double A_TICK_MS = 1000.0 / 60.0;

static const uint8_t MATCH[AGREE_MATCH_BYTES] = "a test match";

double world_random(world *w) {
    w->random += 0x6D2B79F5u;
    uint32_t t = (w->random ^ w->random >> 15) * (1u | w->random);
    t = (t + (t ^ t >> 7) * (61u | t)) ^ t;
    return (t ^ t >> 14) / 4294967296.0;
}

// --- Signatures --------------------------------------------------------------

key_pair world_key(const world *w, uint32_t number) {
    key_pair k = {0};
    uint8_t seed[32] = {(uint8_t)number, (uint8_t)(number >> 8), (uint8_t)(number >> 16), 7};
    if (w->options.real_signatures)
        crypto_ed25519_key_pair(k.secret, k.open, seed);
    else
        memcpy(k.open, seed, sizeof k.open);
    return k;
}

// Real ones are slow. Nobody here knows how these are made, except this file.
static void fake_signature(const uint8_t key[AGREE_KEY_BYTES], const uint8_t *bytes,
                           uint32_t length, uint8_t signature[AGREE_SIGNATURE_BYTES]) {
    crypto_blake2b_keyed(signature, AGREE_SIGNATURE_BYTES, key, AGREE_KEY_BYTES, bytes, length);
}

static bool host_verify(void *context, const uint8_t key[AGREE_KEY_BYTES],
                        const uint8_t signature[AGREE_SIGNATURE_BYTES], const uint8_t *bytes,
                        uint32_t length) {
    const player *p = context;
    if (p->w->options.real_signatures)
        return agree_verify_ed25519(nullptr, key, signature, bytes, length);
    uint8_t right[AGREE_SIGNATURE_BYTES];
    fake_signature(key, bytes, length, right);
    return memcmp(right, signature, sizeof right) == 0;
}

void world_sign(const world *w, const key_pair *key, const statement *s,
                uint8_t signature[AGREE_SIGNATURE_BYTES]) {
    uint8_t bytes[SIGNED_BYTES];
    agree_statement_to_sign(s, MATCH, bytes);
    if (w->options.real_signatures)
        crypto_ed25519_sign(signature, key->secret, bytes, sizeof bytes);
    else
        fake_signature(key->open, bytes, sizeof bytes, signature);
}

static void host_sign(void *context, uint32_t ticket, uint32_t block,
                      [[maybe_unused]] const uint8_t *bytes, [[maybe_unused]] uint32_t length) {
    player *p = context;
    world *w = p->w;
    // As a page would: remember how far this key has signed, a second ahead.
    if (block + 1 > p->signed_to)
        p->signed_to = block + 10;
    request *r = &p->a->requests[ticket % REQUESTS_MAX];
    if (p->evil.parting && r->is.kind == STATEMENT_MOVES)
        return;
    if (p->evil.silent && (r->is.kind == STATEMENT_VOTE || r->is.kind == STATEMENT_PROPOSAL))
        return;
    if (w->options.sign_loss > 0.0 && world_random(w) < w->options.sign_loss)
        return;
    mischief_before_signing(p, r);
    int64_t due = (int64_t)w->now + w->options.sign_ticks;
    if (w->options.sign_shuffled)
        due += (int64_t)(world_random(w) * 4.0);
    if (r->is.kind == STATEMENT_MOVES)
        due += p->evil.wait;
    if (p->answer_count == ANSWERS_MAX)
        abort();
    answer *answer = &p->answers[p->answer_count++];
    answer->ticket = ticket;
    answer->due = due;
    world_sign(w, &p->key, &r->is, answer->signature);
}

static void give_answers(player *p) {
    for (uint32_t i = 0; i < p->answer_count;) {
        if (p->answers[i].due > (int64_t)p->w->now) {
            i++;
            continue;
        }
        const answer due = p->answers[i];
        p->answer_count--;
        memmove(&p->answers[i], &p->answers[i + 1], (p->answer_count - i) * sizeof due);
        agree_signed(p->a, due.ticket, due.signature); // can ask for more
    }
}

// --- The game ----------------------------------------------------------------

static void game_step(void *context, const agree_tick *t) {
    player *p = context;
    const uint32_t place = t->tick % TRAIL_TICKS;
    p->trail[place].tick = t->tick;
    p->trail[place].hash = arena_hash(&p->live);
    memcpy(p->trail[place].cars, p->live.cars, sizeof p->live.cars);
    uint8_t pressed[ARENA_CARS];
    for (int i = 0; i < ARENA_CARS; ++i) {
        if ((t->newcomers >> i & 1) != 0)
            arena_new_car(&p->live, i);
        pressed[i] = t->inputs[i].bytes[0];
    }
    const arena_flaws flaws = {.cheat = p->evil.speed ? (int)p->seat : -1,
                               .rub = p->evil.maths ? 0.9701 : 0.97};
    arena_step(&p->live, pressed, flaws);
    p->w->played++;
}

static void game_save(void *context, uint32_t slot) {
    player *p = context;
    if (slot >= AGREE_SAVES)
        abort();
    p->saves[slot] = p->live;
}

static void game_restore(void *context, uint32_t slot) {
    player *p = context;
    if (slot >= AGREE_SAVES)
        abort();
    p->live = p->saves[slot];
}

static uint64_t game_hash(void *context) {
    return arena_hash(&((player *)context)->live);
}

static bool game_legal(const agree_input *input) {
    return input->bytes[0] < 64 && input->bytes[3] == 0; // the others may be a stick
}

// --- The network -------------------------------------------------------------

static link link_now(const world *w, uint32_t from, uint32_t to) {
    link l = w->base;
    if (w->test->link != nullptr)
        w->test->link(w, &l, from, to);
    return l;
}

// On its way, or lost.
static void travel(world *w, const packet *sent) {
    const link l = link_now(w, sent->from, sent->to);
    if (l.cut || world_random(w) < l.loss)
        return;
    const int copies = world_random(w) < l.twice ? 2 : 1;
    for (int i = 0; i < copies; ++i) {
        const double ms = l.delay_ms * (1.0 + world_random(w) * l.jitter);
        double ticks = round(ms / A_TICK_MS);
        if (ticks < 1.0)
            ticks = 1.0;
        packet *p = malloc(sizeof *p);
        if (p == nullptr || ticks >= TIMES)
            abort();
        *p = *sent;
        p->next = nullptr;
        // In the order they were sent.
        const uint32_t place = (w->now + (uint32_t)ticks) % WORLD_TIMES;
        *w->arriving_end[place] = p;
        w->arriving_end[place] = &p->next;
    }
}

void world_send(world *w, uint32_t from, uint32_t to, const uint8_t *bytes, uint32_t length) {
    if (!w->on[from] || !w->on[to] || length > AGREE_PACKET_BYTES)
        return;
    w->sent[from] += length + PACKET_OVERHEAD;
    w->packets[from]++;
    packet sent = {.to = to,
                   .from = from,
                   .connection = w->connection[from] + w->connection[to],
                   .length = length};
    memcpy(sent.bytes, bytes, length);
    queue *q = &w->queues[from][to];
    if (link_now(w, from, to).rate == 0.0 && q->first == nullptr) {
        travel(w, &sent);
        return;
    }
    if (q->bytes > QUEUE_FULL)
        return;
    packet *p = malloc(sizeof *p);
    if (p == nullptr)
        abort();
    *p = sent;
    if (q->first == nullptr)
        q->first = p;
    else
        q->last->next = p;
    q->last = p;
    q->bytes += length + PACKET_OVERHEAD;
}

// What the lines carry in this tick.
static void carry(world *w) {
    for (uint32_t from = 0; from < PLAYERS; ++from)
        for (uint32_t to = 0; to < PLAYERS; ++to) {
            queue *q = &w->queues[from][to];
            const double rate = link_now(w, from, to).rate;
            q->credit = q->first == nullptr ? 0.0 : q->credit + rate;
            while (q->first != nullptr &&
                   (rate == 0.0 || q->credit >= q->first->length + PACKET_OVERHEAD)) {
                packet *p = q->first;
                q->first = p->next;
                q->bytes -= p->length + PACKET_OVERHEAD;
                q->credit -= p->length + PACKET_OVERHEAD;
                travel(w, p);
                free(p);
            }
        }
}

static void host_send(void *context, uint32_t to, const uint8_t *bytes, uint32_t length) {
    player *p = context;
    if (mischief_changes_packets(&p->evil))
        mischief_send(p, to, bytes, length);
    else
        world_send(p->w, p->seat, to, bytes, length);
}

static void deliver(world *w) {
    packet *p = w->arriving[w->now % WORLD_TIMES];
    w->arriving[w->now % WORLD_TIMES] = nullptr;
    w->arriving_end[w->now % WORLD_TIMES] = &w->arriving[w->now % WORLD_TIMES];
    while (p != nullptr) {
        packet *next = p->next;
        p->next = nullptr;
        // What was sent to or by whoever sat there before is gone.
        if (!w->on[p->to] || !w->on[p->from] ||
            p->connection != w->connection[p->from] + w->connection[p->to]) {
            free(p);
        } else if (w->frozen_until[p->to] > w->now) {
            *w->box_end[p->to] = p;
            w->box_end[p->to] = &p->next;
        } else {
            agree_receive(w->players[p->to]->a, p->from, p->bytes, p->length);
            free(p);
        }
        p = next;
    }
}

static void empty_box(world *w, uint32_t seat, bool read) {
    packet *p = w->box[seat];
    while (p != nullptr) {
        packet *next = p->next;
        if (read)
            agree_receive(w->players[seat]->a, p->from, p->bytes, p->length);
        free(p);
        p = next;
    }
    w->box[seat] = nullptr;
    w->box_end[seat] = &w->box[seat];
}

// --- Players -----------------------------------------------------------------

static player *new_player(world *w, uint32_t seat, const key_pair *key, uint32_t signed_to,
                          bool late, const mischief *evil) {
    player *p = calloc(1, sizeof *p);
    if (p == nullptr)
        abort();
    p->w = w;
    p->seat = seat;
    p->key = *key;
    p->signed_to = signed_to;
    if (evil != nullptr)
        p->evil = *evil;
    arena_start(&p->live);
    p->driver.luck = 77 * (seat + 1) + w->now;
    for (uint32_t i = 0; i < TRAIL_TICKS; ++i)
        p->trail[i].tick = NEVER;
    const uint32_t length = w->test->length != 0 ? w->test->length : LENGTH;
    agree_setup setup = {
        .me = seat,
        .late = late,
        .signed_before = signed_to,
        .last_tick = w->options.last_tick != 0
                         ? w->options.last_tick
                         : (length + 600) / CHECKPOINT_TICKS * CHECKPOINT_TICKS,
        .game = {.context = p,
                 .step = game_step,
                 .save = game_save,
                 .restore = game_restore,
                 .hash = game_hash,
                 .legal = p->evil.illegal ? nullptr : game_legal},
        .host = {.context = p, .send = host_send, .sign = host_sign, .verify = host_verify},
    };
    memcpy(setup.match, MATCH, sizeof setup.match);
    memcpy(setup.keys, w->line_up, sizeof setup.keys);
    memcpy(setup.my_key, key->open, sizeof setup.my_key);
    p->a = agree_create(&setup);
    if (p->a == nullptr)
        abort();
    p->a->off = w->options.off;
    return p;
}

static void free_player(player *p) {
    if (p == nullptr)
        return;
    agree_destroy(p->a);
    free(p->tape);
    free(p);
}

void world_leave(world *w, uint32_t seat) {
    w->on[seat] = false;
}

void world_join_as(world *w, uint32_t seat, const key_pair *key, uint32_t signed_to) {
    player *old = w->players[seat];
    if (memcmp(key->open, old->key.open, KEY_BYTES) != 0 && (w->bad >> seat & 1) != 0) {
        w->bad &= (uint8_t)~(1u << seat);
        w->bad_until[seat] = w->now + 60;
    }
    w->players[seat] = new_player(w, seat, key, signed_to, true, nullptr);
    free_player(old);
    w->on[seat] = true;
    w->connection[seat]++;
    w->frozen_until[seat] = 0;
    w->compared[seat] = 0;
    empty_box(w, seat, false);
    world_invite(w, seat, key);
    for (uint32_t p = 0; p < PLAYERS; ++p)
        if (p != seat)
            agree_connected(w->players[p]->a, seat);
}

void world_join(world *w, uint32_t seat, bool somebody_new) {
    const player *old = w->players[seat];
    const key_pair key = somebody_new ? world_key(w, 1000 + w->now * 4 + seat) : old->key;
    world_join_as(w, seat, &key, somebody_new ? 0 : old->signed_to);
}

void world_invite(world *w, uint32_t seat, const key_pair *key) {
    for (uint32_t p = 0; p < PLAYERS; ++p)
        if (p != seat && w->on[p] && (w->test->lost_lobby >> p & 1) == 0)
            agree_invite(w->players[p]->a, seat, key->open);
}

void world_ask(world *w, uint32_t seat, const key_pair *key) {
    seat_request m = {.seat = (uint8_t)seat};
    memcpy(m.key, key->open, KEY_BYTES);
    const statement s = agree_seat_statement(m.seat);
    world_sign(w, key, &s, m.signature);
    uint8_t bytes[200];
    writer out = {.start = bytes, .at = bytes, .end = bytes + sizeof bytes};
    agree_put_seat(&out, &m);
    for (uint32_t p = 0; p < PLAYERS; ++p)
        if (p != seat && w->on[p])
            agree_receive(w->players[p]->a, seat, bytes, (uint32_t)(out.at - bytes));
}

uint8_t world_honest(const world *w) {
    uint8_t honest = 0;
    for (uint32_t p = 0; p < PLAYERS; ++p)
        if (w->on[p] && ((w->bad | w->sick) >> p & 1) == 0)
            honest |= (uint8_t)(1u << p);
    return honest;
}

world *world_create(const match_test *test, const world_options *options) {
    world *w = calloc(1, sizeof *w);
    if (w == nullptr)
        abort();
    w->test = test;
    if (options != nullptr)
        w->options = *options;
    w->fewest_voters = PLAYERS;
    w->random = w->options.seed != 0 ? w->options.seed : 7;
    w->base = w->options.base != nullptr ? *w->options.base : (link){.delay_ms = 60, .jitter = 0.3};
    w->bad = test->bad;
    w->sick = test->sick;
    for (uint32_t i = 0; i < WORLD_TIMES; ++i)
        w->arriving_end[i] = &w->arriving[i];
    key_pair keys[PLAYERS];
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        keys[p] = world_key(w, p + 1);
        memcpy(w->line_up[p], keys[p].open, AGREE_KEY_BYTES);
        w->on[p] = true;
        w->rate[p] = 1.0;
        w->box_end[p] = &w->box[p];
        w->rewinds[p] = calloc(WORLD_TICKS_MAX, sizeof *w->rewinds[p]);
        w->jumps[p] = calloc(WORLD_TICKS_MAX, sizeof *w->jumps[p]);
        if (w->rewinds[p] == nullptr || w->jumps[p] == nullptr)
            abort();
    }
    if (test->drift != 0.0)
        w->rate[1] = 1.0 + test->drift;
    for (uint32_t p = 0; p < PLAYERS; ++p)
        w->players[p] =
            new_player(w, p, &keys[p], 0, false,
                       ((test->bad | test->sick) >> p & 1) != 0 ? &test->evil : nullptr);
    return w;
}

void world_destroy(world *w) {
    for (uint32_t i = 0; i < WORLD_TIMES; ++i)
        for (packet *p = w->arriving[i]; p != nullptr;) {
            packet *next = p->next;
            free(p);
            p = next;
        }
    for (uint32_t from = 0; from < PLAYERS; ++from)
        for (uint32_t to = 0; to < PLAYERS; ++to)
            for (packet *p = w->queues[from][to].first; p != nullptr;) {
                packet *next = p->next;
                free(p);
                p = next;
            }
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        empty_box(w, p, false);
        free_player(w->players[p]);
        free(w->rewinds[p]);
        free(w->jumps[p]);
    }
    free(w);
}

// --- Time --------------------------------------------------------------------

static bool is_calm(const world *w) {
    const uint32_t *skip = w->test->skip;
    return w->now > WARM_UP && !(w->now >= skip[0] && w->now < skip[1]);
}

static void watch_blocks(world *w, uint32_t seat, uint32_t end) {
    const agree *a = w->players[seat]->a;
    if (((w->bad >> seat) & 1) != 0)
        return;
    for (uint32_t block = w->compared[seat]; block < end; ++block) {
        if (!a->log[block].here)
            continue;
        uint8_t id[ID_BYTES];
        agree_value_id(&a->log[block].is.value, MATCH, block, id);
        if (!w->agreed[block].here) {
            w->agreed[block].here = true;
            memcpy(w->agreed[block].id, id, ID_BYTES);
            w->extra_rounds += a->log[block].is.round != 0;
        } else if (memcmp(w->agreed[block].id, id, ID_BYTES) != 0) {
            w->splits++;
        }
    }
    w->compared[seat] = a->next;
}

// Everyone has to come to the same list of voters, or they don't agree on what
// is settled.
static void watch_voters(world *w, uint32_t seat) {
    const agree *a = w->players[seat]->a;
    for (uint32_t i = 0; i < VOTES_RING; ++i) {
        const uint32_t block = a->voters_of[i];
        if (block == NEVER || block >= AGREE_BLOCKS_MAX)
            continue;
        const uint8_t list = a->voters_are[i] | 1 << 7;
        if (w->voters[block] == 0)
            w->voters[block] = list;
        w->other_voters += w->voters[block] != list;
        if (bits_in(a->voters_are[i]) < w->fewest_voters)
            w->fewest_voters = bits_in(a->voters_are[i]);
    }
}

static void step_player(world *w, uint32_t seat) {
    player *p = w->players[seat];
    empty_box(w, seat, true);
    give_answers(p);
    mischief_every_tick(p);
    agree_input input = {.bytes = {arena_drive(&p->driver, &p->live, (int)seat)}};
    if (w->options.sticks) {
        // The game ignores these, but nobody can know that.
        input.bytes[1] = (uint8_t)(w->now * (seat + 3) / 2);
        input.bytes[2] = (uint8_t)(w->now * (seat + 5) / 4);
    }
    if (p->evil.illegal)
        input = (agree_input){.bytes = {0xe7, 3}};

    const uint32_t tick = p->a->tick;
    const uint32_t game_tick = p->a->game_tick;
    const arena before = p->live;
    agree_step(p->a, w->clock_ms[seat], input);
    // The page's answer comes a moment later, or longer.
    give_answers(p);

    // What was really pressed.
    for (uint32_t t = tick; t < p->a->tick && t < WORLD_TICKS_MAX; ++t) {
        const known_moves *k = agree_moves_at(p->a, seat, t / BLOCK_TICKS);
        if (w->truth[seat][t].here || k == nullptr || (k->moves.mask >> t % BLOCK_TICKS & 1) == 0)
            continue;
        w->truth[seat][t].here = true;
        w->truth[seat][t].input = k->moves.inputs[t % BLOCK_TICKS];
    }
    watch_blocks(w, seat, p->a->next);
    if (!is_calm(w) || (world_honest(w) >> seat & 1) == 0 || w->watched[seat] == WORLD_TICKS_MAX)
        return;
    // How far did the cars jump, that were on the screen a moment ago?
    double jump = 0.0;
    const agree_status status = agree_get_status(p->a);
    if (status.rewound != 0 && p->a->game_tick >= game_tick) {
        const arena_car *cars =
            p->a->game_tick == game_tick ? p->live.cars : p->trail[game_tick % TRAIL_TICKS].cars;
        for (int i = 0; i < ARENA_CARS; ++i) {
            const double dx = cars[i].x - before.cars[i].x;
            const double dy = cars[i].y - before.cars[i].y;
            const double d = sqrt(dx * dx + dy * dy);
            if (cars[i].dead == 0 && before.cars[i].dead == 0 && d > jump)
                jump = d;
        }
    }
    w->rewinds[seat][w->watched[seat]] = (uint16_t)status.rewound;
    w->jumps[seat][w->watched[seat]++] = jump;
}

void world_tick(world *w) {
    if (w->test->each != nullptr)
        w->test->each(w);
    if (w->options.also != nullptr)
        w->options.also(w);
    carry(w);
    deliver(w);
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        w->clock_ms[p] += A_TICK_MS * w->rate[p];
        if (w->on[p] && w->frozen_until[p] <= w->now)
            step_player(w, p);
    }
    uint32_t top = 0;
    const uint8_t honest = world_honest(w);
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        if ((honest >> p & 1) == 0)
            continue;
        watch_voters(w, p);
        const agree *a = w->players[p]->a;
        if (a->next > top)
            top = a->next;
        w->framed += (agree_get_status(a).thrown_out & honest & ~(uint32_t)w->test->bad) != 0;
    }
    if (top > w->last_next) {
        if (w->now > WARM_UP && w->now - w->last_moved > w->longest_wait)
            w->longest_wait = w->now - w->last_moved;
        w->last_next = top;
        w->last_moved = w->now;
    }
    w->now++;
}

// --- The judge ---------------------------------------------------------------

static int compare_doubles(const void *a, const void *b) {
    const double x = *(const double *)a;
    const double y = *(const double *)b;
    return (x > y) - (x < y);
}

// The value that 95 of 100 stay below.
static double usual(double *values, uint32_t count) {
    if (count == 0)
        return 0.0;
    qsort(values, count, sizeof *values, compare_doubles);
    return values[(uint32_t)(count * 0.95)];
}

typedef struct judging {
    verdicts v;
    size_t used;
} judging;

static void check(judging *j, bool ok, const char *what, double value) {
    if (ok)
        return;
    j->v.ok = false;
    j->v.failed++;
    const int n =
        snprintf(j->v.text + j->used, sizeof j->v.text - j->used, " | %s: %g", what, value);
    if (n > 0 && j->used + (size_t)n < sizeof j->v.text)
        j->used += (size_t)n;
}

verdicts world_judge(world *w) {
    judging j = {.v = {.ok = true, .moves = 1.0}};
    const uint8_t honest = world_honest(w);
    uint32_t low = NEVER;
    uint32_t top = 0;
    uint32_t from = 0;
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        if ((honest >> p & 1) == 0)
            continue;
        const agree *a = w->players[p]->a;
        uint32_t end = a->next + VOTERS_BLOCKS;
        watch_blocks(w, p, end > a->last_block ? a->last_block : end);
        if (a->next < low) {
            low = a->next;
            from = p;
        }
        if (a->next > top)
            top = a->next;
    }

    // Play the agreed moves from the start on a clean copy: this is what
    // everyone has to see.
    const agree *a = w->players[from]->a;
    arena right;
    arena_start(&right);
    for (uint32_t block = 0; block < low; ++block) {
        for (uint32_t p = 0; p < PLAYERS; ++p)
            for (uint32_t i = 1; i < a->seats[p].count; ++i)
                if (a->seats[p].is[i].from == block)
                    arena_new_car(&right, (int)p);
        for (int k = 0; k < BLOCK_TICKS; ++k) {
            uint8_t pressed[ARENA_CARS];
            for (int p = 0; p < PLAYERS; ++p)
                pressed[p] = a->log[block].is.value.moves[p].inputs[k].bytes[0];
            arena_step(&right, pressed, ARENA_FAIR);
        }
    }
    const uint64_t expected = arena_hash(&right);
    uint32_t wrong = 0;
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        if ((honest >> p & 1) == 0)
            continue;
        const player *who = w->players[p];
        const uint32_t tick = low * BLOCK_TICKS;
        const uint64_t hash = who->a->game_tick == tick ? arena_hash(&who->live)
                              : who->trail[tick % TRAIL_TICKS].tick == tick
                                  ? who->trail[tick % TRAIL_TICKS].hash
                                  : 0;
        // Everyone has to have got there, too, unless the match is stuck.
        wrong +=
            who->a->dirty > tick && who->a->game_tick >= tick ? hash != expected : !w->test->stops;
    }

    uint32_t faked = 0;
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        uint32_t pressed = 0;
        uint32_t counted = 0;
        if (((w->bad | w->sick) >> p & 1) != 0)
            continue;
        for (uint32_t t = 20 * BLOCK_TICKS; t < low * BLOCK_TICKS; ++t) {
            if (t < w->bad_until[p])
                continue;
            const moves *m = &a->log[t / BLOCK_TICKS].is.value.moves[p];
            const uint32_t k = t % BLOCK_TICKS;
            const bool there = (m->mask >> k & 1) != 0;
            const bool truly = w->truth[p][t].here;
            faked += there && (!truly || memcmp(&m->inputs[k], &w->truth[p][t].input,
                                                sizeof m->inputs[k]) != 0);
            const uint32_t *skip = w->test->skip;
            if (!truly || (skip[1] != 0 && t + 20 >= skip[0] && t < skip[1] + 20))
                continue;
            pressed++;
            counted += there;
        }
        if ((honest >> p & 1) != 0 && pressed > 30 && (double)counted / pressed < j.v.moves)
            j.v.moves = (double)counted / pressed;
    }

    const uint32_t still = w->now - w->last_moved;
    uint32_t rewinds_seen = 0;
    j.v.apart_ms = (top - low) * 100.0;
    j.v.wait_ms = (still > w->longest_wait ? still : w->longest_wait) * A_TICK_MS;
    j.v.played_per_tick = (double)w->played / (w->now * (uint32_t)PLAYERS);
    for (uint32_t p = 0; p < PLAYERS; ++p) {
        if ((honest >> p & 1) == 0)
            continue;
        double *rewinds = malloc((w->watched[p] + 1) * sizeof *rewinds);
        if (rewinds == nullptr)
            abort();
        for (uint32_t i = 0; i < w->watched[p]; ++i)
            rewinds[i] = w->rewinds[p][i] * A_TICK_MS;
        for (uint32_t i = 0; i < w->watched[p]; ++i)
            rewinds_seen += w->rewinds[p][i] != 0;
        const double rewind = usual(rewinds, w->watched[p]);
        const double jump = usual(w->jumps[p], w->watched[p]);
        const double upload = (double)w->sent[p] * 8.0 * 60.0 / w->now / 1000.0;
        if (w->watched[p] != 0) {
            j.v.worst_rewind_ms = fmax(j.v.worst_rewind_ms, rewinds[w->watched[p] - 1]);
            j.v.worst_jump = fmax(j.v.worst_jump, w->jumps[p][w->watched[p] - 1]);
        }
        free(rewinds);
        j.v.rewind_ms = fmax(j.v.rewind_ms, rewind);
        j.v.jump = fmax(j.v.jump, jump);
        j.v.upload_kbit = fmax(j.v.upload_kbit, upload);
        j.v.packets = fmax(j.v.packets, w->packets[p] * 60.0 / w->now);
    }

    check(&j, w->splits == 0, "different histories", w->splits);
    check(&j, w->other_voters == 0, "different voters", w->other_voters);
    check(&j, wrong == 0, "players with the wrong state", wrong);
    check(&j, faked == 0, "faked moves", faked);
    check(&j, w->framed == 0, "honest players thrown out", w->framed);
    const bool stopped = still > 150;
    j.v.safe = j.v.ok && stopped == w->test->stops;
    if (w->test->stops) {
        check(&j, stopped, "still running after", w->now);
    } else {
        check(&j, j.v.apart_ms <= LIMIT_WAIT_MS && !stopped, "ms between first and last",
              j.v.apart_ms);
        check(&j, j.v.moves >= LIMIT_MOVES, "share of honest moves counted", j.v.moves);
        check(&j, j.v.rewind_ms <= LIMIT_REWIND_MS + 1.0, "usual rewind, ms", j.v.rewind_ms);
        check(&j, j.v.jump <= LIMIT_JUMP, "usual jump", j.v.jump);
        check(&j, j.v.wait_ms <= LIMIT_WAIT_MS + w->test->gap_ms + 1.0, "longest wait, ms",
              j.v.wait_ms);
        // Or this wasn't much of a test.
        check(&j, rewinds_seen > 50, "hardly any rewinds", rewinds_seen);
    }
    check(&j, j.v.upload_kbit <= LIMIT_UPLOAD_KBIT, "upload, kbit/s", j.v.upload_kbit);
    if (w->test->expect != nullptr)
        check(&j, w->test->expect(w), w->test->expectation, 0);
    return j.v;
}

verdicts world_run(const match_test *test, const world_options *options, bool loud) {
    world *w = world_create(test, options);
    const uint32_t length = test->length != 0 ? test->length : LENGTH;
    while (w->now < length)
        world_tick(w);
    const verdicts v = world_judge(w);
    if (loud)
        printf("%-4s %-12s moves %5.1f%%  rewind %3.0f ms (worst %3.0f)  jump %4.1f (worst %3.0f)  "
               "wait %4.0f ms  up %3.0f kbit/s in %3.0f packets  rounds %u  played %.2f%s\n",
               v.ok ? "ok" : "BAD", test->id, v.moves * 100.0, v.rewind_ms, v.worst_rewind_ms,
               v.jump, v.worst_jump, v.wait_ms, v.upload_kbit, v.packets, w->extra_rounds,
               v.played_per_tick, v.text);
    world_destroy(w);
    return v;
}
