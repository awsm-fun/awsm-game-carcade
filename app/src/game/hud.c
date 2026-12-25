// hud.c — see hud.h.

#include "game/hud.h"

#include <math.h>

#include "sim/boss.h"
#include "sim/cars.h"
#include "sim/drive.h"
#include "sim/fight.h"
#include "sim/lift.h"
#include "sim/special.h"
#include "sim/storm.h"
#include "sim/tuning.h"
#include "sim/wheel.h"

static vec3 from_b3(b3Vec3 v) {
    return (vec3){v.x, v.y, v.z};
}

// Radians from where the camera looks to `at`, seen from above, right positive.
static float angle_to(const view_camera *camera, vec3 at) {
    vec3 look = vec3_sub(camera->target, camera->eye), to = vec3_sub(at, camera->eye);
    float ahead = look.x * to.x + look.z * to.z;
    float right = look.x * to.z - look.z * to.x;
    return atan2f(right, ahead);
}

// Where `at` is in the picture. False when it is behind the camera.
static bool project(const view_camera *camera, float aspect, vec3 at, float *x, float *y) {
    vec3 ahead = vec3_normalize(vec3_sub(camera->target, camera->eye));
    vec3 right = vec3_normalize(vec3_cross(ahead, camera->up));
    vec3 up = vec3_cross(right, ahead);
    vec3 to = vec3_sub(at, camera->eye);
    float deep = vec3_dot(to, ahead);
    if (deep < 0.5f) {
        return false;
    }
    float half = tanf(0.5f * camera->fov_y) * deep;
    *x = vec3_dot(to, right) / (half * aspect);
    *y = vec3_dot(to, up) / half;
    return true;
}

// The nearest thing that flies at me.
static const sim_shot *find_threat(const sim_match *match, int me) {
    const sim_car *car = &match->cars[me];
    const sim_shot *worst = nullptr;
    float soonest = 1.6f; // seconds
    for (int i = 0; i < SIM_SHOTS; ++i) {
        const sim_shot *shot = &match->shots[i];
        if (!shot->live || shot->stuck || (shot->owner == me && shot->bounces == 0) ||
            sim_is_out(car)) {
            continue;
        }
        vec3 to = vec3_sub(from_b3(car->position), from_b3(shot->position));
        vec3 closing = vec3_sub(from_b3(shot->velocity), from_b3(car->velocity));
        float speed = vec3_length(closing), far = vec3_length(to);
        if (speed < 1.0f || far < 0.01f) {
            continue;
        }
        float straight = vec3_dot(closing, to) / (speed * far);
        bool mine = shot->kind == SIM_WEAPON_SEEKER && shot->target == me;
        if (straight > (mine ? 0.0f : 0.96f) && far / speed < soonest) {
            soonest = far / speed;
            worst = shot;
        }
    }
    return worst;
}

void hud_step(runtime_state *runtime, const game_state *game) {
    const sim_match *match = sim_get();
    const sim_car *me = &match->cars[game->me];
    const view_camera *camera = runtime_get_camera(runtime);
    float aspect = runtime_aspect(runtime);
    constexpr float SECOND = 1.0f / (float)SIM_HZ;
    float hud[GAME_HUD_COUNT] = {
        [GAME_HUD_SCREEN] = (float)game->screen,
        [GAME_HUD_MATCH] = (float)game->match,
        [GAME_HUD_PHASE] = (float)match->phase,
        [GAME_HUD_CLOCK] = (float)match->clock * SECOND,
        [GAME_HUD_ME] = (float)game->me,
        [GAME_HUD_LEADER] = (float)game_leader(game),
        [GAME_HUD_SKILL] = (float)game->skill,
        [GAME_HUD_CAMERA] = (float)game->follow.mode,
        [GAME_HUD_HEALTH] = me->health / car_get_spec(me->kind)->health,
        [GAME_HUD_TURBO] = me->turbo,
        [GAME_HUD_HEAT] = me->heat,
        [GAME_HUD_JAMMED] = me->jammed ? 1.0f : 0.0f,
        [GAME_HUD_WEAPON] = (float)me->weapon,
        [GAME_HUD_PARRY] = 1.0f - (float)me->parry_wait / (float)PARRY_WAIT,
        [GAME_HUD_SHIELD] = (float)me->shield * SECOND,
        [GAME_HUD_WRECKED] = (float)me->wrecked * SECOND,
        [GAME_HUD_SPEED] = fabsf(me->speed),
        [GAME_HUD_SPEED_MARKS] = (float)car_get_spec(me->kind)->speed_marks,
        [GAME_HUD_ARMOUR_MARKS] = (float)car_get_spec(me->kind)->armour_marks,
        [GAME_HUD_GRIP_MARKS] = (float)car_get_spec(me->kind)->grip_marks,
        [GAME_HUD_SPECIAL] = me->special_left > 0 ? 1.0f + special_get_left(me) : me->special,
        [GAME_HUD_SPECIAL_KIND] = (float)car_get_spec(me->kind)->special,
        [GAME_HUD_STAGE] = game->run.stages > 0 ? (float)game->run.stage + 1.0f : 0.0f,
        [GAME_HUD_STAGES] = (float)game->run.stages,
        [GAME_HUD_RUN_SCORE] = (float)game->run.score,
        [GAME_HUD_ARENA] = (float)match->arena,
        [GAME_HUD_NEXT_ARENA] = game->run.stage + 1 < game->run.stages
                                    ? (float)game->run.arenas[game->run.stage + 1]
                                    : -1.0f,
        [GAME_HUD_BOSS] = (float)game_boss(game),
        [GAME_HUD_BOSS_HERE] = game->run.boss ? 1.0f : 0.0f,
        [GAME_HUD_BOSS_HIT] = (float)__builtin_popcount(match->boss.hit),
        [GAME_HUD_CHAIN] = me->chain_left > 0 ? (float)me->chain : 0.0f,
    };
    for (int w = 0; w < SIM_WEAPONS; ++w) {
        hud[GAME_HUD_AMMO + w] = (float)me->ammo[w];
    }
    if (fight_remote(match, game->me) != nullptr) {
        // The next press sets it off, however many more there are.
        hud[GAME_HUD_AMMO + SIM_WEAPON_REMOTE] = -1.0f - (float)me->ammo[SIM_WEAPON_REMOTE];
    }
    storm_now storm;
    if (storm_look(match, &storm) && storm.strikes > 0.0f && storm_target(match) == game->me) {
        hud[GAME_HUD_BOLT] = storm.strikes;
    }
    const sim_shot *threat = find_threat(match, game->me);
    if (threat != nullptr) {
        hud[GAME_HUD_THREAT] = 1.0f;
        hud[GAME_HUD_THREAT_AT] = angle_to(camera, from_b3(threat->position));
    }
    b3Vec3 away;
    if (!sim_is_out(me) && wheel_comes_by(match, me->position, 2.0f, &away)) {
        hud[GAME_HUD_THREAT] = 1.0f; // worse than anything that flies
        hud[GAME_HUD_THREAT_AT] = angle_to(camera, from_b3(wheel_look(match).hub));
    }
    if (!sim_is_out(me) && boss_comes_by(match, me->position, &away)) {
        hud[GAME_HUD_THREAT] = 1.0f;
        hud[GAME_HUD_THREAT_AT] = angle_to(camera, from_b3(match->boss.at));
    }
    b3Vec3 lamp;
    if (lift_find(match, game->me, me->position, &lamp)) {
        hud[GAME_HUD_LAMP] = 1.0f;
        b3Vec3 nose = car_nose(me), to = b3Sub(lamp, me->position);
        hud[GAME_HUD_LAMP_AT] =
            atan2f(nose.x * to.z - nose.z * to.x, nose.x * to.x + nose.z * to.z);
    }
    for (int c = 0; c < SIM_CARS; ++c) {
        const sim_car *car = &match->cars[c];
        float *out = &hud[GAME_HUD_CARS + c * GAME_HUD_CAR_SIZE];
        vec3 above = from_b3(car->position);
        above.y += car_get_spec(car->kind)->roof + 0.96f;
        const game_tally *before = &game->run.before[c];
        out[GAME_HUD_CAR_SCORE] = (float)(before->score + car->score);
        out[GAME_HUD_CAR_HEALTH] =
            car->wrecked > 0 ? 0.0f : car->health / car_get_spec(car->kind)->health;
        out[GAME_HUD_CAR_WRECKS] = (float)(before->wrecks + car->wrecks);
        out[GAME_HUD_CAR_DEATHS] = (float)(before->deaths + car->deaths);
        float *x = &out[GAME_HUD_CAR_X], *y = &out[GAME_HUD_CAR_Y];
        bool seen = project(camera, aspect, above, x, y) && fabsf(*x) < 0.96f && fabsf(*y) < 0.96f;
        out[GAME_HUD_CAR_SEEN] = seen ? 1.0f : 0.0f;
        out[GAME_HUD_CAR_ANGLE] = angle_to(camera, above);
        out[GAME_HUD_CAR_FAR] = b3Distance(car->position, me->position);
        out[GAME_HUD_CAR_TEMPER] = (float)car->bot.temper;
        out[GAME_HUD_CAR_KIND] = (float)car->kind;
    }
    sound_step(&hud[GAME_HUD_SOUND], game, camera);
    runtime_set_hud(runtime, hud, GAME_HUD_COUNT);
}

void hud_send_events(runtime_state *runtime, const sim_events *events) {
    for (int i = 0; i < events->count; ++i) {
        const sim_event *event = &events->list[i];
        // Scraping along is one sound, not sixty.
        bool light = event->type == SIM_EVENT_PROP || event->type == SIM_EVENT_HIT;
        if (light && event->value < 2.0f) {
            continue;
        }
        const float more[GAME_CUE_MORE] = {
            [GAME_CUE_CAR] = (float)event->car,
            [GAME_CUE_OTHER] = (float)event->other,
            [GAME_CUE_NORMAL] = event->normal.x,
            [GAME_CUE_NORMAL + 1] = event->normal.y,
            [GAME_CUE_NORMAL + 2] = event->normal.z,
            [GAME_CUE_MADE_OF] = (float)sound_of_event(event),
        };
        runtime_send_cue_more(runtime, event->type, event->value, from_b3(event->where), more,
                              GAME_CUE_MORE);
    }
}

void hud_send_bounce(runtime_state *runtime, const game_bit *bit, float speed) {
    const float more[GAME_CUE_MORE] = {
        [GAME_CUE_CAR] = -1.0f,
        [GAME_CUE_OTHER] = -1.0f,
        [GAME_CUE_NORMAL + 1] = 1.0f,
        [GAME_CUE_MADE_OF] = (float)bit->made_of,
    };
    runtime_send_cue_more(runtime, GAME_CUE_BOUNCE, speed, bit->position, more, GAME_CUE_MORE);
}
