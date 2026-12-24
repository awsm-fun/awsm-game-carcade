// Written by tools/art/drydock.py. Change that, not this.

static const arena_piece DRYDOCK_PIECES[] = {
    // quay
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {1.0f, -7.0f, -29.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {83.0f, 7.0f, 31.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {1.0f, -7.0f, 56.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {83.0f, 7.0f, 8.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-64.0f, -7.0f, 25.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {18.0f, 7.0f, 23.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {77.0f, -7.0f, 25.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {7.0f, 7.0f, 23.0f}},
    // dock_floor
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {12.0f, -14.0f, 25.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {58.0f, 1.0f, 23.0f}},
    // low_road
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {12.0f, -9.0f, 5.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {58.0f, 5.0f, 3.25f}},
    // low_ramp
    {ARENA_WEDGE, ARENA_SURFACE_CONCRETE, {-36.0f, -2.0f, 5.25f}, {0.0f, -0.707107f, 0.0f, 0.707107f}, {3.25f, 2.0f, 10.0f}},
    {ARENA_WEDGE, ARENA_SURFACE_CONCRETE, {60.0f, -2.0f, 5.25f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {3.25f, 2.0f, 10.0f}},
    // low_road
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {12.0f, -9.0f, 44.75f}, {0.0f, 0.0f, 0.0f, 1.0f}, {58.0f, 5.0f, 3.25f}},
    // low_ramp
    {ARENA_WEDGE, ARENA_SURFACE_CONCRETE, {-36.0f, -2.0f, 44.75f}, {0.0f, -0.707107f, 0.0f, 0.707107f}, {3.25f, 2.0f, 10.0f}},
    {ARENA_WEDGE, ARENA_SURFACE_CONCRETE, {60.0f, -2.0f, 44.75f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {3.25f, 2.0f, 10.0f}},
    // edge
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {1.0f, -2.5f, -61.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {85.0f, 11.5f, 1.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {1.0f, -2.5f, 65.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {85.0f, 11.5f, 1.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-83.0f, -2.5f, 2.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 11.5f, 62.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {85.0f, -2.5f, 2.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 11.5f, 62.0f}},
    // sky
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {1.0f, 179.5f, -61.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {85.0f, 170.5f, 1.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {1.0f, 179.5f, 65.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {85.0f, 170.5f, 1.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-83.0f, 179.5f, 2.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 170.5f, 62.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {85.0f, 179.5f, 2.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 170.5f, 62.0f}},
    // kerb
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-46.3f, 0.45f, 12.75f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.45f, 4.25f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-46.3f, 0.45f, 37.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.45f, 4.25f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {70.3f, 0.45f, 12.75f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.45f, 4.25f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {70.3f, 0.45f, 37.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.45f, 4.25f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-36.0883f, -1.54126f, 8.25f}, {0.0696766f, 0.703666f, -0.0696766f, 0.703666f}, {0.25f, 0.45f, 10.198f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {60.0883f, -1.54126f, 8.25f}, {0.0696766f, -0.703666f, 0.0696766f, 0.703666f}, {0.25f, 0.45f, 10.198f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-9.0f, -3.55f, 8.25f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.45f, 5.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {12.0f, -3.55f, 8.25f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.45f, 4.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-32.0f, 0.45f, 2.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.45f, 11.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {5.5f, 0.45f, 2.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.45f, 17.5f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {49.5f, 0.45f, 2.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.45f, 17.5f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-36.0883f, -1.54126f, 41.75f}, {0.0696766f, 0.703666f, -0.0696766f, 0.703666f}, {0.25f, 0.45f, 10.198f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {60.0883f, -1.54126f, 41.75f}, {0.0696766f, -0.703666f, 0.0696766f, 0.703666f}, {0.25f, 0.45f, 10.198f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-9.0f, -3.55f, 41.75f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.45f, 5.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {12.0f, -3.55f, 41.75f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.45f, 4.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-32.0f, 0.45f, 48.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.45f, 11.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {5.5f, 0.45f, 48.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.45f, 17.5f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {49.5f, 0.45f, 48.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.45f, 17.5f}},
    // hull
    {ARENA_BOX, ARENA_SURFACE_METAL, {-19.0f, -3.8f, 25.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {15.0f, 10.2f, 9.5f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {34.0f, -3.8f, 25.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {26.0f, 10.2f, 9.5f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {2.0f, 3.7f, 25.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {6.0f, 2.7f, 9.5f}},
    // hold
    {ARENA_BOX, ARENA_SURFACE_METAL, {2.0f, -9.0f, 25.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {6.0f, 5.0f, 9.5f}},
    // scaffold
    {ARENA_BOX, ARENA_SURFACE_METAL, {2.0f, -4.25f, 12.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {6.0f, 0.25f, 3.5f}},
    // scaffold_rail
    {ARENA_BOX, ARENA_SURFACE_METAL, {-3.8f, -3.55f, 12.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.2f, 0.45f, 3.5f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {7.8f, -3.55f, 12.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.2f, 0.45f, 3.5f}},
    // scaffold
    {ARENA_BOX, ARENA_SURFACE_METAL, {2.0f, -4.25f, 38.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {6.0f, 0.25f, 3.5f}},
    // scaffold_rail
    {ARENA_BOX, ARENA_SURFACE_METAL, {-3.8f, -3.55f, 38.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.2f, 0.45f, 3.5f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {7.8f, -3.55f, 38.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.2f, 0.45f, 3.5f}},
    // tower
    {ARENA_BOX, ARENA_SURFACE_METAL, {47.0f, 11.4f, 25.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {7.0f, 5.0f, 5.0f}},
    // bulwark
    {ARENA_BOX, ARENA_SURFACE_METAL, {-21.0f, 6.85f, 15.7f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.2f, 0.45f, 12.0f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {11.9f, 6.85f, 15.7f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.2f, 0.45f, 11.9f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {43.6f, 6.85f, 15.7f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.2f, 0.45f, 12.4f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {-26.6f, 6.85f, 34.3f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.2f, 0.45f, 6.4f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {-2.4f, 6.85f, 34.3f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.2f, 0.45f, 10.4f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {37.0f, 6.85f, 34.3f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.2f, 0.45f, 19.0f}},
    // kicker
    {ARENA_WEDGE, ARENA_SURFACE_METAL, {-31.5f, 7.0f, 25.0f}, {0.0f, -0.707107f, 0.0f, 0.707107f}, {4.5f, 0.6f, 2.5f}},
    // gangway
    {ARENA_BOX, ARENA_SURFACE_METAL, {-32.9402f, 2.95725f, 60.0f}, {-0.0851251f, 0.701964f, 0.0851251f, 0.701964f}, {3.5f, 0.25f, 13.3881f}},
    // ramp_foot
    {ARENA_WEDGE, ARENA_SURFACE_METAL, {-39.75f, 1.525f, 60.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {3.4f, 1.525f, 6.25f}},
    // gangway
    {ARENA_BOX, ARENA_SURFACE_METAL, {-16.55f, 6.15f, 60.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {3.55f, 0.25f, 3.5f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {-16.5f, 6.15f, 45.55f}, {0.0f, 0.0f, 0.0f, 1.0f}, {3.5f, 0.25f, 11.05f}},
    // post
    {ARENA_BOX, ARENA_SURFACE_METAL, {-19.4f, 2.95f, 57.2f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.4f, 2.95f, 0.4f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {-13.6f, 2.95f, 57.2f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.4f, 2.95f, 0.4f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {-19.4f, 0.95f, 47.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.4f, 4.95f, 0.4f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {-13.6f, 0.95f, 47.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.4f, 4.95f, 0.4f}},
    // box_ramp
    {ARENA_WEDGE, ARENA_SURFACE_METAL, {-60.0f, 1.45f, -14.25f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {3.75f, 1.45f, 6.0f}},
    // stack
    {ARENA_BOX, ARENA_SURFACE_METAL, {-41.8f, 1.45f, -14.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {12.2f, 1.45f, 3.75f}},
    // plank
    {ARENA_BOX, ARENA_SURFACE_METAL, {-25.6f, 2.725f, -14.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {4.1f, 0.175f, 3.5f}},
    // stack
    {ARENA_BOX, ARENA_SURFACE_METAL, {-9.4f, 1.45f, -14.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {12.2f, 1.45f, 3.75f}},
    // box_ramp
    {ARENA_WEDGE, ARENA_SURFACE_METAL, {-3.2f, 4.35f, -14.25f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {3.75f, 1.45f, 6.0f}},
    // plank
    {ARENA_BOX, ARENA_SURFACE_METAL, {6.8f, 5.625f, -14.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {4.1f, 0.175f, 3.5f}},
    // stack
    {ARENA_BOX, ARENA_SURFACE_METAL, {23.0f, 2.9f, -14.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {12.2f, 2.9f, 3.75f}},
    // plank
    {ARENA_BOX, ARENA_SURFACE_METAL, {39.2f, 5.625f, -14.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {4.1f, 0.175f, 3.5f}},
    // stack
    {ARENA_BOX, ARENA_SURFACE_METAL, {44.6f, 2.9f, -14.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.4f, 2.9f, 3.75f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {52.0f, 1.45f, -14.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {6.0f, 1.45f, 3.75f}},
    // box_ramp
    {ARENA_WEDGE, ARENA_SURFACE_METAL, {52.0f, 4.35f, -14.25f}, {0.0f, -0.707107f, 0.0f, 0.707107f}, {3.75f, 1.45f, 6.0f}},
    {ARENA_WEDGE, ARENA_SURFACE_METAL, {64.0f, 1.45f, -14.25f}, {0.0f, -0.707107f, 0.0f, 0.707107f}, {3.75f, 1.45f, 6.0f}},
    // gangway
    {ARENA_BOX, ARENA_SURFACE_METAL, {27.5f, 5.85007f, 2.50572f}, {-0.0114481f, 0.0f, 0.0f, 0.999934f}, {3.5f, 0.25f, 13.1034f}},
    // post
    {ARENA_BOX, ARENA_SURFACE_METAL, {24.6f, 2.75f, 1.4f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.4f, 2.75f, 0.4f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {30.4f, 2.75f, 1.4f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.4f, 2.75f, 0.4f}},
    // box_ramp
    {ARENA_WEDGE, ARENA_SURFACE_METAL, {-46.0f, 1.45f, -29.75f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {3.75f, 1.45f, 6.0f}},
    // stack
    {ARENA_BOX, ARENA_SURFACE_METAL, {-27.8f, 1.45f, -29.75f}, {0.0f, 0.0f, 0.0f, 1.0f}, {12.2f, 1.45f, 3.75f}},
    // plank
    {ARENA_BOX, ARENA_SURFACE_METAL, {-11.6f, 2.725f, -29.75f}, {0.0f, 0.0f, 0.0f, 1.0f}, {4.1f, 0.175f, 3.5f}},
    // tunnel_roof
    {ARENA_BOX, ARENA_SURFACE_METAL, {4.6f, 2.775f, -29.75f}, {0.0f, 0.0f, 0.0f, 1.0f}, {12.2f, 0.125f, 3.75f}},
    // tunnel_wall
    {ARENA_BOX, ARENA_SURFACE_METAL, {4.6f, 1.325f, -33.35f}, {0.0f, 0.0f, 0.0f, 1.0f}, {12.2f, 1.325f, 0.15f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {4.6f, 1.325f, -26.15f}, {0.0f, 0.0f, 0.0f, 1.0f}, {12.2f, 1.325f, 0.15f}},
    // plank
    {ARENA_BOX, ARENA_SURFACE_METAL, {20.8f, 2.725f, -29.75f}, {0.0f, 0.0f, 0.0f, 1.0f}, {4.1f, 0.175f, 3.5f}},
    // stack
    {ARENA_BOX, ARENA_SURFACE_METAL, {37.0f, 1.45f, -29.75f}, {0.0f, 0.0f, 0.0f, 1.0f}, {12.2f, 1.45f, 3.75f}},
    // box_ramp
    {ARENA_WEDGE, ARENA_SURFACE_METAL, {55.2f, 1.45f, -29.75f}, {0.0f, -0.707107f, 0.0f, 0.707107f}, {3.75f, 1.45f, 6.0f}},
    // stack
    {ARENA_BOX, ARENA_SURFACE_METAL, {-53.9f, 4.35f, -45.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {6.1f, 4.35f, 3.75f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {6.1f, 5.8f, -45.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {6.1f, 5.8f, 3.75f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {64.1f, 4.35f, -45.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {6.1f, 4.35f, 3.75f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {-23.8f, 2.9f, -45.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {12.2f, 2.9f, 3.75f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {34.2f, 2.9f, -45.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {12.2f, 2.9f, 3.75f}},
    // gangway
    {ARENA_BOX, ARENA_SURFACE_METAL, {-28.0f, 4.20858f, -37.55f}, {-1.03573e-17f, 0.985591f, 0.169148f, 6.035e-17f}, {3.0f, 0.15f, 4.34885f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {38.0f, 4.20858f, -37.55f}, {-1.03573e-17f, 0.985591f, 0.169148f, 6.035e-17f}, {3.0f, 0.15f, 4.34885f}},
    // bank
    {ARENA_WEDGE, ARENA_SURFACE_CONCRETE, {80.5f, 1.5f, -30.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {12.0f, 1.5f, 3.5f}},
    {ARENA_WEDGE, ARENA_SURFACE_CONCRETE, {-78.5f, 1.5f, 30.0f}, {0.0f, -0.707107f, 0.0f, 0.707107f}, {12.0f, 1.5f, 3.5f}},
    // kicker
    {ARENA_WEDGE, ARENA_SURFACE_METAL, {-56.0f, 0.95f, 25.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {3.5f, 0.95f, 4.0f}},
    {ARENA_WEDGE, ARENA_SURFACE_METAL, {12.0f, 0.6f, 52.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {3.0f, 0.6f, 2.5f}},
    {ARENA_WEDGE, ARENA_SURFACE_METAL, {17.0f, 0.6f, 52.0f}, {0.0f, -0.707107f, 0.0f, 0.707107f}, {3.0f, 0.6f, 2.5f}},
    {ARENA_WEDGE, ARENA_SURFACE_METAL, {-29.0f, 0.6f, -55.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {3.0f, 0.6f, 2.5f}},
    {ARENA_WEDGE, ARENA_SURFACE_METAL, {-24.0f, 0.6f, -55.0f}, {0.0f, -0.707107f, 0.0f, 0.707107f}, {3.0f, 0.6f, 2.5f}},
};

static const arena_prop DRYDOCK_PROPS[] = {
    {ARENA_PROP_CRATE, {{-13.0f, 0.56f, -5.0f}, 0.0f}},
    {ARENA_PROP_CRATE, {{-11.7f, 0.56f, -4.8f}, 0.0f}},
    {ARENA_PROP_CRATE, {{-12.4f, 1.67f, -4.9f}, 0.0f}},
    {ARENA_PROP_CRATE, {{-12.8f, 0.56f, -3.6f}, 0.0f}},
    {ARENA_PROP_CRATE, {{16.0f, 0.56f, -39.0f}, 0.174533f}},
    {ARENA_PROP_CRATE, {{17.3f, 0.56f, -38.8f}, 0.436332f}},
    {ARENA_PROP_CRATE, {{16.6f, 1.67f, -38.9f}, 0.698132f}},
    {ARENA_PROP_CRATE, {{16.2f, 0.56f, -37.6f}, 0.261799f}},
    {ARENA_PROP_CRATE, {{39.0f, 0.56f, 55.0f}, 0.349066f}},
    {ARENA_PROP_CRATE, {{40.3f, 0.56f, 55.2f}, 0.872665f}},
    {ARENA_PROP_CRATE, {{39.6f, 1.67f, 55.1f}, 1.39626f}},
    {ARENA_PROP_CRATE, {{39.2f, 0.56f, 56.4f}, 0.523599f}},
    {ARENA_PROP_CRATE, {{-70.0f, 0.56f, 10.0f}, 0.523599f}},
    {ARENA_PROP_CRATE, {{-68.7f, 0.56f, 10.2f}, 1.309f}},
    {ARENA_PROP_CRATE, {{-69.4f, 1.67f, 10.1f}, 2.0944f}},
    {ARENA_PROP_CRATE, {{-69.8f, 0.56f, 11.4f}, 0.785398f}},
    {ARENA_PROP_CRATE, {{74.0f, 0.56f, 20.0f}, 0.698132f}},
    {ARENA_PROP_CRATE, {{75.3f, 0.56f, 20.2f}, 1.74533f}},
    {ARENA_PROP_CRATE, {{74.6f, 1.67f, 20.1f}, 2.79253f}},
    {ARENA_PROP_CRATE, {{74.2f, 0.56f, 21.4f}, 1.0472f}},
    {ARENA_PROP_CRATE, {{-52.0f, 0.56f, -22.0f}, 0.872665f}},
    {ARENA_PROP_CRATE, {{-50.7f, 0.56f, -21.8f}, 2.18166f}},
    {ARENA_PROP_CRATE, {{-51.4f, 1.67f, -21.9f}, 3.49066f}},
    {ARENA_PROP_CRATE, {{-51.8f, 0.56f, -20.6f}, 1.309f}},
    {ARENA_PROP_CRATE, {{60.0f, 0.56f, -36.0f}, 1.0472f}},
    {ARENA_PROP_CRATE, {{61.3f, 0.56f, -35.8f}, 2.61799f}},
    {ARENA_PROP_CRATE, {{60.6f, 1.67f, -35.9f}, 4.18879f}},
    {ARENA_PROP_CRATE, {{60.2f, 0.56f, -34.6f}, 1.5708f}},
    {ARENA_PROP_BARREL, {{12.0f, 6.96f, 27.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{12.9f, 6.96f, 27.3f}, 0.0f}},
    {ARENA_PROP_BARREL, {{12.3f, 6.96f, 27.95f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-10.0f, 6.96f, 21.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-9.1f, 6.96f, 21.3f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-9.7f, 6.96f, 21.95f}, 0.0f}},
    {ARENA_PROP_BARREL, {{30.0f, -3.44f, 4.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{30.9f, -3.44f, 4.3f}, 0.0f}},
    {ARENA_PROP_BARREL, {{30.3f, -3.44f, 4.95f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-14.0f, -3.44f, 46.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-13.1f, -3.44f, 46.3f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-13.7f, -3.44f, 46.95f}, 0.0f}},
    {ARENA_PROP_BARREL, {{30.0f, 3.46f, -31.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{30.9f, 3.46f, -30.7f}, 0.0f}},
    {ARENA_PROP_BARREL, {{30.3f, 3.46f, -30.05f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-44.0f, 3.46f, -13.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-43.1f, 3.46f, -12.7f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-43.7f, 3.46f, -12.05f}, 0.0f}},
    {ARENA_PROP_BARREL, {{74.0f, 0.56f, -50.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{74.9f, 0.56f, -49.7f}, 0.0f}},
    {ARENA_PROP_BARREL, {{74.3f, 0.56f, -49.05f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-72.0f, 0.56f, -44.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-71.1f, 0.56f, -43.7f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-71.7f, 0.56f, -43.05f}, 0.0f}},
    {ARENA_PROP_BARREL, {{64.0f, 0.56f, 60.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{64.9f, 0.56f, 60.3f}, 0.0f}},
    {ARENA_PROP_BARREL, {{64.3f, 0.56f, 60.95f}, 0.0f}},
};

static const arena_place DRYDOCK_STARTS[] = {
    {{-66.0f, 0.0f, -4.0f}, 1.5708f},
    {{77.0f, 0.0f, 8.0f}, 3.14159f},
    {{28.0f, 0.0f, -4.0f}, -1.5708f},
    {{2.0f, 0.0f, -37.5f}, 1.5708f},
    {{-72.0f, 0.0f, 12.0f}, 3.14159f},
    {{-36.0f, 0.0f, -37.5f}, 1.5708f},
    {{46.0f, 0.0f, -37.5f}, -1.5708f},
    {{24.0f, 0.0f, -22.0f}, -1.5708f},
};

static const arena_pickup DRYDOCK_PICKUPS[] = {
    {{-50.0f, 0.0f, -4.0f}, false},
    {{46.0f, 0.0f, -4.0f}, false},
    {{74.0f, 0.0f, -8.0f}, false},
    {{-34.0f, 0.0f, -22.0f}, false},
    {{40.0f, 0.0f, -22.0f}, false},
    {{-22.0f, 0.0f, -37.5f}, false},
    {{62.0f, 0.0f, -22.0f}, false},
    {{-70.0f, 0.0f, -30.0f}, false},
    {{-50.0f, 0.0f, -54.5f}, false},
    {{14.0f, 0.0f, -54.5f}, false},
    {{76.0f, 0.0f, 40.0f}, false},
    {{-74.0f, 0.0f, 40.0f}, false},
    {{16.0f, 0.0f, 60.0f}, false},
    {{56.0f, 0.0f, 52.0f}, false},
    {{4.0f, 0.0f, -29.75f}, false},
    {{-10.0f, 0.0f, -4.0f}, true},
    {{14.0f, 6.4f, 25.0f}, true},
    {{-24.0f, 5.8f, -45.25f}, true},
    {{2.0f, -4.0f, 25.0f}, true},
    {{57.0f, 6.4f, 25.0f}, true},
    {{20.0f, 5.8f, -14.25f}, true},
};

static const float DRYDOCK_MARKS[][3] = {
    {-10.0f, 0.0f, -4.0f},
    {14.0f, 6.4f, 25.0f},
    {20.0f, 0.0f, -37.5f},
    {36.0f, 0.0f, 53.0f},
    {66.0f, 0.0f, -4.0f},
    {62.0f, 0.0f, -22.0f},
    {-28.0f, 0.0f, -22.0f},
    {-50.0f, 0.0f, -4.0f},
};

static const float DRYDOCK_DROPS[][3] = {
    {-66.0f, 0.0f, -26.0f},
    {-40.5f, 0.0f, 25.0f},
    {0.0f, 0.0f, 53.0f},
    {-24.0f, 5.8f, -45.25f},
    {-24.0f, 6.4f, 25.0f},
    {65.0f, 0.0f, 25.0f},
    {-40.5f, 0.0f, 25.0f},
};
