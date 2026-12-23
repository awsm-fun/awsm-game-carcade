// RUNTIME: shared by every game; your game goes in app/src/game/ and dom/game.js
//
// Tests for bridge.c: the block layout, the event rings and the snapshot seqlock.

#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "runtime/bridge.h"
#include "runtime/check.h"

static uint32_t ring_end(bridge_header *b, int which) {
    return b->ring_offset[which] + b->ring_header_size + BRIDGE_RING_CAPACITY * b->record_size;
}

static void test_layout(void) {
    bridge_header *b = bridge_create(120.0f);
    CHECK(b != nullptr);
    if (b == nullptr) {
        return;
    }

    CHECK((uintptr_t)b % BRIDGE_ALIGN == 0);
    CHECK(b->magic == BRIDGE_MAGIC);
    CHECK(b->version == BRIDGE_VERSION);
    CHECK(b->header_size == sizeof(bridge_header));
    CHECK(b->total_size == bridge_block_size());
    CHECK(b->step_hz == 120.0f);

    // Every section on its own cache line, in order, without overlaps.
    CHECK(b->input_offset % BRIDGE_ALIGN == 0);
    CHECK(b->stats_offset % BRIDGE_ALIGN == 0);
    CHECK(b->snapshot_offset % BRIDGE_ALIGN == 0);
    CHECK(b->snapshot_stride % BRIDGE_ALIGN == 0);
    CHECK(b->input_offset >= b->header_size);
    CHECK(b->input_size == sizeof(bridge_input));
    CHECK(b->stats_offset >= b->input_offset + b->input_size);
    CHECK(b->stats_size == sizeof(bridge_stats));
    CHECK(b->snapshot_offset >= b->stats_offset + b->stats_size);

    CHECK(b->snapshot_count == BRIDGE_SNAPSHOT_COUNT);
    CHECK(b->snapshot_header_size == sizeof(bridge_snapshot_header));
    CHECK(b->pose_capacity == BRIDGE_POSE_CAPACITY);
    CHECK(b->pose_stride == sizeof(bridge_pose));
    CHECK(b->snapshot_stride >= b->snapshot_header_size + b->pose_capacity * b->pose_stride);

    CHECK(b->ring_header_size == sizeof(bridge_ring));
    CHECK(b->record_size == sizeof(bridge_record));
    uint32_t end = b->snapshot_offset + b->snapshot_count * b->snapshot_stride;
    for (int i = 0; i < BRIDGE_RING_COUNT; ++i) {
        CHECK(b->ring_offset[i] % BRIDGE_ALIGN == 0);
        CHECK(b->ring_offset[i] >= end);
        end = ring_end(b, i);
        bridge_ring *ring = bridge_get_ring(b, i);
        CHECK(ring->capacity == BRIDGE_RING_CAPACITY);
        CHECK(atomic_load(&ring->head) == 0);
        CHECK(atomic_load(&ring->tail) == 0);
    }
    CHECK(b->timing_offset % BRIDGE_ALIGN == 0);
    CHECK(b->timing_offset >= end);
    CHECK(b->timing_capacity == BRIDGE_TIMING_CAPACITY);
    CHECK(b->timing_stride == sizeof(bridge_timing));
    end = b->timing_offset + b->timing_capacity * b->timing_stride;
    CHECK(end <= b->hud_offset);
    end = b->hud_offset + (uint32_t)sizeof(bridge_hud);
    for (int i = 0; i < BRIDGE_BYTES_COUNT; ++i) {
        CHECK(b->bytes_offset[i] % BRIDGE_ALIGN == 0);
        CHECK(b->bytes_offset[i] >= end);
        end = b->bytes_offset[i] + b->bytes_header_size + BRIDGE_BYTES_CAPACITY;
        CHECK(bridge_get_bytes(b, i)->capacity == BRIDGE_BYTES_CAPACITY);
    }
    CHECK(end <= b->total_size);

    // Freshly zeroed.
    CHECK(atomic_load(&b->frame_tick) == 0);
    CHECK(atomic_load(&b->latest_step) == 0);
    CHECK(atomic_load(&bridge_get_input(b)->keys[0]) == 0);
    CHECK(atomic_load(&bridge_get_stats(b)->frame_count) == 0);

    bridge_destroy(b);
}

static void test_timing_table(void) {
    bridge_header *b = bridge_create(60.0f);
    bridge_timing *table = (bridge_timing *)(void *)((unsigned char *)b + b->timing_offset);

    CHECK(atomic_load(&table[1].kind) == BRIDGE_TIMING_UNUSED);
    bridge_timing_name(b, 1, BRIDGE_TIMING_PHYSICS_STAGE, "collide");
    CHECK(atomic_load(&table[1].kind) == BRIDGE_TIMING_PHYSICS_STAGE);
    CHECK(strcmp(table[1].name, "collide") == 0);

    // Totals are in nanoseconds; the count is how many steps they cover.
    bridge_timing_add(b, 1, 0.0015); // 1.5 microseconds
    bridge_timing_add(b, 1, 0.0005);
    CHECK(atomic_load(&table[1].total_ns) == 2000u);
    CHECK(atomic_load(&table[1].count) == 2u);

    // The renderer's entries are not the app's to write.
    bridge_timing_name(b, BRIDGE_TIMING_APP_SLOTS, BRIDGE_TIMING_APP_PHASE, "not mine");
    bridge_timing_add(b, BRIDGE_TIMING_APP_SLOTS, 1.0);
    CHECK(atomic_load(&table[BRIDGE_TIMING_APP_SLOTS].kind) == BRIDGE_TIMING_UNUSED);
    CHECK(atomic_load(&table[BRIDGE_TIMING_APP_SLOTS].count) == 0u);

    // The page turns detail on and off through the stats section.
    CHECK(bridge_detail(b) == 0);
    atomic_store(&bridge_get_stats(b)->detail, BRIDGE_DETAIL_APP | BRIDGE_DETAIL_PHYSICS);
    CHECK(bridge_detail(b) == (BRIDGE_DETAIL_APP | BRIDGE_DETAIL_PHYSICS));

    bridge_destroy(b);
}

static void test_init_rejects_bad_memory(void) {
    size_t size = bridge_block_size();
    unsigned char *memory = aligned_alloc(BRIDGE_ALIGN, size + BRIDGE_ALIGN);
    CHECK(memory != nullptr);
    if (memory == nullptr) {
        return;
    }
    CHECK(bridge_init(nullptr, size, 60.0f) == nullptr);
    CHECK(bridge_init(memory, size - 1, 60.0f) == nullptr);    // too small
    CHECK(bridge_init(memory + 4, size, 60.0f) == nullptr);    // misaligned
    CHECK(bridge_init(memory, size, 60.0f) == (void *)memory); // just right
    free(memory);
}

static bridge_record make_record(uint32_t type, uint32_t value) {
    bridge_record rec = {.type = type, .step = value};
    rec.u[0] = value;
    rec.u[13] = ~value;
    return rec;
}

static void test_ring_fifo_and_wraparound(void) {
    bridge_header *b = bridge_create(60.0f);
    bridge_ring *ring = bridge_get_ring(b, BRIDGE_RING_DOM_TO_APP);
    bridge_record out;

    CHECK(!bridge_ring_pop(ring, &out)); // empty

    // Go round the ring several times, keeping a few records in flight so
    // the slot index wraps while the ring is part-full.
    uint32_t next_in = 0;
    uint32_t next_out = 0;
    for (int round = 0; round < 4 * (int)BRIDGE_RING_CAPACITY; ++round) {
        for (int k = 0; k < 3; ++k) {
            bridge_record rec = make_record(BRIDGE_EV_KEY, next_in++);
            CHECK(bridge_ring_push(ring, &rec));
        }
        for (int k = 0; k < 3; ++k) {
            CHECK(bridge_ring_pop(ring, &out));
            CHECK(out.type == BRIDGE_EV_KEY);
            CHECK(out.u[0] == next_out);
            CHECK(out.u[13] == ~next_out);
            next_out++;
        }
    }
    CHECK(!bridge_ring_pop(ring, &out));
    CHECK(atomic_load(&ring->dropped) == 0);

    bridge_destroy(b);
}

static void test_ring_full_drops(void) {
    bridge_header *b = bridge_create(60.0f);
    bridge_ring *ring = bridge_get_ring(b, BRIDGE_RING_APP_TO_DOM);
    bridge_record out;

    for (uint32_t i = 0; i < BRIDGE_RING_CAPACITY; ++i) {
        bridge_record rec = make_record(BRIDGE_CUE, i);
        CHECK(bridge_ring_push(ring, &rec));
    }
    bridge_record extra = make_record(BRIDGE_CUE, 9999);
    CHECK(!bridge_ring_push(ring, &extra)); // full: dropped, not overwritten
    CHECK(atomic_load(&ring->dropped) == 1);

    CHECK(bridge_ring_pop(ring, &out));
    CHECK(out.u[0] == 0);                  // the oldest survived
    CHECK(bridge_ring_push(ring, &extra)); // room again

    uint32_t count = 0;
    uint32_t last = 0;
    while (bridge_ring_pop(ring, &out)) {
        last = out.u[0];
        count++;
    }
    CHECK(count == BRIDGE_RING_CAPACITY);
    CHECK(last == 9999);

    bridge_destroy(b);
}

static void test_ring_counter_wrap(void) {
    // head/tail are free-running u32 counters; they must survive 2^32.
    bridge_header *b = bridge_create(60.0f);
    bridge_ring *ring = bridge_get_ring(b, BRIDGE_RING_RENDERER_TO_APP);
    atomic_store(&ring->head, UINT32_MAX - 2u);
    atomic_store(&ring->tail, UINT32_MAX - 2u);

    for (uint32_t i = 0; i < 6; ++i) {
        bridge_record rec = make_record(BRIDGE_SCENE_COLLIDER, i);
        CHECK(bridge_ring_push(ring, &rec));
    }
    CHECK(atomic_load(&ring->head) == 3u); // wrapped past zero
    bridge_record out;
    for (uint32_t i = 0; i < 6; ++i) {
        CHECK(bridge_ring_pop(ring, &out));
        CHECK(out.u[0] == i);
    }
    CHECK(!bridge_ring_pop(ring, &out));

    bridge_destroy(b);
}

// ── Byte rings ──

static uint8_t sent[BRIDGE_MESSAGE_MAX], got[BRIDGE_MESSAGE_MAX];

static void fill(uint8_t *bytes, uint32_t length, uint32_t seed) {
    for (uint32_t i = 0; i < length; ++i) {
        bytes[i] = (uint8_t)(seed * 31u + i * 7u);
    }
}

// Messages of every length come out whole and in order, also those that go
// round the end of the ring, and when the counters wrap at 2^32.
static void test_bytes_of_any_length(void) {
    bridge_header *b = bridge_create(60.0f);
    bridge_bytes *ring = bridge_get_bytes(b, BRIDGE_BYTES_DOM_TO_APP);
    const uint32_t start = 0u - 3u * BRIDGE_BYTES_CAPACITY; // wraps on the way
    atomic_store(&ring->head, start);
    atomic_store(&ring->tail, start);
    bridge_message out;
    CHECK(!bridge_bytes_pop(ring, &out, got));
    uint32_t next_read = 0, length_of[4000];
    for (uint32_t i = 0; i < 4000; ++i) {
        length_of[i] = i < 40 ? i : i == 40 ? BRIDGE_MESSAGE_MAX : (i * 7919u) % 1101u;
        fill(sent, length_of[i], i);
        bridge_message in = {.length = length_of[i], .type = i, .u = {i ^ 5u, ~i}};
        CHECK(bridge_bytes_push(ring, &in, sent, false));
        while (next_read + 9 < i || (i == 3999 && next_read < 4000)) {
            bool right = bridge_bytes_pop(ring, &out, got) && out.type == next_read &&
                         out.length == length_of[next_read] && out.u[0] == (next_read ^ 5u) &&
                         out.u[1] == ~next_read;
            fill(sent, length_of[next_read], next_read);
            right = right && memcmp(sent, got, length_of[next_read]) == 0;
            CHECK(right);
            next_read += 1;
        }
    }
    CHECK(!bridge_bytes_pop(ring, &out, got));
    CHECK(atomic_load(&ring->head) < start); // it did wrap
    CHECK(atomic_load(&ring->dropped) == 0 && atomic_load(&ring->broken) == 0);
    bridge_destroy(b);
}

// All that three players send at once to someone who comes back.
static void test_bytes_hold_a_burst(void) {
    bridge_header *b = bridge_create(60.0f);
    bridge_bytes *ring = bridge_get_bytes(b, BRIDGE_BYTES_DOM_TO_APP);
    for (int i = 0; i < 3 * 40; ++i) {
        CHECK(bridge_bytes_push(ring, &(bridge_message){.length = 1100}, sent, true));
    }
    bridge_destroy(b);
}

static void test_bytes_full(void) {
    bridge_header *b = bridge_create(60.0f);
    bridge_bytes *ring = bridge_get_bytes(b, BRIDGE_BYTES_APP_TO_DOM);
    const bridge_message packet = {.length = 1000, .type = 1}, answer = {.length = 64, .type = 2};
    fill(sent, 1000, 3);
    uint32_t packets = 0, answers = 0;
    while (bridge_bytes_push(ring, &packet, sent, true)) {
        packets += 1;
    }
    CHECK(atomic_load(&ring->dropped) == 1);
    // There is still room for what may not get lost.
    while (bridge_bytes_push(ring, &answer, sent, false)) {
        answers += 1;
    }
    CHECK(answers >= BRIDGE_BYTES_KEPT / 80u);
    CHECK(atomic_load(&ring->dropped) == 2);
    CHECK(atomic_load(&ring->head) <= BRIDGE_BYTES_CAPACITY);
    // What was refused left no trace, and what got in is unharmed.
    bridge_message out;
    for (uint32_t i = 0; i < packets + answers; ++i) {
        CHECK(bridge_bytes_pop(ring, &out, got) && out.type == (i < packets ? 1u : 2u));
        CHECK(memcmp(sent, got, out.length) == 0);
    }
    CHECK(!bridge_bytes_pop(ring, &out, got));
    // Longer than any message may be.
    CHECK(!bridge_bytes_push(ring, &(bridge_message){.length = BRIDGE_MESSAGE_MAX + 1u}, sent,
                             false));
    CHECK(!bridge_bytes_push(ring, &(bridge_message){.length = UINT32_MAX}, sent, false));
    CHECK(atomic_load(&ring->broken) == 0);
    bridge_destroy(b);
}

// Counters and lengths that make no sense. The sanitizers of the debug build
// notice a read or write outside; here the reader starts afresh every time.
static void test_bytes_believe_nothing(void) {
    bridge_header *b = bridge_create(60.0f);
    bridge_bytes *ring = bridge_get_bytes(b, BRIDGE_BYTES_APP_TO_DOM); // last in the block
    bridge_message out;
    const struct {
        uint32_t tail, waiting, length;
    } CASES[] = {
        {0, 16, 4},                // longer than what is there
        {0, 64, UINT32_MAX},       // rounding it up gives 0
        {0, 64, UINT32_MAX - 15u}, // with its head, too
        {0, BRIDGE_BYTES_CAPACITY, BRIDGE_MESSAGE_MAX + 1u},
        {0, BRIDGE_BYTES_CAPACITY + 4u, 8}, // more than fits
        {0, UINT32_MAX - 3u, 8},            // the reader is ahead
        {0, 8, 0},                          // half a head
        {0, 30, 4},                         // not whole words
        {2, 64, 4},
        {BRIDGE_BYTES_CAPACITY - 4u, 16, 1}, // round the end
    };
    for (size_t i = 0; i < sizeof CASES / sizeof CASES[0]; ++i) {
        uint32_t tail = CASES[i].tail;
        memset(ring + 1, 0, BRIDGE_BYTES_CAPACITY);
        memcpy((uint8_t *)(ring + 1) + tail, &CASES[i].length, 4);
        atomic_store(&ring->tail, tail);
        atomic_store(&ring->head, tail + CASES[i].waiting);
        CHECK(!bridge_bytes_pop(ring, &out, got));
        CHECK(atomic_load(&ring->broken) == i + 1);
        CHECK(atomic_load(&ring->tail) == atomic_load(&ring->head));
    }
    // And it works again afterwards.
    atomic_store(&ring->head, 0);
    atomic_store(&ring->tail, 0);
    CHECK(bridge_bytes_push(ring, &(bridge_message){.length = 5, .type = 9}, sent, false));
    CHECK(bridge_bytes_pop(ring, &out, got) && out.type == 9 && out.length == 5);
    // A reader that claims to be ahead: nothing is written.
    atomic_store(&ring->tail, atomic_load(&ring->head) + 4u);
    CHECK(!bridge_bytes_push(ring, &(bridge_message){.length = 5}, sent, false));
    bridge_destroy(b);
}

static void test_snapshot_seqlock(void) {
    bridge_header *b = bridge_create(60.0f);

    bridge_snapshot_header *snap = bridge_snapshot_begin(b, 1);
    CHECK(atomic_load(&snap->version) % 2 == 1); // odd while writing
    CHECK(atomic_load(&b->latest_step) == 0);    // not published yet
    CHECK((unsigned char *)bridge_snapshot_poses(snap) ==
          (unsigned char *)snap + b->snapshot_header_size);
    snap->pose_count = 1;
    bridge_snapshot_poses(snap)[0].flags = BRIDGE_POSE_ACTIVE;
    bridge_snapshot_publish(b, snap);
    CHECK(atomic_load(&snap->version) == 2);
    CHECK(snap->step == 1);
    CHECK(atomic_load(&b->latest_step) == 1);

    // Step 1 + count lands in the same slot and bumps the same seqlock.
    uint32_t again = 1 + BRIDGE_SNAPSHOT_COUNT;
    bridge_snapshot_header *reused = bridge_snapshot_begin(b, again);
    CHECK(reused == snap);
    bridge_snapshot_publish(b, reused);
    CHECK(atomic_load(&snap->version) == 4);
    CHECK(snap->step == again);
    CHECK(atomic_load(&b->latest_step) == again);

    // Consecutive steps use consecutive slots, one stride apart.
    bridge_snapshot_header *next = bridge_snapshot_begin(b, again + 1);
    CHECK((unsigned char *)next == (unsigned char *)snap + b->snapshot_stride);
    bridge_snapshot_publish(b, next);

    bridge_destroy(b);
}

static void test_input_readers(void) {
    bridge_header *b = bridge_create(60.0f);
    bridge_input *input = bridge_get_input(b);

    CHECK(bridge_canvas_aspect(input) == 1.0f); // no size reported yet
    atomic_store(&input->canvas_width, 1600u);
    atomic_store(&input->canvas_height, 800u);
    CHECK(bridge_canvas_aspect(input) == 2.0f);

    atomic_store(&input->keys[0], 1u << BRIDGE_KEY_FORWARD);
    atomic_store(&input->keys[1], 1u << (40 - 32));
    CHECK(bridge_key_held(input, BRIDGE_KEY_FORWARD));
    CHECK(!bridge_key_held(input, BRIDGE_KEY_BACK));
    CHECK(bridge_key_held(input, 40));
    CHECK(!bridge_key_held(input, 1000)); // out of range is simply "not held"

    // The page writes f32 bit patterns into u32 words.
    float x = -0.25f;
    float y = 0.75f;
    uint32_t bits;
    memcpy(&bits, &x, sizeof bits);
    atomic_store(&input->pointer_ndc_x, bits);
    memcpy(&bits, &y, sizeof bits);
    atomic_store(&input->pointer_ndc_y, bits);
    CHECK(bridge_pointer_ndc_x(input) == -0.25f);
    CHECK(bridge_pointer_ndc_y(input) == 0.75f);

    bridge_destroy(b);
}

static void test_frame_tick(void) {
    bridge_header *b = bridge_create(60.0f);
    uint32_t tick = bridge_frame_tick(b);
    bridge_signal_frame(b);
    bridge_signal_frame(b);
    CHECK(bridge_frame_tick(b) == tick + 2);
    // Every frame wakes the app; the page can wake it without one.
    uint32_t woken = bridge_wake_count(b);
    CHECK(woken == 2);
    bridge_wake(b);
    CHECK(bridge_wake_count(b) == woken + 1 && bridge_frame_tick(b) == tick + 2);
    bridge_wait(b, woken, 0.0);

    // No frame time until a renderer stores one; then always the latest.
    uint32_t time_us = 77;
    CHECK(!bridge_frame_time(b, &time_us));
    CHECK(time_us == 77);
    bridge_signal_frame_at(b, 0xFFFFFFF0u);
    CHECK(bridge_frame_tick(b) == tick + 3);
    CHECK(bridge_frame_time(b, &time_us) && time_us == 0xFFFFFFF0u);
    bridge_signal_frame_at(b, 0u); // wrapped; a frame time of 0 is still valid
    CHECK(bridge_frame_time(b, &time_us) && time_us == 0u);
    bridge_destroy(b);
}

static void test_hash(void) {
    // Published FNV-1a 32-bit test vectors. bridge.js and bridge.rs must agree.
    CHECK(bridge_hash("") == 2166136261u);
    CHECK(bridge_hash("a") == 0xe40c292cu);
    CHECK(bridge_hash("foobar") == 0xbf9cf968u);
    CHECK(bridge_hash("Ball") != bridge_hash("ball"));
}

int main(void) {
    test_layout();
    test_init_rejects_bad_memory();
    test_ring_fifo_and_wraparound();
    test_ring_full_drops();
    test_ring_counter_wrap();
    test_bytes_of_any_length();
    test_bytes_hold_a_burst();
    test_bytes_full();
    test_bytes_believe_nothing();
    test_snapshot_seqlock();
    test_input_readers();
    test_timing_table();
    test_frame_tick();
    test_hash();
    return check_report();
}
