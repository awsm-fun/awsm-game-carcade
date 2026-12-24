// drive.c — how a car drives.
//
// Each wheel is a ray and a Box3D tyre joint: a spring that holds the car up,
// and friction that keeps the tyre from sliding sideways until it has no more
// grip to give. Everything else is help on top, so that it is easy to drive
// fast: the nose is held to the line that is steered, a slide opens to an angle
// the stick decides, and a car in the air levels itself out.

#include "sim/drive.h"

#include "sim/tuning.h"

static constexpr float QUARTER = 0.25f;

typedef struct axes {
    b3Vec3 left, up, forward;
} axes;

static axes car_axes(b3Quat q) {
    return (axes){
        b3RotateVector(q, b3Vec3_axisX),
        b3RotateVector(q, b3Vec3_axisY),
        b3RotateVector(q, b3Vec3_axisZ),
    };
}

static float approach(float value, float target, float step) {
    return value < target ? b3MinFloat(value + step, target) : b3MaxFloat(value - step, target);
}

void sim_emit(sim_match *match, sim_events *events, sim_event event) {
    if (events == nullptr || events->count == SIM_EVENTS) {
        return;
    }
    event.tick = match->tick;
    events->list[events->count++] = event;
}

// ── Making one ─────────────────────────────────────────────────────────────

void car_create(sim_match *match, int index, int kind, const arena_place *place) {
    const car_spec *spec = car_get_spec(kind);
    sim_car *car = &match->cars[index];
    *car = (sim_car){.kind = (uint8_t)kind, .turbo = 0.5f, .grip_back = 1.0f};

    b3BodyDef def = b3DefaultBodyDef();
    def.type = b3_dynamicBody;
    def.position = (b3Pos){place->position[0], place->position[1] + 0.05f, place->position[2]};
    def.rotation = arena_yaw(place->yaw);
    def.enableSleep = false; // cars are always in play
    def.userData = (void *)(uintptr_t)(SIM_TAG_CAR + index);
    car->body = b3CreateBody(match->world, &def);

    b3ShapeDef shape = b3DefaultShapeDef();
    shape.filter.categoryBits = SIM_CATEGORY_CAR << index;
    shape.enableHitEvents = true;
    shape.baseMaterial.friction = 0.12f; // glances off walls instead of sticking
    shape.baseMaterial.restitution = 0.18f;

    // The hull tapers downwards at the ends, so that the nose rides up kerbs
    // and ramps instead of digging in.
    float w = spec->half_width, l = spec->half_length;
    float low = spec->floor, mid = spec->floor + 0.4f * (spec->waist - spec->floor);
    b3Vec3 body[14];
    int n = 0;
    for (int side = -1; side <= 1; side += 2) {
        float x = (float)side * w;
        body[n++] = (b3Vec3){0.92f * x, low, 0.80f * l};
        body[n++] = (b3Vec3){0.92f * x, low, -0.80f * l};
        body[n++] = (b3Vec3){x, mid, l};
        body[n++] = (b3Vec3){x, mid, -l};
        body[n++] = (b3Vec3){x, spec->nose, 0.96f * l};
        body[n++] = (b3Vec3){x, spec->waist, -0.96f * l};
        if (spec->nose < spec->waist) { // a wedge rises to the windscreen
            body[n++] = (b3Vec3){x, spec->waist, spec->cabin_front};
        }
    }
    b3HullData *hull = b3CreateHull(body, n, n);
    b3CreateHullShape(car->body, &shape, hull);
    b3DestroyHull(hull);

    b3Vec3 cabin[8];
    n = 0;
    float front = spec->roof_front != 0.0f ? spec->roof_front : 0.55f * spec->cabin_front;
    float back = spec->roof_back != 0.0f ? spec->roof_back : 0.75f * spec->cabin_back;
    for (int side = -1; side <= 1; side += 2) {
        float x = (float)side * w;
        cabin[n++] = (b3Vec3){0.9f * x, spec->waist, spec->cabin_front};
        cabin[n++] = (b3Vec3){0.9f * x, spec->waist, spec->cabin_back};
        cabin[n++] = (b3Vec3){0.75f * x, spec->roof, front};
        cabin[n++] = (b3Vec3){0.75f * x, spec->roof, back};
    }
    hull = b3CreateHull(cabin, n, n);
    b3CreateHullShape(car->body, &shape, hull);
    b3DestroyHull(hull);

    if (spec->crane > 0.0f) {
        b3Vec3 crane[8];
        n = 0;
        for (int side = -1; side <= 1; side += 2) {
            float x = (float)side * w;
            crane[n++] = (b3Vec3){0.5f * x, spec->waist, spec->cabin_back};
            crane[n++] = (b3Vec3){0.5f * x, spec->waist, -0.96f * l};
            crane[n++] = (b3Vec3){0.2f * x, spec->crane, -0.62f * l};
            crane[n++] = (b3Vec3){0.2f * x, spec->crane, -0.96f * l};
        }
        hull = b3CreateHull(crane, n, n);
        b3CreateHullShape(car->body, &shape, hull);
        b3DestroyHull(hull);
    }

    // The weight sits low, whatever the shapes say, so it is hard to tip.
    float height = spec->roof - spec->floor;
    float part = spec->mass * spec->inertia / 3.0f;
    b3MassData mass = {
        .mass = spec->mass,
        .center = {0.0f, spec->centre_height, 0.0f},
    };
    mass.inertia.cx.x = part * (l * l + 0.25f * height * height);
    mass.inertia.cy.y = part * (l * l + w * w) * 0.8f;
    mass.inertia.cz.z = part * (w * w + 0.25f * height * height) * 1.5f;
    b3Body_SetMassData(car->body, mass);
    car_read(car);
}

void car_read(sim_car *car) {
    car->position = b3ToVec3(b3Body_GetPosition(car->body));
    car->rotation = b3Body_GetRotation(car->body);
    car->velocity = b3Body_GetLinearVelocity(car->body);
    car->angular = b3Body_GetAngularVelocity(car->body);
    car->speed = b3Dot(car->velocity, b3RotateVector(car->rotation, b3Vec3_axisZ));
}

static void leave_anchor(sim_car *car) {
    car->anchor = car->position;
    car->tried_forward = car->tried_back = 0;
}

void car_place(sim_car *car, b3Vec3 position, b3Quat rotation) {
    b3Body_SetTransform(car->body, b3ToPos(position), rotation);
    b3Body_SetLinearVelocity(car->body, b3Vec3_zero);
    b3Body_SetAngularVelocity(car->body, b3Vec3_zero);
    car->drifting = false;
    car->grip_back = 1.0f;
    car->down_ticks = 0;
    car->righting = 0;
    car->air_ticks = 0;
    car_read(car);
    leave_anchor(car);
}

bool car_is_stranded(sim_car *car) {
    if (b3DistanceSquared(car->position, car->anchor) > STRANDED_ROOM * STRANDED_ROOM) {
        leave_anchor(car);
        return false;
    }
    if (b3AbsFloat(car->drive) > 0.5f) {
        uint16_t *way = car->drive > 0.0f ? &car->tried_forward : &car->tried_back;
        *way += *way < STRANDED_AFTER ? 1 : 0;
    }
    // Pushing one way is never enough: that may be a wall or a rival, and it could
    // back out. With wheels in the air it is clear sooner.
    int enough = car->grounded < 3 ? HUNG_AFTER : STRANDED_AFTER;
    return car->tried_forward >= enough && car->tried_back >= enough;
}

// ── Wheels ─────────────────────────────────────────────────────────────────

static void drop_joint(sim_wheel *wheel) {
    if (B3_IS_NON_NULL(wheel->joint) && b3Joint_IsValid(wheel->joint)) {
        b3DestroyJoint(wheel->joint, false);
    }
    wheel->joint = b3_nullJointId;
}

// Where the wheel's joint sits on the car: its x points along the suspension,
// up, and its z along the axle.
static b3Transform wheel_frame(const car_spec *spec, int index, float turned) {
    float side = index % 2 == 0 ? 1.0f : -1.0f;
    b3Transform frame;
    frame.p = (b3Vec3){
        side * spec->track,
        spec->wheel_radius + spec->travel - car_sag(spec),
        index < 2 ? spec->axle_front : spec->axle_back,
    };
    b3Quat stand = {{0.5f, 0.5f, 0.5f}, 0.5f};
    frame.q = b3MulQuat(b3MakeQuatFromAxisAngle(b3Vec3_axisY, turned), stand);
    return frame;
}

static float surface_grip(uint8_t surface) {
    switch (surface) {
    case ARENA_SURFACE_SAND:
        return 0.55f;
    case ARENA_SURFACE_METAL:
        return 0.85f;
    default:
        return 1.0f;
    }
}

// Finds the ground under one wheel and keeps its joint up to date.
static void wheel_update(sim_match *match, int car_index, int index, float turned, float brake) {
    constexpr float ABOVE = 0.45f; // the ray starts inside the car
    sim_car *car = &match->cars[car_index];
    const car_spec *spec = car_get_spec(car->kind);
    sim_wheel *wheel = &car->wheels[index];
    axes a = car_axes(car->rotation);
    b3Transform frame = wheel_frame(spec, index, turned);
    wheel->turned = turned;

    b3Pos mount = b3Body_GetWorldPoint(car->body, frame.p);
    float reach = spec->travel + spec->wheel_radius;
    b3QueryFilter filter = b3DefaultQueryFilter();
    filter.maskBits = ~((SIM_CATEGORY_CAR << car_index) | SIM_CATEGORY_GHOST);
    b3RayResult ray = b3World_CastRayClosest(match->world, b3OffsetPos(mount, b3MulSV(ABOVE, a.up)),
                                             b3MulSV(-(ABOVE + reach), a.up), filter);
    // Too steep to stand on: that is a wall.
    bool down = ray.hit && b3Dot(ray.normal, a.up) > 0.5f;
    if (down && B3_ID_EQUALS(b3Shape_GetBody(ray.shapeId), match->tram)) {
        down = ray.normal.y > 0.5f; // its roof, but not its front, however the car lies
    }
    if (!down) {
        drop_joint(wheel);
        wheel->length = spec->travel;
        wheel->slip = 0.0f;
        return;
    }

    b3BodyId on = b3Shape_GetBody(ray.shapeId);
    b3Vec3 local = b3Body_GetLocalPoint(on, ray.point);
    wheel->contact = b3ToVec3(ray.point);
    wheel->normal = ray.normal;
    wheel->surface = (uint8_t)ray.userMaterialId;

    // In steps, because a change of grip means a new joint.
    constexpr float STEPS = 12.0f;
    float grip = spec->grip;
    if (index >= 2) {
        grip = b3LerpFloat(spec->slide_grip, spec->grip, car->grip_back);
    }
    if (car->held_up) {
        grip = SCRAPE_GRIP;
    } else if (car->afloat) {
        grip = POOL_GRIP;
    }
    grip *= surface_grip(wheel->surface);
    grip = (float)(int)(grip * STEPS + 0.5f) / STEPS;

    if (B3_IS_NULL(wheel->joint) || !b3Joint_IsValid(wheel->joint) ||
        !B3_ID_EQUALS(on, wheel->on) || grip != wheel->grip) {
        b3TireJointDef def = b3DefaultTireJointDef();
        if (B3_IS_NON_NULL(wheel->joint) && b3Joint_IsValid(wheel->joint)) {
            // The new joint goes on pushing where the old one stopped.
            def.suspensionImpulse = b3TireJoint_GetSuspensionImpulse(wheel->joint);
            def.stopImpulse = b3TireJoint_GetStopImpulse(wheel->joint);
            def.lateralImpulse = b3TireJoint_GetLateralImpulse(wheel->joint);
            def.rollingImpulse = b3TireJoint_GetRollingImpulse(wheel->joint);
        }
        drop_joint(wheel);
        def.base.bodyIdA = on;
        def.base.bodyIdB = car->body;
        def.base.localFrameA.p = local;
        def.base.localFrameB = frame;
        def.base.collideConnected = true;
        def.normal = ray.normal;
        def.radius = spec->wheel_radius;
        def.halfWidth = 0.5f * spec->wheel_width;
        def.maxSuspensionLength = spec->travel;
        def.restLength = spec->travel;
        def.suspensionHertz = spec->hertz;
        def.suspensionDampingRatio = spec->damping;
        def.bumpDampingRatio = 0.6f * spec->damping;
        def.lateralFriction = grip;
        def.rollingFriction = 1.6f * surface_grip(wheel->surface);
        def.rollingResistance = 0.004f;
        def.tireForceHeight = 0.75f * spec->centre_height; // leans, but doesn't roll over
        wheel->joint = b3CreateTireJoint(match->world, &def);
        wheel->on = on;
        wheel->grip = grip;
    } else {
        b3TireJoint_SetContact(wheel->joint, local, ray.normal);
        b3Joint_SetLocalFrameB(wheel->joint, frame);
    }
    b3TireJoint_SetBrakeForce(wheel->joint, brake);
    wheel->length = b3ClampFloat(b3TireJoint_GetSuspensionLength(wheel->joint), 0.0f, spec->travel);

    b3Vec3 over = b3Body_GetWorldPointVelocity(car->body, ray.point);
    b3Vec3 axle = b3RotateVector(b3MulQuat(car->rotation, frame.q), b3Vec3_axisZ);
    wheel->slip = b3Dot(over, axle);
    car->grounded += 1;
}

// ── Driving ────────────────────────────────────────────────────────────────

// The angle from where it goes to where it points: + when the nose is to the
// right of its way.
static float slide_angle(const sim_car *car, const axes *a) {
    float along = b3Dot(car->velocity, a->forward);
    float sideways = b3Dot(car->velocity, a->left);
    if (along * along + sideways * sideways < 4.0f) {
        return 0.0f;
    }
    return b3Atan2(sideways, b3AbsFloat(along));
}

static void turn_nose(sim_car *car, const axes *a, float right, float most) {
    float now = -b3Dot(car->angular, a->up);
    float change = b3ClampFloat((right - now) * YAW_HELP, -most, most) * SIM_DT;
    b3Matrix3 inertia = b3Body_GetLocalRotationalInertia(car->body);
    b3Body_ApplyAngularImpulse(car->body, b3MulSV(-change * inertia.cy.y, a->up), true);
}

static void drive_on_ground(sim_car *car, const car_spec *spec, const axes *a, float angle) {
    float share = (float)car->grounded * QUARTER;
    float top = car->boosting ? spec->turbo_speed : spec->speed;
    float pull = car->boosting ? spec->turbo_accel : spec->accel;
    float wanted = car->boosting ? 1.0f : car->drive;
    float v = car->speed;
    float accel = 0.0f;
    if (wanted > 0.0f) {
        float part = b3MaxFloat(v, 0.0f) / top;
        accel = wanted * pull * (1.0f - part * part * part);
        // Above the top speed (the turbo ran out): ease back to it.
        accel = b3MaxFloat(accel, -5.0f);
    } else if (wanted < 0.0f && v < 1.0f) {
        accel = wanted * spec->accel * 0.8f * b3MaxFloat(0.0f, 1.0f + v / spec->reverse);
    }

    // The way forward, along the ground.
    b3Vec3 normal = b3Vec3_zero;
    for (int i = 0; i < SIM_WHEELS; ++i) {
        if (B3_IS_NON_NULL(car->wheels[i].joint)) {
            normal = b3Add(normal, car->wheels[i].normal);
        }
    }
    normal = b3Normalize(normal);
    b3Vec3 way = a->forward;
    if (car->drifting && v > 0.0f) {
        way = b3Lerp(way, b3Normalize(car->velocity), SLIDE_CARRY * 0.5f);
    }
    if (car->held_up) {
        way = b3MulSub(way, car->steer * (car->drive > 0.0f ? 1.0f : -1.0f), a->left);
    }
    way = b3Normalize(b3MulSub(way, b3Dot(way, normal), normal));
    // Wheels find a wall too, when the car climbs it. The engine doesn't push it up there.
    if (normal.y < 0.6f && accel * way.y > 0.0f) {
        accel = 0.0f;
    }

    float mass = spec->mass;
    b3Pos centre = b3Body_GetWorldCenter(car->body);
    // A little below the centre of mass, so that it squats when it pulls.
    b3Pos at = b3OffsetPos(centre, b3MulSV(-0.12f, a->up));
    b3Body_ApplyForce(car->body, b3MulSV(mass * accel * share, way), at, true);

    // Pressed onto the road as it gets faster.
    float speed = b3Length(car->velocity);
    b3Body_ApplyForceToCenter(
        car->body, b3MulSV(-mass * SIM_GRAVITY * DOWNFORCE * speed * share, normal), true);

    float right;
    if (car->drifting) {
        float open = car->steer * SLIDE_ANGLE;
        float path = car->steer * 0.7f * spec->turn_accel / b3MaxFloat(speed, 9.0f);
        right = path + b3ClampFloat((open - angle) * 4.5f, -spec->slide_turn, spec->slide_turn);
    } else {
        float radius = b3MaxFloat(spec->turn_radius, v * v / spec->turn_accel);
        float going = car->held_up ? (car->drive > 0.0f ? SCRAPE : -SCRAPE) : v;
        right = car->steer * going / radius;
    }
    turn_nose(car, a, right, YAW_HELP_MOST * share);
}

static void fly(sim_car *car, const axes *a) {
    b3Matrix3 inertia = b3Body_GetLocalRotationalInertia(car->body);
    b3Vec3 turn = b3MulSV(-car->steer * AIR_YAW, a->up);
    turn = b3MulAdd(turn, car->drive * AIR_PITCH, a->left); // + is nose down
    turn = b3MulAdd(turn, AIR_LEVEL, b3Cross(a->up, b3Vec3_axisY));
    turn = b3MulSub(turn, AIR_CALM, car->angular);
    b3Vec3 local = b3InvRotateVector(car->rotation, turn);
    local = (b3Vec3){local.x * inertia.cx.x, local.y * inertia.cy.y, local.z * inertia.cz.z};
    b3Body_ApplyTorque(car->body, b3RotateVector(car->rotation, local), true);
}

// Lying on its side or roof: a push up, and a roll back onto the wheels.
static void get_up(sim_match *match, int index, const axes *a, bool hop, sim_events *events) {
    sim_car *car = &match->cars[index];
    if (car->righting > 0) {
        car->righting -= 1;
        b3Vec3 axis = b3Cross(a->up, b3Vec3_axisY);
        float length = b3Length(axis);
        // Exactly upside down has no shortest way: roll over the nose's axis.
        axis = length > 0.05f ? b3MulSV(1.0f / length, axis) : a->forward;
        float left = b3Atan2(length, a->up.y);
        b3Vec3 spin = b3MulSV(b3MinFloat(left * 7.0f, 7.5f), axis);
        b3Body_SetAngularVelocity(car->body, spin);
        if (a->up.y > 0.97f) {
            car->righting = 0;
        }
        return;
    }
    bool lying = a->up.y < 0.4f && car->grounded < 2;
    if (!lying) {
        car->down_ticks = 0;
        return;
    }
    float speed = b3Length(car->velocity);
    if (speed < 9.0f) {
        car->down_ticks += 1;
    }
    if (car->down_ticks > RIGHT_AFTER || (hop && speed < 14.0f)) {
        car->down_ticks = 0;
        car->righting = RIGHT_TICKS;
        b3Vec3 v = car->velocity;
        v.y = b3MaxFloat(v.y, 0.0f) + RIGHT_LIFT;
        b3Body_SetLinearVelocity(car->body, v);
        sim_emit(match, events,
                 (sim_event){.type = SIM_EVENT_RIGHT,
                             .car = (int8_t)index,
                             .other = -1,
                             .where = car->position});
    }
}

void car_drive(sim_match *match, int index, const sim_input *input, sim_events *events) {
    sim_car *car = &match->cars[index];
    const car_spec *spec = car_get_spec(car->kind);
    if (car->inside >= 0) {
        // Its wheels turn in the air, if at all.
        for (int i = 0; i < SIM_WHEELS; ++i) {
            drop_joint(&car->wheels[i]);
        }
        car->buttons = input->buttons;
        return;
    }
    axes a = car_axes(car->rotation);
    uint16_t pressed = (uint16_t)(input->buttons & ~car->buttons);
    car->buttons = input->buttons;

    float steer = b3MaxFloat((float)input->steer / 127.0f, -1.0f);
    float drive = b3MaxFloat((float)input->drive / 127.0f, -1.0f);
    bool returning = steer * car->steer < 0.0f || b3AbsFloat(steer) < b3AbsFloat(car->steer);
    car->steer = approach(car->steer, steer, (returning ? STEER_RETURN : STEER_RATE) * SIM_DT);
    car->drive = approach(car->drive, drive, DRIVE_RATE * SIM_DT);

    // ── Slides ──
    bool handbrake = (input->buttons & SIM_BUTTON_HANDBRAKE) != 0;
    float speed = b3Length(car->velocity);
    float angle = slide_angle(car, &a);
    bool was_down = car->grounded >= 2;
    if (!car->drifting) {
        car->drifting = handbrake && was_down && car->speed > SLIDE_FROM_SPEED &&
                        b3AbsFloat(car->steer) > 0.15f;
    } else {
        bool straight = b3AbsFloat(angle) < SLIDE_LEAVE && b3AbsFloat(car->steer) < 0.3f;
        // Going on without the handbrake takes throttle and steering.
        bool held = handbrake || (car->drive > 0.3f && b3AbsFloat(car->steer) > 0.3f);
        if (speed < 0.7f * SLIDE_FROM_SPEED || car->speed < 0.0f || (!handbrake && straight) ||
            (!held && b3AbsFloat(angle) < 0.3f)) {
            car->drifting = false;
        }
    }
    bool loose = car->drifting || (handbrake && speed > 3.0f);
    car->grip_back = approach(car->grip_back, loose ? 0.0f : 1.0f,
                              (loose ? GRIP_LEAVES : GRIP_RETURNS) * SIM_DT);

    // With its nose against a wall: the wheels spin and scrape it round, so that
    // throttle and steering are enough to get away. Only after a moment, so that
    // an ordinary start is not one.
    bool pushing = was_down && b3AbsFloat(car->drive) > 0.5f;
    car->held_ticks = pushing && speed < 1.0f ? (uint8_t)b3MinInt(car->held_ticks + 1, 200) : 0;
    car->held_up = pushing && b3AbsFloat(car->steer) > 0.5f &&
                   (car->held_up ? speed < 5.0f : car->held_ticks > HELD_AFTER);

    // ── Turbo ──
    car->boosting = (input->buttons & SIM_BUTTON_TURBO) != 0 && car->turbo > 0.0f;
    if (car->boosting) {
        car->turbo -= TURBO_USE * SIM_DT;
    } else {
        float gain = TURBO_REST;
        if (car->drifting && was_down && b3AbsFloat(angle) > 0.2f) {
            gain += TURBO_SLIDE;
        } else if (car->air_ticks > 20) {
            gain += TURBO_AIR;
        }
        car->turbo += gain * SIM_DT;
    }
    car->turbo = b3ClampFloat(car->turbo, 0.0f, 1.0f);

    // ── Wheels ──
    float brake = 0.0f;
    if (car->drive < 0.0f && car->speed > 1.0f) {
        brake = -car->drive * spec->brake;
    } else if (b3AbsFloat(car->drive) < 0.05f && !car->boosting) {
        // Rolling out, and standing still on a slope.
        brake = speed < 1.0f ? 8.0f : COAST;
    }
    brake = car->afloat ? 0.0f : brake;
    float radius = b3MaxFloat(spec->turn_radius, car->speed * car->speed / spec->turn_accel);
    float wheelbase = spec->axle_front - spec->axle_back;
    float turned = -car->steer * b3Atan2(wheelbase, radius);
    if (car->drifting) {
        // The front wheels point where it goes, as a good driver would.
        turned = b3ClampFloat(angle * 0.85f - car->steer * 0.18f, -0.75f, 0.75f);
    }
    int before = car->grounded;
    car->grounded = 0;
    for (int i = 0; i < SIM_WHEELS; ++i) {
        float force = brake;
        if (i >= 2 && handbrake) {
            force += HANDBRAKE;
        }
        wheel_update(match, index, i, i < 2 ? turned : 0.0f, force * spec->mass * QUARTER);
        // Turning with the road, locked, or racing.
        float rolling = car->speed / spec->wheel_radius;
        if (i >= 2 && handbrake) {
            rolling *= 0.25f;
        } else if (i >= 2 && (car->boosting || (car->drifting && car->drive > 0.0f))) {
            rolling += 18.0f;
        }
        car->wheels[i].spin += (rolling - car->wheels[i].spin) * 0.35f;
    }
    car->afloat = false;

    // ── Up and down ──
    if (car->grounded >= 2) {
        if (car->air_ticks > 14) {
            sim_emit(match, events,
                     (sim_event){.type = SIM_EVENT_LAND,
                                 .car = (int8_t)index,
                                 .other = -1,
                                 .value = b3MaxFloat(-car->velocity.y, 0.0f),
                                 .where = car->position,
                                 .normal = b3Vec3_axisY});
        }
        car->air_ticks = 0;
    } else if (car->grounded == 0) {
        car->air_ticks += car->air_ticks < 60000 ? 1 : 0;
    }
    if (car->hop_wait > 0) {
        car->hop_wait -= 1;
    }
    bool hop = (pressed & SIM_BUTTON_HOP) != 0;
    if (hop && car->hop_wait == 0 && before >= 2 && car->grounded >= 2) {
        car->hop_wait = HOP_WAIT;
        float up_now = b3Dot(car->velocity, a.up);
        float add = b3MaxFloat(HOP_SPEED - b3MaxFloat(up_now, 0.0f), 0.4f * HOP_SPEED);
        b3Body_ApplyLinearImpulseToCenter(car->body, b3MulSV(spec->mass * add, a.up), true);
        sim_emit(
            match, events,
            (sim_event){
                .type = SIM_EVENT_HOP, .car = (int8_t)index, .other = -1, .where = car->position});
    }
    if (car->wrecked == 0) {
        get_up(match, index, &a, hop, events);
    }

    if (car->grounded > 0) {
        drive_on_ground(car, spec, &a, angle);
    } else if (car->righting == 0) {
        fly(car, &a);
    }
}
