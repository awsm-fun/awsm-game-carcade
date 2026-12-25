// Written by tools/art/gladeport.py. Change that, not this.

static const arena_piece GLADEPORT_PIECES[] = {
    // ground
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-42.0f, -6.0f, -40.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {36.0f, 6.0f, 18.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {39.0f, -6.0f, -40.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {33.0f, 6.0f, 18.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-3.0f, -6.0f, -1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {75.0f, 6.0f, 21.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-65.5f, -6.0f, 29.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {12.5f, 6.0f, 9.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {61.0f, -6.0f, 29.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {11.0f, 6.0f, 9.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-3.0f, -6.0f, 48.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {75.0f, 6.0f, 10.0f}},
    // causeway
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-30.0f, -6.0f, 29.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {6.0f, 6.0f, 9.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {27.0f, -6.0f, 29.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {6.0f, 6.0f, 9.0f}},
    // edge
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-3.0f, -1.5f, -59.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {77.0f, 10.5f, 1.0f}},
    // sky
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-3.0f, 179.5f, -59.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {77.0f, 170.5f, 1.0f}},
    // edge
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-3.0f, -1.5f, 59.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {77.0f, 10.5f, 1.0f}},
    // sky
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-3.0f, 179.5f, 59.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {77.0f, 170.5f, 1.0f}},
    // edge
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-79.0f, -1.5f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 10.5f, 58.0f}},
    // sky
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-79.0f, 179.5f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 170.5f, 58.0f}},
    // edge
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {73.0f, -1.5f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 10.5f, 58.0f}},
    // sky
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {73.0f, 179.5f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 170.5f, 58.0f}},
    // kerb
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-44.5f, 0.45f, 38.3f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.45f, 8.5f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-1.5f, 0.45f, 38.3f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.45f, 22.5f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {41.5f, 0.45f, 38.3f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.45f, 8.5f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-44.5f, 0.45f, 19.7f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.45f, 8.5f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-16.0f, 0.45f, 19.7f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.45f, 8.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {41.5f, 0.45f, 19.7f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.45f, 8.5f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-53.0f, 0.45f, 29.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.45f, 9.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {50.0f, 0.45f, 29.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.45f, 9.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-36.0f, 0.45f, 22.75f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.45f, 2.75f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-36.0f, 0.45f, 35.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.45f, 2.75f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-24.0f, 0.45f, 22.75f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.45f, 2.75f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-24.0f, 0.45f, 35.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.45f, 2.75f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {21.0f, 0.45f, 22.75f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.45f, 2.75f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {21.0f, 0.45f, 35.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.45f, 2.75f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {33.0f, 0.45f, 22.75f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.45f, 2.75f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {33.0f, 0.45f, 35.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.45f, 2.75f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {0.0f, 0.45f, -22.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.25f, 0.45f, 6.0f}},
    // lip
    {ARENA_WEDGE, ARENA_SURFACE_CONCRETE, {-10.5f, 0.95f, -46.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {12.0f, 0.95f, 4.5f}},
    {ARENA_WEDGE, ARENA_SURFACE_CONCRETE, {10.5f, 0.95f, -46.0f}, {0.0f, -0.707107f, 0.0f, 0.707107f}, {12.0f, 0.95f, 4.5f}},
    // kerb
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-6.0f, 0.45f, -28.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.45f, 6.0f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {6.0f, 0.45f, -28.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.45f, 6.0f}},
    // bank
    {ARENA_WEDGE, ARENA_SURFACE_SAND, {68.0f, 1.6f, -44.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {10.0f, 1.6f, 4.0f}},
    {ARENA_WEDGE, ARENA_SURFACE_SAND, {-74.0f, 1.6f, -44.0f}, {0.0f, -0.707107f, 0.0f, 0.707107f}, {10.0f, 1.6f, 4.0f}},
    // mound
    {ARENA_BOX, ARENA_SURFACE_SAND, {-72.5f, 1.5f, -52.5f}, {0.0f, 0.92388f, 0.0f, 0.382683f}, {1.0f, 2.5f, 7.77817f}},
    {ARENA_BOX, ARENA_SURFACE_SAND, {66.5f, 1.5f, -52.5f}, {0.0f, -0.92388f, 0.0f, 0.382683f}, {1.0f, 2.5f, 7.77817f}},
    // body_roof
    {ARENA_BOX, ARENA_SURFACE_METAL, {13.7588f, 3.95f, 0.368081f}, {0.0f, 0.573576f, 0.0f, 0.819152f}, {4.1f, 0.25f, 12.0f}},
    // body_wall
    {ARENA_BOX, ARENA_SURFACE_METAL, {15.0926f, 1.85f, -3.29672f}, {0.0f, 0.573576f, 0.0f, 0.819152f}, {0.2f, 1.85f, 12.0f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {12.4249f, 1.85f, 4.03288f}, {0.0f, 0.573576f, 0.0f, 0.819152f}, {0.2f, 1.85f, 12.0f}},
    // body_roof
    {ARENA_BOX, ARENA_SURFACE_METAL, {-14.432f, 3.95f, -9.89252f}, {0.0f, 0.573576f, 0.0f, 0.819152f}, {4.1f, 0.25f, 10.0f}},
    // body_wall
    {ARENA_BOX, ARENA_SURFACE_METAL, {-13.0981f, 1.85f, -13.5573f}, {0.0f, 0.573576f, 0.0f, 0.819152f}, {0.2f, 1.85f, 10.0f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {-15.7659f, 1.85f, -6.22772f}, {0.0f, 0.573576f, 0.0f, 0.819152f}, {0.2f, 1.85f, 10.0f}},
    // fin
    {ARENA_BOX, ARENA_SURFACE_METAL, {-21.0099f, 9.2f, -12.2867f}, {0.0f, 0.573576f, 0.0f, 0.819152f}, {0.25f, 5.0f, 3.0f}},
    // tailplane
    {ARENA_BOX, ARENA_SURFACE_METAL, {-19.2395f, 3.95f, -18.6127f}, {0.0f, 0.984808f, 0.0f, 0.173648f}, {2.5f, 0.15f, 2.55f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {-23.7199f, 3.95f, -6.30269f}, {0.0f, -0.173648f, 0.0f, 0.984808f}, {2.5f, 0.15f, 2.55f}},
    // nose
    {ARENA_BOX, ARENA_SURFACE_METAL, {26.6435f, 5.70269f, 5.05773f}, {0.09775f, 0.569478f, -0.0684453f, 0.813299f}, {3.3f, 1.85f, 2.11009f}},
    // wing
    {ARENA_BOX, ARENA_SURFACE_METAL, {18.0156f, 1.88157f, -11.3274f}, {-0.118973f, -0.172376f, -0.0209782f, 0.977595f}, {4.5f, 0.225f, 8.75557f}},
    // wing_foot
    {ARENA_WEDGE, ARENA_SURFACE_METAL, {19.2311f, 1.22029f, -14.667f}, {0.0f, -0.173648f, 0.0f, 0.984808f}, {4.4f, 1.22029f, 5.0f}},
    // wing
    {ARENA_BOX, ARENA_SURFACE_METAL, {9.12641f, 5.87937f, 13.0954f}, {-0.0970406f, -0.172803f, -0.0171109f, 0.980015f}, {4.5f, 0.225f, 9.68814f}},
    // engine
    {ARENA_CYLINDER, ARENA_SURFACE_METAL, {9.65453f, 2.5f, 11.6444f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.1f, 2.5f, 1.1f}},
    // hangar_roof
    {ARENA_BOX, ARENA_SURFACE_METAL, {-7.0f, 4.75f, 50.5f}, {0.0f, 0.0f, 0.0f, 1.0f}, {19.0f, 0.25f, 7.5f}},
    // hangar_wall
    {ARENA_BOX, ARENA_SURFACE_METAL, {-19.0f, 2.25f, 43.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {7.0f, 2.25f, 0.25f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {4.5f, 2.25f, 43.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {7.5f, 2.25f, 0.25f}},
    // parapet
    {ARENA_BOX, ARENA_SURFACE_METAL, {-7.0f, 5.35f, 43.2f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {0.2f, 0.35f, 19.0f}},
    // hangar_bank
    {ARENA_WEDGE, ARENA_SURFACE_METAL, {-7.0f, 6.3f, 55.5f}, {0.0f, 0.0f, 0.0f, 1.0f}, {19.0f, 1.3f, 2.5f}},
    // gangway
    {ARENA_BOX, ARENA_SURFACE_METAL, {-35.8897f, 2.25739f, 51.0f}, {0.0859857f, -0.701859f, 0.0859857f, 0.701859f}, {4.5f, 0.25f, 10.3563f}},
    // gangway_foot
    {ARENA_WEDGE, ARENA_SURFACE_METAL, {-41.0f, 1.225f, 51.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {4.4f, 1.225f, 5.0f}},
    // terminal
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-64.0f, 2.0f, -10.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {8.0f, 2.0f, 5.75f}},
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-64.0f, 2.0f, 9.25f}, {0.0f, 0.0f, 0.0f, 1.0f}, {8.0f, 2.0f, 4.75f}},
    // terminal_roof
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {-64.0f, 4.25f, -1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {8.0f, 0.25f, 15.0f}},
    // ramp
    {ARENA_WEDGE, ARENA_SURFACE_CONCRETE, {-64.0f, 2.25f, -26.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {4.5f, 2.25f, 10.0f}},
    {ARENA_WEDGE, ARENA_SURFACE_CONCRETE, {-64.0f, 2.25f, 24.0f}, {0.0f, 1.0f, 0.0f, 6.12323e-17f}, {4.5f, 2.25f, 10.0f}},
    // gangway
    {ARENA_BOX, ARENA_SURFACE_METAL, {-48.05f, 4.25f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {8.05f, 0.25f, 3.2f}},
    // post
    {ARENA_BOX, ARENA_SURFACE_METAL, {-48.0f, 2.0f, -2.6f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.4f, 2.0f, 0.4f}},
    {ARENA_BOX, ARENA_SURFACE_METAL, {-48.0f, 2.0f, 2.6f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.4f, 2.0f, 0.4f}},
    // gangway
    {ARENA_BOX, ARENA_SURFACE_METAL, {-31.1103f, 2.00739f, -1.04083e-17f}, {0.0859403f, 0.701865f, -0.0859403f, 0.701865f}, {3.2f, 0.25f, 9.3255f}},
    // gangway_foot
    {ARENA_WEDGE, ARENA_SURFACE_METAL, {-26.5f, 1.10378f, 0.0f}, {0.0f, -0.707107f, 0.0f, 0.707107f}, {3.1f, 1.10378f, 4.5f}},
    // tower
    {ARENA_CYLINDER, ARENA_SURFACE_CONCRETE, {-68.5f, 12.75f, 9.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {2.4f, 8.25f, 2.4f}},
    // hill
    {ARENA_WEDGE, ARENA_SURFACE_SAND, {44.1189f, 1.2f, -17.1683f}, {0.0f, 0.173648f, 0.0f, 0.984808f}, {6.0f, 1.2f, 4.0f}},
    {ARENA_WEDGE, ARENA_SURFACE_SAND, {47.8811f, 1.2f, -6.83169f}, {0.0f, 0.984808f, 0.0f, -0.173648f}, {6.0f, 1.2f, 4.0f}},
    {ARENA_BOX, ARENA_SURFACE_SAND, {46.0f, 1.2f, -12.0f}, {0.0f, 0.173648f, 0.0f, 0.984808f}, {6.0f, 1.2f, 1.5f}},
    {ARENA_WEDGE, ARENA_SURFACE_SAND, {66.0f, 1.2f, -3.5f}, {0.0f, 0.0f, 0.0f, 1.0f}, {6.0f, 1.2f, 4.0f}},
    {ARENA_WEDGE, ARENA_SURFACE_SAND, {66.0f, 1.2f, 7.5f}, {0.0f, 1.0f, 0.0f, 6.12323e-17f}, {6.0f, 1.2f, 4.0f}},
    {ARENA_BOX, ARENA_SURFACE_SAND, {66.0f, 1.2f, 2.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {6.0f, 1.2f, 1.5f}},
    // tank
    {ARENA_CYLINDER, ARENA_SURFACE_METAL, {-72.0f, 3.0f, 52.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {6.0f, 3.0f, 6.0f}},
    {ARENA_CYLINDER, ARENA_SURFACE_METAL, {25.0f, 3.0f, 50.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {3.5f, 3.0f, 3.5f}},
    // pad
    {ARENA_BOX, ARENA_SURFACE_CONCRETE, {64.5f, 1.5f, 51.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {7.5f, 1.5f, 7.0f}},
    // ramp
    {ARENA_WEDGE, ARENA_SURFACE_CONCRETE, {51.0f, 1.5f, 52.0f}, {0.0f, 0.707107f, 0.0f, 0.707107f}, {4.5f, 1.5f, 6.0f}},
    {ARENA_WEDGE, ARENA_SURFACE_CONCRETE, {65.0f, 1.5f, 38.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {4.5f, 1.5f, 6.0f}},
};

static const arena_prop GLADEPORT_PROPS[] = {
    {ARENA_PROP_CRATE, {{-46.0f, 0.56f, -14.0f}, 0.0f}},
    {ARENA_PROP_CRATE, {{-44.7f, 0.56f, -13.8f}, 0.0f}},
    {ARENA_PROP_CRATE, {{-45.4f, 1.67f, -13.9f}, 0.0f}},
    {ARENA_PROP_CRATE, {{-45.8f, 0.56f, -12.6f}, 0.0f}},
    {ARENA_PROP_CRATE, {{34.0f, 0.56f, 2.0f}, 0.174533f}},
    {ARENA_PROP_CRATE, {{35.3f, 0.56f, 2.2f}, 0.436332f}},
    {ARENA_PROP_CRATE, {{34.6f, 1.67f, 2.1f}, 0.698132f}},
    {ARENA_PROP_CRATE, {{34.2f, 0.56f, 3.4f}, 0.261799f}},
    {ARENA_PROP_CRATE, {{-18.0f, 0.56f, 8.0f}, 0.349066f}},
    {ARENA_PROP_CRATE, {{-16.7f, 0.56f, 8.2f}, 0.872665f}},
    {ARENA_PROP_CRATE, {{-17.4f, 1.67f, 8.1f}, 1.39626f}},
    {ARENA_PROP_CRATE, {{-17.8f, 0.56f, 9.4f}, 0.523599f}},
    {ARENA_PROP_CRATE, {{42.0f, 0.56f, -28.0f}, 0.523599f}},
    {ARENA_PROP_CRATE, {{43.3f, 0.56f, -27.8f}, 1.309f}},
    {ARENA_PROP_CRATE, {{42.6f, 1.67f, -27.9f}, 2.0944f}},
    {ARENA_PROP_CRATE, {{42.2f, 0.56f, -26.6f}, 0.785398f}},
    {ARENA_PROP_CRATE, {{-22.0f, 0.56f, -46.0f}, 0.698132f}},
    {ARENA_PROP_CRATE, {{-20.7f, 0.56f, -45.8f}, 1.74533f}},
    {ARENA_PROP_CRATE, {{-21.4f, 1.67f, -45.9f}, 2.79253f}},
    {ARENA_PROP_CRATE, {{-21.8f, 0.56f, -44.6f}, 1.0472f}},
    {ARENA_PROP_CRATE, {{-48.0f, 0.56f, 44.0f}, 0.872665f}},
    {ARENA_PROP_CRATE, {{-46.7f, 0.56f, 44.2f}, 2.18166f}},
    {ARENA_PROP_CRATE, {{-47.4f, 1.67f, 44.1f}, 3.49066f}},
    {ARENA_PROP_CRATE, {{-47.8f, 0.56f, 45.4f}, 1.309f}},
    {ARENA_PROP_CRATE, {{54.0f, 0.56f, 14.0f}, 1.0472f}},
    {ARENA_PROP_CRATE, {{55.3f, 0.56f, 14.2f}, 2.61799f}},
    {ARENA_PROP_CRATE, {{54.6f, 1.67f, 14.1f}, 4.18879f}},
    {ARENA_PROP_CRATE, {{54.2f, 0.56f, 15.4f}, 1.5708f}},
    {ARENA_PROP_CRATE, {{18.0f, 0.56f, 41.0f}, 1.22173f}},
    {ARENA_PROP_CRATE, {{19.3f, 0.56f, 41.2f}, 3.05433f}},
    {ARENA_PROP_CRATE, {{18.6f, 1.67f, 41.1f}, 4.88692f}},
    {ARENA_PROP_CRATE, {{18.2f, 0.56f, 42.4f}, 1.8326f}},
    {ARENA_PROP_BARREL, {{-66.0f, 5.06f, -8.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-65.1f, 5.06f, -7.7f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-65.7f, 5.06f, -7.05f}, 0.0f}},
    {ARENA_PROP_BARREL, {{8.0f, 5.56f, 51.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{8.9f, 5.56f, 51.3f}, 0.0f}},
    {ARENA_PROP_BARREL, {{8.3f, 5.56f, 51.95f}, 0.0f}},
    {ARENA_PROP_BARREL, {{69.0f, 3.56f, 55.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{69.9f, 3.56f, 55.3f}, 0.0f}},
    {ARENA_PROP_BARREL, {{69.3f, 3.56f, 55.95f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-75.0f, 0.56f, 20.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-74.1f, 0.56f, 20.3f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-74.7f, 0.56f, 20.95f}, 0.0f}},
    {ARENA_PROP_BARREL, {{40.0f, 0.56f, 14.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{40.9f, 0.56f, 14.3f}, 0.0f}},
    {ARENA_PROP_BARREL, {{40.3f, 0.56f, 14.95f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-40.0f, 0.56f, -54.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-39.1f, 0.56f, -53.7f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-39.7f, 0.56f, -53.05f}, 0.0f}},
    {ARENA_PROP_BARREL, {{58.0f, 0.56f, -54.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{58.9f, 0.56f, -53.7f}, 0.0f}},
    {ARENA_PROP_BARREL, {{58.3f, 0.56f, -53.05f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-20.0f, 0.56f, -28.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-19.1f, 0.56f, -27.7f}, 0.0f}},
    {ARENA_PROP_BARREL, {{-19.7f, 0.56f, -27.05f}, 0.0f}},
    {ARENA_PROP_BARREL, {{68.0f, 0.56f, -18.0f}, 0.0f}},
    {ARENA_PROP_BARREL, {{68.9f, 0.56f, -17.7f}, 0.0f}},
    {ARENA_PROP_BARREL, {{68.3f, 0.56f, -17.05f}, 0.0f}},
};

static const arena_place GLADEPORT_STARTS[] = {
    {{-66.0f, 0.0f, -45.0f}, 1.5708f},
    {{30.0f, 0.0f, -45.0f}, -0.349066f},
    {{56.0f, 0.0f, 32.0f}, 3.14159f},
    {{-56.0f, 0.0f, 41.0f}, 1.5708f},
    {{-44.0f, 0.0f, -20.0f}, 1.5708f},
    {{34.0f, 0.0f, 41.0f}, -1.5708f},
    {{51.0f, 0.0f, 6.0f}, -1.5708f},
    {{-50.0f, 0.0f, 14.0f}, 1.5708f},
};

static const arena_pickup GLADEPORT_PICKUPS[] = {
    {{-54.0f, 0.0f, -35.5f}, false},
    {{-20.0f, 0.0f, -36.0f}, false},
    {{24.0f, 0.0f, -45.0f}, false},
    {{56.0f, 0.0f, -45.0f}, false},
    {{-75.0f, 0.0f, 0.0f}, false},
    {{-44.0f, 0.0f, 10.0f}, false},
    {{-30.0f, 0.0f, 29.0f}, false},
    {{27.0f, 0.0f, 29.0f}, false},
    {{40.0f, 0.0f, 2.0f}, false},
    {{68.0f, 0.0f, -14.0f}, false},
    {{56.0f, 0.0f, 38.0f}, false},
    {{-66.0f, 0.0f, 42.0f}, false},
    {{-36.0f, 0.0f, 42.0f}, false},
    {{32.0f, 0.0f, 42.0f}, false},
    {{58.0f, 0.0f, 18.0f}, false},
    {{0.0f, 0.0f, -14.0f}, false},
    {{15.6382f, 0.0f, 1.05212f}, false},
    {{-7.0f, 0.0f, 52.0f}, false},
    {{-7.0f, 5.0f, 48.0f}, true},
    {{7.94443f, 6.79365f, 16.3429f}, true},
    {{-64.0f, 4.5f, 0.0f}, true},
    {{65.0f, 3.0f, 51.0f}, true},
};

static const arena_leap GLADEPORT_LEAPS[] = {
    {{6.0f, 1.9f, -44.0f}, {-18.0f, 0.0f, -44.0f}, 21.0f, 60.0f},
    {{-6.0f, 1.9f, -44.0f}, {18.0f, 0.0f, -44.0f}, 21.0f, 60.0f},
    {{5.89231f, 8.0f, 21.981f}, {-3.34224f, 5.0f, 47.3527f}, 21.0f, 68.0f},
};
