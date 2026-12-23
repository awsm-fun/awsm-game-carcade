// RUNTIME: shared by every game; your game goes in app/src/game/ and dom/game.js
//
// camera.h — the view the renderer draws: from where, at what, through which
// lens. The game sets it every step (runtime_get_camera); the renderer blends
// between two steps like everything else, except over a jump of more than a few
// metres, which it takes as a cut.

#ifndef CAMERA_H
#define CAMERA_H

#include "runtime/bridge.h"
#include "runtime/math3d.h"

typedef struct view_camera {
    vec3 eye;
    vec3 target;
    vec3 up;
    float fov_y; // vertical, radians
    float near;
    float far;
} view_camera;

static inline view_camera camera_default(void) {
    return (view_camera){
        .eye = {0.0f, 6.0f, 12.0f},
        .target = {0.0f, 1.0f, 0.0f},
        .up = {0.0f, 1.0f, 0.0f},
        .fov_y = 1.0f,
        .near = 0.15f,
        .far = 900.0f,
    };
}

static inline bridge_camera camera_to_bridge(const view_camera *camera) {
    return (bridge_camera){
        .eye = {camera->eye.x, camera->eye.y, camera->eye.z},
        .target = {camera->target.x, camera->target.y, camera->target.z},
        .up = {camera->up.x, camera->up.y, camera->up.z},
        .fov_y = camera->fov_y,
        .near = camera->near,
        .far = camera->far,
    };
}

#endif // CAMERA_H
