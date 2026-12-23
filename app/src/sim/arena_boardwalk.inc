// Written by tools/art/boardwalk.py. Change that, not this.

static const arena_piece BOARDWALK_PIECES[] = {
    // promenade
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {0.0f, -0.6f, -57.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {62.0f, 0.6f, 15.0f}},
    // sea_wall
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {0.0f, -5.8f, -61.3f}, {0.0f, 0.0f, 0.0f, 1.0f}, {64.0f, 4.6f, 18.7f}},
    // shops
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {0.0f, 4.5f, -76.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {63.0f, 4.5f, 4.0f}},
    // end_wall
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-63.0f, 3.0f, -57.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 3.0f, 15.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {63.0f, 3.0f, -57.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 3.0f, 15.0f}},
    // bank
    {ARENA_WEDGE, ARENA_SURFACE_CONCRETE, {-58.5f, 1.6f, -58.0f}, {0.0f, -0.707107f, 0.0f, 0.707107f}, {14.0f, 1.6f, 3.5f}},
    {ARENA_WEDGE, ARENA_SURFACE_CONCRETE, {58.5f, 1.6f, -64.5f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {7.5f, 1.6f, 3.5f}},
    // hall_roof
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-20.0f, 4.7f, -58.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {14.0f, 0.3f, 8.0f}},
    // hall_wall
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-20.0f, 2.2f, -65.6f}, {0.0f, 0.0f, 0.0f, 1.0f}, {14.0f, 2.2f, 0.4f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-29.5f, 2.2f, -50.4f}, {0.0f, 0.0f, 0.0f, 1.0f}, {4.5f, 2.2f, 0.4f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-10.5f, 2.2f, -50.4f}, {0.0f, 0.0f, 0.0f, 1.0f}, {4.5f, 2.2f, 0.4f}},
    // hall_column
    {ARENA_CYLINDER, ARENA_SURFACE_METAL, {-24.5f, 2.2f, -50.5f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.5f, 2.2f, 0.5f}},
    {ARENA_CYLINDER, ARENA_SURFACE_METAL, {-15.5f, 2.2f, -50.5f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.5f, 2.2f, 0.5f}},
    // roof_ramp
    {ARENA_WEDGE, ARENA_SURFACE_WOOD, {2.35f, 2.5f, -62.0f}, {0.0f, -0.707107f, 0.0f, 0.707107f}, {3.5f, 2.5f, 8.65f}},
    // kicker
    {ARENA_WEDGE, ARENA_SURFACE_WOOD, {-31.5f, 5.6f, -58.0f}, {0.0f, -0.707107f, 0.0f, 0.707107f}, {4.0f, 0.6f, 2.0f}},
    // deck
    {ARENA_BOX, ARENA_SURFACE_WOOD, {0.0f, -0.6f, 8.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {40.0f, 0.6f, 50.0f}},
    // rail
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-39.7f, 0.55f, -35.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.2f, 0.55f, 5.0f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-39.7f, 0.55f, -2.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.2f, 0.55f, 6.0f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-39.7f, 0.55f, 19.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.2f, 0.55f, 5.0f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-39.7f, 0.55f, 50.5f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.2f, 0.55f, 6.5f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {39.7f, 0.55f, -32.5f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.2f, 0.55f, 8.5f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {39.7f, 0.55f, -1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.2f, 0.55f, 9.0f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {39.7f, 0.55f, 51.5f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.2f, 0.55f, 5.5f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-31.0f, 0.55f, 57.7f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.2f, 0.55f, 9.0f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {31.0f, 0.55f, 57.7f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.2f, 0.55f, 9.0f}},
    // wheel_foot
    {ARENA_BOX, ARENA_SURFACE_METAL, {-6.5f, 1.7f, -3.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.7f, 1.7f, 0.7f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {-6.5f, 1.7f, 11.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.7f, 1.7f, 0.7f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {6.5f, 1.7f, -3.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.7f, 1.7f, 0.7f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {6.5f, 1.7f, 11.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.7f, 1.7f, 0.7f}},
    // kicker
    {ARENA_WEDGE, ARENA_SURFACE_WOOD, {0.0f, 0.55f, -9.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {3.5f, 0.55f, 3.0f}},
    {ARENA_WEDGE, ARENA_SURFACE_WOOD, {0.0f, 0.55f, 17.0f}, {0.0f, 1.0f, 0.0f, 6.12323e-17f}, {3.5f, 0.55f, 3.0f}},
    // low_deck
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-51.0f, -3.6f, 8.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {11.0f, 0.4f, 34.0f}},
    // low_ramp
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-51.0f, -1.99223f, -34.0784f}, {0.0985376f, 0.0f, 0.0f, 0.995133f}, {7.0f, 0.4f, 8.15843f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-41.9546f, -1.98546f, 48.5894f}, {-0.0685289f, 0.413654f, 0.0312431f, 0.907314f}, {4.5f, 0.4f, 10.7189f}},
    {ARENA_WEDGE, ARENA_SURFACE_WOOD, {-43.5f, -1.6f, 4.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {4.0f, 1.6f, 3.5f}},
    // rail
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-61.7f, -2.65f, -10.5f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.2f, 0.55f, 15.5f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-61.7f, -2.65f, 27.5f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.2f, 0.55f, 14.5f}},
    // pilings
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-39.75f, -2.6f, 8.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 1.4f, 34.0f}},
    // rail
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-60.0f, 0.55f, -41.8f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.2f, 0.55f, 2.0f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-60.0f, -2.65f, -25.8f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.2f, 0.55f, 2.0f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-42.0f, 0.55f, -41.8f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.2f, 0.55f, 2.0f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-42.0f, -2.65f, -25.8f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.2f, 0.55f, 2.0f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-59.0f, -2.65f, 41.8f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.2f, 0.55f, 3.0f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-42.0f, -2.65f, 41.8f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.2f, 0.55f, 2.0f}},
    // shed
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-56.5f, -1.7f, -10.5f}, {0.0f, 0.0f, 0.0f, 1.0f}, {2.5f, 1.5f, 3.5f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-56.5f, -1.7f, 27.5f}, {0.0f, 0.0f, 0.0f, 1.0f}, {2.5f, 1.5f, 3.5f}},
    // coaster
    {ARENA_BOX, ARENA_SURFACE_WOOD, {51.0f, 3.21032f, -42.922f}, {-0.131119f, 0.0f, 0.0f, 0.991367f}, {3.75f, 0.3f, 13.4629f}},
    // coaster_foot
    {ARENA_WEDGE, ARENA_SURFACE_WOOD, {51.0f, 1.05f, -51.9f}, {0.0f, 0.0f, 0.0f, 1.0f}, {3.55f, 1.05f, 4.1f}},
    {ARENA_WEDGE, ARENA_SURFACE_WOOD, {-5.2f, 1.05f, 40.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {3.55f, 1.05f, 3.8f}},
    // coaster
    {ARENA_BOX, ARENA_SURFACE_WOOD, {51.0f, 6.7f, -19.1f}, {0.0f, 0.0f, 0.0f, 1.0f}, {3.75f, 0.3f, 11.1f}},
    // coaster_kicker
    {ARENA_BOX, ARENA_SURFACE_WOOD, {51.0f, 7.35477f, -4.5467f}, {-0.0891968f, 0.0f, 0.0f, 0.996014f}, {3.75f, 0.3f, 3.65821f}},
    // coaster
    {ARENA_BOX, ARENA_SURFACE_WOOD, {51.0f, 6.7f, 19.5f}, {0.0f, 0.0f, 0.0f, 1.0f}, {3.75f, 0.3f, 10.5f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {46.05f, 6.7f, 34.15f}, {0.0f, -0.382683f, 0.0f, 0.92388f}, {3.75f, 0.3f, 9.2631f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {28.5f, 6.7f, 40.0f}, {0.0f, -0.707107f, 0.0f, 0.707107f}, {3.75f, 0.3f, 13.5f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {3.18336f, 3.21181f, 40.0f}, {0.0992219f, -0.700111f, 0.0992219f, 0.700111f}, {3.75f, 0.3f, 12.596f}},
    // coaster_post
    {ARENA_CYLINDER, ARENA_SURFACE_WOOD, {30.0f, 3.2f, 36.9f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.3f, 3.2f, 0.3f}},
    {ARENA_CYLINDER, ARENA_SURFACE_WOOD, {30.0f, 3.2f, 43.1f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.3f, 3.2f, 0.3f}},
    {ARENA_CYLINDER, ARENA_SURFACE_WOOD, {17.0f, 3.2f, 36.9f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.3f, 3.2f, 0.3f}},
    {ARENA_CYLINDER, ARENA_SURFACE_WOOD, {17.0f, 3.2f, 43.1f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.3f, 3.2f, 0.3f}},
    // coaster_rail
    {ARENA_BOX, ARENA_SURFACE_METAL, {54.6f, 7.35f, -19.5f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.15f, 0.35f, 10.5f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {54.6f, 7.35f, 18.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.15f, 0.35f, 9.0f}},
    // carousel_floor
    {ARENA_CYLINDER, ARENA_SURFACE_WOOD, {-22.0f, 0.175f, 24.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {8.0f, 0.175f, 8.0f}},
    // carousel_core
    {ARENA_CYLINDER, ARENA_SURFACE_METAL, {-22.0f, 2.5f, 24.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {2.2f, 2.5f, 2.2f}},
    // stall
    {ARENA_BOX, ARENA_SURFACE_WOOD, {20.0f, 1.6f, -24.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {2.0f, 1.6f, 1.6f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-20.0f, 1.6f, -22.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {2.0f, 1.6f, 1.6f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {27.0f, 1.6f, 10.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {2.0f, 1.6f, 1.6f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-30.0f, 1.6f, -6.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {2.0f, 1.6f, 1.6f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {12.0f, 1.6f, 24.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {2.0f, 1.6f, 1.6f}},
    {ARENA_BOX, ARENA_SURFACE_WOOD, {-6.0f, 1.6f, -34.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {2.0f, 1.6f, 1.6f}},
    // bumper
    {ARENA_CYLINDER, ARENA_SURFACE_METAL, {24.0f, 0.9f, -6.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.6f, 0.9f, 1.6f}},
    {ARENA_CYLINDER, ARENA_SURFACE_METAL, {31.0f, 0.9f, -14.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.6f, 0.9f, 1.6f}},
    {ARENA_CYLINDER, ARENA_SURFACE_METAL, {17.0f, 0.9f, -12.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.6f, 0.9f, 1.6f}},
    // big_ramp
    {ARENA_WEDGE, ARENA_SURFACE_WOOD, {0.0f, 1.8f, 52.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {5.5f, 1.8f, 6.0f}},
    // barge
    {ARENA_BOX, ARENA_SURFACE_METAL, {0.0f, -5.4f, 91.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {13.0f, 5.0f, 13.0f}},
    // barge_rail
    {ARENA_BOX, ARENA_SURFACE_METAL, {-12.7f, 0.0f, 91.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.4f, 13.0f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {12.7f, 0.0f, 95.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.4f, 9.0f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {0.0f, 0.0f, 103.7f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.4f, 13.0f}},
    // gangway
    {ARENA_BOX, ARENA_SURFACE_METAL, {10.0f, -0.409969f, 68.2465f}, {0.00883617f, 0.0f, 0.0f, 0.999961f}, {2.3f, 0.2f, 10.7517f}},
    // kicker
    {ARENA_WEDGE, ARENA_SURFACE_WOOD, {-30.0f, 0.6f, -30.0f}, {0.0f, 1.0f, 0.0f, 6.12323e-17f}, {3.0f, 0.6f, 2.5f}},
    {ARENA_WEDGE, ARENA_SURFACE_WOOD, {33.0f, 0.65f, 26.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {3.0f, 0.65f, 2.5f}},
};

static const arena_prop BOARDWALK_PROPS[] = {
    {ARENA_PROP_CRATE, {{-12.0f, 0.56f, -28.0f}, 0.0f}},
    {ARENA_PROP_CRATE, {{-10.7f, 0.56f, -27.8f}, 0.0f}},
    {ARENA_PROP_CRATE, {{-11.4f, 1.67f, -27.9f}, 0.0f}},
    {ARENA_PROP_CRATE, {{-11.8f, 0.56f, -26.6f}, 0.0f}},
    {ARENA_PROP_CRATE, {{14.0f, 0.56f, -36.0f}, 0.174533f}},
    {ARENA_PROP_CRATE, {{15.3f, 0.56f, -35.8f}, 0.436332f}},
    {ARENA_PROP_CRATE, {{14.6f, 1.67f, -35.9f}, 0.698132f}},
    {ARENA_PROP_CRATE, {{14.2f, 0.56f, -34.6f}, 0.261799f}},
    {ARENA_PROP_CRATE, {{-33.0f, 0.56f, 12.0f}, 0.349066f}},
    {ARENA_PROP_CRATE, {{-31.7f, 0.56f, 12.2f}, 0.872665f}},
    {ARENA_PROP_CRATE, {{-32.4f, 1.67f, 12.1f}, 1.39626f}},
    {ARENA_PROP_CRATE, {{-32.8f, 0.56f, 13.4f}, 0.523599f}},
    {ARENA_PROP_CRATE, {{34.0f, 0.56f, -30.0f}, 0.523599f}},
    {ARENA_PROP_CRATE, {{35.3f, 0.56f, -29.8f}, 1.309f}},
    {ARENA_PROP_CRATE, {{34.6f, 1.67f, -29.9f}, 2.0944f}},
    {ARENA_PROP_CRATE, {{34.2f, 0.56f, -28.6f}, 0.785398f}},
    {ARENA_PROP_CRATE, {{8.0f, 0.56f, 34.0f}, 0.698132f}},
    {ARENA_PROP_CRATE, {{9.3f, 0.56f, 34.2f}, 1.74533f}},
    {ARENA_PROP_CRATE, {{8.6f, 1.67f, 34.1f}, 2.79253f}},
    {ARENA_PROP_CRATE, {{8.2f, 0.56f, 35.4f}, 1.0472f}},
    {ARENA_PROP_CRATE, {{-14.0f, 0.56f, 46.0f}, 0.872665f}},
    {ARENA_PROP_CRATE, {{-12.7f, 0.56f, 46.2f}, 2.18166f}},
    {ARENA_PROP_CRATE, {{-13.4f, 1.67f, 46.1f}, 3.49066f}},
    {ARENA_PROP_CRATE, {{-13.8f, 0.56f, 47.4f}, 1.309f}},
    {ARENA_PROP_CRATE, {{28.0f, 0.56f, 50.0f}, 1.0472f}},
    {ARENA_PROP_CRATE, {{29.3f, 0.56f, 50.2f}, 2.61799f}},
    {ARENA_PROP_CRATE, {{28.6f, 1.67f, 50.1f}, 4.18879f}},
    {ARENA_PROP_CRATE, {{28.2f, 0.56f, 51.4f}, 1.5708f}},
    {ARENA_PROP_BARREL, {{-56.0f, -2.64f, 10.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-55.1f, -2.64f, 10.3f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-55.7f, -2.64f, 10.95f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-46.0f, -2.64f, 34.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-45.1f, -2.64f, 34.3f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-45.7f, -2.64f, 34.95f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-46.0f, -2.64f, -18.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-45.1f, -2.64f, -17.7f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-45.7f, -2.64f, -17.05f}, 0.0f}},
    {ARENA_PROP_BARREL, {{20.0f, 0.56f, 2.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{20.9f, 0.56f, 2.3f}, 0.0f}},
    {ARENA_PROP_BARREL, {{20.3f, 0.56f, 2.95f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-8.0f, 0.56f, 14.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-7.1f, 0.56f, 14.3f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-7.7f, 0.56f, 14.95f}, 0.0f}},
    {ARENA_PROP_BARREL, {{36.0f, 0.56f, 14.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{36.9f, 0.56f, 14.3f}, 0.0f}},
    {ARENA_PROP_BARREL, {{36.3f, 0.56f, 14.95f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-37.0f, 0.56f, -36.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-36.1f, 0.56f, -35.7f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-36.7f, 0.56f, -35.05f}, 0.0f}},
    {ARENA_PROP_BARREL, {{26.0f, 0.56f, -38.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{26.9f, 0.56f, -37.7f}, 0.0f}},
    {ARENA_PROP_BARREL, {{26.3f, 0.56f, -37.05f}, 0.0f}},
    {ARENA_PROP_BALL, {{6.0f, 0.81f, -20.0f}, 0.0f}},
    {ARENA_PROP_BALL, {{-26.0f, 0.81f, 6.0f}, 0.0f}},
    {ARENA_PROP_BALL, {{10.0f, 0.81f, 8.0f}, 0.0f}},
    {ARENA_PROP_BALL, {{-16.0f, 0.81f, 34.0f}, 0.0f}},
    {ARENA_PROP_BALL, {{0.0f, 0.41f, 90.0f}, 0.0f}},
    {ARENA_PROP_BALL, {{4.0f, 0.41f, 94.0f}, 0.0f}},
    {ARENA_PROP_BIN, {{-20.0f, 0.51f, -44.0f}, 0.0f}},
    {ARENA_PROP_BIN, {{0.0f, 0.51f, -44.0f}, 0.0f}},
    {ARENA_PROP_BIN, {{20.0f, 0.51f, -44.0f}, 0.0f}},
    {ARENA_PROP_BIN, {{38.0f, 0.51f, -46.0f}, 0.0f}},
    {ARENA_PROP_BIN, {{-40.0f, 0.51f, -46.0f}, 0.0f}},
    {ARENA_PROP_BIN, {{14.0f, 0.51f, 16.0f}, 0.0f}},
    {ARENA_PROP_BIN, {{-16.0f, 0.51f, -8.0f}, 0.0f}},
    {ARENA_PROP_BIN, {{36.0f, 0.51f, 4.0f}, 0.0f}},
    {ARENA_PROP_BIN, {{-34.0f, 0.51f, 30.0f}, 0.0f}},
};

static const arena_place BOARDWALK_STARTS[] = {
    {{-14.0f, 0.0f, -12.0f}, 0.0872665f},
    {{14.0f, 0.0f, 18.0f}, -3.05433f},
    {{40.0f, 0.0f, -50.0f}, -1.5708f},
    {{-50.0f, -3.2f, 14.0f}, 0.0f},
    {{-46.0f, 0.0f, -52.0f}, 1.74533f},
    {{30.0f, 0.0f, 34.0f}, -2.53073f},
    {{-28.0f, 0.0f, 50.0f}, 2.44346f},
    {{0.0f, 0.0f, -47.0f}, 0.0f},
};

static const arena_pickup BOARDWALK_PICKUPS[] = {
    {{-14.0f, 0.0f, 0.0f}, false},
    {{14.0f, 0.0f, 8.0f}, false},
    {{-32.0f, 0.0f, -18.0f}, false},
    {{30.0f, 0.0f, -36.0f}, false},
    {{-10.0f, 0.0f, 40.0f}, false},
    {{32.0f, 0.0f, 42.0f}, false},
    {{-40.0f, 0.0f, -52.0f}, false},
    {{22.0f, 0.0f, -56.0f}, false},
    {{0.0f, 0.0f, -30.0f}, false},
    {{-51.0f, -3.2f, 22.0f}, false},
    {{-51.0f, -3.2f, -4.0f}, false},
    {{-20.0f, 5.0f, -58.0f}, true},
    {{-20.0f, 0.0f, -58.0f}, false},
    {{0.0f, 0.0f, 4.0f}, true},
    {{51.0f, 7.0f, -20.0f}, true},
    {{51.0f, 7.0f, 18.0f}, true},
    {{24.0f, 7.0f, 40.0f}, false},
    {{0.0f, -0.4f, 96.0f}, true},
    {{-6.0f, -0.4f, 86.0f}, false},
    {{-37.0f, 0.0f, 52.0f}, true},
};
