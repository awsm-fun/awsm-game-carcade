// follow.c — see follow.h.

#include "game/follow.h"

#include <math.h>

#include "sim/tram.h"

// How far towards a target in one step, for a rate a second: the same whatever
// the step's length.
static float ease(float rate, float dt) {
    return 1.0f - expf(-rate * dt);
}

// The short way round, however many circles lie between the two.
static float turn_between(float from, float to) {
    return remainderf(to - from, 2.0f * MATH3D_PI);
}

static vec3 from_b3(b3Vec3 v) {
    return (vec3){v.x, v.y, v.z};
}

void follow_shake(follow_camera *follow, float strength) {
    follow->shake = fminf(1.0f, fmaxf(follow->shake, strength));
}

// Smooth noise, -1 .. 1.
static float wobble(float t, float seed) {
    return sinf(t * 31.0f + seed) * 0.6f + sinf(t * 53.0f + seed * 2.3f) * 0.4f;
}

// The eye comes in when something solid is between it and the car.
static vec3 keep_clear(vec3 from, vec3 eye) {
    constexpr float MARGIN = 0.35f;
    vec3 way = vec3_sub(eye, from);
    float length = vec3_length(way);
    float fraction;
    b3Vec3 normal;
    if (length < 0.01f || !sim_look((b3Vec3){from.x, from.y, from.z}, (b3Vec3){way.x, way.y, way.z},
                                    &fraction, &normal)) {
        return eye;
    }
    float room = fmaxf(fraction * length - MARGIN, 0.6f);
    return vec3_add(from, vec3_scale(way, room / length));
}

static void bonnet(view_camera *camera, const sim_car *car, bool back) {
    const car_spec *spec = car_get_spec(car->kind);
    // Looking back over a crane shows nothing but the crane: then from the tail.
    float tail = spec->crane > 0.0f ? -spec->half_length : spec->cabin_back;
    b3Vec3 at = {0.0f, spec->waist + 0.28f, back ? tail : spec->cabin_front + 0.35f};
    b3Vec3 ahead = {0.0f, at.y - 0.3f, back ? -12.0f : 12.0f};
    b3Vec3 up = b3RotateVector(car->rotation, b3Vec3_axisY);
    camera->eye = from_b3(b3Add(car->position, b3RotateVector(car->rotation, at)));
    camera->target = from_b3(b3Add(car->position, b3RotateVector(car->rotation, ahead)));
    camera->up = from_b3(up);
    camera->fov_y = 1.25f;
}

void follow_step(follow_camera *follow, view_camera *camera, const sim_car *car, float look_x,
                 bool back, float dt) {
    follow->time += dt;
    follow->shake *= 1.0f - ease(5.0f, dt);
    camera->up = (vec3){0.0f, 1.0f, 0.0f};
    // It stays above the sea and watches the car go under.
    float surface = arena_get_spec(sim_get()->arena)->fall + 1.5f;
    bool sinks = car->position.y < surface;
    if (follow->mode == FOLLOW_BONNET && !sinks) {
        bonnet(camera, car, back);
        follow->settled = false;
        return;
    }

    vec3 at = from_b3(car->position);
    at.y = fmaxf(at.y, surface);
    vec3 v = from_b3(car->velocity);
    float speed = sqrtf(v.x * v.x + v.z * v.z);
    b3Vec3 nose = b3RotateVector(car->rotation, b3Vec3_axisZ);
    float nose_yaw = atan2f(nose.x, nose.z);

    // It looks where the car goes more than where it points, so a slide shows
    // the car's side. Slow, backwards or tumbling, the nose is all there is.
    float wanted = nose_yaw;
    float trust = clampf((speed - 4.0f) / 8.0f, 0.0f, 1.0f);
    if (car->speed > 0.0f && !follow->taste.steady) {
        wanted += turn_between(nose_yaw, atan2f(v.x, v.z)) * trust * 0.62f;
    }
    bool upright = b3RotateVector(car->rotation, b3Vec3_axisY).y > 0.3f;
    float rate = upright ? 3.2f + 2.6f * trust : 0.4f;
    if (car->grounded == 0 && upright) {
        rate = 2.0f; // in the air it follows the flight
    }

    float top = car_get_spec(car->kind)->speed;
    float pace = clampf(speed / top, 0.0f, 1.5f);
    bool far = follow->mode == FOLLOW_FAR;
    // A long car would fill the picture. A short one may look small: it is.
    float longer = fmaxf(0.0f, car_get_spec(car->kind)->half_length - 2.35f);
    float distance =
        longer * 1.6f + (far ? 9.4f : 6.6f) + pace * 1.1f + (car->boosting ? 1.0f : 0.0f);
    distance *= 1.0f + follow->taste.further;
    float height = (far ? 4.6f : 2.9f) * (1.0f + follow->taste.higher);
    float fov = 0.98f + 0.16f * pace + (car->boosting ? 0.13f : 0.0f);
    // The way it turns comes into view.
    float lean = follow->taste.steady ? 0.0f : -car->steer * pace * 0.9f;

    if (!follow->settled) {
        follow->settled = true;
        follow->yaw = nose_yaw;
        follow->height = at.y;
        follow->distance = distance;
        follow->fov = fov;
        follow->lean = 0.0f;
        follow->lift = 0.0f;
    }
    follow->yaw += turn_between(follow->yaw, wanted) * ease(rate, dt);
    // Quick to go down with the car, slow to go up: a jump looks high.
    follow->height += (at.y - follow->height) * ease(at.y < follow->height ? 9.0f : 5.5f, dt);
    follow->distance += (distance - follow->distance) * ease(3.0f, dt);
    follow->fov += (fov - follow->fov) * ease(4.0f, dt);
    follow->lean += (lean - follow->lean) * ease(2.5f, dt);

    if (follow->mode == FOLLOW_OVERVIEW) {
        vec3 centre = vec3_add(at, vec3_scale(v, 0.45f));
        camera->target = centre;
        camera->eye = vec3_add(centre, (vec3){0.0f, 38.0f, -20.0f});
        camera->fov_y = 0.85f;
        return;
    }

    look_x = follow->taste.reversed ? -look_x : look_x;
    float yaw = follow->yaw - look_x * 2.4f + (back ? MATH3D_PI : 0.0f);
    vec3 ahead = {sinf(yaw), 0.0f, cosf(yaw)};
    vec3 left = {cosf(yaw), 0.0f, -sinf(yaw)};
    vec3 head = {at.x, follow->height + 1.25f, at.z};
    vec3 eye = vec3_add(head, vec3_scale(ahead, -follow->distance));
    eye.y = follow->height + height;
    eye = keep_clear(head, eye);
    // Inside the tram there is nothing to see: over its roof, then.
    float roof = tram_roof(sim_get(), (b3Vec3){eye.x, eye.y, eye.z}, 0.5f);
    float lift = roof > 0.0f ? fmaxf(roof + 0.7f - eye.y, 0.0f) : 0.0f;
    follow->lift += (lift - follow->lift) * ease(lift > follow->lift ? 25.0f : 4.0f, dt);
    eye.y += follow->lift;
    vec3 target = vec3_add(head, vec3_scale(ahead, 5.0f));
    target.y += far ? -0.6f : -0.1f;
    target = vec3_add(target, vec3_scale(left, back ? 0.0f : follow->lean));

    float s = follow->shake * follow->shake;
    eye = vec3_add(eye, vec3_scale(left, wobble(follow->time, 0.0f) * s * 0.35f));
    eye.y += wobble(follow->time, 1.7f) * s * 0.35f;
    target.y += wobble(follow->time, 4.1f) * s * 0.5f;

    camera->eye = eye;
    camera->target = target;
    camera->fov_y = follow->fov;
}
