// player.h — what a browser does in its conversation with the lobby, for the
// tests: a key of its own, and signatures.

#ifndef LOBBY_TEST_PLAYER_H
#define LOBBY_TEST_PLAYER_H

#include <string.h>

#include "lobby/lobby_wire.h"
#include "monocypher-ed25519.h"

typedef struct test_key {
    uint8_t secret[64], open[LOBBY_KEY_SIZE];
} test_key;

static inline test_key test_key_make(uint32_t number) {
    uint8_t seed[32] = {(uint8_t)number, (uint8_t)(number >> 8), 1};
    test_key key;
    crypto_ed25519_key_pair(key.secret, key.open, seed);
    return key;
}

static inline lobby_message test_hello(const test_key *key, const uint8_t nonce[LOBBY_NONCE_SIZE]) {
    lobby_message m = {.kind = LOBBY_HELLO,
                       .hello = {.protocol = LOBBY_PROTOCOL, .build = "one", .name = {1, "P"}}};
    uint8_t words[LOBBY_WORDS_MAX];
    const uint32_t length = lobby_words_hello(words, nonce);
    crypto_ed25519_sign(m.hello.signature, key->secret, words, length);
    memcpy(m.hello.key, key->open, LOBBY_KEY_SIZE);
    return m;
}

// The answer to MEET, with this number under the seal.
static inline lobby_message test_link(const test_key *key, const uint8_t match[LOBBY_MATCH_SIZE],
                                      const uint8_t keys[LOBBY_SEATS][LOBBY_KEY_SIZE],
                                      const uint16_t ms[LOBBY_SEATS],
                                      const uint8_t number[LOBBY_NUMBER_SIZE]) {
    lobby_message m = {.kind = LOBBY_LINK};
    memcpy(m.link.match, match, LOBBY_MATCH_SIZE);
    memcpy(m.link.ms, ms, sizeof m.link.ms);
    lobby_seal(m.link.seal, number);
    uint8_t words[LOBBY_WORDS_MAX];
    const uint32_t length = lobby_words_lineup(words, match, keys, m.link.seal);
    crypto_ed25519_sign(m.link.signature, key->secret, words, length);
    return m;
}

#endif
