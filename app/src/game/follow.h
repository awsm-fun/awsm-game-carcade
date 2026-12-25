// follow.h — the camera behind the car.
//
// It is drawing only: it looks at the match and never changes it, so a rewind
// never shakes it.

#ifndef GAME_FOLLOW_H
#define GAME_FOLLOW_H

#include "runtime/camera.h"
#include "sim/sim.h"

typedef enum follow_mode {
    FOLLOW_NEAR,     // behind and above
    FOLLOW_FAR,      // the same, further and higher
    FOLLOW_BONNET,   // low and fast
    FOLLOW_OVERVIEW, // from above
    FOLLOW_MODES,
} follow_mode;

// How the player likes it. All zero: as made.
typedef struct follow_taste {
    float further, higher; // -0.3 .. 0.5: that much more of the distance and the height
    bool steady;           // it doesn't follow the turn
    bool reversed;         // looking around by hand goes the other way
} follow_taste;

typedef struct follow_camera {
    follow_mode mode;
    follow_taste taste;
    bool hangs;   // the car is on a crane's ropes, and aims by turning
    bool settled; // false: jump to where it belongs, without gliding
    float yaw;    // which way it looks, 0 along +Z
    float height; // eased, so that a jump shows the car rising
    float distance;
    float fov;
    float lean;  // to the side, into the turn
    float shake; // 0 .. 1, dies away
    float lift;  // over a tram that it would be in
    float rise;  // over a wall beside the car, as an angle
    float under; // lower while it hangs, to see out between the car and the magnet, in metres
    float held;  // nearer than it would be, because of a wall
    float time;
    vec3 last_eye;
} follow_camera;

// One step. `look_x` turns it by hand (right positive), `back` looks behind.
void follow_step(follow_camera *follow, view_camera *camera, const sim_car *car, float look_x,
                 bool back, float dt);

// A knock: 0.2 is felt, 1 is an explosion next to you.
void follow_shake(follow_camera *follow, float strength);

#endif // GAME_FOLLOW_H
