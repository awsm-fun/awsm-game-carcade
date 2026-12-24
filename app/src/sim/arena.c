// arena.c — see arena.h.

#include "sim/arena.h"

#include "sim/sim.h"

#include "sim/arena_boardwalk.inc"
#include "sim/arena_drydock.inc"
#include "sim/arena_gladeport.inc"
#include "sim/arena_neon_mile.inc"

static const arena_piece PROVING_PIECES[] = {
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {0, -1, 0}, {0, 0, 0, 1}, {600, 1, 600}},
    // One ramp far off to the side, 3 m up over 12 m.
    {ARENA_WEDGE, ARENA_SURFACE_WOOD, {200, 1.5f, 0}, {0, 0, 0, 1}, {6, 1.5f, 6}},
    // And a wall.
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-200, 3, 0}, {0, 0, 0, 1}, {40, 3, 1}},
};
static const arena_place PROVING_STARTS[] = {
    {{0, 0, 0}, 0}, {{40, 0, 0}, 0}, {{80, 0, 0}, 0}, {{120, 0, 0}, 0}};

#define COUNT(list) ((int)(sizeof(list) / sizeof((list)[0])))

static const arena_spec ARENAS[ARENA_COUNT] = {
    [ARENA_BOARDWALK] =
        {
            .name = "Boardwalk",
            .fall = -9.0f,
            .pieces = BOARDWALK_PIECES,
            .piece_count = COUNT(BOARDWALK_PIECES),
            .props = BOARDWALK_PROPS,
            .prop_count = COUNT(BOARDWALK_PROPS),
            .starts = BOARDWALK_STARTS,
            .start_count = COUNT(BOARDWALK_STARTS),
            .pickups = BOARDWALK_PICKUPS,
            .pickup_count = COUNT(BOARDWALK_PICKUPS),
            .mapped = true,
        },
    [ARENA_PROVING] =
        {
            .name = "Proving ground",
            .fall = -9.0f,
            .pieces = PROVING_PIECES,
            .piece_count = COUNT(PROVING_PIECES),
            .starts = PROVING_STARTS,
            .start_count = COUNT(PROVING_STARTS),
        },
    [ARENA_NEON_MILE] =
        {
            .name = "Neon Mile",
            .fall = -6.0f,
            .pieces = NEON_MILE_PIECES,
            .piece_count = COUNT(NEON_MILE_PIECES),
            .props = NEON_MILE_PROPS,
            .prop_count = COUNT(NEON_MILE_PROPS),
            .starts = NEON_MILE_STARTS,
            .start_count = COUNT(NEON_MILE_STARTS),
            .pickups = NEON_MILE_PICKUPS,
            .pickup_count = COUNT(NEON_MILE_PICKUPS),
            .mapped = true,
            // Twice a minute, across in seven seconds.
            .tram = {.from = -74.0f,
                     .to = 88.0f,
                     .half = {12.0f, 1.65f, 1.25f},
                     .above = 0.15f,
                     .speed = 24.0f,
                     .every = 1800,
                     .warn = 240},
        },
    [ARENA_DRYDOCK] =
        {
            .name = "Drydock",
            .fall = -8.0f,
            .dry = true,
            .pieces = DRYDOCK_PIECES,
            .piece_count = COUNT(DRYDOCK_PIECES),
            .props = DRYDOCK_PROPS,
            .prop_count = COUNT(DRYDOCK_PROPS),
            .starts = DRYDOCK_STARTS,
            .start_count = COUNT(DRYDOCK_STARTS),
            .pickups = DRYDOCK_PICKUPS,
            .pickup_count = COUNT(DRYDOCK_PICKUPS),
            .mapped = true,
            .crane = {.marks = DRYDOCK_MARKS,
                      .mark_count = COUNT(DRYDOCK_MARKS),
                      .drops = DRYDOCK_DROPS,
                      .drop_count = COUNT(DRYDOCK_DROPS),
                      .high = 21.0f},
        },
    [ARENA_GLADEPORT] =
        {
            .name = "Gladeport",
            .fall = -4.0f,
            .pieces = GLADEPORT_PIECES,
            .piece_count = COUNT(GLADEPORT_PIECES),
            .props = GLADEPORT_PROPS,
            .prop_count = COUNT(GLADEPORT_PROPS),
            .starts = GLADEPORT_STARTS,
            .start_count = COUNT(GLADEPORT_STARTS),
            .pickups = GLADEPORT_PICKUPS,
            .pickup_count = COUNT(GLADEPORT_PICKUPS),
            .leaps = GLADEPORT_LEAPS,
            .leap_count = COUNT(GLADEPORT_LEAPS),
            .mapped = true,
            // Along the airliner's wings: with whoever jumps off the upper one, or against.
            .storm = {.way = {-0.342f, 0.940f},
                      .tower = {-72.5f, 21.0f, 9.0f},
                      .every = 2100,
                      .warn = 240,
                      .blows = 720},
        },
};

static_assert(COUNT(GLADEPORT_PROPS) <= SIM_PROPS, "too many loose things");
static_assert(COUNT(GLADEPORT_PICKUPS) <= SIM_PICKUPS, "too many pickups");
static_assert(COUNT(DRYDOCK_PROPS) <= SIM_PROPS, "too many loose things");
static_assert(COUNT(DRYDOCK_PICKUPS) <= SIM_PICKUPS, "too many pickups");
static_assert(COUNT(BOARDWALK_PROPS) <= SIM_PROPS, "too many loose things");
static_assert(COUNT(BOARDWALK_PICKUPS) <= SIM_PICKUPS, "too many pickups");
static_assert(COUNT(NEON_MILE_PROPS) <= SIM_PROPS, "too many loose things");
static_assert(COUNT(NEON_MILE_PICKUPS) <= SIM_PICKUPS, "too many pickups");

static const arena_prop_spec PROPS[ARENA_PROP_KINDS] = {
    [ARENA_PROP_CRATE] = {0, {0.55f, 0.55f, 0.55f}, 45.0f, 0.5f, 0.1f},
    [ARENA_PROP_BARREL] = {1, {0.38f, 0.55f, 0.38f}, 70.0f, 0.4f, 0.15f},
    [ARENA_PROP_BALL] = {2, {0.8f, 0.8f, 0.8f}, 6.0f, 0.5f, 0.75f},
    [ARENA_PROP_BIN] = {1, {0.3f, 0.5f, 0.3f}, 50.0f, 0.5f, 0.1f},
};

const arena_spec *arena_get_spec(int arena) {
    return &ARENAS[arena >= 0 && arena < ARENA_COUNT ? arena : 0];
}

const arena_prop_spec *arena_get_prop_spec(int kind) {
    return &PROPS[kind >= 0 && kind < ARENA_PROP_KINDS ? kind : 0];
}

b3Quat arena_yaw(float radians) {
    return b3MakeQuatFromAxisAngle(b3Vec3_axisY, radians);
}

static void add_piece(b3BodyId ground, const arena_piece *piece) {
    constexpr int ROUND_SIDES = 16;
    b3ShapeDef def = b3DefaultShapeDef();
    def.filter.categoryBits = SIM_CATEGORY_WORLD;
    def.baseMaterial.friction = 0.5f;
    def.baseMaterial.userMaterialId = piece->surface;
    b3Transform at = {
        .p = {piece->position[0], piece->position[1], piece->position[2]},
        .q = {{piece->rotation[0], piece->rotation[1], piece->rotation[2]}, piece->rotation[3]},
    };
    float x = piece->half[0], y = piece->half[1], z = piece->half[2];
    b3HullData *hull = nullptr;
    switch ((arena_shape)piece->shape) {
    case ARENA_BOX: {
        b3BoxHull box = b3MakeTransformedBoxHull(x, y, z, at);
        b3CreateHullShape(ground, &def, &box.base);
        return;
    }
    case ARENA_WEDGE: {
        b3Vec3 points[6] = {
            {-x, -y, -z}, {x, -y, -z}, {-x, -y, z}, {x, -y, z}, {-x, y, z}, {x, y, z},
        };
        hull = b3CreateHull(points, 6, 6);
        break;
    }
    case ARENA_CYLINDER:
        hull = b3CreateCylinder(2.0f * y, x, -y, ROUND_SIDES);
        break;
    }
    if (hull == nullptr) {
        return;
    }
    b3HullData *placed = b3CloneAndTransformHull(hull, at, (b3Vec3){1.0f, 1.0f, 1.0f});
    b3CreateHullShape(ground, &def, placed);
    b3DestroyHull(placed);
    b3DestroyHull(hull);
}

void arena_build(b3WorldId world, const arena_spec *arena) {
    // One body for all of it: a wheel's joint then lasts from one piece of
    // ground to the next.
    b3BodyDef def = b3DefaultBodyDef();
    b3BodyId ground = b3CreateBody(world, &def);
    for (int i = 0; i < arena->piece_count; ++i) {
        add_piece(ground, &arena->pieces[i]);
    }
}
