// sound.c — see sound.h. It only reads the match.

#include "game/sound.h"

#include <math.h>

#include "game/online.h"
#include "sim/cars.h"
#include "sim/crane.h"
#include "sim/runaway.h"
#include "sim/special.h"
#include "sim/storm.h"
#include "sim/tram.h"
#include "sim/tuning.h"
#include "sim/wheel.h"

static void put(float *out, b3Vec3 v) {
    out[0] = v.x;
    out[1] = v.y;
    out[2] = v.z;
}

static int tag_of(b3ShapeId shape) {
    return (int)(uintptr_t)b3Body_GetUserData(b3Shape_GetBody(shape));
}

static int made_of(int tag, uint64_t surface) {
    if (tag >= SIM_TAG_PROP) {
        return GAME_SOUND_OF_PROP + sim_get()->props[tag - SIM_TAG_PROP].kind;
    }
    return tag >= SIM_TAG_CAR ? (int)GAME_SOUND_OF_CAR : (int)surface;
}

// How fast the body slides along what it touches, and what that is. The wheels are not
// part of the body.
static float find_scrape(const sim_car *car, int *on) {
    b3ContactData contacts[16];
    int count = b3Body_GetContactData(car->body, contacts, 16);
    float fastest = 0.0f;
    for (int i = 0; i < count; ++i) {
        const b3ContactData *contact = &contacts[i];
        b3BodyId a = b3Shape_GetBody(contact->shapeIdA);
        bool first = B3_ID_EQUALS(a, car->body);
        b3ShapeId other = first ? contact->shapeIdB : contact->shapeIdA;
        b3BodyId b = b3Shape_GetBody(other);
        for (int m = 0; m < contact->manifoldCount; ++m) {
            const b3Manifold *manifold = &contact->manifolds[m];
            for (int p = 0; p < manifold->pointCount; ++p) {
                const b3ManifoldPoint *point = &manifold->points[p];
                if (point->totalNormalImpulse <= 0.0f) {
                    continue; // near, but it doesn't touch
                }
                b3Vec3 arm = first ? point->anchorA : point->anchorB;
                b3Pos at = b3OffsetPos(b3Body_GetWorldCenter(car->body), arm);
                b3Vec3 along = b3Sub(b3Body_GetWorldPointVelocity(car->body, at),
                                     b3Body_GetWorldPointVelocity(b, at));
                along = b3MulAdd(along, -b3Dot(along, manifold->normal), manifold->normal);
                float speed = b3Length(along);
                if (speed > fastest) {
                    fastest = speed;
                    *on = made_of(tag_of(other), b3Shape_GetSurfaceMaterial(other).userMaterialId);
                }
            }
        }
    }
    return fastest;
}

static void put_car(float *out, const sim_car *car) {
    const float radius = car_get_spec(car->kind)->wheel_radius;
    const sim_wheel *w = car->wheels;
    put(&out[GAME_SOUND_CAR_AT], car->position);
    put(&out[GAME_SOUND_CAR_VELOCITY], car->velocity);
    out[GAME_SOUND_CAR_KIND] = (float)car->kind;
    if (car->wrecked > 0) {
        const arena_spec *arena = arena_get_spec(sim_get()->arena);
        out[GAME_SOUND_CAR_SUNK] = !arena->dry && car->position.y < arena->fall ? 1.0f : 0.0f;
        return; // it does nothing any more
    }
    out[GAME_SOUND_CAR_WATER] = special_get_wave(car) - special_get_pool(car);
    out[GAME_SOUND_CAR_SPEED] = car->speed;
    out[GAME_SOUND_CAR_DRIVE] = car->drive;
    out[GAME_SOUND_CAR_BOOST] = car->boosting || special_burns(car) ? 1.0f : 0.0f;
    out[GAME_SOUND_CAR_WHEELS] = (float)car->grounded / (float)SIM_WHEELS;
    out[GAME_SOUND_CAR_SLIP_FRONT] = fmaxf(fabsf(w[0].slip), fabsf(w[1].slip));
    out[GAME_SOUND_CAR_SLIP_BACK] = fmaxf(fabsf(w[2].slip), fabsf(w[3].slip));
    out[GAME_SOUND_CAR_TREAD] = 0.5f * (w[2].spin + w[3].spin) * radius;
    // Most of it is where the rear wheels stand: they do the work.
    int down = B3_IS_NON_NULL(w[2].joint) ? 2 : B3_IS_NON_NULL(w[3].joint) ? 3 : 0;
    out[GAME_SOUND_CAR_SURFACE] = (float)w[down].surface;
    int on = 0;
    out[GAME_SOUND_CAR_SCRAPE] = find_scrape(car, &on);
    out[GAME_SOUND_CAR_SCRAPE_ON] = (float)on;
    out[GAME_SOUND_CAR_HORN] = (car->buttons & SIM_BUTTON_HORN) != 0 ? 1.0f : 0.0f;
}

static void put_shot(float *out, const sim_match *match, int slot) {
    const sim_shot *shot = &match->shots[slot];
    out[GAME_SOUND_SHOT_KIND] = (float)shot->kind + 1.0f;
    out[GAME_SOUND_SHOT_SLOT] = (float)slot;
    put(&out[GAME_SOUND_SHOT_AT], shot->position);
    // What sticks to a car goes where the car goes.
    put(&out[GAME_SOUND_SHOT_VELOCITY],
        shot->stuck && shot->on >= 0 ? match->cars[shot->on].velocity : shot->velocity);
    if ((shot->kind == SIM_WEAPON_SEEKER || shot->kind == SIM_SHOT_PIP) && shot->target >= 0) {
        float far = b3Distance(match->cars[shot->target].position, shot->position);
        out[GAME_SOUND_SHOT_CLOSE] = 1.0f - fminf(far / 60.0f, 1.0f);
    } else if (shot->kind == SIM_WEAPON_REMOTE) {
        out[GAME_SOUND_SHOT_CLOSE] = fminf((float)shot->age / (float)REMOTE_LASTS, 1.0f);
    }
}

// What is heard while it flies, or while it waits: a remote beeps where it sticks. Gum is
// silent and lies around for a long time. It must not take the place of one of these.
static bool is_heard(const sim_shot *shot) {
    return shot->live && shot->kind != SIM_WEAPON_GUM;
}

// The least goes first: the nearest, but what comes in swarms only takes what is left.
static float rank(const sim_shot *shot, b3Vec3 eye) {
    float far = b3DistanceSquared(shot->position, eye);
    bool swarm = shot->kind == SIM_WEAPON_SKYROCKET || shot->kind == SIM_SHOT_PIP ||
                 shot->kind == SIM_SHOT_STAR;
    return swarm ? 1.0e6f + far : far;
}

// One place for all of the burning road: the nearest, louder the more there is around it.
static void put_fire(float *out, const sim_match *match, b3Vec3 eye) {
    const sim_flame *nearest = nullptr;
    float least = INFINITY;
    for (int i = 0; i < SIM_FLAMES; ++i) {
        float far = b3DistanceSquared(match->flames[i].position, eye);
        if (match->flames[i].left > 0 && far < least) {
            least = far;
            nearest = &match->flames[i];
        }
    }
    if (nearest == nullptr) {
        return;
    }
    put(out, nearest->position);
    for (int i = 0; i < SIM_FLAMES; ++i) {
        const sim_flame *flame = &match->flames[i];
        if (flame->left > 0 && b3Distance(flame->position, nearest->position) < 12.0f) {
            out[3] += 0.2f * fminf((float)flame->left / 60.0f, 1.0f); // it goes out slowly
        }
    }
    out[3] = fminf(out[3], 1.0f);
}

static void put_wheel(float *out, const sim_match *match) {
    const sim_big_wheel *wheel = &match->wheel;
    if (wheel->state == SIM_WHEEL_NONE || wheel->state == SIM_WHEEL_GONE) {
        return;
    }
    put(&out[GAME_SOUND_WHEEL_AT], wheel_look(match).hub);
    out[GAME_SOUND_WHEEL_THERE] = 1.0f;
    bool on_its_way = wheel->state == SIM_WHEEL_OUT || wheel->state == SIM_WHEEL_BACK;
    bool in_the_air = wheel->rise != 0.0f;
    out[GAME_SOUND_WHEEL_ROLLS] = on_its_way && !in_the_air ? wheel->speed : 0.0f;
}

static void put_tram(float *out, const sim_match *match) {
    tram_now now;
    if (!tram_look(match, &now) || !now.announced) {
        return;
    }
    const arena_tram *tram = &arena_get_spec(match->arena)->tram;
    out[GAME_SOUND_TRAM_GATE] = now.way > 0.0f ? tram->from : tram->to;
    out[GAME_SOUND_TRAM_NOSE] = now.nose;
    out[GAME_SOUND_TRAM_TAIL] = 2.0f * now.middle - now.nose;
    out[GAME_SOUND_TRAM_UNTIL] = now.until;
    out[GAME_SOUND_TRAM_SPEED] = now.way * tram->speed;
}

static void put_crane(float *out, const sim_match *match) {
    crane_now now;
    if (!crane_look(match, &now)) {
        return;
    }
    put(&out[GAME_SOUND_CRANE_AT], now.magnet);
    out[GAME_SOUND_CRANE_UNTIL] = now.warns ? now.until : 0.0f;
    bool holds = false;
    for (int i = 0; i < SIM_HELD; ++i) {
        holds = holds || match->held[i].tag != 0;
    }
    out[GAME_SOUND_CRANE_HOLDS] = holds ? 2.0f : now.carries ? 1.0f : 0.0f;
}

// Asked for every step: a rewind can give the lightning to somebody else, or to nobody.
static void put_storm(float *out, const sim_match *match, const game_state *game) {
    if (match->arena != ARENA_GLADEPORT) {
        return;
    }
    out[GAME_SOUND_STORM_RAIN] = game->rain;
    storm_now now;
    const bool goes_on = match->phase == SIM_PHASE_PLAY || match->phase == SIM_PHASE_FREE;
    if (!goes_on || !storm_look(match, &now)) {
        return;
    }
    const arena_storm *storm = &arena_get_spec(match->arena)->storm;
    out[GAME_SOUND_STORM_WAY] = atan2f(now.way.x, now.way.z);
    out[GAME_SOUND_STORM_UNTIL] = now.warns ? now.until : 0.0f;
    out[GAME_SOUND_STORM_BLOWS] = now.blows ? (float)storm->blows * SIM_DT + now.until : 0.0f;
    if (now.strikes > 0.0f) {
        const int on = storm_target(match);
        const float *tower = storm->tower;
        put(&out[GAME_SOUND_STORM_AT],
            on >= 0 ? match->cars[on].position : (b3Vec3){tower[0], tower[1], tower[2]});
        out[GAME_SOUND_STORM_ON] = (float)(on + 1);
        out[GAME_SOUND_STORM_STRIKES] = now.strikes;
    }
}

// How fast it is, from where it was a step ago: it is moved by hand, not by forces.
static void put_boss(float *out, const sim_match *match) {
    static struct {
        uint32_t tick;
        b3Vec3 at, velocity;
    } was;
    const sim_boss *boss = &match->boss;
    const uint32_t ticks = match->tick - was.tick;
    if (ticks > 0) {
        b3Vec3 way = b3Sub(boss->at, was.at);
        // Longer ago than that, or in another match.
        was.velocity = ticks > 4 ? b3Vec3_zero : b3MulSV((float)SIM_HZ / (float)ticks, way);
        was.at = boss->at;
        was.tick = match->tick;
    }
    if (boss->kind == SIM_BOSS_NONE) {
        return;
    }
    // When the clock has run out it stands still in the middle of what it did.
    const bool goes_on = match->phase == SIM_PHASE_PLAY || boss->state == SIM_BOSS_BEATEN;
    const int state = goes_on ? boss->state : SIM_BOSS_LOOKS;
    out[GAME_SOUND_BOSS_STATE] = (float)state;
    put(&out[GAME_SOUND_BOSS_AT], boss->at);
    put(&out[GAME_SOUND_BOSS_VELOCITY], was.velocity);
    const bool still_turns = boss->kind == SIM_BOSS_RUNAWAY && boss->ticks > RUNAWAY_LOCKED;
    if (state == SIM_BOSS_AIMS && !still_turns) {
        out[GAME_SOUND_BOSS_LEFT] = (float)boss->ticks * SIM_DT;
    }
}

void sound_step(float *out, const game_state *game, const view_camera *camera) {
    const sim_match *match = sim_get();
    for (int i = 0; i < GAME_SOUND_COUNT; ++i) {
        out[i] = 0.0f;
    }
    b3Vec3 eye = {camera->eye.x, camera->eye.y, camera->eye.z};
    put(&out[GAME_SOUND_EYE], eye);
    put(&out[GAME_SOUND_TARGET], (b3Vec3){camera->target.x, camera->target.y, camera->target.z});
    out[GAME_SOUND_WATCHED] = (float)game->watched;
    for (int c = 0; c < SIM_CARS; ++c) {
        put_car(&out[GAME_SOUND_CARS + c * GAME_SOUND_CAR_SIZE], &match->cars[c]);
    }
    put_fire(&out[GAME_SOUND_FIRE], match, eye);
    put_wheel(&out[GAME_SOUND_WHEEL], match);
    out[GAME_SOUND_ARENA] = (float)match->arena;
    put_tram(&out[GAME_SOUND_TRAM], match);
    put_crane(&out[GAME_SOUND_CRANE], match);
    put_storm(&out[GAME_SOUND_STORM], match, game);
    const agree_status online = online_status();
    out[GAME_SOUND_WAITS] = online.held || online.joining ? 1.0f : 0.0f;
    put_boss(&out[GAME_SOUND_BOSS], match);
    bool taken[SIM_SHOTS] = {0};
    for (int n = 0; n < GAME_SOUND_SHOTS; ++n) {
        int nearest = -1;
        float least = INFINITY;
        for (int i = 0; i < SIM_SHOTS; ++i) {
            float far = rank(&match->shots[i], eye);
            if (is_heard(&match->shots[i]) && !taken[i] && far < least) {
                least = far;
                nearest = i;
            }
        }
        if (nearest < 0) {
            return;
        }
        taken[nearest] = true;
        put_shot(&out[GAME_SOUND_SHOT + n * GAME_SOUND_SHOT_SIZE], match, nearest);
    }
}

int sound_of_event(const sim_event *event) {
    b3Vec3 from = event->where;
    if (event->type == SIM_EVENT_SHOT) {
        if (event->other >= 0) {
            return GAME_SOUND_OF_CAR;
        }
        from = b3MulAdd(from, event->value, event->normal);
    } else if (event->type == SIM_EVENT_PROP) {
        return GAME_SOUND_OF_PROP + sim_get()->props[event->other].kind;
    } else if (event->type != SIM_EVENT_HIT) {
        return GAME_SOUND_OF_NOTHING;
    } else if (event->other >= 0) {
        return made_of(event->other, 0);
    }
    // The arena, then: a short look through the place it was hit at.
    b3QueryFilter filter = b3DefaultQueryFilter();
    filter.maskBits = SIM_CATEGORY_WORLD;
    b3RayResult ray =
        b3World_CastRayClosest(sim_get()->world, b3ToPos(b3MulAdd(from, -0.4f, event->normal)),
                               b3MulSV(0.9f, event->normal), filter);
    return ray.hit ? (int)ray.userMaterialId : GAME_SOUND_OF_NOTHING;
}
