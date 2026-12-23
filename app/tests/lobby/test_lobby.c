// The lobby's rules, without a Worker or a socket.

#include "lobby/lobby.h"
#include "runtime/check.h"

static uint32_t sent_to;
static uint8_t sent_kind;
static int sent;

void lobby_host_send(uint32_t socket, const uint8_t *bytes, uint32_t length) {
    sent_to = socket;
    sent_kind = length == 1 ? bytes[0] : 0;
    sent++;
}

int main(void) {
    const uint8_t ping = LOBBY_PING;
    CHECK(lobby_hear(7, &ping, 1));
    CHECK(sent == 1 && sent_to == 7 && sent_kind == LOBBY_PONG);

    const uint8_t nonsense = 0xff;
    CHECK(!lobby_hear(7, &nonsense, 1));
    CHECK(!lobby_hear(7, &ping, 0));
    CHECK(sent == 1);
    return check_report();
}
