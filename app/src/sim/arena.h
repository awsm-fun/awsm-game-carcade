// arena.h — the arenas as the match knows them: solid shapes, loose things and
// places to start. Each is data that is part of the build (arena_<name>.inc,
// written by tools/art/arena.py), so every browser has exactly the same ones in
// the same order before the first tick. What the renderer draws is made from the
// same layout.

#ifndef SIM_ARENA_H
#define SIM_ARENA_H

#include <box3d/box3d.h>
#include <stdint.h>

enum {
    ARENA_BOARDWALK,
    ARENA_PROVING, // flat, empty and endless: for the tests
    ARENA_NEON_MILE,
    ARENA_DRYDOCK,
    ARENA_GLADEPORT,
    ARENA_COUNT,
};

typedef enum arena_shape {
    ARENA_BOX,      // half sizes
    ARENA_WEDGE,    // a ramp in that box: from the floor at -Z up to the top at +Z
    ARENA_CYLINDER, // upright: half[0] is the radius, half[1] half the height
} arena_shape;

typedef enum arena_surface {
    ARENA_SURFACE_WOOD,
    ARENA_SURFACE_CONCRETE,
    ARENA_SURFACE_METAL,
    ARENA_SURFACE_SAND,
    ARENA_SURFACE_COUNT,
} arena_surface;

typedef struct arena_piece {
    uint8_t shape;   // arena_shape
    uint8_t surface; // arena_surface
    float position[3];
    float rotation[4]; // x y z w
    float half[3];
} arena_piece;

typedef enum arena_prop_kind {
    ARENA_PROP_CRATE,
    ARENA_PROP_BARREL,
    ARENA_PROP_BALL,
    ARENA_PROP_BIN,
    ARENA_PROP_KINDS,
} arena_prop_kind;

typedef struct arena_prop_spec {
    uint8_t shape; // 0 box, 1 upright cylinder, 2 ball
    float half[3]; // as for a piece; a ball's radius is half[0]
    float density; // kg/m³
    float friction;
    float bounce;
} arena_prop_spec;

typedef struct arena_place {
    float position[3];
    float yaw; // radians, 0 faces +Z
} arena_place;

// Where something to pick up lies. `good`: a better one, in a place that costs you.
typedef struct arena_pickup {
    float position[3];
    bool good;
} arena_pickup;

typedef struct arena_prop {
    uint8_t kind;
    arena_place place;
} arena_prop;

// A tram on rails along X, in the middle (z = 0). See tram.h.
typedef struct arena_tram {
    float from, to; // where it comes in and goes out, or the other way round
    float half[3];
    float above;    // its floor over the ground
    float speed;    // m/s
    uint16_t every; // ticks from one to the next, 0: there is none
    uint16_t warn;  // ticks it is announced before its front comes in
} arena_tram;

// A crane that goes from mark to mark and drops what it finds there. See crane.h.
typedef struct arena_crane {
    int mark_count, drop_count;
    const float (*marks)[3]; // on the ground
    const float (*drops)[3]; // the ground, or whatever is under it
    float high;              // of its magnet, while it travels
} arena_crane;

// A storm that comes again and again, one way and then the other. See storm.h.
typedef struct arena_storm {
    float way[2];   // where the first one blows to: x and z, together 1 long
    float tower[3]; // what the lightning strikes when no car is high up
    uint16_t every; // ticks from one to the next, 0: there is none
    uint16_t warn;  // ticks it is announced before it blows
    uint16_t blows; // ticks
} arena_storm;

// A jump that the bots know.
typedef struct arena_leap {
    float edge[3], there[3]; // where the ground ends, and about where one lands
    float speed;             // m/s, at least
    float run;               // m, straight up to the edge
} arena_leap;

typedef struct arena_spec {
    const char *name;
    float fall;  // below this height a car is lost
    bool dry;    // and there is no water down there: it blows up
    bool mapped; // small enough for a map (nav.h), so bots can drive here
    int piece_count, prop_count, start_count, pickup_count;
    const arena_piece *pieces;
    const arena_prop *props;
    const arena_place *starts;
    const arena_pickup *pickups;
    int leap_count;
    const arena_leap *leaps;
    arena_tram tram;
    arena_crane crane;
    arena_storm storm;
} arena_spec;

const arena_spec *arena_get_spec(int arena);
const arena_prop_spec *arena_get_prop_spec(int kind);

// Makes the arena's solid shapes in `world`.
void arena_build(b3WorldId world, const arena_spec *arena);

b3Quat arena_yaw(float radians);

#endif // SIM_ARENA_H
