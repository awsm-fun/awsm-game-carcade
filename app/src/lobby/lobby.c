// lobby.c — see lobby.h.

#include "lobby/lobby.h"

#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "monocypher-ed25519.h"
#include "monocypher.h"

static const uint8_t ANYONE[LOBBY_ROOM_SIZE]; // the room of a public match

static bool same_key(const uint8_t a[LOBBY_KEY_SIZE], const uint8_t b[LOBBY_KEY_SIZE]) {
    return memcmp(a, b, LOBBY_KEY_SIZE) == 0;
}

// ── Talking ────────────────────────────────────────────────────────────────

static void say(lobby_state *lobby, const lobby_player *player, const lobby_message *message) {
    const uint32_t length = lobby_encode(message, lobby->out, sizeof lobby->out);
    assert(length > 0);
    lobby_host_send(player->socket, lobby->out, length);
}

static void say_out(lobby_state *lobby, lobby_player *player, lobby_out_reason why) {
    player->state = LOBBY_IDLE;
    player->match = nullptr;
    say(lobby, player, &(lobby_message){.kind = LOBBY_OUT, .out.why = (uint8_t)why});
}

// ── Players ────────────────────────────────────────────────────────────────

static bool can_meet(const lobby_player *a, const lobby_player *b) {
    return memcmp(a->build, b->build, LOBBY_BUILD_SIZE) == 0 &&
           memcmp(a->room, b->room, LOBBY_ROOM_SIZE) == 0;
}

static bool among_friends(const uint8_t room[LOBBY_ROOM_SIZE]) {
    return memcmp(room, ANYONE, LOBBY_ROOM_SIZE) != 0;
}

static bool is_new(const lobby_state *lobby, const lobby_player *player) {
    return player->first_seen == 0 || lobby->now - player->first_seen < LOBBY_NEW_TIME;
}

static void tell_waiting(lobby_state *lobby, lobby_player *player) {
    uint16_t waiting = 0;
    for (uint32_t i = 0; i < LOBBY_PLAYERS; i++) {
        const lobby_player *other = &lobby->players[i];
        waiting += other->state == LOBBY_WAITING && can_meet(player, other);
    }
    if (waiting == player->told)
        return;
    player->told = waiting;
    say(lobby, player, &(lobby_message){.kind = LOBBY_WAIT, .wait.waiting = waiting});
}

// Into the queue, or back into it: whoever waited before keeps their place.
static void queue(lobby_state *lobby, lobby_player *player) {
    player->state = LOBBY_WAITING;
    player->match = nullptr;
    player->told = 0;
    tell_waiting(lobby, player);
}

static lobby_memory *recollect(lobby_player *player, const uint8_t key[LOBBY_KEY_SIZE]) {
    uint64_t id;
    memcpy(&id, key, sizeof id);
    for (uint32_t i = 0; i < LOBBY_MEMORY; i++)
        if (player->memory[i].key == id)
            return &player->memory[i];
    return nullptr;
}

// The same, forgetting the oldest if this one is not in there yet.
static lobby_memory *memorize(lobby_player *player, const uint8_t key[LOBBY_KEY_SIZE]) {
    lobby_memory *memory = recollect(player, key);
    if (memory)
        return memory;
    memory = &player->memory[player->memory_next++ % LOBBY_MEMORY];
    *memory = (lobby_memory){.ms = -1};
    memcpy(&memory->key, key, sizeof memory->key);
    return memory;
}

static bool refuses(const lobby_state *lobby, lobby_player *a, const lobby_player *b) {
    const lobby_memory *memory = recollect(a, b->key);
    return memory && memory->refused_until > lobby->now;
}

static bool get_along(const lobby_state *lobby, lobby_player *a, lobby_player *b) {
    return !refuses(lobby, a, b) && !refuses(lobby, b, a);
}

// The delay between two players, one way: measured if they met before, else
// guessed from the distance. INFINITY if they can't connect directly.
static double delay(lobby_player *a, const lobby_player *b) {
    const lobby_memory *memory = recollect(a, b->key);
    if (memory && memory->ms >= 0)
        return memory->ms;
    if (a->strict && b->strict)
        return INFINITY;
    if (!a->has_place || !b->has_place)
        return 40;
    double square = 0;
    for (uint32_t i = 0; i < 3; i++)
        square += (a->place[i] - b->place[i]) * (a->place[i] - b->place[i]);
    const double km = 2 * 6371 * asin(fmin(1, sqrt(square) / 2));
    return 12 + km / 100;
}

// ── Matches ────────────────────────────────────────────────────────────────

static lobby_match *find_match(lobby_state *lobby, const uint8_t id[LOBBY_MATCH_SIZE]) {
    for (uint32_t i = 0; i < LOBBY_PLAYERS; i++) {
        lobby_match *match = &lobby->matches[i];
        if (match->state != LOBBY_NO_MATCH &&
            memcmp(match->lineup.match, id, LOBBY_MATCH_SIZE) == 0)
            return match;
    }
    return nullptr;
}

static lobby_match *new_match(lobby_state *lobby, lobby_match_state state,
                              const lobby_player *player) {
    lobby_match *match = lobby->matches;
    while (match->state != LOBBY_NO_MATCH) {
        match++;
        assert(match < lobby->matches + LOBBY_PLAYERS);
    }
    *match = (lobby_match){.state = state, .since = lobby->now};
    memcpy(match->build, player->build, LOBBY_BUILD_SIZE);
    memcpy(match->room, player->room, LOBBY_ROOM_SIZE);
    return match;
}

// Whether they have had a seat in this match. Nobody votes them in again. After a restart we
// know the four who started, and whoever has come back since.
static bool has_played(const lobby_match *match, const uint8_t key[LOBBY_KEY_SIZE]) {
    uint64_t id;
    memcpy(&id, key, sizeof id);
    bool played = false;
    for (uint32_t i = 0; i < LOBBY_SEATS; i++)
        played = played || same_key(match->seats[i].key, key);
    for (uint32_t i = 0; i < LOBBY_LEFT; i++)
        played = played || match->left[i] == id;
    return played;
}

// The seat is about to go to `key`: remember who had it, forgetting the oldest.
static void remember_who_sat(lobby_match *match, const lobby_seat *seat,
                             const uint8_t key[LOBBY_KEY_SIZE]) {
    if (!same_key(seat->key, key))
        memcpy(&match->left[match->left_next++ % LOBBY_LEFT], seat->key, sizeof match->left[0]);
}

static void sit(lobby_match *match, uint32_t seat, lobby_player *player) {
    match->seats[seat].player = player;
    player->state = LOBBY_IN_MATCH;
    player->match = match;
    player->seat = seat;
}

static void tell_others(lobby_state *lobby, const lobby_match *match, uint32_t seat,
                        const lobby_message *message) {
    for (uint32_t i = 0; i < LOBBY_SEATS; i++)
        if (i != seat && match->seats[i].player)
            say(lobby, match->seats[i].player, message);
}

// A suggested match won't happen. Everyone goes back to their place in the
// queue, except `blamed` (a seat, or -1) and whoever didn't answer.
static void call_off(lobby_state *lobby, lobby_match *match, lobby_off_reason why, int blamed) {
    const bool linking = match->state == LOBBY_LINKING;
    match->state = LOBBY_NO_MATCH;
    for (uint32_t i = 0; i < LOBBY_SEATS; i++) {
        const lobby_seat *seat = &match->seats[i];
        if (!seat->player)
            continue;
        const bool silent = why == LOBBY_OFF_SLOW && !(linking ? seat->linked : seat->shown);
        if (silent || (int)i == blamed) {
            say_out(lobby, seat->player, LOBBY_OUT_SLOW);
            continue;
        }
        lobby_message off = {.kind = LOBBY_OFF, .off.why = (uint8_t)why};
        memcpy(off.off.match, match->lineup.match, LOBBY_MATCH_SIZE);
        say(lobby, seat->player, &off);
        queue(lobby, seat->player);
    }
}

static void empty_seat(lobby_match *match, uint32_t seat) {
    match->seats[seat].player = nullptr;
    for (uint32_t i = 0; i < LOBBY_SEATS; i++)
        if (match->seats[i].player)
            return;
    match->state = LOBBY_NO_MATCH; // nobody is left to tell us about it
}

static void leave_match(lobby_state *lobby, lobby_player *player) {
    lobby_match *match = player->match;
    if (!match)
        return;
    player->match = nullptr;
    if (match->state != LOBBY_RUNNING) {
        match->seats[player->seat].player = nullptr;
        call_off(lobby, match, LOBBY_OFF_LEFT, -1);
        return;
    }
    empty_seat(match, player->seat);
    lobby_message gone = {.kind = LOBBY_GONE, .seat.seat = (uint8_t)player->seat};
    memcpy(gone.seat.match, match->lineup.match, LOBBY_MATCH_SIZE);
    tell_others(lobby, match, player->seat, &gone);
}

static void drop(lobby_state *lobby, lobby_player *player) {
    const uint32_t socket = player->socket;
    player->state = LOBBY_NOBODY;
    leave_match(lobby, player);
    lobby_host_close(socket);
}

static void refuse(lobby_state *lobby, lobby_player *player, lobby_refusal why) {
    say(lobby, player, &(lobby_message){.kind = LOBBY_REFUSED, .refused.why = (uint8_t)why});
    drop(lobby, player);
}

// Puts `player` in a seat of a running match, and tells everyone in it.
static void join(lobby_state *lobby, lobby_match *match, uint32_t seat, lobby_player *player,
                 bool back) {
    sit(match, seat, player);
    lobby_message in = {.kind = LOBBY_JOIN,
                        .join = {.seat = (uint8_t)seat, .back = back, .lineup = match->lineup}};
    for (uint32_t i = 0; i < LOBBY_SEATS; i++) {
        const lobby_seat *other = &match->seats[i];
        in.join.peers[i] = other->player ? other->player->socket : 0;
        in.join.names[i] = i == seat ? player->name : other->name;
    }
    say(lobby, player, &in);

    lobby_message came = {.kind = LOBBY_CAME,
                          .came = {.seat = (uint8_t)seat,
                                   .fresh = !back,
                                   .peer = player->socket,
                                   .boot = player->boot,
                                   .name = player->name}};
    memcpy(came.came.match, match->lineup.match, LOBBY_MATCH_SIZE);
    memcpy(came.came.key, player->key, LOBBY_KEY_SIZE);
    tell_others(lobby, match, seat, &came);
}

// ── Recognizing our own matches after a restart ────────────────────────────
// A match's id is the time it was suggested (6 bytes) and a tag that only this
// lobby can make, over that time, the build, the room and the four keys.

static int64_t match_time(const uint8_t id[LOBBY_MATCH_SIZE]) {
    int64_t time = 0;
    for (uint32_t i = 0; i < 6; i++)
        time |= (int64_t)id[i] << (8 * i);
    return time;
}

static void match_id(uint8_t id[LOBBY_MATCH_SIZE], const lobby_state *lobby, int64_t time,
                     const uint8_t build[LOBBY_BUILD_SIZE], const uint8_t room[LOBBY_ROOM_SIZE],
                     const uint8_t keys[LOBBY_SEATS][LOBBY_KEY_SIZE]) {
    static const char purpose[] = "match";
    for (uint32_t i = 0; i < 6; i++)
        id[i] = (uint8_t)(time >> (8 * i));
    crypto_blake2b_ctx hash;
    crypto_blake2b_keyed_init(&hash, LOBBY_MATCH_SIZE - 6, lobby->secret, sizeof lobby->secret);
    crypto_blake2b_update(&hash, (const uint8_t *)purpose, sizeof purpose);
    crypto_blake2b_update(&hash, id, 6);
    crypto_blake2b_update(&hash, build, LOBBY_BUILD_SIZE);
    crypto_blake2b_update(&hash, room, LOBBY_ROOM_SIZE);
    crypto_blake2b_update(&hash, keys[0], (size_t)LOBBY_SEATS * LOBBY_KEY_SIZE);
    crypto_blake2b_final(&hash, id + 6);
}

static void pass_tag(uint8_t tag[LOBBY_PASS_SIZE], const lobby_state *lobby,
                     const uint8_t match[LOBBY_MATCH_SIZE], const lobby_pass *pass,
                     const uint8_t key[LOBBY_KEY_SIZE]) {
    static const char purpose[] = "pass";
    uint8_t time[8];
    for (uint32_t i = 0; i < 8; i++)
        time[i] = (uint8_t)(pass->time >> (8 * i));
    crypto_blake2b_ctx hash;
    crypto_blake2b_keyed_init(&hash, LOBBY_PASS_SIZE, lobby->secret, sizeof lobby->secret);
    crypto_blake2b_update(&hash, (const uint8_t *)purpose, sizeof purpose);
    crypto_blake2b_update(&hash, match, LOBBY_MATCH_SIZE);
    crypto_blake2b_update(&hash, &pass->seat, 1);
    crypto_blake2b_update(&hash, time, sizeof time);
    crypto_blake2b_update(&hash, key, LOBBY_KEY_SIZE);
    crypto_blake2b_final(&hash, tag);
}

// From a key's first match with strangers on, its age counts. Not from its first
// visit: then anyone could make a thousand keys today and use them tomorrow.
static void note_match(lobby_state *lobby, const lobby_match *match, lobby_player *player) {
    if (player->first_seen != 0 || among_friends(match->room))
        return;
    player->first_seen = lobby->now;
    lobby_host_store(player->key, lobby->now);
}

// So that whoever came later can prove their seat too.
static void give_pass(lobby_state *lobby, const lobby_match *match, uint32_t number) {
    const lobby_seat *seat = &match->seats[number];
    lobby_message keep = {.kind = LOBBY_PASS,
                          .pass.pass = {.seat = (uint8_t)number, .time = (uint64_t)seat->taken}};
    memcpy(keep.pass.match, match->lineup.match, LOBBY_MATCH_SIZE);
    pass_tag(keep.pass.pass.tag, lobby, match->lineup.match, &keep.pass.pass, seat->key);
    say(lobby, seat->player, &keep);
    note_match(lobby, match, seat->player);
}

// Back to a running match, after a reload or a restart of the lobby. Everyone
// proves only their own seat: the four who started with the line-up, somebody
// who came later with their pass too. The newest pass for a seat counts. Somebody whom
// the match has only just voted in may not have got theirs yet.
// Returns why not, or 0.
static uint32_t come_back(lobby_state *lobby, lobby_player *player, const lobby_lineup *lineup,
                          const lobby_pass *pass) {
    const int64_t made = match_time(lineup->match);
    if (made > lobby->now || lobby->now - made > LOBBY_MATCH_TIME)
        return LOBBY_OUT_NO_MATCH;
    uint8_t id[LOBBY_MATCH_SIZE];
    match_id(id, lobby, made, player->build, player->room, lineup->keys);
    if (crypto_verify16(id, lineup->match) != 0)
        return LOBBY_OUT_NO_MATCH;

    lobby_match *match = find_match(lobby, id);
    uint32_t seat = LOBBY_SEATS;
    int64_t taken = 0;
    bool needs_pass = false;
    if (pass) {
        uint8_t tag[LOBBY_PASS_SIZE];
        pass_tag(tag, lobby, id, pass, player->key);
        if (crypto_verify16(tag, pass->tag) != 0)
            return LOBBY_OUT_NO_MATCH;
        seat = pass->seat;
        taken = (int64_t)pass->time;
    } else {
        for (uint32_t i = 0; i < LOBBY_SEATS; i++)
            if (same_key(lineup->keys[i], player->key))
                seat = i;
        for (uint32_t i = 0; i < LOBBY_SEATS && match && seat == LOBBY_SEATS; i++) {
            const lobby_seat *is = &match->seats[i];
            if (!same_key(is->offered ? is->offered_key : is->key, player->key))
                continue;
            seat = i;
            taken = is->taken;
            needs_pass = true;
        }
        if (seat == LOBBY_SEATS)
            return LOBBY_OUT_NO_MATCH;
    }

    if (!match) {
        if (!lobby_lineup_is_real(lineup))
            return LOBBY_OUT_NO_MATCH;
        match = new_match(lobby, LOBBY_RUNNING, player);
        match->made = made;
        match->lineup = *lineup;
        for (uint32_t i = 0; i < LOBBY_SEATS; i++)
            memcpy(match->seats[i].key, lineup->keys[i], LOBBY_KEY_SIZE);
    }
    lobby_seat *mine = &match->seats[seat];
    if (match->state != LOBBY_RUNNING)
        return LOBBY_OUT_NO_MATCH;
    // After a restart we may know them only from the others, and since a moment ago.
    if (taken < mine->taken) {
        if (!same_key(mine->key, player->key))
            return LOBBY_OUT_NO_MATCH;
        taken = mine->taken;
        needs_pass = true;
    }

    if (mine->offered) {
        if (same_key(mine->key, player->key)) // and not the newcomer
            mine->wanted_at = lobby->now;
        return LOBBY_OUT_OFFERED;
    }
    if (mine->player)
        say_out(lobby, mine->player, LOBBY_OUT_REMOVED);
    remember_who_sat(match, mine, player->key);
    *mine = (lobby_seat){.taken = taken, .name = player->name, .settled_at = lobby->now};
    memcpy(mine->key, player->key, LOBBY_KEY_SIZE);
    join(lobby, match, seat, player, true);
    if (needs_pass)
        give_pass(lobby, match, seat);
    return 0;
}

// ── Messages from browsers ─────────────────────────────────────────────────

static void hear_hello(lobby_state *lobby, lobby_player *player, const lobby_message *message) {
    uint8_t words[LOBBY_WORDS_MAX];
    const uint32_t length = lobby_words_hello(words, player->nonce);
    if (crypto_ed25519_check(message->hello.signature, message->hello.key, words, length) != 0) {
        refuse(lobby, player, LOBBY_REFUSED_PROOF);
        return;
    }
    for (uint32_t i = 0; i < LOBBY_PLAYERS; i++) {
        lobby_player *other = &lobby->players[i];
        if (other->state <= LOBBY_ARRIVING || !same_key(other->key, message->hello.key))
            continue;
        say(lobby, other, &(lobby_message){.kind = LOBBY_OUT, .out.why = LOBBY_OUT_REPLACED});
        drop(lobby, other);
    }

    memcpy(player->key, message->hello.key, LOBBY_KEY_SIZE);
    memcpy(player->build, message->hello.build, LOBBY_BUILD_SIZE);
    memcpy(player->room, message->hello.room, LOBBY_ROOM_SIZE);
    player->name = message->hello.name;
    player->boot = message->hello.boot;
    player->strict = message->hello.strict;
    player->first_seen = lobby_host_recall(player->key);
    player->since = lobby->now;
    if (!message->hello.back)
        queue(lobby, player);
    else {
        // Not into the queue if that fails: their match may well be running without us.
        const uint32_t why = come_back(lobby, player, &message->hello.lineup,
                                       message->hello.has_pass ? &message->hello.pass : nullptr);
        if (why != 0)
            say_out(lobby, player, (lobby_out_reason)why);
    }
}

// The longest way between any two of four, passed on by a third where they
// can't connect directly.
static double reach(const double ms[LOBBY_SEATS][LOBBY_SEATS]) {
    double worst = 0;
    for (uint32_t a = 0; a < LOBBY_SEATS; a++)
        for (uint32_t b = a + 1; b < LOBBY_SEATS; b++) {
            double way = ms[a][b];
            for (uint32_t via = 0; via < LOBBY_SEATS && ms[a][b] == INFINITY; via++)
                if (via != a && via != b)
                    way = fmin(way, ms[a][via] + ms[via][b]);
            worst = fmax(worst, way);
        }
    return worst;
}

// Everyone has measured everyone. Is this playable? Either way, remember it.
static void judge_links(lobby_state *lobby, lobby_match *match) {
    double ms[LOBBY_SEATS][LOBBY_SEATS] = {};
    bool near = true;
    for (uint32_t a = 0; a < LOBBY_SEATS; a++)
        for (uint32_t b = a + 1; b < LOBBY_SEATS; b++) {
            // If the two disagree, the worse one counts.
            const uint16_t there = match->seats[a].ms[b], back = match->seats[b].ms[a];
            const bool linked = there != LOBBY_NO_LINK && back != LOBBY_NO_LINK;
            ms[a][b] = ms[b][a] = linked ? fmax(there, back) : INFINITY;
            near = near && (!linked || ms[a][b] <= LOBBY_FAR);

            lobby_player *one = match->seats[a].player, *other = match->seats[b].player;
            memorize(one, other->key)->ms = ms[a][b];
            memorize(other, one->key)->ms = ms[a][b];
            if (!linked)
                one->strict = other->strict = true;
        }
    const double far = reach(ms);
    const bool playable =
        among_friends(match->room) ? far < INFINITY : near && far <= LOBBY_VIA_FAR;
    if (!playable) {
        call_off(lobby, match, LOBBY_OFF_FAR, -1);
        return;
    }
    match->state = LOBBY_DRAWING;
    match->since = lobby->now;
    lobby_message draw = {.kind = LOBBY_DRAW};
    memcpy(draw.draw.match, match->lineup.match, sizeof draw.draw.match);
    memcpy(draw.draw.seals, match->lineup.seals, sizeof draw.draw.seals);
    memcpy(draw.draw.signatures, match->lineup.signatures, sizeof draw.draw.signatures);
    tell_others(lobby, match, LOBBY_SEATS, &draw);
}

static void hear_link(lobby_state *lobby, lobby_player *player, const lobby_message *message) {
    lobby_match *match = player->match;
    lobby_seat *seat = &match->seats[player->seat];
    if (match->state != LOBBY_LINKING || seat->linked)
        return;
    // The others check this too. Here, it costs only the one who got it wrong.
    if (!lobby_signed_lineup(match->lineup.match, match->lineup.keys, message->link.seal,
                             player->seat, message->link.signature)) {
        call_off(lobby, match, LOBBY_OFF_NO, (int)player->seat);
        return;
    }
    seat->linked = true;
    memcpy(seat->ms, message->link.ms, sizeof seat->ms);
    memcpy(match->lineup.seals[player->seat], message->link.seal, LOBBY_SEAL_SIZE);
    memcpy(match->lineup.signatures[player->seat], message->link.signature, LOBBY_SIGNATURE_SIZE);
    for (uint32_t i = 0; i < LOBBY_SEATS; i++)
        if (!match->seats[i].linked)
            return;
    judge_links(lobby, match);
}

static void hear_show(lobby_state *lobby, lobby_player *player, const lobby_message *message) {
    lobby_match *match = player->match;
    if (match->state != LOBBY_DRAWING)
        return;
    uint8_t seal[LOBBY_SEAL_SIZE];
    lobby_seal(seal, message->show.number);
    if (memcmp(seal, match->lineup.seals[player->seat], LOBBY_SEAL_SIZE) != 0) {
        call_off(lobby, match, LOBBY_OFF_NO, (int)player->seat);
        return;
    }
    match->seats[player->seat].shown = true;
    memcpy(match->lineup.numbers[player->seat], message->show.number, LOBBY_NUMBER_SIZE);
    for (uint32_t i = 0; i < LOBBY_SEATS; i++)
        if (!match->seats[i].shown)
            return;

    match->state = LOBBY_RUNNING;
    match->since = lobby->now;
    tell_others(lobby, match, LOBBY_SEATS,
                &(lobby_message){.kind = LOBBY_GO, .go.lineup = match->lineup});
    for (uint32_t i = 0; i < LOBBY_SEATS; i++)
        note_match(lobby, match, match->seats[i].player);
}

static void hear_no(lobby_state *lobby, lobby_player *player, const lobby_message *message) {
    lobby_match *match = player->match;
    if (match->state == LOBBY_RUNNING)
        return;
    bool someone = false;
    for (uint32_t i = 0; i < LOBBY_SEATS; i++)
        if (i != player->seat && (message->no.who >> i & 1)) {
            memorize(player, match->seats[i].key)->refused_until = lobby->now + LOBBY_REFUSED_TIME;
            someone = true;
        }
    // Without a reason, or again and again, it is this player who has to go.
    const bool fair = someone && ++player->refused < 6;
    call_off(lobby, match, LOBBY_OFF_NO, fair ? -1 : (int)player->seat);
}

// Somebody who was only offered their seat has no say about the others.
static bool has_say(const lobby_player *player) {
    return player->match->state == LOBBY_RUNNING && !player->match->seats[player->seat].offered;
}

static void hear_open(lobby_state *lobby, const lobby_player *player, uint32_t seat) {
    lobby_match *match = player->match;
    if (!has_say(player) || seat == player->seat || lobby->now - match->made > LOBBY_JOIN_TIME ||
        lobby->now - match->seats[seat].settled_at < LOBBY_SETTLE_TIME)
        return;
    match->seats[seat].open_says |= (uint8_t)(1 << player->seat);
    match->seats[seat].open_at = lobby->now;
}

static bool two_say(uint8_t says) {
    return (says & (says - 1)) != 0;
}

// Voted in, say two others in the match: from now on it is their seat, also if we have
// forgotten the offer or given up on it. If one voice were enough, a cheat could get rid
// of everyone we send.
static void hear_seated(lobby_state *lobby, const lobby_player *player,
                        const lobby_message *message) {
    const typeof(message->seated) *about = &message->seated;
    lobby_match *match = player->match;
    lobby_seat *seat = &match->seats[about->seat];
    // While somebody else is being voted on, this is old news.
    if (!has_say(player) || about->seat == player->seat ||
        (seat->offered ? !same_key(seat->offered_key, about->key)
                       : same_key(seat->key, about->key)))
        return;
    seat->seated_says |= (uint8_t)(1 << player->seat);
    memcpy(seat->seated_keys[player->seat], about->key, LOBBY_KEY_SIZE);
    uint32_t voices = 0;
    for (uint32_t i = 0; i < LOBBY_SEATS; i++)
        voices += (seat->seated_says >> i & 1) && same_key(seat->seated_keys[i], about->key);
    if (voices < 2)
        return;
    lobby_player *sits = seat->player;
    if (sits && !same_key(sits->key, about->key)) {
        say_out(lobby, sits, LOBBY_OUT_REMOVED);
        sits = nullptr;
    }
    // Without an offer we learn their name when they come back.
    const lobby_name name = seat->offered ? seat->offered_name : (lobby_name){0};
    remember_who_sat(match, seat, about->key);
    *seat =
        (lobby_seat){.player = sits, .name = name, .taken = lobby->now, .settled_at = lobby->now};
    memcpy(seat->key, about->key, LOBBY_KEY_SIZE);
    if (sits)
        give_pass(lobby, match, about->seat);
}

static void hear_signal(lobby_state *lobby, const lobby_player *player,
                        const lobby_message *message) {
    const lobby_match *match = player->match;
    for (uint32_t i = 0; i < LOBBY_SEATS; i++) {
        const lobby_player *to = match->seats[i].player;
        if (!to || to == player || to->socket != message->signal.peer)
            continue;
        lobby_message onward = *message;
        onward.signal.peer = player->socket;
        say(lobby, to, &onward);
    }
}

static void hear_end(lobby_player *player) {
    if (player->match->state != LOBBY_RUNNING)
        return;
    empty_seat(player->match, player->seat);
    player->match = nullptr;
    player->state = LOBBY_IDLE;
}

static void hear(lobby_state *lobby, lobby_player *player, const lobby_message *message) {
    if (message->kind == LOBBY_PING) {
        say(lobby, player, &(lobby_message){.kind = LOBBY_PONG});
        return;
    }
    if ((message->kind == LOBBY_HELLO) != (player->state == LOBBY_ARRIVING)) {
        refuse(lobby, player, LOBBY_REFUSED_NONSENSE);
        return;
    }
    if (message->kind == LOBBY_HELLO) {
        hear_hello(lobby, player, message);
        return;
    }

    // Everything else is about a match. It may have ended in the meantime.
    const uint8_t *id = nullptr;
    switch (message->kind) {
    case LOBBY_SIGNAL:
        id = message->signal.match;
        break;
    case LOBBY_LINK:
        id = message->link.match;
        break;
    case LOBBY_SHOW:
        id = message->show.match;
        break;
    case LOBBY_NO:
        id = message->no.match;
        break;
    case LOBBY_OPEN:
        id = message->seat.match;
        break;
    case LOBBY_SEATED:
        id = message->seated.match;
        break;
    case LOBBY_END:
        id = message->end.match;
        break;
    default:
        refuse(lobby, player, LOBBY_REFUSED_NONSENSE);
        return;
    }
    if (!player->match || memcmp(player->match->lineup.match, id, LOBBY_MATCH_SIZE) != 0)
        return;

    switch (message->kind) {
    case LOBBY_SIGNAL:
        hear_signal(lobby, player, message);
        break;
    case LOBBY_LINK:
        hear_link(lobby, player, message);
        break;
    case LOBBY_SHOW:
        hear_show(lobby, player, message);
        break;
    case LOBBY_NO:
        hear_no(lobby, player, message);
        break;
    case LOBBY_OPEN:
        hear_open(lobby, player, message->seat.seat);
        break;
    case LOBBY_SEATED:
        hear_seated(lobby, player, message);
        break;
    default:
        hear_end(player);
    }
}

// ── Suggesting matches ─────────────────────────────────────────────────────

static int by_wait(const void *a, const void *b) {
    const lobby_player *one = *(lobby_player *const *)a, *other = *(lobby_player *const *)b;
    if (one->since != other->since)
        return one->since < other->since ? -1 : 1;
    return one < other ? -1 : one > other;
}

// Everyone who is waiting, longest wait first.
static void line_up(lobby_state *lobby) {
    lobby->line_length = 0;
    for (uint32_t i = 0; i < LOBBY_PLAYERS; i++)
        if (lobby->players[i].state == LOBBY_WAITING)
            lobby->line[lobby->line_length++] = &lobby->players[i];
    qsort(lobby->line, lobby->line_length, sizeof lobby->line[0], by_wait);
}

// How far apart two players may be. First only the best will do.
static double limit(const lobby_player *player, int64_t waited) {
    if (among_friends(player->room))
        return INFINITY;
    return waited < 3000 ? 50 : waited < 7000 ? 90 : LOBBY_FAR;
}

typedef struct candidate {
    lobby_player *player;
    double ms; // to the player a group is being found for
} candidate;

// Keeps the `room` nearest in `list`, nearest first.
static void insert(candidate *list, uint32_t *count, uint32_t room, candidate one) {
    uint32_t at = *count;
    while (at > 0 && list[at - 1].ms > one.ms)
        at--;
    if (at == room)
        return;
    if (*count < room)
        ++*count;
    memmove(&list[at + 1], &list[at], (*count - 1 - at) * sizeof list[0]);
    list[at] = one;
}

// The lower, the better a group is. `few_open`: most of those waiting are behind
// strict routers, so spread the others out.
static double score(const lobby_state *lobby, lobby_player *const four[LOBBY_SEATS],
                    const double ms[LOBBY_SEATS][LOBBY_SEATS], bool few_open) {
    static const double few[LOBBY_SEATS + 1] = {60, 30, 0, -20, 0};
    static const double many[LOBBY_SEATS + 1] = {0, 0, -25, 60, 0};
    double worst = 0, patience = 0;
    uint32_t strict = 0;
    for (uint32_t a = 0; a < LOBBY_SEATS; a++) {
        strict += four[a]->strict;
        patience += fmin(20, (double)(lobby->now - four[a]->since) / 1000);
        for (uint32_t b = a + 1; b < LOBBY_SEATS; b++)
            if (ms[a][b] != INFINITY)
                worst = fmax(worst, ms[a][b]);
    }
    return worst + (few_open ? few : many)[strict] - patience;
}

static void suggest(lobby_state *lobby, lobby_player *const four[LOBBY_SEATS]) {
    lobby_match *match = new_match(lobby, LOBBY_LINKING, four[0]);
    match->made = lobby->now;
    lobby_message meet = {.kind = LOBBY_MEET, .meet.friends = among_friends(match->room)};
    for (uint32_t i = 0; i < LOBBY_SEATS; i++) {
        sit(match, i, four[i]);
        match->seats[i].name = meet.meet.names[i] = four[i]->name;
        meet.meet.peers[i] = four[i]->socket;
        memcpy(match->seats[i].key, four[i]->key, LOBBY_KEY_SIZE);
        memcpy(match->lineup.keys[i], four[i]->key, LOBBY_KEY_SIZE);
        memcpy(meet.meet.keys[i], four[i]->key, LOBBY_KEY_SIZE);
    }
    match_id(match->lineup.match, lobby, match->made, match->build, match->room,
             match->lineup.keys);
    memcpy(meet.meet.match, match->lineup.match, LOBBY_MATCH_SIZE);
    for (uint32_t i = 0; i < LOBBY_SEATS; i++) {
        meet.meet.seat = (uint8_t)i;
        say(lobby, four[i], &meet);
    }
}

// Finds the best group for the player who is first in line.
static void find_group(lobby_state *lobby, lobby_player *first) {
    enum { STRICT = 7, OPEN = 9, MOST = 1 + STRICT + OPEN };
    const int64_t waited = lobby->now - first->since;
    const double most = limit(first, waited);
    const bool friends = among_friends(first->room);

    // The nearest candidates, of both kinds
    candidate strict[STRICT], open[OPEN];
    uint32_t stricts = 0, opens = 0, pool = 0, pool_strict = 0;
    for (uint32_t i = 0; i < lobby->line_length; i++) {
        lobby_player *other = lobby->line[i];
        if (!can_meet(first, other))
            continue;
        pool++;
        pool_strict += other->strict;
        if (other == first || other->state != LOBBY_WAITING || !get_along(lobby, first, other))
            continue;
        const candidate one = {other, delay(first, other)};
        if (one.ms > most && one.ms != INFINITY)
            continue;
        if (other->strict)
            insert(strict, &stricts, STRICT, one);
        else
            insert(open, &opens, OPEN, one);
    }
    if (stricts + opens < LOBBY_SEATS - 1)
        return;
    const bool few_open = pool_strict * 2 > pool;

    // Everyone's delay to everyone, negative if those two can't be together
    lobby_player *who[MOST] = {first};
    double ms[MOST][MOST] = {};
    uint32_t count = 1;
    for (uint32_t i = 0; i < stricts; i++)
        who[count++] = strict[i].player;
    for (uint32_t i = 0; i < opens; i++)
        who[count++] = open[i].player;
    for (uint32_t a = 0; a < count; a++)
        for (uint32_t b = a + 1; b < count; b++) {
            const double between = delay(who[a], who[b]);
            const bool possible =
                (between <= most || between == INFINITY) && get_along(lobby, who[a], who[b]);
            ms[a][b] = ms[b][a] = possible ? between : -1;
        }

    lobby_player *best[LOBBY_SEATS] = {};
    double best_score = INFINITY;
    for (uint32_t i = 1; i < count; i++)
        for (uint32_t j = i + 1; j < count; j++) {
            if (ms[i][j] < 0)
                continue;
            for (uint32_t k = j + 1; k < count; k++) {
                if (ms[i][k] < 0 || ms[j][k] < 0)
                    continue;
                const uint32_t at[LOBBY_SEATS] = {0, i, j, k};
                lobby_player *four[LOBBY_SEATS];
                double between[LOBBY_SEATS][LOBBY_SEATS];
                uint32_t newcomers = 0;
                for (uint32_t a = 0; a < LOBBY_SEATS; a++) {
                    four[a] = who[at[a]];
                    newcomers += is_new(lobby, four[a]);
                    for (uint32_t b = 0; b < LOBBY_SEATS; b++)
                        between[a][b] = ms[at[a]][at[b]];
                }
                // A little below what is allowed, because these are guesses
                const double far = reach(between);
                if (friends ? far == INFINITY : far > LOBBY_VIA_FAR - 10)
                    continue;
                if (!friends && newcomers > 1 && waited < LOBBY_NEW_WAIT)
                    continue;
                const double its_score = score(lobby, four, between, few_open);
                if (its_score < best_score) {
                    best_score = its_score;
                    memcpy(best, four, sizeof best);
                }
            }
        }
    if (best[0])
        suggest(lobby, best);
}

// Would this player fit into the free seat?
static bool fits(lobby_state *lobby, const lobby_match *match, uint32_t seat,
                 lobby_player *player) {
    if (memcmp(player->build, match->build, LOBBY_BUILD_SIZE) != 0 ||
        memcmp(player->room, match->room, LOBBY_ROOM_SIZE) != 0 || has_played(match, player->key))
        return false;
    if (player->no_seat_until > lobby->now &&
        memcmp(player->no_seat, match->lineup.match, LOBBY_MATCH_SIZE) == 0)
        return false;
    const bool may_be_new = !is_new(lobby, player) || among_friends(match->room) ||
                            lobby->now - player->since >= LOBBY_NEW_WAIT;
    bool linked = false;
    for (uint32_t i = 0; i < LOBBY_SEATS; i++) {
        lobby_player *other = match->seats[i].player;
        if (i == seat || !other)
            continue;
        const double ms = delay(player, other);
        if ((ms > LOBBY_FAR && ms != INFINITY) || !get_along(lobby, player, other) ||
            (is_new(lobby, other) && !may_be_new))
            return false;
        linked = linked || ms <= LOBBY_FAR;
    }
    return linked;
}

static void fill_seat(lobby_state *lobby, lobby_match *match, uint32_t number) {
    lobby_seat *seat = &match->seats[number];
    if (seat->offered) {
        if (lobby->now - seat->offered_at < LOBBY_SEAT_TIME)
            return;
        // Not voted in: the seat wasn't free, as far as the match is concerned.
        lobby_player *player = seat->player;
        seat->offered = false;
        seat->open_says = seat->seated_says = 0;
        // Whoever asked for it meanwhile gets the time to ask once more.
        if (lobby->now - seat->wanted_at <= 2 * LOBBY_ASK_AGAIN)
            seat->settled_at = lobby->now;
        if (!player)
            return;
        empty_seat(match, number);
        memcpy(player->no_seat, match->lineup.match, LOBBY_MATCH_SIZE);
        player->no_seat_until = lobby->now + LOBBY_NO_SEAT_TIME;
        lobby_message off = {.kind = LOBBY_OFF, .off.why = LOBBY_OFF_SEAT_TAKEN};
        memcpy(off.off.match, match->lineup.match, LOBBY_MATCH_SIZE);
        say(lobby, player, &off);
        queue(lobby, player);
        return;
    }
    if (lobby->now - seat->open_at > LOBBY_OPEN_TIME)
        seat->open_says = 0;
    // It takes two of those still playing to say so.
    if (!two_say(seat->open_says))
        return;
    for (uint32_t i = 0; i < lobby->line_length; i++) {
        lobby_player *player = lobby->line[i];
        if (player->state != LOBBY_WAITING || !fits(lobby, match, number, player))
            continue;
        if (seat->player)
            say_out(lobby, seat->player, LOBBY_OUT_REMOVED);
        seat->offered = true;
        seat->offered_at = lobby->now;
        seat->seated_says = 0;
        seat->wanted_at = 0;
        seat->offered_name = player->name;
        memcpy(seat->offered_key, player->key, LOBBY_KEY_SIZE);
        join(lobby, match, number, player, false);
        return;
    }
}

// ── Called from outside ────────────────────────────────────────────────────

static lobby_player *find_player(lobby_state *lobby, uint32_t socket) {
    for (uint32_t i = 0; i < LOBBY_PLAYERS; i++)
        if (lobby->players[i].state != LOBBY_NOBODY && lobby->players[i].socket == socket)
            return &lobby->players[i];
    return nullptr;
}

// A hash of an address. For IPv6 only its first half: one home has all the
// addresses that start with it.
static uint64_t address_id(const char *address) {
    if (address[0] == '\0')
        return 0;
    uint32_t length = 0, colons = 0;
    for (; address[length] != '\0'; length++)
        if (address[length] == ':' && (++colons == 4 || address[length + 1] == ':'))
            break;
    // "2001:db8:0:0" is also written as "2001:db8::"
    while (colons > 0 && length > 2 && address[length - 1] == '0' && address[length - 2] == ':')
        length -= 2;
    uint64_t id;
    crypto_blake2b((uint8_t *)&id, sizeof id, (const uint8_t *)address, length);
    return id;
}

void lobby_init(lobby_state *lobby, const uint8_t secret[32]) {
    memset(lobby, 0, sizeof *lobby);
    memcpy(lobby->secret, secret, sizeof lobby->secret);
}

void lobby_connect(lobby_state *lobby, uint32_t socket, const lobby_visitor *visitor, int64_t now) {
    lobby->now = now;
    const uint64_t address = address_id(visitor->address);
    lobby_player *free = nullptr;
    uint32_t neighbours = 0;
    for (uint32_t i = 0; i < LOBBY_PLAYERS; i++) {
        lobby_player *player = &lobby->players[i];
        if (player->state == LOBBY_NOBODY)
            free = free ? free : player;
        else
            neighbours += address != 0 && player->address == address;
    }
    if (!free || neighbours >= LOBBY_PER_ADDRESS) {
        const lobby_message full = {.kind = LOBBY_REFUSED, .refused.why = LOBBY_REFUSED_FULL};
        say(lobby, &(lobby_player){.socket = socket}, &full);
        lobby_host_close(socket);
        return;
    }
    *free = (lobby_player){.state = LOBBY_ARRIVING,
                           .socket = socket,
                           .address = address,
                           .has_place = visitor->has_place,
                           .since = now,
                           .heard = now,
                           .budget = LOBBY_BURST};
    if (visitor->has_place) {
        const double degree = 3.14159265358979323846 / 180;
        const double latitude = visitor->latitude * degree, longitude = visitor->longitude * degree;
        free->place[0] = cos(latitude) * cos(longitude);
        free->place[1] = cos(latitude) * sin(longitude);
        free->place[2] = sin(latitude);
    }
    lobby_message hi = {.kind = LOBBY_HI, .hi.protocol = LOBBY_PROTOCOL};
    memcpy(free->nonce, visitor->nonce, LOBBY_NONCE_SIZE);
    memcpy(hi.hi.nonce, visitor->nonce, LOBBY_NONCE_SIZE);
    say(lobby, free, &hi);
}

void lobby_hear(lobby_state *lobby, uint32_t socket, const uint8_t *bytes, uint32_t length,
                int64_t now) {
    lobby->now = now;
    lobby_player *player = find_player(lobby, socket);
    if (!player)
        return;
    const double refill = (double)((now - player->heard) * LOBBY_PER_SECOND) / 1000;
    player->budget = fmin(LOBBY_BURST, player->budget + fmax(0, refill)) - 1 - length / 1024;
    player->heard = now;
    if (player->budget < 0) {
        refuse(lobby, player, LOBBY_REFUSED_BUSY);
        return;
    }
    // What comes after these two bytes may differ in another version.
    if (length >= 2 && length <= LOBBY_MESSAGE_MAX && bytes[0] == LOBBY_HELLO &&
        bytes[1] != LOBBY_PROTOCOL) {
        refuse(lobby, player, LOBBY_REFUSED_PROTOCOL);
        return;
    }
    lobby_message message;
    if (length > LOBBY_MESSAGE_MAX || !lobby_decode(bytes, length, &message)) {
        refuse(lobby, player, LOBBY_REFUSED_NONSENSE);
        return;
    }
    hear(lobby, player, &message);
}

void lobby_leave(lobby_state *lobby, uint32_t socket, int64_t now) {
    lobby->now = now;
    lobby_player *player = find_player(lobby, socket);
    if (!player)
        return;
    player->state = LOBBY_NOBODY;
    leave_match(lobby, player);
}

void lobby_tick(lobby_state *lobby, int64_t now) {
    lobby->now = now;
    for (uint32_t i = 0; i < LOBBY_PLAYERS; i++) {
        lobby_player *player = &lobby->players[i];
        if ((player->state == LOBBY_ARRIVING && now - player->since > LOBBY_HELLO_TIME) ||
            (player->state != LOBBY_NOBODY && now - player->heard > LOBBY_SILENT_TIME))
            refuse(lobby, player, LOBBY_REFUSED_SILENT);
    }
    for (uint32_t i = 0; i < LOBBY_PLAYERS; i++) {
        lobby_match *match = &lobby->matches[i];
        if ((match->state == LOBBY_LINKING && now - match->since > LOBBY_LINK_TIME) ||
            (match->state == LOBBY_DRAWING && now - match->since > LOBBY_DRAW_TIME))
            call_off(lobby, match, LOBBY_OFF_SLOW, -1);
    }

    line_up(lobby);
    for (uint32_t i = 0; i < LOBBY_PLAYERS; i++)
        for (uint32_t seat = 0; seat < LOBBY_SEATS; seat++)
            if (lobby->matches[i].state == LOBBY_RUNNING)
                fill_seat(lobby, &lobby->matches[i], seat);
    for (uint32_t i = 0; i < lobby->line_length; i++)
        if (lobby->line[i]->state == LOBBY_WAITING)
            find_group(lobby, lobby->line[i]);
    for (uint32_t i = 0; i < lobby->line_length; i++)
        if (lobby->line[i]->state == LOBBY_WAITING)
            tell_waiting(lobby, lobby->line[i]);
}
