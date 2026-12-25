#include "game/bits.h"

#include <math.h>

#include "game/hud.h"
#include "game/view.h"
#include "sim/sim.h"

constexpr float STEP = 1.0f / (float)SIM_HZ;
constexpr int LIES = 420;     // steps, from when it comes off
constexpr int SINKS = 40;     // of those, the last: into the ground
constexpr float FALLS = 9.8f; // m/s²
constexpr float KEEPS = 0.42f;
constexpr float RESTS = 1.1f;    // m/s: slower than that after a bounce, and it stays
constexpr float HEARD = 1.0f;    // m/s: a bounce slower than that makes no sound
constexpr float FLAT = 0.05f;    // m, a panel or a bumper: from its middle to its edge
constexpr float SETTLES = 0.25f; // a step, of the way that is left to how it lies

enum { PANEL, BUMPER, WHEEL, PIECES }; // in the order of GAME_SOUND_OF_PANEL and the next

static const char *const PANEL_NODES[SIM_CARS] = {"bit_panel_1", "bit_panel_2", "bit_panel_3",
                                                  "bit_panel_4"};

// -1 .. 1, a different one for each `which`. Drawing needs no better chance than this.
static float scatter(uint32_t seed, uint32_t which) {
    uint32_t x = (seed * 747796405u + which * 2891336453u) ^ 0x9e3779b9u;
    x = (x ^ (x >> 16)) * 0x45d9f3bu;
    x = (x ^ (x >> 16)) * 0x45d9f3bu;
    return (float)((x >> 8) & 0xffff) / 32767.5f - 1.0f;
}

static uint32_t slot_of(int index) {
    return (uint32_t)(SLOT_BITS + index);
}

void bits_burst(runtime_state *runtime, game_state *game, int car, int count) {
    const sim_match *match = sim_get();
    const sim_car *from = &match->cars[car];
    for (int i = 0; i < count; ++i) {
        int index = game->next_bit;
        game->next_bit = (index + 1) % GAME_BITS;
        uint32_t seed = match->tick * 31u + (uint32_t)(car * 7 + index);
        b3Vec3 out = {scatter(seed, 0), 0.35f + 0.3f * scatter(seed, 1), 1.6f * scatter(seed, 2)};
        b3Vec3 at = b3Add(from->position, b3RotateVector(from->rotation, out));
        b3Vec3 way = b3RotateVector(from->rotation, (b3Vec3){out.x, 0.0f, 0.6f * out.z});
        float hard = 4.0f + 1.5f * scatter(seed, 3);
        game->bits[index] = (game_bit){
            .left = (uint16_t)(LIES + (int)(60.0f * scatter(seed, 4))),
            .position = {at.x, at.y + 0.4f, at.z},
            // It leaves with a part of the car's own speed.
            .velocity = {way.x * hard + 0.6f * from->velocity.x,
                         5.5f + 1.8f * scatter(seed, 5) + 0.3f * fmaxf(from->velocity.y, 0.0f),
                         way.z * hard + 0.6f * from->velocity.z},
            .axis = vec3_normalize((vec3){scatter(seed, 6), 0.4f, scatter(seed, 7) + 0.01f}),
            .spin = 9.0f + 5.0f * scatter(seed, 8),
            .rotation = quat_identity(),
        };
        int piece = i % PIECES;
        const car_spec *spec = car_get_spec(from->kind);
        game->bits[index].round = piece == WHEEL;
        game->bits[index].made_of = (uint8_t)(GAME_SOUND_OF_PANEL + piece);
        game->bits[index].reach = piece == WHEEL ? spec->wheel_radius : FLAT;
        game->bits[index].half_thick = piece == WHEEL ? 0.5f * spec->wheel_width : 0.0f;
        const char *node = piece == PANEL    ? PANEL_NODES[car]
                           : piece == BUMPER ? "bit_bumper"
                                             : view_wheel_node(from->kind);
        runtime_spawn_node(runtime, slot_of(index), node, game->bits[index].position,
                           game->bits[index].rotation);
    }
}

// It comes to lie on ground that faces `up`, turned as it came.
static void lie_down(game_bit *bit, vec3 ground, vec3 up) {
    vec3 front = quat_rotate(bit->rotation, (vec3){0.0f, 0.0f, 1.0f});
    quat turned = quat_from_axis_angle((vec3){0.0f, 1.0f, 0.0f}, atan2f(front.x, front.z));
    if (bit->round) {
        // On the side that is nearer. Its axle is its own x.
        float over = quat_rotate(bit->rotation, (vec3){1.0f, 0.0f, 0.0f}).y < 0.0f ? -1.0f : 1.0f;
        quat side = quat_from_axis_angle((vec3){0.0f, 0.0f, 1.0f}, over * 0.5f * MATH3D_PI);
        turned = quat_mul(turned, side);
    }
    // As steep as the ground is there.
    quat slope = quat_normalize((quat){up.z, 0.0f, -up.x, 1.0f + up.y});
    bit->lies = quat_mul(slope, turned);
    bit->bed = vec3_add(ground, vec3_scale(up, bit->half_thick));
    bit->rests = true;
}

// Lying: it tips over the last bit of the way.
static void settle(game_bit *bit) {
    quat a = bit->rotation, b = bit->lies;
    float same = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0.0f ? -1.0f : 1.0f;
    float to = SETTLES * same, from = 1.0f - SETTLES;
    bit->rotation = quat_normalize((quat){from * a.x + to * b.x, from * a.y + to * b.y,
                                          from * a.z + to * b.z, from * a.w + to * b.w});
    bit->position = vec3_add(bit->position, vec3_scale(vec3_sub(bit->bed, bit->position), SETTLES));
}

// Flies for one step, and bounces off what is in its way. Returns how fast it hit that, m/s.
static float fly(game_bit *bit) {
    vec3 step = vec3_scale(bit->velocity, STEP);
    float fraction = 1.0f;
    b3Vec3 normal;
    b3Vec3 from = {bit->position.x, bit->position.y, bit->position.z};
    vec3 ahead = vec3_add(step, vec3_scale(vec3_normalize(bit->velocity), bit->reach));
    if (!sim_look(from, (b3Vec3){ahead.x, ahead.y, ahead.z}, &fraction, &normal)) {
        bit->position = vec3_add(bit->position, step);
        bit->velocity.y -= FALLS * STEP;
        quat turn = quat_from_axis_angle(bit->axis, bit->spin * STEP);
        bit->rotation = quat_normalize(quat_mul(turn, bit->rotation));
        return 0.0f;
    }
    vec3 up = {normal.x, normal.y, normal.z};
    float into = vec3_dot(bit->velocity, up);
    vec3 along = vec3_sub(bit->velocity, vec3_scale(up, into));
    bit->velocity = vec3_add(vec3_scale(along, 0.7f), vec3_scale(up, -KEEPS * into));
    bit->spin *= -0.6f;
    if (up.y > 0.6f && vec3_length(bit->velocity) < RESTS) {
        lie_down(bit, vec3_add(bit->position, vec3_scale(ahead, fraction)), up);
    }
    return -into;
}

void bits_step(runtime_state *runtime, game_state *game) {
    float under = arena_get_spec(sim_get()->arena)->fall;
    for (int i = 0; i < GAME_BITS; ++i) {
        game_bit *bit = &game->bits[i];
        if (bit->left == 0) {
            continue;
        }
        bit->left -= 1;
        if (bit->left == 0 || bit->position.y < under) {
            bit->left = 0;
            runtime_release_slot(runtime, slot_of(i));
            continue;
        }
        if (bit->rests) {
            settle(bit);
        } else {
            float hit = fly(bit);
            if (hit > HEARD) {
                hud_send_bounce(runtime, bit, hit);
            }
        }
        if (bit->left < SINKS) {
            bit->bed.y -= 0.4f * STEP;
            bit->position.y -= 0.4f * STEP;
        }
        runtime_set_pose(runtime, slot_of(i), bit->position, bit->rotation, false);
    }
}

void bits_clear(runtime_state *runtime, game_state *game) {
    for (int i = 0; i < GAME_BITS; ++i) {
        if (game->bits[i].left > 0) {
            game->bits[i].left = 0;
            runtime_release_slot(runtime, slot_of(i));
        }
    }
}
