// links.c — see internal.h.
//
// The lower seat of a pair dials, always: then two offers can't cross. Each attempt
// has a random number that goes along with all that is said about it, so that
// whatever is left of an older attempt is told apart. Nobody says that a link is
// dead: the silence does.

#include <math.h>
#include <string.h>

#include "net/internal.h"

// The first byte of a packet between two browsers.
enum {
    PACKET_MATCH = 0, // the rest is agree's
    PACKET_PING = 1,  // the sender's time and boot number
    PACKET_PONG = 2,  // the same time back, and the boot number of who answers
    TIMING_BYTES = 1 + 8 + 4,
};

static constexpr double SILENT = 3000;   // then a link is dead
static constexpr double PING_FIRST = 60; // until the delay is known
static constexpr double PING_LATER = 1000;
static constexpr double ANSWER_TIME = 500;  // or the ping was lost
static constexpr double DIAL_TIME = 5000;   // to get through, for the first attempt
static constexpr double REDIAL_TIME = 3000; // once it worked, so it can work
static constexpr double TRIES_MAX = 3;      // each try waits a second longer, up to this many
static constexpr uint32_t OFFER = 1u << 31;

// --- Attempts ----------------------------------------------------------------

static void close_link(net *n, uint32_t seat) {
    net_link *link = &n->links[seat];
    if (link->attempt != 0)
        net_tell(n, NET_LINK_SHUT, seat, link->attempt, nullptr, 0);
    link->attempt = 0;
    link->open = false;
    link->trip_count = 0;
}

static void dial(net *n, uint32_t seat, uint32_t attempt, bool offer) {
    net_link *link = &n->links[seat];
    close_link(n, seat);
    link->attempt = attempt;
    link->since = n->now;
    link->tries++;
    net_tell(n, NET_LINK_DIAL, seat, attempt | (offer ? OFFER : 0), nullptr, 0);
}

static void dial_if_mine(net *n, uint32_t seat) {
    if (n->seat > seat || n->links[seat].peer == 0 || n->lobby != NET_LOBBY_IN)
        return;
    uint32_t attempt = 0;
    while (attempt == 0) {
        n->host.random(n->host.context, (uint8_t *)&attempt, sizeof attempt);
        attempt &= ~OFFER;
    }
    dial(n, seat, attempt, true);
}

void net_links_reset(net *n) {
    for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat) {
        close_link(n, seat);
        n->links[seat] = (net_link){0};
    }
}

void net_link_begin(net *n, uint32_t seat, uint32_t peer, uint32_t boot) {
    net_link *link = &n->links[seat];
    close_link(n, seat);
    link->peer = peer;
    link->boot = boot;
    link->ever = false;
    link->tries = 0;
    dial_if_mine(n, seat);
}

// --- What the two pages say to each other ------------------------------------
// Through the lobby: the attempt and the sender's boot number in front, then the
// page's own words.

static void put_u32(uint8_t *out, uint32_t value) {
    memcpy(out, &value, sizeof value); // little endian, like every browser
}

static uint32_t get_u32(const uint8_t *in) {
    uint32_t value;
    memcpy(&value, in, sizeof value);
    return value;
}

static void pass_on(net *n, uint32_t seat, const uint8_t *bytes, uint32_t length) {
    const net_link *link = &n->links[seat];
    if (link->peer == 0 || length == 0 || length > NET_SIGNAL_MAX)
        return;
    uint8_t words[LOBBY_SIGNAL_MAX];
    put_u32(words, link->attempt);
    put_u32(words + 4, n->me.boot);
    memcpy(words + 8, bytes, length);
    lobby_message m = {.kind = LOBBY_SIGNAL,
                       .signal = {.peer = link->peer, .bytes = words, .length = length + 8}};
    memcpy(m.signal.match, n->lineup.match, LOBBY_MATCH_SIZE);
    net_say(n, &m);
}

void net_link_signal(net *n, const lobby_message *message) {
    if (message->signal.length <= 8)
        return;
    for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat) {
        net_link *link = &n->links[seat];
        if (seat == n->seat || link->peer == 0 || link->peer != message->signal.peer)
            continue;
        const uint32_t attempt = get_u32(message->signal.bytes);
        if (attempt == 0 || attempt >= OFFER)
            return;
        const uint32_t boot = get_u32(message->signal.bytes + 4);
        if (link->open && link->boot != boot)
            return; // another page than the one I am linked to. See is_expected()
        if (attempt != link->attempt) {
            if (n->seat < seat)
                return; // an answer to an offer that was given up
            dial(n, seat, attempt, false);
        }
        link->boot = boot;
        net_tell(n, NET_LINK_TOLD, seat, attempt, message->signal.bytes + 8,
                 message->signal.length - 8);
        return;
    }
}

// --- Packets -----------------------------------------------------------------

static void send_timing(net *n, uint32_t seat, uint8_t kind, const uint8_t time[8]) {
    uint8_t bytes[TIMING_BYTES] = {kind};
    memcpy(bytes + 1, time, 8);
    put_u32(bytes + 9, n->me.boot);
    net_tell(n, NET_LINK_SEND, seat, n->links[seat].attempt, bytes, sizeof bytes);
}

static void ping(net *n, uint32_t seat) {
    uint8_t time[8];
    memcpy(time, &n->now, sizeof time);
    net_link *link = &n->links[seat];
    link->asked = n->now;
    link->next_ping = n->now + (net_link_measured(link) ? PING_LATER : PING_FIRST);
    send_timing(n, seat, PACKET_PING, time);
}

static void hear_packet(net *n, uint32_t seat, const uint8_t *bytes, uint32_t length) {
    net_link *link = &n->links[seat];
    link->heard = n->now;
    if (bytes[0] == PACKET_MATCH) {
        if (n->playing && length > 1 && length <= NET_PACKET_MAX)
            n->host.packet(n->host.context, n->player_of[seat], bytes + 1, length - 1);
        return;
    }
    if (length != TIMING_BYTES)
        return;
    if (bytes[0] == PACKET_PING) {
        send_timing(n, seat, PACKET_PONG, bytes + 1);
    } else if (bytes[0] == PACKET_PONG) {
        double then;
        memcpy(&then, bytes + 1, sizeof then);
        // They can send anything here. Only the newest question counts, once.
        if (then != link->asked || link->asked == 0)
            return;
        link->trips[link->trip_count++ % NET_SAMPLES] = n->now - then;
        link->asked = 0;
    }
}

void net_link_hear(net *n, uint32_t type, uint32_t seat, uint32_t attempt, const uint8_t *bytes,
                   uint32_t length) {
    if (seat >= NET_PLAYERS)
        return;
    net_link *link = &n->links[seat];
    if (attempt == 0 || link->attempt != attempt)
        return; // the end of an older one
    switch (type) {
    case NET_LINK_OPENED:
        link->open = link->ever = true;
        link->tries = 0;
        link->since = link->heard = n->now;
        // The same page as before still knows what I told it.
        if (n->playing && (link->met == 0 || link->met != link->boot))
            n->host.connected(n->host.context, n->player_of[seat]);
        link->met = link->boot;
        ping(n, seat);
        break;
    case NET_LINK_CLOSED:
        link->since = n->now;
        close_link(n, seat);
        break;
    case NET_LINK_SIGNAL:
        pass_on(n, seat, bytes, length);
        break;
    case NET_LINK_HEARD:
        if (link->open && length > 0)
            hear_packet(n, seat, bytes, length);
        break;
    default:
        break;
    }
}

void net_send(net *n, uint32_t player, const uint8_t *bytes, uint32_t length) {
    uint8_t packet[NET_PACKET_MAX] = {PACKET_MATCH};
    if (length >= NET_PACKET_MAX)
        return;
    memcpy(packet + 1, bytes, length);
    for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat)
        if (n->player_of[seat] == player && n->links[seat].open)
            net_tell(n, NET_LINK_SEND, seat, n->links[seat].attempt, packet, length + 1);
}

// --- Time --------------------------------------------------------------------

bool net_link_measured(const net_link *link) {
    return link->open && link->trip_count >= 5;
}

uint32_t net_link_delay(const net_link *link) {
    if (!link->open || link->trip_count == 0)
        return NET_NO_DELAY;
    double sorted[NET_SAMPLES];
    const uint32_t count = link->trip_count < NET_SAMPLES ? link->trip_count : NET_SAMPLES;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t at = i;
        for (; at > 0 && sorted[at - 1] > link->trips[i]; --at)
            sorted[at] = sorted[at - 1];
        sorted[at] = link->trips[i];
    }
    return (uint32_t)lround(fmin(sorted[count / 2] / 2, NET_NO_DELAY - 1));
}

void net_links_forgive(net *n, double gap) {
    for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat) {
        n->links[seat].heard += gap;
        n->links[seat].since += gap;
        n->links[seat].asked = 0;
    }
}

void net_links_step(net *n) {
    for (uint32_t seat = 0; seat < NET_PLAYERS; ++seat) {
        net_link *link = &n->links[seat];
        if (seat == n->seat)
            continue;
        if (link->open) {
            if (n->now - link->heard > SILENT) {
                link->since = n->now;
                close_link(n, seat);
                dial_if_mine(n, seat);
                continue;
            }
            // An answer that never came is asked for again after a while.
            if (link->asked == 0 ? n->now >= link->next_ping : n->now - link->asked > ANSWER_TIME)
                ping(n, seat);
            continue;
        }
        const double tries = fmin(link->tries, TRIES_MAX);
        const double patience = link->attempt == 0
                                    ? 300 * tries
                                    : (link->ever ? REDIAL_TIME : DIAL_TIME) + 1000 * tries;
        if (n->now - link->since > patience)
            dial_if_mine(n, seat);
    }
}
