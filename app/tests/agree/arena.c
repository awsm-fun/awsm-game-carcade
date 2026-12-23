// arena.c — see arena.h. The order of every sum matters: it decides the last bit.

#include "agree/arena.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "golden/sine.h"

constexpr double WIDTH = 960.0;
constexpr double HEIGHT = 600.0;
constexpr double EDGE = 20.0;

static const int32_t START[ARENA_CARS][3] = {
    {90, 90, 128}, {870, 90, 384}, {870, 510, 640}, {90, 510, 896}};
static const double ROCKS[5][3] = {
    {480, 300, 50}, {270, 300, 26}, {690, 300, 26}, {480, 110, 24}, {480, 490, 24}};

static double sine(int32_t angle) {
    return GOLDEN_SINE[angle & 1023] / 65536.0;
}

static double cosine(int32_t angle) {
    return sine(angle + 256);
}

static double length(double x, double y) {
    return sqrt(x * x + y * y);
}

static double length_or_one(double x, double y) {
    const double d = length(x, y);
    return d == 0.0 ? 1.0 : d;
}

void arena_new_car(arena *s, int car) {
    s->cars[car] = (arena_car){.x = START[car][0],
                               .y = START[car][1],
                               .angle = START[car][2],
                               .health = 100,
                               .turbo = 100,
                               .reload = 30,
                               .safe = 60,
                               .by = -1};
}

void arena_start(arena *s) {
    memset(s, 0, sizeof *s);
    for (int i = 0; i < ARENA_CARS; ++i)
        arena_new_car(s, i);
}

static void hurt(arena_car *car, double damage, int by) {
    if (car->dead != 0 || car->safe != 0 || damage <= 0.0)
        return;
    car->health -= damage;
    car->hit = 10;
    car->by = by;
}

static void drive_car(arena *s, int i, uint8_t pressed, arena_flaws flaws) {
    arena_car *k = &s->cars[i];
    if (k->dead != 0) {
        if (--k->dead == 0) {
            const int32_t score = k->score;
            arena_new_car(s, i);
            k->score = score;
        }
        return;
    }
    k->hit -= k->hit != 0;
    k->safe -= k->safe != 0;
    k->reload -= k->reload != 0;
    double c = cosine(k->angle);
    double z = sine(k->angle);
    double f = k->vx * c + k->vy * z;
    const int turn = ((pressed & PRESS_RIGHT) != 0) - ((pressed & PRESS_LEFT) != 0);
    if (f > 0.3 || f < -0.3)
        k->angle = (k->angle + turn * (f < 0.0 ? -1 : 1) * (f > 1.5 || f < -1.5 ? 10 : 5)) & 1023;
    c = cosine(k->angle);
    z = sine(k->angle);
    f = k->vx * c + k->vy * z;
    double l = k->vy * c - k->vx * z;
    double g = 0.0;
    if ((pressed & PRESS_FORWARD) != 0)
        g = 0.16;
    if ((pressed & PRESS_BACK) != 0)
        g = -0.11;
    if ((pressed & PRESS_TURBO) != 0 && (pressed & PRESS_FORWARD) != 0 && k->turbo >= 1.0) {
        g = 0.27;
        k->turbo -= 1.0;
    } else if (k->turbo < 100.0) {
        k->turbo += 0.25;
    }
    if (flaws.cheat == i)
        g *= 2.2;
    f = (f + g) * flaws.rub;
    l *= 0.87;
    k->vx = f * c - l * z;
    k->vy = f * z + l * c;
    k->x += k->vx;
    k->y += k->vy;
    if (k->x < EDGE) {
        k->x = EDGE;
        k->vx *= -0.4;
    }
    if (k->x > WIDTH - EDGE) {
        k->x = WIDTH - EDGE;
        k->vx *= -0.4;
    }
    if (k->y < EDGE) {
        k->y = EDGE;
        k->vy *= -0.4;
    }
    if (k->y > HEIGHT - EDGE) {
        k->y = HEIGHT - EDGE;
        k->vy *= -0.4;
    }
    for (int r = 0; r < 5; ++r) {
        const double dx = k->x - ROCKS[r][0];
        const double dy = k->y - ROCKS[r][1];
        const double d = length_or_one(dx, dy);
        const double reach = ROCKS[r][2] + 17.0;
        if (d >= reach)
            continue;
        const double nx = dx / d;
        const double ny = dy / d;
        const double v = k->vx * nx + k->vy * ny;
        k->x = ROCKS[r][0] + nx * reach;
        k->y = ROCKS[r][1] + ny * reach;
        if (v < 0.0) {
            k->vx -= 1.4 * v * nx;
            k->vy -= 1.4 * v * ny;
        }
    }
    if ((pressed & PRESS_FIRE) != 0 && k->reload == 0 && s->missile_count < ARENA_MISSILES) {
        k->reload = 90;
        s->missiles[s->missile_count++] = (arena_missile){.x = k->x + c * 26.0,
                                                          .y = k->y + z * 26.0,
                                                          .angle = k->angle,
                                                          .owner = i,
                                                          .ticks_left = 110};
    }
}

static void crash(arena *s, int i, int j) {
    arena_car *p = &s->cars[i];
    arena_car *q = &s->cars[j];
    if (p->dead != 0 || q->dead != 0)
        return;
    const double dx = q->x - p->x;
    const double dy = q->y - p->y;
    const double d = length_or_one(dx, dy);
    if (d >= 36.0)
        return;
    const double nx = dx / d;
    const double ny = dy / d;
    const double vp = p->vx * nx + p->vy * ny;
    const double vq = -(q->vx * nx + q->vy * ny);
    const double o = (36.0 - d) / 2.0;
    p->x -= nx * o;
    p->y -= ny * o;
    q->x += nx * o;
    q->y += ny * o;
    if (vp + vq > 0.0) {
        const double v = (vp + vq) * 0.8;
        p->vx -= v * nx;
        p->vy -= v * ny;
        q->vx += v * nx;
        q->vy += v * ny;
        hurt(q, (vp > 2.0 ? vp - 2.0 : 0.0) * 6.0, i);
        hurt(p, (vq > 2.0 ? vq - 2.0 : 0.0) * 6.0, j);
    }
}

// Returns whether it still flies.
static bool fly(arena *s, arena_missile *m) {
    if (--m->ticks_left < 0)
        return false;
    arena_car *target = nullptr;
    double nearest = 1e9;
    for (int i = 0; i < ARENA_CARS; ++i) {
        arena_car *k = &s->cars[i];
        if (i == m->owner || k->dead != 0)
            continue;
        const double d = length(k->x - m->x, k->y - m->y);
        if (d < nearest) {
            nearest = d;
            target = k;
        }
    }
    if (target != nullptr) {
        const double side =
            cosine(m->angle) * (target->y - m->y) - sine(m->angle) * (target->x - m->x);
        m->angle = (m->angle + (side > 0.0 ? 7 : -7)) & 1023;
    }
    m->x += cosine(m->angle) * 7.5;
    m->y += sine(m->angle) * 7.5;
    if (m->x < 0.0 || m->y < 0.0 || m->x > WIDTH || m->y > HEIGHT)
        return false;
    for (int r = 0; r < 5; ++r)
        if (length(m->x - ROCKS[r][0], m->y - ROCKS[r][1]) < ROCKS[r][2])
            return false;
    if (target != nullptr && length(target->x - m->x, target->y - m->y) < 22.0) {
        hurt(target, 28.0, m->owner);
        target->vx += cosine(m->angle) * 2.5;
        target->vy += sine(m->angle) * 2.5;
        return false;
    }
    return true;
}

void arena_step(arena *s, const uint8_t pressed[ARENA_CARS], arena_flaws flaws) {
    for (int i = 0; i < ARENA_CARS; ++i)
        drive_car(s, i, pressed[i], flaws);
    for (int i = 0; i < ARENA_CARS; ++i)
        for (int j = i + 1; j < ARENA_CARS; ++j)
            crash(s, i, j);
    int32_t flying = 0;
    for (int32_t i = 0; i < s->missile_count; ++i)
        if (fly(s, &s->missiles[i]))
            s->missiles[flying++] = s->missiles[i];
    s->missile_count = flying;
    for (int i = 0; i < ARENA_CARS; ++i) {
        arena_car *k = &s->cars[i];
        if (flaws.cheat == i)
            k->health = 100.0;
        if (k->dead != 0 || k->health > 0.0)
            continue;
        k->dead = 120;
        k->vx = k->vy = 0.0;
        if (k->by >= 0)
            s->cars[k->by].score++;
    }
}

static uint64_t mix(uint64_t hash, uint64_t x) {
    hash = (hash ^ x) * 0x9e3779b97f4a7c15u;
    return hash ^ hash >> 29;
}

static uint64_t mix_double(uint64_t hash, double x) {
    uint64_t bits;
    memcpy(&bits, &x, sizeof bits);
    return mix(hash, bits);
}

uint64_t arena_hash(const arena *s) {
    uint64_t h = 1;
    for (int i = 0; i < ARENA_CARS; ++i) {
        const arena_car *k = &s->cars[i];
        const double reals[] = {k->x, k->y, k->vx, k->vy, k->health, k->turbo};
        const int32_t numbers[] = {k->angle, k->reload, k->dead, k->hit, k->safe, k->by, k->score};
        for (int n = 0; n < 6; ++n)
            h = mix_double(h, reals[n]);
        for (int n = 0; n < 7; ++n)
            h = mix(h, (uint32_t)numbers[n]);
    }
    for (int32_t i = 0; i < s->missile_count; ++i) {
        const arena_missile *m = &s->missiles[i];
        h = mix_double(mix_double(h, m->x), m->y);
        h = mix(mix(mix(h, (uint32_t)m->angle), (uint32_t)m->owner), (uint32_t)m->ticks_left);
    }
    return mix(h, (uint32_t)s->missile_count);
}

static uint8_t think(arena_driver *d, const arena *s, int me) {
    const arena_car *k = &s->cars[me];
    if (k->dead != 0)
        return 0;
    const arena_car *rival = nullptr;
    double nearest = 1e9;
    for (int i = 0; i < ARENA_CARS; ++i) {
        const arena_car *q = &s->cars[i];
        if (i == me || q->dead != 0)
            continue;
        const double distance = length(q->x - k->x, q->y - k->y);
        if (distance < nearest) {
            nearest = distance;
            rival = q;
        }
    }
    if (rival == nullptr)
        return PRESS_FORWARD;
    double tx = rival->x + rival->vx * 12.0 - k->x;
    double ty = rival->y + rival->vy * 12.0 - k->y;
    const double c = cosine(k->angle);
    const double z = sine(k->angle);
    for (int r = 0; r < 5; ++r) { // around the rocks
        const double rx = ROCKS[r][0] - k->x;
        const double ry = ROCKS[r][1] - k->y;
        const double f = rx * c + ry * z;
        const double l = c * ry - z * rx;
        if (f > 0.0 && f < 130.0 && fabs(l) < ROCKS[r][2] + 26.0 && f < nearest) {
            const double side = l > 0.0 ? -1.0 : 1.0;
            tx = c * 60.0 - z * side * 90.0;
            ty = z * 60.0 + c * side * 90.0;
        }
    }
    const double f = tx * c + ty * z;
    const double l = c * ty - z * tx;
    if (length(k->vx, k->vy) < 0.5)
        d->stuck++;
    else if (d->stuck > 0)
        d->stuck = 0;
    if (d->stuck > 5)
        d->stuck = -6;
    if (d->stuck < 0) {
        d->stuck++;
        return (uint8_t)(PRESS_BACK | (l > 0.0 ? PRESS_LEFT : PRESS_RIGHT));
    }
    uint8_t pressed = PRESS_FORWARD;
    if (fabs(l) > fabs(f) * 0.18 || f < 0.0)
        pressed |= l > 0.0 ? PRESS_RIGHT : PRESS_LEFT;
    if (f > 0.0 && fabs(l) < f * 0.3 && nearest < 380.0 && d->clock % 5 == 1)
        pressed |= PRESS_FIRE;
    if (f > 0.0 && fabs(l) < f * 0.25 && nearest < 260.0 && k->turbo > 40.0)
        pressed |= PRESS_TURBO;
    return pressed;
}

uint8_t arena_drive(arena_driver *d, const arena *s, int me) {
    const uint32_t now = d->clock++;
    if (now < d->think)
        return d->last;
    d->think = now + 7;
    d->last = think(d, s, me);
    // On its own, that ends in cars that circle each other and never press
    // anything new. So now and then, do something silly.
    d->luck = d->luck * 1103515245u + 12345u;
    if ((d->luck >> 16) % 6 == 0)
        d->last = (uint8_t)(d->luck >> 20 & 63);
    return d->last;
}
