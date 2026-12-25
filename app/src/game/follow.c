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

constexpr float MARGIN = 0.35f; // m between the eye and a wall
constexpr float LEAST = 0.6f;   // m: it never comes nearer to the car's middle

// How far one sees from `from` towards `eye`, up to the eye itself, in metres.
static float free_way(vec3 from, vec3 eye) {
    vec3 way = vec3_sub(eye, from);
    float length = vec3_length(way);
    float fraction;
    b3Vec3 normal;
    if (length < 0.01f || !sim_look((b3Vec3){from.x, from.y, from.z}, (b3Vec3){way.x, way.y, way.z},
                                    &fraction, &normal)) {
        return length;
    }
    return fraction * length;
}

// The eye comes in at once when something solid is between it and the car, and takes its time
// to go out again. `held`: how much nearer it is than it would be, in metres.
static vec3 keep_clear(vec3 from, vec3 eye, float *held, float dt) {
    float length = vec3_length(vec3_sub(eye, from));
    float room = free_way(from, eye);
    float in = room < length ? length - fmaxf(room - MARGIN, LEAST) : 0.0f;
    *held += in > *held ? in - *held : (in - *held) * ease(5.0f, dt);
    if (*held < 0.01f) {
        return eye;
    }
    return vec3_add(from, vec3_scale(vec3_sub(eye, from), fmaxf(length - *held, LEAST) / length));
}

// `eye`, higher by the angle `rise` and as far from `from` as before.
static vec3 raised(vec3 from, vec3 eye, float rise) {
    vec3 way = vec3_sub(eye, from);
    float flat = sqrtf(way.x * way.x + way.z * way.z);
    if (flat < 0.01f) {
        return eye;
    }
    float c = cosf(rise), s = sinf(rise);
    float further = (flat * c - way.y * s) / flat;
    return vec3_add(from, (vec3){way.x * further, way.y * c + flat * s, way.z * further});
}

// Whether the eye would be in the car, or so near that it sees little else. `near`: how much
// room it wants around the car, in metres.
static bool in_the_car(const sim_car *car, vec3 eye, float near) {
    const car_spec *spec = car_get_spec(car->kind);
    b3Vec3 at =
        b3InvRotateVector(car->rotation, b3Sub((b3Vec3){eye.x, eye.y, eye.z}, car->position));
    bool cabin = at.z < spec->cabin_front + near && at.z > spec->cabin_back - near;
    float top = cabin ? spec->roof : spec->waist;
    if (at.z < spec->cabin_back) {
        top = fmaxf(top, spec->crane);
    }
    return fabsf(at.x) < spec->half_width + near && fabsf(at.z) < spec->half_length + near &&
           at.y < top + near && at.y > spec->floor - near;
}

// With a wall right beside the car, the eye would come in until it is inside the car. It looks
// over the wall instead: how much higher, as an angle. `now`: how much it is.
static float over_the_wall(const sim_car *car, vec3 from, vec3 eye, float now) {
    constexpr float ENOUGH = 4.2f; // m, once it goes up
    constexpr float MOST = 1.05f, STEPS = 7.0f;
    constexpr float SIGNS = 0.6f; // m: what stands on a wall and isn't solid, like a shop's name
    float length = vec3_length(vec3_sub(eye, from));
    float most_room = free_way(from, eye), best = 0.0f;
    float in = fmaxf(most_room - MARGIN, LEAST) / length;
    if (most_room >= length || !in_the_car(car, vec3_add(from, vec3_scale(vec3_sub(eye, from), in)),
                                           now > 0.1f ? 0.6f : 0.45f)) {
        return 0.0f;
    }
    for (float step = 1.0f; step <= STEPS && most_room < ENOUGH; step += 1.0f) {
        float rise = MOST * step / STEPS;
        vec3 there = raised(from, eye, rise);
        float room = free_way(from, there);
        there.y -= SIGNS;
        room = fminf(room, free_way(from, there));
        // What it does already is as good as something a little better.
        room += fabsf(rise - now) < 0.5f * MOST / STEPS ? 0.5f : 0.0f;
        if (room > most_room + 0.01f) {
            most_room = room;
            best = rise;
        }
    }
    return best;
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
    float trust = follow->hangs ? 0.0f : clampf((speed - 4.0f) / 8.0f, 0.0f, 1.0f);
    if (car->speed > 0.0f && !follow->taste.steady) {
        wanted += turn_between(nose_yaw, atan2f(v.x, v.z)) * trust * 0.62f;
    }
    bool upright = b3RotateVector(car->rotation, b3Vec3_axisY).y > 0.3f;
    float rate = upright ? 3.2f + 2.6f * trust : 0.4f;
    if (follow->hangs) {
        rate = 6.0f; // where it points is where it shoots
    } else if (car->grounded == 0 && upright) {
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
    float lean = follow->taste.steady || follow->hangs ? 0.0f : -car->steer * pace * 0.9f;

    if (!follow->settled) {
        follow->settled = true;
        follow->yaw = nose_yaw;
        follow->height = at.y;
        follow->distance = distance;
        follow->fov = fov;
        follow->lean = 0.0f;
        follow->lift = 0.0f;
        follow->rise = 0.0f;
        follow->held = 0.0f;
        follow->under = 0.0f;
    }
    follow->yaw += turn_between(follow->yaw, wanted) * ease(rate, dt);
    // Quick to go down with the car, slow to go up: a jump looks high.
    follow->height += (at.y - follow->height) * ease(at.y < follow->height ? 9.0f : 5.5f, dt);
    follow->distance += (distance - follow->distance) * ease(3.0f, dt);
    follow->fov += (fov - follow->fov) * ease(4.0f, dt);
    follow->lean += (lean - follow->lean) * ease(2.5f, dt);
    follow->under += ((follow->hangs ? 0.6f : 0.0f) - follow->under) * ease(3.0f, dt);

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
    eye.y = follow->height + height - follow->under;
    float rise = over_the_wall(car, head, eye, follow->rise);
    follow->rise += (rise - follow->rise) * ease(rise > follow->rise ? 9.0f : 3.0f, dt);
    eye = keep_clear(head, raised(head, eye, follow->rise), &follow->held, dt);
    // Inside the tram there is nothing to see: over its roof, then.
    float roof = tram_roof(sim_get(), (b3Vec3){eye.x, eye.y, eye.z}, 0.5f);
    float lift = roof > 0.0f ? fmaxf(roof + 0.7f - eye.y, 0.0f) : 0.0f;
    follow->lift += (lift - follow->lift) * ease(lift > follow->lift ? 25.0f : 4.0f, dt);
    eye.y += follow->lift;
    // Higher up it also looks down more, so that the car keeps its place in the picture.
    vec3 target = vec3_add(head, vec3_scale(ahead, 5.0f));
    target.y += far ? -0.6f : -0.1f;
    target = raised(head, target, -follow->rise);
    target = vec3_add(target, vec3_scale(left, back ? 0.0f : follow->lean));

    float s = follow->shake * follow->shake;
    eye = vec3_add(eye, vec3_scale(left, wobble(follow->time, 0.0f) * s * 0.35f));
    eye.y += wobble(follow->time, 1.7f) * s * 0.35f;
    target.y += wobble(follow->time, 4.1f) * s * 0.5f;

    camera->eye = eye;
    camera->target = target;
    camera->fov_y = follow->fov;
}
