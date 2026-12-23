// Every message between browser and lobby survives the trip, and nothing that
// isn't a whole message gets through.

#include "lobby/lobby_wire.h"
#include "player.h"
#include "runtime/check.h"

static const lobby_kind KINDS[] = {
    LOBBY_PING, LOBBY_PONG, LOBBY_SIGNAL, LOBBY_HELLO, LOBBY_LINK, LOBBY_SHOW,
    LOBBY_NO,   LOBBY_OPEN, LOBBY_SEATED, LOBBY_END,   LOBBY_HI,   LOBBY_REFUSED,
    LOBBY_WAIT, LOBBY_MEET, LOBBY_DRAW,   LOBBY_GO,    LOBBY_OFF,  LOBBY_OUT,
    LOBBY_JOIN, LOBBY_CAME, LOBBY_GONE,   LOBBY_PASS,
};

static uint32_t seed = 1;

static uint8_t noise(void) {
    seed = seed * 1664525 + 1013904223;
    return (uint8_t)(seed >> 24);
}

// Fields are filled by decoding noise: whatever is accepted must be written
// back as exactly the same bytes. Then no field is forgotten or swapped.
static void round_trips(lobby_kind kind) {
    uint8_t in[LOBBY_MESSAGE_MAX + 1], out[LOBBY_MESSAGE_MAX + 1];
    int accepted = 0;
    for (uint32_t length = 1; length < 1200; length++)
        for (int attempt = 0; attempt < 8; attempt++) {
            in[0] = (uint8_t)kind;
            for (uint32_t i = 1; i < length; i++)
                in[i] = attempt % 4 == 0 ? noise() : noise() & 1; // flags and seats are small
            lobby_message message;
            if (!lobby_decode(in, length, &message))
                continue;
            accepted++;
            CHECK(message.kind == kind);
            CHECK(lobby_encode(&message, out, sizeof out) == length);
            CHECK(memcmp(in, out, length) == 0);
            // One byte short or one too many is not this message.
            if (kind != LOBBY_SIGNAL && accepted < 5) {
                CHECK(!lobby_decode(in, length - 1, &message));
                in[length] = 0;
                CHECK(!lobby_decode(in, length + 1, &message));
            }
        }
    CHECK(accepted > 0);
}

static void limits(void) {
    static uint8_t bytes[LOBBY_MESSAGE_MAX + 100];
    static const uint8_t details[LOBBY_SIGNAL_MAX + 1] = {1, 2, 3};
    lobby_message signal = {.kind = LOBBY_SIGNAL,
                            .signal = {.peer = 7, .bytes = details, .length = LOBBY_SIGNAL_MAX}};
    const uint32_t length = lobby_encode(&signal, bytes, LOBBY_MESSAGE_MAX);
    CHECK(length > LOBBY_SIGNAL_MAX);
    CHECK(lobby_encode(&signal, bytes, length - 1) == 0);
    lobby_message message;
    CHECK(lobby_decode(bytes, length, &message));
    CHECK(message.signal.peer == 7 && message.signal.length == LOBBY_SIGNAL_MAX);
    CHECK(memcmp(message.signal.bytes, details, LOBBY_SIGNAL_MAX) == 0);
    CHECK(!lobby_decode(bytes, length + 1, &message));
    CHECK(!lobby_decode(bytes, length - LOBBY_SIGNAL_MAX, &message)); // no details at all
    signal.signal.length = LOBBY_SIGNAL_MAX + 1;
    CHECK(lobby_encode(&signal, bytes, sizeof bytes) == 0);
    signal.signal.length = 0;
    CHECK(lobby_encode(&signal, bytes, sizeof bytes) == 0);

    CHECK(!lobby_decode(bytes, 0, &message));
    CHECK(!lobby_decode((const uint8_t[]){255}, 1, &message));
    CHECK(!lobby_decode((const uint8_t[]){0}, 1, &message));

    lobby_message gone = {.kind = LOBBY_GONE, .seat.seat = LOBBY_SEATS};
    CHECK(lobby_encode(&gone, bytes, sizeof bytes) == 0);
    gone.seat.seat = 3;
    CHECK(lobby_encode(&gone, bytes, sizeof bytes) == 18);

    lobby_message hello = {.kind = LOBBY_HELLO, .hello.name.length = LOBBY_NAME_MAX + 1};
    CHECK(lobby_encode(&hello, bytes, sizeof bytes) == 0);
}

static void lineups(void) {
    test_key keys[LOBBY_SEATS];
    lobby_lineup lineup = {.match = "a match"};
    for (uint32_t i = 0; i < LOBBY_SEATS; i++) {
        keys[i] = test_key_make(i);
        memcpy(lineup.keys[i], keys[i].open, LOBBY_KEY_SIZE);
        lineup.numbers[i][0] = (uint8_t)i;
    }
    for (uint32_t i = 0; i < LOBBY_SEATS; i++) {
        const lobby_message link = test_link(&keys[i], lineup.match, lineup.keys,
                                             (uint16_t[LOBBY_SEATS]){}, lineup.numbers[i]);
        memcpy(lineup.seals[i], link.link.seal, LOBBY_SEAL_SIZE);
        memcpy(lineup.signatures[i], link.link.signature, LOBBY_SIGNATURE_SIZE);
    }
    CHECK(lobby_lineup_is_real(&lineup));
    // Every single byte counts.
    for (size_t i = 0; i < sizeof lineup; i++) {
        lobby_lineup changed = lineup;
        ((uint8_t *)&changed)[i] ^= 1;
        CHECK(!lobby_lineup_is_real(&changed));
    }
    // Nobody plays against themselves.
    for (uint32_t i = 0; i < LOBBY_SEATS; i++)
        memcpy(lineup.keys[i], keys[0].open, LOBBY_KEY_SIZE);
    for (uint32_t i = 0; i < LOBBY_SEATS; i++) {
        const lobby_message link = test_link(&keys[0], lineup.match, lineup.keys,
                                             (uint16_t[LOBBY_SEATS]){}, lineup.numbers[i]);
        memcpy(lineup.signatures[i], link.link.signature, LOBBY_SIGNATURE_SIZE);
    }
    CHECK(!lobby_lineup_is_real(&lineup));
}

int main(void) {
    for (size_t i = 0; i < sizeof KINDS / sizeof KINDS[0]; i++)
        round_trips(KINDS[i]);
    limits();
    lineups();
    return check_report();
}
