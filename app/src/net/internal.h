// internal.h — what the files of net/ share. Nothing outside includes it.
//
//   net.c    what the player wants, the talk with the lobby, the match's life
//   links.c  the connections to the other three

#ifndef NET_INTERNAL_H
#define NET_INTERNAL_H

#include "net/net.h"

// --- net.c
void net_say(net *n, const lobby_message *message);
bool net_tell(net *n, uint32_t type, uint32_t a, uint32_t b, const void *bytes, uint32_t length);

// --- links.c
// Forgets all four, and closes what is open.
void net_links_reset(net *n);
// Somebody (else) is at that seat now: start over with them.
void net_link_begin(net *n, uint32_t seat, uint32_t peer, uint32_t boot);
void net_link_signal(net *n, const lobby_message *message); // from the lobby
void net_link_hear(net *n, uint32_t type, uint32_t seat, uint32_t attempt, const uint8_t *bytes,
                   uint32_t length);
void net_links_step(net *n);
void net_links_forgive(net *n, double gap); // we slept that long, not they
// Open, and with enough round trips to know the delay.
bool net_link_measured(const net_link *link);
uint32_t net_link_delay(const net_link *link); // one way, in ms, or NET_NO_DELAY

#endif // NET_INTERNAL_H
