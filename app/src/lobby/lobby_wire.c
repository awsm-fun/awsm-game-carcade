// lobby_wire.c — see lobby_wire.h. Each message's fields are listed once, in
// fields(), which both reads and writes them.

#include "lobby/lobby_wire.h"

#include <string.h>

#include "monocypher-ed25519.h"

// ── Bytes ──────────────────────────────────────────────────────────────────

typedef struct codec {
    const uint8_t *in; // reading, or
    uint8_t *out;      // writing
    uint32_t left;
    bool ok; // turns false at the first thing that is wrong
} codec;

static void bytes(codec *c, void *field, uint32_t size) {
    if (c->left < size) {
        c->ok = false;
        return;
    }
    if (c->out) {
        memcpy(c->out, field, size);
        c->out += size;
    } else {
        memcpy(field, c->in, size);
        c->in += size;
    }
    c->left -= size;
}

static uint64_t number(codec *c, uint64_t value, uint32_t size) {
    uint8_t raw[8];
    for (uint32_t i = 0; i < size; i++)
        raw[i] = (uint8_t)(value >> (8 * i));
    bytes(c, raw, size);
    value = 0;
    for (uint32_t i = 0; i < size; i++)
        value |= (uint64_t)raw[i] << (8 * i);
    return value;
}

static void u8(codec *c, uint8_t *value) {
    *value = (uint8_t)number(c, *value, 1);
}

static void u16(codec *c, uint16_t *value) {
    *value = (uint16_t)number(c, *value, 2);
}

static void u32(codec *c, uint32_t *value) {
    *value = (uint32_t)number(c, *value, 4);
}

static void u64(codec *c, uint64_t *value) {
    *value = number(c, *value, 8);
}

static void flag(codec *c, bool *value) {
    const uint64_t raw = number(c, *value, 1);
    c->ok = c->ok && raw <= 1;
    *value = raw == 1;
}

static void seat(codec *c, uint8_t *value) {
    u8(c, value);
    c->ok = c->ok && *value < LOBBY_SEATS;
}

static void name(codec *c, lobby_name *value) {
    u8(c, &value->length);
    c->ok = c->ok && value->length <= LOBBY_NAME_MAX;
    if (c->ok)
        bytes(c, value->text, value->length);
}

static void peers(codec *c, uint32_t values[LOBBY_SEATS]) {
    for (uint32_t i = 0; i < LOBBY_SEATS; i++)
        u32(c, &values[i]);
}

static void names(codec *c, lobby_name values[LOBBY_SEATS]) {
    for (uint32_t i = 0; i < LOBBY_SEATS; i++)
        name(c, &values[i]);
}

static void pass(codec *c, lobby_pass *value) {
    seat(c, &value->seat);
    u64(c, &value->time);
    bytes(c, value->tag, sizeof value->tag);
}

static void lineup(codec *c, lobby_lineup *value) {
    bytes(c, value->match, sizeof value->match);
    bytes(c, value->keys, sizeof value->keys);
    bytes(c, value->seals, sizeof value->seals);
    bytes(c, value->signatures, sizeof value->signatures);
    bytes(c, value->numbers, sizeof value->numbers);
}

// ── Messages ───────────────────────────────────────────────────────────────

static void fields(codec *c, lobby_message *m) {
    switch (m->kind) {
    case LOBBY_PING:
    case LOBBY_PONG:
        break;
    case LOBBY_SIGNAL:
        bytes(c, m->signal.match, sizeof m->signal.match);
        u32(c, &m->signal.peer);
        if (!c->out) {
            m->signal.bytes = c->in;
            m->signal.length = c->left;
        }
        c->ok = c->ok && m->signal.length > 0 && m->signal.length <= LOBBY_SIGNAL_MAX;
        if (!c->ok)
            break;
        if (c->out)
            bytes(c, (void *)m->signal.bytes, m->signal.length);
        else
            c->left = 0;
        break;

    case LOBBY_HELLO:
        u8(c, &m->hello.protocol);
        bytes(c, m->hello.key, sizeof m->hello.key);
        bytes(c, m->hello.signature, sizeof m->hello.signature);
        bytes(c, m->hello.build, sizeof m->hello.build);
        bytes(c, m->hello.room, sizeof m->hello.room);
        u32(c, &m->hello.boot);
        flag(c, &m->hello.strict);
        name(c, &m->hello.name);
        flag(c, &m->hello.back);
        if (!m->hello.back)
            break;
        lineup(c, &m->hello.lineup);
        flag(c, &m->hello.has_pass);
        if (m->hello.has_pass)
            pass(c, &m->hello.pass);
        break;
    case LOBBY_LINK:
        bytes(c, m->link.match, sizeof m->link.match);
        for (uint32_t i = 0; i < LOBBY_SEATS; i++)
            u16(c, &m->link.ms[i]);
        bytes(c, m->link.seal, sizeof m->link.seal);
        bytes(c, m->link.signature, sizeof m->link.signature);
        break;
    case LOBBY_SHOW:
        bytes(c, m->show.match, sizeof m->show.match);
        bytes(c, m->show.number, sizeof m->show.number);
        break;
    case LOBBY_NO:
        bytes(c, m->no.match, sizeof m->no.match);
        u8(c, &m->no.who);
        break;
    case LOBBY_SEATED:
        bytes(c, m->seated.match, sizeof m->seated.match);
        seat(c, &m->seated.seat);
        bytes(c, m->seated.key, sizeof m->seated.key);
        break;
    case LOBBY_OPEN:
    case LOBBY_GONE:
        bytes(c, m->seat.match, sizeof m->seat.match);
        seat(c, &m->seat.seat);
        break;
    case LOBBY_END:
        bytes(c, m->end.match, sizeof m->end.match);
        break;

    case LOBBY_HI:
        u8(c, &m->hi.protocol);
        bytes(c, m->hi.nonce, sizeof m->hi.nonce);
        break;
    case LOBBY_REFUSED:
        u8(c, &m->refused.why);
        break;
    case LOBBY_WAIT:
        u16(c, &m->wait.waiting);
        break;
    case LOBBY_MEET:
        bytes(c, m->meet.match, sizeof m->meet.match);
        seat(c, &m->meet.seat);
        flag(c, &m->meet.friends);
        peers(c, m->meet.peers);
        bytes(c, m->meet.keys, sizeof m->meet.keys);
        names(c, m->meet.names);
        break;
    case LOBBY_DRAW:
        bytes(c, m->draw.match, sizeof m->draw.match);
        bytes(c, m->draw.seals, sizeof m->draw.seals);
        bytes(c, m->draw.signatures, sizeof m->draw.signatures);
        break;
    case LOBBY_GO:
        lineup(c, &m->go.lineup);
        break;
    case LOBBY_OFF:
        bytes(c, m->off.match, sizeof m->off.match);
        u8(c, &m->off.why);
        break;
    case LOBBY_OUT:
        u8(c, &m->out.why);
        break;
    case LOBBY_JOIN:
        seat(c, &m->join.seat);
        flag(c, &m->join.back);
        peers(c, m->join.peers);
        names(c, m->join.names);
        lineup(c, &m->join.lineup);
        break;
    case LOBBY_CAME:
        bytes(c, m->came.match, sizeof m->came.match);
        seat(c, &m->came.seat);
        flag(c, &m->came.fresh);
        u32(c, &m->came.peer);
        u32(c, &m->came.boot);
        bytes(c, m->came.key, sizeof m->came.key);
        name(c, &m->came.name);
        break;
    case LOBBY_PASS:
        bytes(c, m->pass.match, sizeof m->pass.match);
        pass(c, &m->pass.pass);
        break;
    default:
        c->ok = false;
    }
}

uint32_t lobby_encode(const lobby_message *message, uint8_t *out, uint32_t room) {
    codec c = {.out = out, .left = room, .ok = true};
    lobby_message m = *message; // fields() may write to it
    uint8_t kind = (uint8_t)m.kind;
    u8(&c, &kind);
    fields(&c, &m);
    return c.ok ? room - c.left : 0;
}

bool lobby_decode(const uint8_t *in, uint32_t length, lobby_message *message) {
    *message = (lobby_message){};
    codec c = {.in = in, .left = length, .ok = true};
    uint8_t kind = 0;
    u8(&c, &kind);
    message->kind = (lobby_kind)kind;
    fields(&c, message);
    return c.ok && c.left == 0;
}

// ── Signatures ─────────────────────────────────────────────────────────────

// Each purpose has a text of its own in front, so that a signature for one can
// never pass for another.
static uint32_t append(uint8_t *out, uint32_t at, const void *data, size_t size) {
    memcpy(out + at, data, size);
    return at + (uint32_t)size;
}

uint32_t lobby_words_hello(uint8_t out[LOBBY_WORDS_MAX], const uint8_t nonce[LOBBY_NONCE_SIZE]) {
    static const char purpose[] = "carcade lobby 1";
    return append(out, append(out, 0, purpose, sizeof purpose), nonce, LOBBY_NONCE_SIZE);
}

uint32_t lobby_words_lineup(uint8_t out[LOBBY_WORDS_MAX], const uint8_t match[LOBBY_MATCH_SIZE],
                            const uint8_t keys[LOBBY_SEATS][LOBBY_KEY_SIZE],
                            const uint8_t seal[LOBBY_SEAL_SIZE]) {
    static const char purpose[] = "carcade line-up 1";
    static_assert(sizeof purpose + LOBBY_MATCH_SIZE + LOBBY_SEATS * LOBBY_KEY_SIZE +
                      LOBBY_SEAL_SIZE <=
                  LOBBY_WORDS_MAX);
    uint32_t at = append(out, 0, purpose, sizeof purpose);
    at = append(out, at, match, LOBBY_MATCH_SIZE);
    at = append(out, at, keys, (size_t)LOBBY_SEATS * LOBBY_KEY_SIZE);
    return append(out, at, seal, LOBBY_SEAL_SIZE);
}

void lobby_seal(uint8_t seal[LOBBY_SEAL_SIZE], const uint8_t number[LOBBY_NUMBER_SIZE]) {
    static const char purpose[] = "carcade corner 1";
    uint8_t words[sizeof purpose + LOBBY_NUMBER_SIZE];
    append(words, append(words, 0, purpose, sizeof purpose), number, LOBBY_NUMBER_SIZE);
    uint8_t hash[64];
    crypto_sha512(hash, words, sizeof words);
    memcpy(seal, hash, LOBBY_SEAL_SIZE);
}

bool lobby_signed_lineup(const uint8_t match[LOBBY_MATCH_SIZE],
                         const uint8_t keys[LOBBY_SEATS][LOBBY_KEY_SIZE],
                         const uint8_t seal[LOBBY_SEAL_SIZE], uint32_t by,
                         const uint8_t signature[LOBBY_SIGNATURE_SIZE]) {
    uint8_t words[LOBBY_WORDS_MAX];
    const uint32_t length = lobby_words_lineup(words, match, keys, seal);
    return crypto_ed25519_check(signature, keys[by], words, length) == 0;
}

bool lobby_lineup_is_real(const lobby_lineup *l) {
    for (uint32_t i = 0; i < LOBBY_SEATS; i++) {
        for (uint32_t j = 0; j < i; j++)
            if (memcmp(l->keys[i], l->keys[j], LOBBY_KEY_SIZE) == 0)
                return false;
        uint8_t seal[LOBBY_SEAL_SIZE];
        lobby_seal(seal, l->numbers[i]);
        if (memcmp(seal, l->seals[i], LOBBY_SEAL_SIZE) != 0 ||
            !lobby_signed_lineup(l->match, l->keys, l->seals[i], i, l->signatures[i]))
            return false;
    }
    return true;
}
