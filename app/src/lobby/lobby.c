#include "lobby/lobby.h"

bool lobby_hear(uint32_t socket, const uint8_t *bytes, uint32_t length) {
    if (length == 0)
        return false;
    switch (bytes[0]) {
    case LOBBY_PING: {
        const uint8_t pong = LOBBY_PONG;
        lobby_host_send(socket, &pong, 1);
        return true;
    }
    default:
        return false;
    }
}
