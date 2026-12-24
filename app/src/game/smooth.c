// smooth.c — see smooth.h.

#include "game/smooth.h"

#include <math.h>

static constexpr float FADE = 0.03f; // seconds until about a third is left
static constexpr float NOTHING = 0.002f;
// Further than this it is somewhere else: put back on the deck, or never pushed off.
static constexpr float CAR_FAR = 5.0f, PROP_FAR = 3.0f;

static void pose_of(int body, b3Vec3 *position, b3Quat *rotation) {
    const sim_match *match = sim_get();
    if (body < SIM_CARS) {
        *position = match->cars[body].position;
        *rotation = match->cars[body].rotation;
    } else {
        b3BodyId id = match->props[body - SIM_CARS].body;
        *position = b3ToVec3(b3Body_GetPosition(id));
        *rotation = b3Body_GetRotation(id);
    }
}

static int body_count(void) {
    return SIM_CARS + sim_get()->prop_count;
}

void smooth_begin(smooth_state *smooth) {
    *smooth = (smooth_state){.tick = sim_get()->tick};
    for (int i = 0; i < SMOOTH_BODIES; ++i) {
        smooth->bodies[i].turned = smooth->bodies[i].turn = b3Quat_identity;
        if (i < body_count()) {
            pose_of(i, &smooth->bodies[i].was, &smooth->bodies[i].turned);
        }
    }
}

// Back at the newest tick: what was drawn stays where it was drawn, for now.
static void keep_place(smooth_body *body, float far, b3Vec3 position, b3Quat rotation) {
    b3Vec3 off = b3Add(body->off, b3Sub(body->was, position));
    b3Quat turn =
        b3NormalizeQuat(b3MulQuat(body->turn, b3MulQuat(body->turned, b3Conjugate(rotation))));
    float angle = 2.0f * b3Length(turn.v);
    body->moves = b3Length(off) > NOTHING || angle > NOTHING;
    if (b3Length(off) > far) {
        body->moves = false;
        body->cut = true;
    }
    body->off = body->moves ? off : b3Vec3_zero;
    body->turn = body->moves ? turn : b3Quat_identity;
}

void smooth_tick(smooth_state *smooth) {
    uint32_t tick = sim_get()->tick;
    if (tick < smooth->tick) {
        return; // on the way back to it
    }
    for (int i = 0; i < body_count(); ++i) {
        smooth_body *body = &smooth->bodies[i];
        b3Vec3 position;
        b3Quat rotation;
        pose_of(i, &position, &rotation);
        if (tick == smooth->tick) {
            // A wreck that comes back does so somewhere else: that is no jump.
            if (i < SIM_CARS && sim_get()->cars[i].wrecked == 0) {
                smooth->moved = fmaxf(smooth->moved, b3Distance(body->was, position));
            }
            keep_place(body, i < SIM_CARS ? CAR_FAR : PROP_FAR, position, rotation);
        }
        body->was = position;
        body->turned = rotation;
    }
    smooth->tick = tick;
}

// Moves what `slot` shows along with `body`, which is really at `middle`.
static void move_slot(runtime_state *runtime, uint32_t slot, const smooth_body *body,
                      b3Vec3 middle) {
    const runtime_slot *shown = runtime_get_slot(runtime, slot);
    vec3 at = shown->position;
    quat r = shown->rotation;
    b3Vec3 arm = b3Sub((b3Vec3){at.x, at.y, at.z}, middle);
    b3Vec3 to = b3Add(b3Add(middle, body->off), b3RotateVector(body->turn, arm));
    b3Quat turned = b3MulQuat(body->turn, (b3Quat){{r.x, r.y, r.z}, r.w});
    runtime_set_pose(runtime, slot, (vec3){to.x, to.y, to.z},
                     (quat){turned.v.x, turned.v.y, turned.v.z, turned.s}, body->cut);
}

void smooth_draw(smooth_state *smooth, runtime_state *runtime, float dt) {
    float left = expf(-dt / FADE);
    for (int i = 0; i < body_count(); ++i) {
        smooth_body *body = &smooth->bodies[i];
        if (!body->moves && !body->cut) {
            continue;
        }
        body->off = b3MulSV(left, body->off);
        body->turn = b3NLerp(b3Quat_identity, body->turn, left);
        body->moves = body->moves &&
                      (b3Length(body->off) > NOTHING || 2.0f * b3Length(body->turn.v) > NOTHING);
        if (!body->moves) {
            body->off = b3Vec3_zero;
            body->turn = b3Quat_identity;
        }
        if (i < SIM_CARS) {
            // The car, and all that is on it.
            static const int ON_A_CAR[] = {SLOT_CARS,   SLOT_FITTINGS, SLOT_SHIELDS, SLOT_BURNS,
                                           SLOT_TURBOS, SLOT_GUMMED,   SLOT_LIDS};
            for (size_t s = 0; s < sizeof ON_A_CAR / sizeof ON_A_CAR[0]; ++s) {
                move_slot(runtime, (uint32_t)(ON_A_CAR[s] + i), body, body->was);
            }
            for (int s = 0; s < SIM_SHOTS; ++s) {
                const sim_shot *shot = &sim_get()->shots[s];
                if (shot->live && shot->stuck && shot->on == i) {
                    move_slot(runtime, (uint32_t)(SLOT_SHOTS + s), body, body->was);
                }
            }
            for (int w = 0; w < SIM_WHEELS; ++w) {
                move_slot(runtime, (uint32_t)(SLOT_WHEELS + i * SIM_WHEELS + w), body, body->was);
            }
        } else {
            move_slot(runtime, (uint32_t)(SLOT_PROPS + i - SIM_CARS), body, body->was);
        }
        body->cut = false;
    }
}

sim_car smooth_car(const smooth_state *smooth, int car) {
    sim_car shown = sim_get()->cars[car];
    const smooth_body *body = &smooth->bodies[car];
    shown.position = b3Add(shown.position, body->off);
    shown.rotation = b3MulQuat(body->turn, shown.rotation);
    return shown;
}
