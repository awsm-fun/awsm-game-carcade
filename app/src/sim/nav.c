// nav.c — see nav.h.

#include "sim/nav.h"

enum {
    NODES = 3000,
    COLUMNS = 80, // each way
    LEVELS = 4,   // one above the other: a roof, a deck, a lower deck
    WAYS = 8,
};
static constexpr float CELL = 4.0f;
static constexpr float HALF_CAR = 1.25f;

static const int WAY_X[WAYS] = {0, 1, 1, 1, 0, -1, -1, -1};
static const int WAY_Z[WAYS] = {1, 1, 0, -1, -1, -1, 0, 1};

static struct {
    int arena; // + 1; 0: none yet
    int count;
    b3Vec3 at[NODES];
    int16_t to[NODES][WAYS]; // or -1
    bool edge[NODES];        // a drop within a few metres
    int16_t column[COLUMNS][COLUMNS][LEVELS];
    int16_t over[NODES]; // where a jump ends that one can start from here, or -1
} map;

static float column_place(int i) {
    return ((float)i - 0.5f * (float)(COLUMNS - 1)) * CELL;
}

static int column_of(float v) {
    int i = (int)(v / CELL + 0.5f * (float)COLUMNS);
    return i < 0 ? 0 : i >= COLUMNS ? COLUMNS - 1 : i;
}

// Something steep between two points at the height of a bumper.
static bool blocked(b3Vec3 from, b3Vec3 to) {
    float fraction;
    b3Vec3 normal;
    from.y += 0.8f;
    to.y += 0.8f;
    return sim_look(from, b3Sub(to, from), &fraction, &normal) && normal.y < 0.6f;
}

// The same for the width of a car.
static bool blocked_wide(b3Vec3 from, b3Vec3 to) {
    b3Vec3 way = b3Sub(to, from);
    way.y = 0.0f;
    float length = b3Length(way);
    if (length < 0.01f) {
        return false;
    }
    b3Vec3 side = {way.z * HALF_CAR / length, 0.0f, -way.x * HALF_CAR / length};
    return blocked(from, to) || blocked(b3Add(from, side), b3Add(to, side)) ||
           blocked(b3Sub(from, side), b3Sub(to, side));
}

static bool ground_under(b3Vec3 at, float slack) {
    float fraction;
    b3Vec3 normal;
    at.y += slack;
    return sim_look(at, (b3Vec3){0.0f, -2.0f * slack, 0.0f}, &fraction, &normal) && normal.y > 0.6f;
}

// Ground all the way, and wide enough.
static bool carried(b3Vec3 from, b3Vec3 to) {
    b3Vec3 way = b3Sub(to, from);
    float length = sqrtf(way.x * way.x + way.z * way.z);
    b3Vec3 side = {way.z * HALF_CAR / length, 0.0f, -way.x * HALF_CAR / length};
    int parts = 1 + (int)(length / 1.3f);
    for (int i = 1; i <= parts; ++i) {
        b3Vec3 at = b3MulAdd(from, (float)i / (float)parts, way);
        if (!ground_under(b3Add(at, side), 1.0f) || !ground_under(b3Sub(at, side), 1.0f)) {
            return false;
        }
    }
    return true;
}

bool nav_straight(b3Vec3 from, b3Vec3 to) {
    b3Vec3 way = b3Sub(to, from);
    if (way.x * way.x + way.z * way.z < 1.0f) {
        return b3AbsFloat(way.y) < 2.0f;
    }
    return !blocked_wide(from, to) && carried(from, to);
}

static void find_floors(int cx, int cz) {
    b3Vec3 at = {column_place(cx), 40.0f, column_place(cz)};
    float floor = arena_get_spec(map.arena - 1)->fall;
    int level = 0;
    while (level < LEVELS && at.y > floor && map.count < NODES) {
        float fraction;
        b3Vec3 normal;
        float depth = at.y - floor;
        if (!sim_look(at, (b3Vec3){0.0f, -depth, 0.0f}, &fraction, &normal)) {
            return;
        }
        at.y -= fraction * depth;
        b3Vec3 up = {0.0f, 2.2f, 0.0f}, over = {at.x, at.y + 0.05f, at.z};
        bool room = !sim_look(over, up, &fraction, &normal);
        // Not right beside a wall.
        for (int w = 0; w < WAYS && room; ++w) {
            b3Vec3 beside = {at.x + (float)WAY_X[w] * HALF_CAR, at.y,
                             at.z + (float)WAY_Z[w] * HALF_CAR};
            room = !blocked(at, beside);
        }
        if (room && ground_under(at, 0.5f)) {
            map.at[map.count] = at;
            map.column[cx][cz][level] = (int16_t)map.count;
            map.count += 1;
            level += 1;
        }
        at.y -= 0.25f; // on through it
    }
}

void nav_build(const sim_match *match) {
    if (map.arena == match->arena + 1) {
        return;
    }
    map.arena = match->arena + 1;
    map.count = 0;
    for (int x = 0; x < COLUMNS; ++x) {
        for (int z = 0; z < COLUMNS; ++z) {
            for (int l = 0; l < LEVELS; ++l) {
                map.column[x][z][l] = -1;
            }
        }
    }
    if (!arena_get_spec(match->arena)->mapped) {
        return;
    }
    for (int x = 0; x < COLUMNS; ++x) {
        for (int z = 0; z < COLUMNS; ++z) {
            find_floors(x, z);
        }
    }
    for (int n = 0; n < map.count; ++n) {
        map.edge[n] = false;
        for (int w = 0; w < WAYS; ++w) {
            b3Vec3 beside = {map.at[n].x + 3.5f * (float)WAY_X[w], map.at[n].y,
                             map.at[n].z + 3.5f * (float)WAY_Z[w]};
            map.edge[n] |= !blocked(map.at[n], beside) && !ground_under(beside, 7.0f);
        }
    }
    for (int n = 0; n < map.count; ++n) {
        b3Vec3 from = map.at[n];
        int cx = column_of(from.x), cz = column_of(from.z);
        for (int w = 0; w < WAYS; ++w) {
            map.to[n][w] = -1;
            int x = cx + WAY_X[w], z = cz + WAY_Z[w];
            if (x < 0 || z < 0 || x >= COLUMNS || z >= COLUMNS) {
                continue;
            }
            // The nearest level that one can drive or drop to.
            for (int l = 0; l < LEVELS && map.to[n][w] < 0; ++l) {
                int other = map.column[x][z][l];
                if (other < 0) {
                    break;
                }
                b3Vec3 to = map.at[other];
                float rise = to.y - from.y;
                if (rise > 0.55f * CELL || rise < -8.0f) {
                    continue;
                }
                b3Vec3 level = {to.x, b3MaxFloat(to.y, from.y), to.z};
                bool drop = rise < -1.0f && !blocked_wide(from, level);
                if (drop || nav_straight(from, to)) {
                    map.to[n][w] = (int16_t)other;
                }
            }
        }
    }
    // The jumps that the arena knows, from where there is still enough of a run-up.
    const arena_spec *arena = arena_get_spec(match->arena);
    for (int n = 0; n < map.count; ++n) {
        map.over[n] = -1;
        for (int i = 0; i < arena->leap_count; ++i) {
            const arena_leap *leap = &arena->leaps[i];
            b3Vec3 there = {leap->there[0], leap->there[1], leap->there[2]};
            b3Vec3 to = {leap->edge[0] - map.at[n].x, 0.0f, leap->edge[2] - map.at[n].z};
            b3Vec3 way =
                b3Normalize((b3Vec3){there.x - leap->edge[0], 0.0f, there.z - leap->edge[2]});
            float far = b3Dot(to, way), aside = b3AbsFloat(to.x * way.z - to.z * way.x);
            if (far < leap->run && far > leap->run - 16.0f && aside < 4.0f) {
                map.over[n] = (int16_t)nav_find(there);
            }
        }
    }
}

int nav_find(b3Vec3 at) {
    int cx = column_of(at.x), cz = column_of(at.z);
    int best = -1;
    float best_far = 1e9f;
    for (int x = b3MaxInt(cx - 1, 0); x <= b3MinInt(cx + 1, COLUMNS - 1); ++x) {
        for (int z = b3MaxInt(cz - 1, 0); z <= b3MinInt(cz + 1, COLUMNS - 1); ++z) {
            for (int l = 0; l < LEVELS && map.column[x][z][l] >= 0; ++l) {
                int n = map.column[x][z][l];
                b3Vec3 off = b3Sub(map.at[n], at);
                off.y *= 3.0f;
                float far = b3LengthSquared(off);
                if (b3AbsFloat(off.y) < 9.0f && far < best_far) {
                    best_far = far;
                    best = n;
                }
            }
        }
    }
    return best;
}

// The cheapest way: two a step, three a slanted one, and much more along an edge
// with nothing to hold a car. Leaves in `came` where each point was reached from,
// and returns how many were. Points wait in a ring of lists, one for each cost.
static int search(int start, int goal, int16_t came[NODES]) {
    enum { RING = 16, EDGE = 9, LEAP = 14 };
    static int16_t first[RING], next[RING * NODES / 2], point[RING * NODES / 2];
    static int32_t cost[NODES];
    static bool done[NODES];
    for (int i = 0; i < map.count; ++i) {
        came[i] = -1;
        cost[i] = INT32_MAX;
        done[i] = false;
    }
    for (int i = 0; i < RING; ++i) {
        first[i] = -1;
    }
    int used = 1, waiting = 1, reached = 0;
    point[0] = (int16_t)start;
    next[0] = -1;
    first[0] = 0;
    came[start] = (int16_t)start;
    cost[start] = 0;
    for (int32_t now = 0; waiting > 0; ++now) {
        int16_t *list = &first[now % RING];
        while (*list >= 0) {
            int n = point[*list];
            *list = next[*list];
            waiting -= 1;
            if (done[n]) {
                continue;
            }
            done[n] = true;
            reached += 1;
            if (n == goal) {
                return reached;
            }
            for (int w = 0; w <= WAYS; ++w) {
                int to = w < WAYS ? map.to[n][w] : map.over[n];
                if (to < 0) {
                    continue;
                }
                int32_t total = now + (w == WAYS ? LEAP : 2 + (w & 1) + (map.edge[to] ? EDGE : 0));
                if (total < cost[to] && used < RING * NODES / 2) {
                    cost[to] = total;
                    came[to] = (int16_t)n;
                    point[used] = (int16_t)to;
                    next[used] = first[total % RING];
                    first[total % RING] = (int16_t)used;
                    used += 1;
                    waiting += 1;
                }
            }
        }
    }
    return reached;
}

bool nav_next(b3Vec3 from, int start, int goal, b3Vec3 *next) {
    static int16_t came[NODES];
    if (start < 0 || goal < 0) {
        return false;
    }
    search(start, goal, came);
    if (came[goal] < 0) {
        return false;
    }
    enum { AHEAD = 5 };
    int last[AHEAD]; // the first few points after `start`, the nearest last
    int count = 0;
    for (int n = goal; n != start; n = came[n]) {
        for (int i = AHEAD - 1; i > 0; --i) {
            last[i] = last[i - 1];
        }
        last[0] = n;
        count += count < AHEAD ? 1 : 0;
    }
    if (count == 0) {
        *next = map.at[goal];
        return true;
    }
    int pick = 0;
    for (int i = count - 1; i > 0 && pick == 0; --i) {
        pick = nav_straight(from, map.at[last[i]]) ? i : 0;
    }
    *next = map.at[last[pick]];
    return true;
}

int nav_count(void) {
    return map.count;
}

int nav_reach(int start) {
    static int16_t came[NODES];
    return start < 0 ? 0 : search(start, -1, came);
}

b3Vec3 nav_position(int node) {
    return map.at[node];
}
