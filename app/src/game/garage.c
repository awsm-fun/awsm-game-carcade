// garage.c — see garage.h.

#include "game/garage.h"

#include <math.h>

#include "sim/arena.h"
#include "sim/drive.h"

// Ticks.
static constexpr int FIRST_TURN = 150; // less than once round: nobody should have to wait
static constexpr int TURN = 540;       // the whole round has to end before the first tram rings
static constexpr int GLIDE = 50;       // the camera, there and back
static constexpr int RETURN = 70;      // and then my car, if it drove away

static constexpr float AWAY = 6.0f;    // m: from here on it has driven away
static constexpr float BEHIND = 24.0f; // m, out of the picture: from there it comes back

// Where the turntable is in each arena, and from where the camera looks at it, rad: from the
// sun's side, with the town behind the car.
static const struct {
    b3Vec3 at;
    float from;
} PLACES[ARENA_COUNT] = {
    [ARENA_BOARDWALK] = {{-14.0f, 0.0f, -12.0f}, 1.35f},
    [ARENA_PROVING] = {{0.0f, 0.0f, 0.0f}, 1.35f},
    [ARENA_NEON_MILE] = {{-46.0f, 0.0f, 9.0f}, 1.57f},
    [ARENA_DRYDOCK] = {{-62.0f, 0.0f, 0.0f}, 0.45f},
    [ARENA_GLADEPORT] = {{-44.0f, 0.0f, -44.0f}, -2.32f},
};

// How each car shows its move. Metres and degrees, as my car sees them.
static const struct garage_show {
    float across, far; // the camera meanwhile: how far right of the turntable, and from how far
    int ticks;
    struct garage_rival {
        uint8_t kind;
        float ahead, left, turned; // nobody stands at 0, 0
    } rivals[SIM_CARS - 1];
} SHOWS[CAR_KINDS] = {
    [CAR_MARLIN] = {-0.6f, 16, 150, {{CAR_ZEST, 9.5f, 2, 90}}},
    [CAR_ZEST] = {-0.4f,
                  18,
                  160,
                  {{CAR_MARLIN, 9.9f, 3.4f, 165},
                   {CAR_RIPTIDE, 7.1f, 6.6f, 15},
                   {CAR_REPO, 5.6f, 2.8f, 330}}},
    [CAR_REPO] = {2, 19, 220, {{CAR_ZEST, 13.2f, 4.8f, 45}}},
    [CAR_COMET] = {-0.6f, 14, 210, {{0}}},
    [CAR_KAHUNA] = {-0.6f, 15.5f, 140, {{CAR_ZEST, 7.6f, 1.4f, 60}, {CAR_RIPTIDE, 6, 6.8f, 100}}},
    [CAR_RIPTIDE] = {-0.6f, 15.5f, 190, {{CAR_ZEST, 13, -7.5f, 90}}},
    [CAR_STRETCH] = {-0.4f, 17, 180, {{CAR_ZEST, 8.7f, 2.2f, 0}, {CAR_MARLIN, 7.3f, 6.2f, 15}}},
    [CAR_MULCH] = {-1.2f, 14, 140, {{CAR_ZEST, 5.2f, 0, 90}}},
};

// What my car does besides, from so many ticks after the button for the move.
static const struct {
    int from;
    sim_input does;
} DRIVES[CAR_KINDS][4] = {
    [CAR_MARLIN] = {{121, {.buttons = SIM_BUTTON_SPECIAL}}, {122, {0}}}, // and lets go
    [CAR_REPO] = {{1, {.drive = 80}},
                  {11, {.drive = 80, .steer = -127}},
                  {21, {.drive = 80, .steer = -127, .buttons = SIM_BUTTON_HANDBRAKE}},
                  {111, {.buttons = SIM_BUTTON_HANDBRAKE}}},
    [CAR_COMET] = {{1, {.drive = 127}}, {101, {.drive = -127}}, {141, {0}}},
};

static float smooth(float part) {
    part = clampf(part, 0.0f, 1.0f);
    return part * part * (3.0f - 2.0f * part);
}

static const struct garage_show *show_of(const game_state *game) {
    return &SHOWS[game->kind];
}

// How my car really stands: its nose to the right of the picture, and a little to the camera.
static float yaw_of(int arena) {
    return PLACES[arena].from + 1.13f;
}

static void begin(game_state *game, int arena) {
    const struct garage_show *show = show_of(game);
    const arena_spec *spec = arena_get_spec(arena);
    b3Vec3 at = PLACES[arena].at;
    float yaw = yaw_of(arena);
    sim_setup setup = {
        .arena = (uint8_t)arena, .cars = {(uint8_t)game->kind}, .seed = 1, .ready = true};
    arena_place places[SIM_CARS] = {{{at.x, at.y, at.z}, yaw}};
    for (int c = 1; c < SIM_CARS; ++c) {
        const struct garage_rival *rival = &show->rivals[c - 1];
        setup.cars[c] = rival->kind;
        if (rival->ahead == 0.0f && rival->left == 0.0f) {
            places[c] = spec->starts[c % spec->start_count];
            continue;
        }
        b3Vec3 to = b3RotateVector(arena_yaw(yaw), (b3Vec3){rival->left, 0.0f, rival->ahead});
        places[c] = (arena_place){{at.x + to.x, at.y, at.z + to.z},
                                  yaw + rival->turned * MATH3D_PI / 180.0f};
    }
    setup.places = places;
    sim_start(&setup);
    game->garage.tick = 0;
    game->garage.away = false;
}

void garage_start(game_state *game, int arena) {
    game->garage = (game_garage){.turn = FIRST_TURN};
    begin(game, arena);
}

sim_input garage_step(game_state *game) {
    const struct garage_show *show = show_of(game);
    game_garage *garage = &game->garage;
    garage->cut = false;
    garage->tick += 1;
    int since = garage->tick - garage->turn; // it stands
    int back = since - show->ticks;          // it was all
    if (back == 0) {
        garage->away =
            b3Distance(sim_get()->cars[game->me].position, PLACES[sim_get()->arena].at) > AWAY;
    }
    // Without the glide both pictures are cut together, and what is put back isn't seen.
    if (back > GLIDE + RETURN || (back >= 0 && game->shake <= 0.0f)) {
        garage->turn = TURN;
        begin(game, sim_get()->arena);
        garage->cut = true;
    } else if (back == GLIDE) {
        garage->cut = garage->away;
    }
    if (since == 0) {
        return (sim_input){.buttons = SIM_BUTTON_SPECIAL};
    }
    sim_input input = {0};
    for (int i = 0; i < 4 && back < 0; ++i) {
        if (DRIVES[game->kind][i].from > 0 && since >= DRIVES[game->kind][i].from) {
            input = DRIVES[game->kind][i].does;
        }
    }
    return input;
}

// How much of its way home my car still has before it, 1 .. 0.
static float way_home(const game_garage *garage, int back) {
    if (!garage->away) {
        return 1.0f - smooth((float)back / (float)(GLIDE + RETURN));
    }
    float left = 1.0f - clampf((float)(back - GLIDE) / (float)RETURN, 0.0f, 1.0f);
    return left * left;
}

sim_car garage_car(const game_state *game) {
    const struct garage_show *show = show_of(game);
    const game_garage *garage = &game->garage;
    sim_car car = sim_get()->cars[game->me];
    float yaw = yaw_of(sim_get()->arena);
    if (garage->tick < garage->turn) {
        float round = garage->turn == TURN ? 2.0f * MATH3D_PI : 1.6f;
        float part = smooth((float)garage->tick / (float)garage->turn);
        car.rotation = arena_yaw(yaw - round * (1.0f - part));
        return car;
    }
    int back = garage->tick - garage->turn - show->ticks;
    if (back <= 0 || (garage->away && back < GLIDE)) {
        return car;
    }
    // Back to its place, over the ground or, from far away, in from behind.
    b3Quat home = arena_yaw(yaw);
    b3Vec3 nose = b3RotateVector(home, b3Vec3_axisZ), at = PLACES[sim_get()->arena].at;
    b3Vec3 off = garage->away ? b3MulSV(-BEHIND, nose) : b3Sub(car.position, at);
    float left = way_home(garage, back);
    float rolls = (left - way_home(garage, back - 1)) * b3Dot(off, nose) * (float)SIM_HZ;
    car.position = b3MulAdd(at, left, off);
    car.rotation = garage->away ? home : b3NLerp(home, car.rotation, left);
    for (int w = 0; w < SIM_WHEELS; ++w) {
        car.wheels[w].spin = rolls / car_get_spec(car.kind)->wheel_radius;
    }
    return car;
}

// The car stands a little to the right, because the page writes on the left. For the move
// there is room on that side, for whoever it is done to.
void garage_camera(const game_state *game, view_camera *camera) {
    const struct garage_show *show = show_of(game);
    const game_garage *garage = &game->garage;
    int since = garage->tick - garage->turn;
    float there = smooth((float)(since + GLIDE) / (float)GLIDE) *
                  (1.0f - smooth((float)(since - show->ticks) / (float)GLIDE));
    if (game->shake <= 0.0f) { // less motion
        there = since >= 0 ? 1.0f : 0.0f;
    }
    // Every car fits, and a small one still looks small.
    float room = 0.5f + 0.5f * car_get_spec(game->kind)->half_length / 2.35f;
    float across = b3LerpFloat(-1.55f * room, show->across, there);
    float far = b3LerpFloat(7.6f * room, show->far, there);
    float from = PLACES[sim_get()->arena].from;
    b3Vec3 stands = PLACES[sim_get()->arena].at;
    vec3 back = {sinf(from), 0.0f, cosf(from)};
    vec3 at = {stands.x + across * back.z, stands.y, stands.z - across * back.x};
    *camera = camera_default();
    camera->eye = vec3_add(at, vec3_scale(back, far));
    camera->eye.y += 1.85f + 1.2f * there;
    camera->target = at;
    camera->target.y += 0.85f;
    camera->fov_y = 0.72f;
}
