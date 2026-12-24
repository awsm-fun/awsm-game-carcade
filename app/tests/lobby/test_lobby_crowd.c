// A simulated crowd around the real rules: towns, slow phones, strict routers,
// people who leave, lie or never answer, and a lobby that restarts. 19 evenings
// of 40 seconds, each with the limits it has to keep.
//
//   test_lobby_crowd              every evening, with the usual seed
//   test_lobby_crowd <seed> ...   other crowds. A few of these may miss a limit
//                                 on waiting: some crowds are just unlucky

#include "lobby/lobby.h"

#include <math.h>

#include "player.h"
#include "runtime/check.h"

enum {
    MOST_PLAYERS = 100,
    MOST_MATCHES = 200,
    DEFAULT_SEED = 11,
};
static constexpr double STEP = 50; // ms
static constexpr double LENGTH = 40000;

static constexpr int64_t EPOCH = 1700000000000; // the lobby's clock when a test starts

// ── The crowd ──────────────────────────────────────────────────────────────

typedef struct town {
    double x, y, size, latitude, longitude; // x and y in ms of delay
} town;

enum { EUROPE, MIDDLE_EAST, US_EAST, US_WEST, BRAZIL, EAST_ASIA };
static const town TOWNS[] = {
    [EUROPE] = {0, 0, 14, 50, 10},     [MIDDLE_EAST] = {-28, 14, 6, 32, 35},
    [US_EAST] = {44, 4, 12, 40, -75},  [US_WEST] = {78, 10, 8, 37, -120},
    [BRAZIL] = {62, 66, 10, -20, -45}, [EAST_ASIA] = {-96, -18, 14, 35, 130},
};
static const double LOBBY_X = 8, LOBBY_Y = -52;

typedef struct line {
    double delay, jitter;
} line;

enum { FIBRE, WIFI, PHONE };
static const line LINES[] = {[FIBRE] = {6, 0.2}, [WIFI] = {14, 0.8}, [PHONE] = {32, 1.2}};

typedef enum status {
    AWAY, // hasn't come yet
    LOOKING,
    AGAIN, // was told off for not answering; about to press Play again
    MEETING,
    DRAWING,
    PLAYING,
    IDLE,
    GONE,
} status;

typedef struct person {
    test_key key;
    uint32_t number;
    double x, y;
    const town *home; // nullptr: hides it
    int line;
    bool strict, knows_strict, is_new;
    uint8_t build, room;
    double joins;

    bool on;
    status status;
    uint32_t socket; // 0: not connected
    double retry;

    lobby_message meet; // while MEETING or DRAWING
    uint8_t secret[LOBBY_NUMBER_SIZE];

    lobby_lineup lineup; // while PLAYING
    bool late;           // took an open seat
    bool has_pass;
    lobby_pass pass;
    double began, missing[LOBBY_SEATS];
    double confirms; // when the others will have voted this newcomer in; 0: done
    uint32_t seat;
    int called_off;

    // Trouble
    bool bad; // whatever happens to them doesn't count
    bool mute, lies_near, backs_out, flees, bored;
    double quits, slow;
} person;

// One match, as the players saw it start.
typedef struct played {
    uint8_t id[LOBBY_MATCH_SIZE];
    double at;
    uint32_t who[LOBBY_SEATS];
    lobby_lineup views[LOBBY_SEATS];
    bool saw[LOBBY_SEATS];
    uint32_t sat[32]; // who took an open seat later
    uint32_t sat_count;
} played;

typedef enum mail_kind { TO_LOBBY, TO_PERSON, CONNECT, MEASURED, HANG_UP } mail_kind;

typedef struct mail {
    struct mail *next;
    mail_kind kind;
    uint32_t run; // which life of the lobby this belongs to
    uint32_t person, socket;
    uint32_t length;
    uint8_t bytes[1200];
} mail;

typedef struct evening evening;

typedef struct verdict {
    const char *name;
    bool ok;
    int value;
} verdict;

struct evening {
    const char *id, *name;
    uint32_t players; // 0: 24
    double over;      // how long they take to arrive; 0: 8 seconds
    int towns[8];     // drawn from these; all zero: mostly Europe
    uint32_t towns_count;
    double strict; // how many are behind strict routers; 0: depends on their line
    double extra;  // added to the longest usual wait allowed
    void (*start)(void);
    void (*each)(void);
    verdict (*expect)(void);
};

static struct {
    const evening *test;
    double now;
    uint32_t random;
    lobby_state lobby;
    uint8_t secret[32]; // outlives the lobby, as in the Worker's storage
    bool up;
    uint32_t run, last_socket;
    person people[MOST_PLAYERS];
    uint32_t count;
    played matches[MOST_MATCHES];
    uint32_t match_count;
    mail *mail[2000], *mail_last[2000];
    int surprises; // refusals nobody in this crowd should get
} hall;

static double chance(void) { // mulberry32
    hall.random += 0x6D2B79F5u;
    uint32_t t = hall.random;
    t = (t ^ t >> 15) * (1 | t);
    t = (t + (t ^ t >> 7) * (61 | t)) ^ t;
    return (t ^ t >> 14) / 4294967296.0;
}

static double between(const person *a, const person *b) {
    return hypot(a->x - b->x, a->y - b->y) * 0.9 + LINES[a->line].delay + LINES[b->line].delay;
}

static double measured(const person *a, const person *b) {
    return between(a, b) * (1 + (LINES[a->line].jitter + LINES[b->line].jitter) * 0.15);
}

static bool apart(const person *a, const person *b) {
    return a->strict && b->strict;
}

static double to_lobby(const person *p) {
    return (30 + hypot(p->x - LOBBY_X, p->y - LOBBY_Y) * 0.3 + LINES[p->line].delay) *
           (1 + chance() * 0.4);
}

static person *by_socket(uint32_t socket) {
    for (uint32_t i = 0; i < hall.count; i++)
        if (socket != 0 && hall.people[i].socket == socket)
            return &hall.people[i];
    return nullptr;
}

static person *by_key(const uint8_t key[LOBBY_KEY_SIZE]) {
    for (uint32_t i = 0; i < hall.count; i++)
        if (memcmp(hall.people[i].key.open, key, LOBBY_KEY_SIZE) == 0)
            return &hall.people[i];
    return nullptr;
}

static bool plays(const person *p, const uint8_t match[LOBBY_MATCH_SIZE]) {
    return p->on && p->status == PLAYING && memcmp(p->lineup.match, match, LOBBY_MATCH_SIZE) == 0;
}

static played *find_played(const uint8_t match[LOBBY_MATCH_SIZE]) {
    for (uint32_t i = 0; i < hall.match_count; i++)
        if (memcmp(hall.matches[i].id, match, LOBBY_MATCH_SIZE) == 0)
            return &hall.matches[i];
    return nullptr;
}

// ── The network ────────────────────────────────────────────────────────────

static mail *later(double ms, mail_kind kind, const person *p) {
    const uint32_t step = (uint32_t)((hall.now + fmax(1, ms)) / STEP) + 1;
    mail *m = calloc(1, sizeof *m);
    if (!m || step >= sizeof hall.mail / sizeof hall.mail[0])
        abort();
    m->kind = kind;
    m->run = hall.run;
    m->person = p->number;
    m->socket = p->socket;
    if (hall.mail_last[step])
        hall.mail_last[step]->next = m;
    else
        hall.mail[step] = m;
    hall.mail_last[step] = m;
    return m;
}

static void tell(const person *p, const lobby_message *message) {
    if (p->socket == 0)
        return;
    mail *m = later(to_lobby(p) + p->slow * chance(), TO_LOBBY, p);
    m->length = lobby_encode(message, m->bytes, sizeof m->bytes);
    CHECK(m->length > 0);
}

void lobby_host_send(uint32_t socket, const uint8_t *bytes, uint32_t length) {
    const person *p = by_socket(socket);
    if (!p || !hall.up)
        return;
    mail *m = later(to_lobby(p), TO_PERSON, p);
    if (length > sizeof m->bytes)
        abort();
    m->length = length;
    memcpy(m->bytes, bytes, length);
}

void lobby_host_close(uint32_t socket) {
    (void)socket; // the browser already acts on the message before it
}

void lobby_host_store(const uint8_t key[LOBBY_KEY_SIZE], int64_t value) {
    (void)key; // new accounts stay new for longer than these tests last
    (void)value;
}

int64_t lobby_host_recall(const uint8_t key[LOBBY_KEY_SIZE]) {
    const person *p = by_key(key);
    return p && p->is_new ? 0 : EPOCH - 2 * (int64_t)LOBBY_NEW_TIME;
}

static int64_t lobby_time(void) {
    return EPOCH + (int64_t)hall.now;
}

static void lobby_starts(void) {
    hall.up = true;
    hall.run++;
    lobby_init(&hall.lobby, hall.secret);
}

static void lobby_stops(void) {
    hall.up = false;
    for (uint32_t i = 0; i < hall.count; i++) {
        person *p = &hall.people[i];
        if (p->socket == 0)
            continue;
        p->socket = 0;
        p->retry = hall.now + 1000 + chance() * 2000;
    }
}

static void lobby_restarts(void) {
    lobby_stops();
    lobby_starts();
}

// ── One simulated browser ──────────────────────────────────────────────────

static void connects(person *p) {
    if (!hall.up) {
        p->retry = hall.now + 2000;
        return;
    }
    p->socket = ++hall.last_socket;
    later(to_lobby(p) * 3, CONNECT, p);
}

static void connected(person *p) {
    lobby_visitor visitor = {.address = "", .has_place = p->home != nullptr};
    if (p->home) {
        visitor.latitude = p->home->latitude;
        visitor.longitude = p->home->longitude;
    }
    for (uint32_t i = 0; i < LOBBY_NONCE_SIZE; i++)
        visitor.nonce[i] = (uint8_t)(p->socket >> (i % 4 * 8));
    lobby_connect(&hall.lobby, p->socket, &visitor, lobby_time());

    lobby_message hello = test_hello(&p->key, visitor.nonce);
    hello.hello.build[0] = p->build;
    hello.hello.room[0] = p->room;
    hello.hello.strict = p->strict && p->knows_strict;
    hello.hello.back = p->status == PLAYING;
    hello.hello.lineup = p->lineup;
    hello.hello.has_pass = p->has_pass;
    hello.hello.pass = p->pass;
    uint8_t bytes[LOBBY_MESSAGE_MAX];
    const uint32_t length = lobby_encode(&hello, bytes, sizeof bytes);
    lobby_hear(&hall.lobby, p->socket, bytes, length, lobby_time());
}

static void hears_meet(person *p, const lobby_message *m) {
    if (p->mute)
        return;
    p->status = MEETING;
    p->meet = *m;
    for (uint32_t i = 0; i < LOBBY_NUMBER_SIZE; i++)
        p->secret[i] = (uint8_t)(chance() * 256);
    // Connecting takes a few round trips; giving up on someone takes 5 seconds.
    double worst = 0;
    bool all = true;
    for (uint32_t i = 0; i < LOBBY_SEATS; i++) {
        const person *q = by_key(m->meet.keys[i]);
        if (q != p && (!q->on || q->mute || apart(p, q)))
            all = false;
        else if (q != p)
            worst = fmax(worst, round(measured(p, q)));
    }
    mail *measure = later(all ? 800 + worst * 6 : 5000, MEASURED, p);
    memcpy(measure->bytes, m->meet.match, LOBBY_MATCH_SIZE);
}

static void has_measured(person *p, const uint8_t match[LOBBY_MATCH_SIZE]) {
    if (!p->on || p->status != MEETING || memcmp(p->meet.meet.match, match, LOBBY_MATCH_SIZE) != 0)
        return;
    uint16_t ms[LOBBY_SEATS] = {};
    for (uint32_t i = 0; i < LOBBY_SEATS; i++) {
        const person *q = by_key(p->meet.meet.keys[i]);
        if (q == p)
            continue;
        ms[i] = p->lies_near                       ? 5
                : !q->on || q->mute || apart(p, q) ? LOBBY_NO_LINK
                                                   : (uint16_t)round(measured(p, q));
    }
    const lobby_message link = test_link(&p->key, match, p->meet.meet.keys, ms, p->secret);
    tell(p, &link);
}

static void hears_draw(person *p, const lobby_message *m) {
    if (p->status != MEETING || memcmp(p->meet.meet.match, m->draw.match, LOBBY_MATCH_SIZE) != 0)
        return;
    p->status = DRAWING;
    if (p->backs_out)
        return;
    lobby_message show = {.kind = LOBBY_SHOW};
    memcpy(show.show.match, m->draw.match, LOBBY_MATCH_SIZE);
    memcpy(show.show.number, p->secret, LOBBY_NUMBER_SIZE);
    tell(p, &show);
}

static void starts(person *p, const lobby_lineup *lineup, uint32_t seat, bool late) {
    p->status = PLAYING;
    p->began = hall.now;
    p->lineup = *lineup;
    p->seat = seat;
    p->late = late;
    p->has_pass = false;
    memset(p->missing, 0, sizeof p->missing);
}

static void hears_go(person *p, const lobby_message *m) {
    const lobby_lineup *lineup = &m->go.lineup;
    if (p->status != DRAWING || memcmp(p->meet.meet.match, lineup->match, LOBBY_MATCH_SIZE) != 0)
        return;
    CHECK(lobby_lineup_is_real(lineup));
    starts(p, lineup, p->meet.meet.seat, false);
    played *match = find_played(lineup->match);
    if (!match) {
        if (hall.match_count == MOST_MATCHES)
            abort();
        match = &hall.matches[hall.match_count++];
        *match = (played){.at = hall.now};
        memcpy(match->id, lineup->match, LOBBY_MATCH_SIZE);
        for (uint32_t i = 0; i < LOBBY_SEATS; i++)
            match->who[i] = by_key(lineup->keys[i])->number;
    }
    match->views[p->seat] = *lineup;
    match->saw[p->seat] = true;
}

static void hears_join(person *p, const lobby_message *m) {
    if (m->join.back)
        return;
    starts(p, &m->join.lineup, m->join.seat, true);
    p->confirms = hall.now + 4000;
    played *match = find_played(p->lineup.match);
    if (match && match->sat_count < sizeof match->sat / sizeof match->sat[0])
        match->sat[match->sat_count++] = p->number;
}

static void hears(person *p, const uint8_t *bytes, uint32_t length) {
    lobby_message m;
    CHECK(lobby_decode(bytes, length, &m));
    switch (m.kind) {
    case LOBBY_WAIT:
        if (p->status != PLAYING)
            p->status = LOOKING;
        break;
    case LOBBY_MEET:
        hears_meet(p, &m);
        break;
    case LOBBY_DRAW:
        hears_draw(p, &m);
        break;
    case LOBBY_GO:
        hears_go(p, &m);
        break;
    case LOBBY_JOIN:
        hears_join(p, &m);
        break;
    case LOBBY_PASS:
        p->has_pass = true;
        p->pass = m.pass.pass;
        break;
    case LOBBY_OFF:
        p->called_off++;
        p->status = LOOKING;
        break;
    case LOBBY_OUT:
        if (m.out.why == LOBBY_OUT_NO_MATCH) {
            hall.surprises += !p->bad;
            break;
        }
        p->status = IDLE;
        if (m.out.why == LOBBY_OUT_REPLACED)
            p->socket = 0;
        if (!p->bad && m.out.why == LOBBY_OUT_SLOW) {
            p->status = AGAIN;
            p->retry = hall.now + 1500;
            p->socket = 0;
        }
        break;
    case LOBBY_REFUSED:
        hall.surprises++;
        break;
    default:
        break;
    }
}

static void leaves(person *p) {
    if (p->socket != 0)
        later(300, HANG_UP, p);
    p->on = false;
    p->status = GONE;
    p->socket = 0;
}

static void thinks(person *p) {
    if (p->socket == 0 && p->status != IDLE && hall.now >= p->retry) {
        if (p->status != PLAYING)
            p->status = LOOKING;
        connects(p);
        return;
    }
    if (p->status != PLAYING)
        return;
    lobby_message about = {.kind = LOBBY_OPEN};
    memcpy(about.seat.match, p->lineup.match, LOBBY_MATCH_SIZE);
    if (!p->late && hall.now - p->began > 1000) {
        // Players notice within 3 seconds that somebody is missing.
        const played *match = find_played(p->lineup.match);
        bool taken = false;
        for (uint32_t i = 0; i < match->sat_count; i++)
            taken = taken || hall.people[match->sat[i]].on;
        for (uint32_t i = 0; i < LOBBY_SEATS; i++) {
            if (plays(&hall.people[match->who[i]], match->id)) {
                p->missing[i] = 0;
                continue;
            }
            if (p->missing[i] == 0)
                p->missing[i] = hall.now;
            about.seat.seat = (uint8_t)i;
            if (!taken && hall.now - p->missing[i] > 3000)
                tell(p, &about);
        }
    }
    if (p->confirms != 0 && hall.now > p->confirms) {
        p->confirms = 0;
        about = (lobby_message){.kind = LOBBY_SEATED, .seated.seat = (uint8_t)p->seat};
        memcpy(about.seated.match, p->lineup.match, LOBBY_MATCH_SIZE);
        memcpy(about.seated.key, p->key.open, LOBBY_KEY_SIZE);
        for (uint32_t i = 0; i < hall.count; i++) {
            const person *other = &hall.people[i];
            const bool votes = !other->late || other->has_pass;
            if (other == p || !votes || !plays(other, p->lineup.match))
                continue;
            tell(other, &about);
        }
    }
}

static void deliver(const mail *m) {
    person *p = &hall.people[m->person];
    const bool same_lobby = hall.up && hall.run == m->run;
    const bool same_socket = m->socket != 0 && p->socket == m->socket;
    switch (m->kind) {
    case TO_LOBBY:
        if (same_lobby && same_socket)
            lobby_hear(&hall.lobby, m->socket, m->bytes, m->length, lobby_time());
        break;
    case CONNECT:
        if (same_lobby && same_socket && p->on)
            connected(p);
        break;
    case TO_PERSON:
        if (same_socket && p->on)
            hears(p, m->bytes, m->length);
        break;
    case MEASURED:
        has_measured(p, m->bytes);
        break;
    case HANG_UP:
        if (hall.run == m->run)
            lobby_leave(&hall.lobby, m->socket, lobby_time());
        break;
    }
}

// ── An evening ─────────────────────────────────────────────────────────────

static void gather(const evening *test, uint32_t seed) {
    memset(&hall, 0, sizeof hall);
    hall.test = test;
    hall.random = seed;
    hall.secret[0] = 1;
    static const int usual[] = {EUROPE, EUROPE, EUROPE, MIDDLE_EAST, US_EAST};
    const int *towns = test->towns_count ? test->towns : usual;
    const uint32_t towns_count = test->towns_count ? test->towns_count : 5;
    hall.count = test->players ? test->players : 24;
    for (uint32_t i = 0; i < hall.count; i++) {
        person *p = &hall.people[i];
        *p = (person){.number = i, .build = 1, .key = test_key_make(i)};
        p->home = &TOWNS[towns[(uint32_t)(chance() * towns_count)]];
        const double kind = chance();
        p->line = kind < 0.4 ? FIBRE : kind < 0.8 ? WIFI : PHONE;
        const double angle = chance() * 6.283, far = sqrt(chance()) * p->home->size;
        p->x = p->home->x + cos(angle) * far;
        p->y = p->home->y + sin(angle) * far * 0.7;
        const double strict = p->line == PHONE ? 0.75 : 0.32;
        p->strict = chance() < (test->strict > 0 ? test->strict : strict);
        p->is_new = chance() < 0.25;
        p->joins = i == 0 ? 0 : chance() * (test->over > 0 ? test->over : 8000);
        p->knows_strict = chance() < 0.85;
    }
    lobby_starts();
    if (test->start)
        test->start();
}

static void pass_time(void) {
    const uint32_t step = (uint32_t)(hall.now / STEP);
    if (hall.test->each)
        hall.test->each();
    for (uint32_t i = 0; i < hall.count; i++) {
        person *p = &hall.people[i];
        if (p->status != AWAY || hall.now < p->joins)
            continue;
        p->on = true;
        p->status = LOOKING;
        connects(p);
    }
    for (mail *m = hall.mail[step]; m;) {
        mail *next = m->next;
        deliver(m);
        free(m);
        m = next;
    }
    hall.mail[step] = nullptr;
    if (hall.up && step % 10 == 0)
        lobby_tick(&hall.lobby, lobby_time());
    for (uint32_t i = 0; i < hall.count; i++)
        if (hall.people[i].on && (step + i) % (hall.people[i].slow > 0 ? 20 : 10) == 0)
            thinks(&hall.people[i]);
    hall.now += STEP;
}

static void go_home(void) {
    for (size_t i = 0; i < sizeof hall.mail / sizeof hall.mail[0]; i++)
        for (mail *m = hall.mail[i]; m;) {
            mail *next = m->next;
            free(m);
            m = next;
        }
}

// ── The verdict ────────────────────────────────────────────────────────────

static int by_size(const void *a, const void *b) {
    const double one = *(const double *)a, other = *(const double *)b;
    return one < other ? -1 : one > other;
}

// The value that 95% stay below.
static double usual_worst(double *values, uint32_t count) {
    qsort(values, count, sizeof values[0], by_size);
    return count ? values[(uint32_t)(count * 0.95)] : 0;
}

// The longest way between any two of four people, passed on where needed.
static double longest(person *const four[LOBBY_SEATS], bool *direct_ok) {
    double worst = 0;
    *direct_ok = true;
    for (int a = 0; a < 4; a++)
        for (int b = a + 1; b < 4; b++) {
            double way = INFINITY;
            if (!apart(four[a], four[b])) {
                way = measured(four[a], four[b]);
                *direct_ok = *direct_ok && way <= LOBBY_FAR;
            } else {
                for (int c = 0; c < 4; c++)
                    if (c != a && c != b && !apart(four[a], four[c]) && !apart(four[c], four[b]))
                        way = fmin(way, measured(four[a], four[c]) + measured(four[c], four[b]));
            }
            worst = fmax(worst, way);
        }
    return worst;
}

static bool could_play(person *const four[LOBBY_SEATS]) {
    for (int i = 1; i < 4; i++)
        if (four[i]->build != four[0]->build || four[i]->room != four[0]->room)
            return false;
    bool direct_ok;
    const double worst = longest(four, &direct_ok);
    return four[0]->room ? worst < INFINITY : worst <= LOBBY_VIA_FAR && direct_ok;
}

static int count_split(void) {
    int split = 0;
    for (uint32_t i = 0; i < hall.match_count; i++) {
        const played *m = &hall.matches[i];
        const lobby_lineup *first = nullptr;
        bool differ = false;
        for (uint32_t seat = 0; seat < LOBBY_SEATS; seat++) {
            if (!m->saw[seat] || hall.people[m->who[seat]].bad)
                continue;
            first = first ? first : &m->views[seat];
            differ = differ || memcmp(first, &m->views[seat], sizeof *first) != 0;
        }
        split += differ;
    }
    return split;
}

static int count_twice(void) {
    int twice = 0;
    for (uint32_t i = 0; i < hall.count; i++) {
        int in = 0;
        for (uint32_t j = 0; j < hall.match_count; j++) {
            const played *m = &hall.matches[j];
            bool here = false;
            for (uint32_t seat = 0; seat < LOBBY_SEATS; seat++)
                here = here || (m->who[seat] == i && m->saw[seat]);
            for (uint32_t k = 0; k < m->sat_count; k++)
                here = here || m->sat[k] == i;
            in += here;
        }
        twice += in > 1 && !hall.people[i].bad;
    }
    return twice;
}

static int count_left_out(void) {
    person *left[MOST_PLAYERS];
    uint32_t count = 0;
    for (uint32_t i = 0; i < hall.count; i++) {
        person *p = &hall.people[i];
        if (p->on && !p->bad && p->status != PLAYING && hall.now - p->joins > 15000)
            left[count++] = p;
    }
    bool stuck[MOST_PLAYERS] = {};
    for (uint32_t a = 0; a < count; a++)
        for (uint32_t b = a + 1; b < count; b++)
            for (uint32_t c = b + 1; c < count; c++)
                for (uint32_t d = c + 1; d < count; d++)
                    if (could_play((person *[]){left[a], left[b], left[c], left[d]}))
                        stuck[a] = stuck[b] = stuck[c] = stuck[d] = true;
    int total = 0;
    for (uint32_t i = 0; i < count; i++)
        total += stuck[i];
    return total;
}

static double worst_delay(void) {
    double worst = 0;
    for (uint32_t i = 0; i < hall.match_count; i++) {
        const played *m = &hall.matches[i];
        const person *here[LOBBY_SEATS + 32];
        uint32_t count = 0;
        for (uint32_t j = 0; j < LOBBY_SEATS + m->sat_count; j++) {
            const person *p = &hall.people[j < LOBBY_SEATS ? m->who[j] : m->sat[j - LOBBY_SEATS]];
            if (plays(p, m->id) && !p->bad)
                here[count++] = p;
        }
        for (uint32_t a = 0; a < count; a++)
            for (uint32_t b = a + 1; b < count; b++)
                if (!apart(here[a], here[b]) && !here[0]->room)
                    worst = fmax(worst, between(here[a], here[b]));
    }
    return worst;
}

static bool verdict_of(const char *name, bool ok, double value, bool quiet) {
    if (!ok && !quiet)
        printf("  %s: %s: %g\n", hall.test->id, name, value);
    return ok;
}

// Everything that has to be true at the end of any evening.
static bool judge(bool quiet) {
    double waits[MOST_PLAYERS], offs[MOST_PLAYERS];
    uint32_t playing = 0, started = 0;
    for (uint32_t i = 0; i < hall.count; i++) {
        const person *p = &hall.people[i];
        if (p->bad || p->began == 0)
            continue;
        offs[started++] = p->called_off;
        if (p->on)
            waits[playing++] = (p->began - p->joins) / 1000;
    }
    int full = 0;
    for (uint32_t i = 0; i < hall.match_count; i++) {
        int here = 0;
        for (uint32_t seat = 0; seat < LOBBY_SEATS; seat++)
            here += plays(&hall.people[hall.matches[i].who[seat]], hall.matches[i].id);
        full += here == LOBBY_SEATS;
    }
    const double wait = usual_worst(waits, playing), off = usual_worst(offs, started);
    const double delay = worst_delay();
    const int split = count_split(), twice = count_twice(), left = count_left_out();
    bool ok = verdict_of("everyone in a match agrees who is in it", split == 0, split, quiet);
    ok &= verdict_of("nobody ends up in two matches", twice == 0, twice, quiet);
    ok &= verdict_of("no one is left out who could play", left == 0, left, quiet);
    ok &= verdict_of("longest usual wait, s", playing > 0 && wait <= 20 + hall.test->extra, wait,
                     quiet);
    ok &= verdict_of("worst delay inside a match, ms", delay <= LOBBY_FAR + 5, delay, quiet);
    ok &= verdict_of("called-off matches per player", off <= 5, off, quiet);
    ok &= verdict_of("there is a full match", full > 0, full, quiet);
    ok &= verdict_of("nobody is refused", hall.surprises == 0, hall.surprises, quiet);
    if (hall.test->expect) {
        const verdict also = hall.test->expect();
        ok &= verdict_of(also.name, also.ok, also.value, quiet);
    }
    if (!quiet)
        printf("%s %s (%s): %u matches, wait %.0f s, delay %.0f ms, called off %.0f\n",
               ok ? "ok  " : "MISS", hall.test->name, hall.test->id, hall.match_count, wait, delay,
               off);
    return ok;
}

// ── The tests ──────────────────────────────────────────────────────────────

#define SOME(p, every)                                                                             \
    for (person *p = &hall.people[every]; p < hall.people + hall.count; p += (every))

static bool at(double ms) {
    return hall.now == ms;
}

static verdict nothing_like(const char *name, int count) {
    return (verdict){name, count == 0, count};
}

static int count_seats_filled(void) {
    int filled = 0;
    for (uint32_t i = 0; i < hall.match_count; i++)
        filled += (int)hall.matches[i].sat_count;
    return filled;
}

static void friends_start(void) {
    static const uint32_t who[] = {0, 5, 9, 14};
    for (uint32_t i = 0; i < 4; i++) {
        person *p = &hall.people[who[i]];
        p->room = 1;
        p->strict = i == 1 || i == 2;
        p->joins = i == 3 ? 10000 : i * 700;
    }
    person *far = &hall.people[14];
    far->x = 60;
    far->y = 30;
    far->home = &TOWNS[US_WEST];
}

static verdict friends_expect(void) {
    const person *p = hall.people;
    const bool ok = p[0].status == PLAYING && plays(&p[5], p[0].lineup.match) &&
                    plays(&p[9], p[0].lineup.match) && plays(&p[14], p[0].lineup.match);
    return (verdict){"the friends are together", ok, ok};
}

static void restart_each(void) {
    if (at(5000))
        lobby_restarts();
}

static void down_each(void) {
    if (at(9000))
        lobby_stops();
    if (at(19000))
        lobby_starts();
}

static verdict down_expect(void) {
    int kept = 0;
    for (uint32_t i = 0; i < hall.match_count; i++) {
        const played *m = &hall.matches[i];
        bool all = m->at < 9000;
        for (uint32_t seat = 0; seat < LOBBY_SEATS; seat++)
            all = all && hall.people[m->who[seat]].status == PLAYING;
        kept += all;
    }
    return (verdict){"running matches carry on", kept > 0, kept};
}

static void during_start(void) {
    for (uint32_t i = 28; i < 36; i++)
        hall.people[i].joins = 17000 + (i - 28) * 300;
}

static void during_each(void) {
    if (at(15000))
        lobby_restarts();
    if (!at(20000))
        return;
    for (uint32_t i = 0; i < hall.match_count && i < 3; i++)
        for (uint32_t seat = 0; seat < LOBBY_SEATS; seat++) {
            person *p = &hall.people[hall.matches[i].who[seat]];
            if (p->number == 0 || !p->on)
                continue;
            p->bad = true;
            leaves(p);
            break;
        }
}

static verdict during_expect(void) {
    bool waiting = false;
    for (uint32_t i = 0; i < hall.count; i++)
        waiting = waiting || (hall.people[i].on && hall.people[i].status == LOOKING);
    const int filled = count_seats_filled();
    return (verdict){"empty seats are taken", filled > 0 || !waiting, filled};
}

static void quit_start(void) {
    SOME(p, 3)
    p->quits = p->joins + 1000 + chance() * 5000;
}

static void quit_each(void) {
    for (uint32_t i = 0; i < hall.count; i++) {
        person *p = &hall.people[i];
        if (p->quits > 0 && p->on && p->status != PLAYING && hall.now > p->quits)
            leaves(p);
    }
}

static void vanish_start(void) {
    SOME(p, 6)
    p->flees = true;
}

static void vanish_each(void) {
    for (uint32_t i = 0; i < hall.count; i++) {
        person *p = &hall.people[i];
        if (!p->flees || p->status != DRAWING)
            continue;
        p->bad = true;
        leaves(p);
    }
}

static void afk_start(void) {
    SOME(p, 5)
    p->mute = p->bad = true;
}

static void hidden_start(void) {
    SOME(p, 2)
    p->slow = 1000;
}

static void old_start(void) {
    SOME(p, 2)
    p->build = 2;
}

static verdict old_expect(void) {
    int mixed = 0;
    for (uint32_t i = 0; i < hall.match_count; i++) {
        const played *m = &hall.matches[i];
        const uint8_t build = hall.people[m->who[0]].build;
        bool same = true;
        for (uint32_t seat = 0; seat < LOBBY_SEATS; seat++)
            same = same && hall.people[m->who[seat]].build == build;
        for (uint32_t j = 0; j < m->sat_count; j++)
            same = same && hall.people[m->sat[j]].build == build;
        mixed += !same;
    }
    return nothing_like("versions never mix", mixed);
}

static void refill_start(void) {
    for (uint32_t i = 28; i < 36; i++)
        hall.people[i].joins = 16000 + (i - 28) * 500;
    SOME(p, 5)
    p->bored = p->number < 28;
}

static void refill_each(void) {
    for (uint32_t i = 0; i < hall.count; i++) {
        person *p = &hall.people[i];
        if (!p->bored || p->status != PLAYING || hall.now - p->began <= 3000)
            continue;
        p->bad = true;
        leaves(p);
    }
}

static verdict refill_expect(void) {
    const int filled = count_seats_filled();
    return (verdict){"empty seats are taken", filled > 0, filled};
}

static void twice_start(void) {
    SOME(p, 6) {
        person *other = p - 1;
        other->key = p->key;
        p->bad = other->bad = true;
    }
}

static verdict twice_expect(void) {
    int doubled = 0;
    for (uint32_t i = 0; i < hall.match_count; i++)
        for (uint32_t a = 0; a < LOBBY_SEATS; a++)
            for (uint32_t b = a + 1; b < LOBBY_SEATS; b++)
                doubled += hall.matches[i].who[a] == hall.matches[i].who[b];
    return nothing_like("no match has the same account twice", doubled);
}

static void near_start(void) {
    SOME(p, 5) {
        p->x = -150;
        p->y = -90;
        p->lies_near = p->bad = true;
        p->home = nullptr;
    }
}

static verdict near_expect(void) {
    int got_in = 0;
    for (uint32_t i = 0; i < hall.match_count; i++) {
        int bad = 0;
        for (uint32_t seat = 0; seat < LOBBY_SEATS; seat++)
            bad += hall.people[hall.matches[i].who[seat]].bad;
        got_in += bad > 0 && bad < LOBBY_SEATS;
    }
    return nothing_like("no far-away liar gets in", got_in);
}

static void draw_start(void) {
    SOME(p, 6)
    p->backs_out = p->bad = true;
}

static bool all_known; // switches the limit on new accounts off

static void many_start(void) {
    for (uint32_t i = 0; i < hall.count; i++)
        hall.people[i].is_new = false;
    for (uint32_t i = 4; i <= 6; i++) {
        person *p = &hall.people[i];
        p->x = 4;
        p->y = 3;
        p->strict = false;
        p->line = FIBRE;
        p->bad = true;
        p->is_new = !all_known;
        p->joins = 3000;
    }
}

static verdict many_expect(void) {
    int together = 0;
    for (uint32_t i = 0; i < hall.match_count; i++) {
        int bad = 0;
        for (uint32_t seat = 0; seat < LOBBY_SEATS; seat++)
            bad += hall.people[hall.matches[i].who[seat]].bad;
        together += bad > 1;
    }
    return nothing_like("no match has two of them", together);
}

static const evening EVENINGS[] = {
    // Finding players
    {.id = "usual", .name = "An ordinary evening"},
    {.id = "rush", .name = "Everyone at once", .players = 100, .over = 1000},
    {.id = "quiet",
     .name = "Hardly anyone online",
     .players = 5,
     .over = 15000,
     .towns = {EUROPE, EUROPE, MIDDLE_EAST},
     .towns_count = 3,
     .strict = 0.2,
     .extra = 15},
    {.id = "world",
     .name = "Players all over the world",
     .players = 40,
     .towns = {EUROPE, MIDDLE_EAST, US_EAST, US_WEST, BRAZIL, EAST_ASIA},
     .towns_count = 6},
    {.id = "friends",
     .name = "Four friends with an invite link: one far away, two who can't connect, one late",
     .extra = 12,
     .start = friends_start,
     .expect = friends_expect},
    {.id = "walls",
     .name = "Most routers block direct links",
     .players = 32,
     .strict = 0.7,
     .extra = 20},

    // The lobby itself
    {.id = "restart",
     .name = "The lobby restarts and forgets everything",
     .extra = 5,
     .each = restart_each},
    {.id = "down",
     .name = "The lobby is down for 10 seconds",
     .over = 16000,
     .extra = 15,
     .each = down_each,
     .expect = down_expect},
    {.id = "during",
     .name = "The lobby restarts during matches, then a player leaves each one",
     .players = 36,
     .over = 4000,
     .extra = 15,
     .start = during_start,
     .each = during_each,
     .expect = during_expect},

    // People
    {.id = "quit",
     .name = "People give up while waiting",
     .players = 30,
     .extra = 5,
     .start = quit_start,
     .each = quit_each},
    {.id = "vanish",
     .name = "Someone vanishes as the match is found",
     .players = 30,
     .extra = 10,
     .start = vanish_start,
     .each = vanish_each},
    {.id = "afk", .name = "Someone never answers", .players = 30, .extra = 20, .start = afk_start},
    {.id = "hidden", .name = "Waiting in a hidden tab", .start = hidden_start},
    {.id = "old",
     .name = "Two versions of the game",
     .players = 32,
     .start = old_start,
     .expect = old_expect},
    {.id = "refill",
     .name = "Players leave early and seats refill",
     .players = 36,
     .over = 4000,
     .extra = 10,
     .start = refill_start,
     .each = refill_each,
     .expect = refill_expect},

    // Cheats
    {.id = "twice",
     .name = "The same account in two tabs",
     .players = 30,
     .extra = 5,
     .start = twice_start,
     .expect = twice_expect},
    {.id = "near",
     .name = "Lying about delay",
     .players = 30,
     .towns = {EUROPE, EUROPE, MIDDLE_EAST},
     .towns_count = 3,
     .extra = 10,
     .start = near_start,
     .expect = near_expect},
    {.id = "draw",
     .name = "Backing out of the draw",
     .players = 30,
     .extra = 15,
     .start = draw_start},
    {.id = "many",
     .name = "One person with several new accounts",
     .players = 27,
     .start = many_start,
     .expect = many_expect},
};
enum { EVENING_COUNT = sizeof EVENINGS / sizeof EVENINGS[0] };
static_assert(EVENING_COUNT == 19);

static bool run(const evening *test, uint32_t seed, bool quiet) {
    gather(test, seed);
    while (hall.now < LENGTH)
        pass_time();
    const bool ok = judge(quiet);
    go_home();
    return ok;
}

int main(int count, char **seeds) {
    if (count > 1) {
        int misses = 0;
        for (int i = 1; i < count; i++) {
            printf("seed %s\n", seeds[i]);
            for (size_t j = 0; j < EVENING_COUNT; j++)
                misses += !run(&EVENINGS[j], (uint32_t)strtoul(seeds[i], nullptr, 10), false);
        }
        printf("%d of %d evenings missed something\n", misses, (count - 1) * EVENING_COUNT);
        return EXIT_SUCCESS;
    }
    for (size_t i = 0; i < EVENING_COUNT; i++)
        CHECK(run(&EVENINGS[i], DEFAULT_SEED, false));

    // Without the limit on new accounts, the last one has to fail.
    all_known = true;
    CHECK(!run(&EVENINGS[EVENING_COUNT - 1], DEFAULT_SEED, true));
    return check_report();
}
