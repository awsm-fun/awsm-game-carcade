// net.h — meeting other players and staying connected to them: the talk with the
// lobby, the links between the browsers, and everything that is checked before a
// match starts and watched while it runs.
//
// The page holds what only a page can: the WebSocket, the WebRTC connections, the
// signing key and what is stored. It does what the NET_* messages ask and reports
// what happened, and decides nothing. The match is behind net_host, so this
// knows nothing of the game.
//
// Nothing is allocated. All times are milliseconds on a clock that never goes back
// and starts in 1970 or thereabouts.

#ifndef NET_NET_H
#define NET_NET_H

#include <stdint.h>

#include "agree/agree.h"
#include "lobby/lobby_wire.h"

enum {
    NET_PLAYERS = LOBBY_SEATS,
    NET_SAMPLES = 9, // the delay is the middle one of this many round trips
    NET_CHEATS = 200,
    NET_LEFT = 8,                            // matches
    NET_PACKET_MAX = AGREE_PACKET_BYTES + 1, // its kind, then a packet of agree's
    // What the page may put into one SIGNAL.
    NET_SIGNAL_MAX = LOBBY_SIGNAL_MAX - 8,
    NET_NO_DELAY = 0xffff,
    // NET_SIGN: these bytes say nothing about a block of a match.
    NET_NO_BLOCK = 0xffffffff,
};

// The messages between page and app (bridge_message.type), and their two numbers.
// dom/layout.js has the same; `task test` compares them.
enum {
    // ── page → game ──
    NET_GO = 1, // a net_go, then the record to go back with, if any
    NET_LEAVE = 2,
    NET_CHEATER = 3,      // keys caught in earlier matches, one after another
    NET_LOBBY_OPENED = 4, // the socket is open
    NET_LOBBY_CLOSED = 5, // or it isn't, or couldn't be opened
    NET_LOBBY_HEARD = 6,  // a message from the lobby
    NET_LINK_OPENED = 7,  // the link of attempt u[1] to seat u[0]
    NET_LINK_CLOSED = 8,  // the same
    NET_LINK_SIGNAL = 9,  // pass this on to seat u[0], for attempt u[1]
    NET_LINK_HEARD = 10,  // a packet, over the link of attempt u[1] to seat u[0]. May get lost
    NET_SIGNED = 11,      // the signature asked for with ticket u[0]

    // ── game → page ──
    NET_LOBBY_OPEN = 32, // connect to the lobby. An older socket is of no more use
    NET_LOBBY_SHUT = 33,
    NET_LOBBY_SAY = 34,
    // Make a link to seat u[0], in place of the one before. The low 31 bits of u[1] are
    // the attempt, the highest says that this end makes the offer.
    NET_LINK_DIAL = 35,
    NET_LINK_SHUT = 36,
    NET_LINK_TOLD = 37, // what the other end's NET_LINK_SIGNAL said, for attempt u[1]
    NET_LINK_SEND = 38, // a packet to seat u[0], over attempt u[1]. May get lost
    // Sign these bytes; u[0] is the ticket. If u[1] isn't NET_NO_BLOCK, first store, beside
    // the key, that it has signed up to block u[1] (agree_host.sign).
    NET_SIGN = 39,
    // Store these bytes for a later NET_GO, instead of the ones before; none: forget them.
    // u[0] is 1 when another match begins, in which nothing is signed yet.
    NET_KEEP = 40,
    NET_CAUGHT = 41, // the key of a cheat: store it for NET_CHEATER
    NET_VIEW = 42,   // a net_view: how it stands
    NET_HEALTH = 43, // a net_health, once a second during a match
};

// What NET_GO starts with, in the order and size it is sent.
typedef struct net_go {
    uint8_t key[LOBBY_KEY_SIZE];     //   0
    uint8_t room[LOBBY_ROOM_SIZE];   //  32  all zero: strangers
    uint8_t build[LOBBY_BUILD_SIZE]; //  48  which version of the game this is
    uint32_t boot;                   //  64  random, new each time the page loads
    uint32_t strict;                 //  68  1: behind a router that makes links hard
    uint32_t choice;                 //  72  0 to 255: the car, for all this knows
    uint32_t signed_before;          //  76  agree_setup.signed_before, for the record
    uint32_t name_length;            //  80
    uint8_t name[LOBBY_NAME_MAX];    //  84
    uint32_t turn;                   // 116  comes back in net_view
} net_go;                            // 120

typedef enum net_stage {
    NET_OFFLINE,
    NET_WAITING,
    NET_MEETING,
    NET_RETURNING,
    NET_PLAYING,
    NET_SHORT,  // playing, but somebody left
    NET_PAUSED, // too few are left
    NET_OVER,
} net_stage;

// Why it is offline, or what else the player should know. The page has the words.
typedef enum net_error {
    NET_FINE,
    NET_ERROR_OLD,      // the lobby speaks another version: reload the page
    NET_ERROR_FULL,     // no room in the lobby
    NET_ERROR_REFUSED,  // the lobby didn't take what we said
    NET_ERROR_LOST,     // the lobby can't be reached. Still trying
    NET_ERROR_SLOW,     // we didn't answer in time
    NET_ERROR_REPLACED, // the same key is playing somewhere else
    NET_ERROR_GONE,     // the match to go back to is over, or somebody has the seat
    NET_ERROR_LINEUP,   // the line-up wasn't signed properly
    NET_ERROR_FEW,      // too few were left for too long: no result
    NET_ERROR_OUT,      // the others threw us out
    NET_ERROR_BROKEN,   // this browser works out another match than the others
    NET_ERROR_SIGN,     // the browser doesn't sign
} net_error;

typedef enum net_quality {
    NET_NO_LINK,
    NET_POOR,
    NET_FAIR,
    NET_GOOD,
} net_quality;

enum { // net_view.seats[].flags
    NET_SEAT_READY = 1,
    NET_SEAT_HERE = 2,
    NET_SEAT_CHEATED = 4,
    NET_SEAT_SIGNED = 8,
};

// How it stands, in the order and size it is sent: for dom/online.js.
typedef struct net_view {
    uint32_t stage;                //  0  net_stage
    uint32_t error;                //  4  net_error
    uint32_t waiting;              //  8  how many are, this player included; 0: not known yet
    uint32_t seconds;              // 12  while NET_PAUSED: until it ends
    uint32_t me;                   // 16
    uint32_t count;                // 20  0 or NET_PLAYERS
    uint8_t room[LOBBY_ROOM_SIZE]; // 24  all zero: strangers
    uint32_t turn;                 // 40  of the last net_go
    struct net_view_seat {
        uint32_t flags;               //  0  NET_SEAT_*
        uint32_t quality;             //  4  net_quality
        uint32_t delay;               //  8  one way, in ms, or NET_NO_DELAY
        uint32_t name_length;         // 12
        uint8_t name[LOBBY_NAME_MAX]; // 16
    } seats[NET_PLAYERS];             // 44, each 48
} net_view;                           // 236

enum { NET_REWINDS = 128 };                  // more ticks than that count as the last
enum { NET_JUMPS = 200, NET_JUMP_STEP = 5 }; // cm, and the same

// For the stats panel, once a second. "Most" and "longest" are since the last one.
typedef struct net_health {
    uint32_t tick;    //  0  of the match
    uint32_t settled; //  4  every tick before this is final
    uint32_t rewound; //  8  the most ticks that were played again at once
    uint32_t waited;  // 12  ms: the longest that nothing new was settled
    uint32_t repairs; // 16  agree_status.repairs
    uint32_t usual;   // 20  the same, but what 95 of 100 ticks of the match stayed within
    uint32_t jump;    // 24  cm: how far cars were moved by it, in 95 of 100 ticks too
} net_health;         // 28

// A match to start. Its players are in the order of the draw, not in the lobby's.
typedef struct net_match {
    uint8_t match[AGREE_MATCH_BYTES];
    uint8_t keys[NET_PLAYERS][AGREE_KEY_BYTES];
    uint8_t my_key[AGREE_KEY_BYTES];
    uint32_t me;
    bool late;
    uint32_t signed_before;
    uint8_t choices[NET_PLAYERS]; // net_go.choice of each of the four who started
    uint8_t draw[32];             // random, the same for all four, and nobody could choose it
} net_match;

typedef struct net_host {
    void *context;
    // To the page. False if there was no room: what may get lost (packets, and what
    // agree wants signed) is asked for again anyway.
    bool (*tell)(void *context, uint32_t type, uint32_t a, uint32_t b, const void *bytes,
                 uint32_t length);
    // Random bytes that nobody can guess.
    void (*random)(void *context, uint8_t *out, uint32_t length);

    // The match. `player` is a number in net_match's order.
    bool (*start)(void *context, const net_match *match); // false: it can't be played
    void (*stop)(void *context);
    void (*packet)(void *context, uint32_t player, const uint8_t *bytes, uint32_t length);
    void (*signature)(void *context, uint32_t ticket, const uint8_t signature[64]);
    void (*connected)(void *context, uint32_t player); // it is another browser than before
    void (*invite)(void *context, uint32_t player, const uint8_t key[AGREE_KEY_BYTES]);
    agree_status (*status)(void *context);
    const uint8_t *(*key)(void *context, uint32_t player);        // whose seat it is now
    const uint8_t *(*newest_key)(void *context, uint32_t player); // or will be, that is settled
    float (*moved)(void *context); // the most a car was corrected by since last time, in metres
} net_host;

typedef enum net_lobby_state {
    NET_LOBBY_AWAY,    // no socket
    NET_LOBBY_CALLING, // asked for one
    NET_LOBBY_GREETED, // it is open, and the key isn't proven yet
    NET_LOBBY_IN,
} net_lobby_state;

// The connection to one of the others, by the lobby's seats.
typedef struct net_link {
    uint32_t peer; // whom to address in the lobby; 0: not there
    uint32_t boot; // their page, as far as known; 0: not
    uint32_t met;  // the one the match talks to
    lobby_name name;

    uint32_t attempt; // 0: none
    bool open;
    bool ever;      // it was open once, with this browser at the other end
    double since;   // when it was dialled, or opened
    uint32_t tries; // in a row
    double heard;
    double asked; // when the round trip began that isn't back yet; or 0
    double next_ping;
    double trips[NET_SAMPLES];
    uint32_t trip_count;

    // A newcomer has the link, and maybe not yet the seat.
    bool fresh;
    double fresh_at;
    lobby_name next_name;
    uint8_t next_key[LOBBY_KEY_SIZE];

    // Whom the lobby has announced for this seat, for as long as my match doesn't expect
    // them there. Only the last one.
    bool has_came;
    lobby_message came;
} net_link;

typedef struct net {
    net_host host;
    double now;
    net_error error;

    bool on; // the player wants to play
    net_go me;
    uint8_t cheats[NET_CHEATS][LOBBY_KEY_SIZE];
    uint32_t cheat_count; // ever; the oldest are forgotten

    // ── The lobby ──
    net_lobby_state lobby;
    double lobby_since;
    double lobby_heard, lobby_pinged;
    double lobby_doubted; // after a sleep: when we asked whether it is still there, or 0
    double lobby_again;   // when to call again
    uint32_t lobby_tries;
    bool alone;      // the lobby can't help this match any more
    bool given_away; // it says that somebody else has my seat, or there is no match
    uint32_t waiting;

    // ── The four ──
    bool met;      // a group: `lineup.match` and its keys are set
    bool measured; // LINK is on its way
    bool shown;    // and SHOW
    bool playing;  // the match is running
    bool late;     // we came later, or came back
    bool original; // our key is in the line-up: no pass is needed
    double met_at;
    uint32_t seat;                   // mine
    uint32_t player_of[NET_PLAYERS]; // seat → player
    lobby_lineup lineup;
    bool has_pass;
    lobby_pass pass;
    uint8_t left[NET_LEFT][LOBBY_MATCH_SIZE]; // the last matches I had a seat in and left
    uint32_t left_count;                      // ever
    net_link links[NET_PLAYERS];

    // ── The match ──
    double started;
    double held_since;                         // or negative
    double opened_at;                          // when OPEN was last said
    uint8_t keys[NET_PLAYERS][LOBBY_KEY_SIZE]; // who had each player's seat, last time
    // Who was voted into it last, when I learned that, and when I last told the lobby.
    uint8_t newest[NET_PLAYERS][LOBBY_KEY_SIZE];
    double newest_at[NET_PLAYERS], newest_told[NET_PLAYERS];
    uint8_t thrown_out;
    bool seated;                   // I had my seat
    net_health health;             // so far
    uint32_t rewinds[NET_REWINDS]; // how many ticks came with a rewind that long
    uint32_t ticks, went_back;     // how many in all, and the longest since the last one
    uint32_t jumps[NET_JUMPS];     // how many ticks moved a car that far
    double settled_at, health_at;  // when that last went on, and was told
    bool ended;                    // END was said

    uint32_t ticket;                    // the last one of mine
    uint32_t first_ticket;              // what agree's 0 is called in this match
    uint32_t next_ticket;               // no match has used this one or a later one
    uint32_t hello_ticket, link_ticket; // 0: none
    bool viewed;
    net_view view; // as last told
    uint8_t out[LOBBY_MESSAGE_MAX];
} net;

void net_init(net *n, const net_host *host);

// Anything from the page. `bytes` are gone afterwards.
void net_hear(net *n, double now, uint32_t type, uint32_t a, uint32_t b, const uint8_t *bytes,
              uint32_t length);

// Call it often while net_awake(): at least ten times a second.
void net_step(net *n, double now);
bool net_awake(const net *n);

// The player leaves; or the match can't go on, for a reason that only the game sees.
void net_leave(net *n);
void net_give_up(net *n, net_error why);

// What agree asks of its host: a packet to a player, and a signature.
void net_send(net *n, uint32_t player, const uint8_t *bytes, uint32_t length);
void net_sign(net *n, uint32_t ticket, uint32_t block, const uint8_t *bytes, uint32_t length);

#endif // NET_NET_H
