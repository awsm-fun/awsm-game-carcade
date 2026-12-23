// block.c — see block.h.

#include "sim/block.h"

#include <box3d/box3d.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Box3D keeps its worlds in a global array, outside what its allocator hands
// out, so the first world and the two counters are saved too. The type is in
// one of its private headers.
#include "physics_world.h"

extern b3World b3_worlds[B3_MAX_WORLDS];
extern b3AtomicInt b3_worldCount;
extern int b3_maxWorldCount;

enum {
    BLOCK_BYTES = 12 << 20,
    BLOCK_FIRST = 4096, // the block's own bookkeeping comes before this
    BLOCK_ALIGN = 64,
    BLOCK_SMALLEST = 6, // sizes are powers of two, from 64 bytes up
    BLOCK_CLASSES = 32,
};

typedef struct free_node {
    struct free_node *next;
} free_node;

// At the start of the block, so that it is saved and restored with the rest.
typedef struct block_head {
    size_t top; // everything from here on is untouched
    free_node *free[BLOCK_CLASSES];
} block_head;

static_assert(sizeof(block_head) <= BLOCK_FIRST, "the bookkeeping outgrew its place");

static _Alignas(BLOCK_ALIGN) unsigned char block[BLOCK_BYTES];

typedef struct save_head {
    size_t top;
    int world_count;
    int max_world_count;
    b3World world;
} save_head;

static block_head *head(void) {
    return (block_head *)(void *)block;
}

static int size_class(size_t size) {
    int c = BLOCK_SMALLEST;
    while (((size_t)1 << c) < size) {
        c += 1;
    }
    return c;
}

static void *take(size_t size, int32_t alignment) {
    (void)alignment; // never more than BLOCK_ALIGN
    int c = size_class(size);
    free_node *node = head()->free[c];
    if (node != nullptr) {
        head()->free[c] = node->next;
        return node;
    }
    size_t bytes = (size_t)1 << c;
    if (head()->top + bytes > BLOCK_BYTES) {
        // Going on would give this player a different match than the others.
        fprintf(stderr, "sim: the match outgrew its %d bytes\n", BLOCK_BYTES);
        abort();
    }
    void *memory = block + head()->top;
    head()->top += bytes;
    return memory;
}

static void give_back(void *memory, size_t size) {
    if (memory == nullptr) {
        return;
    }
    int c = size_class(size);
    free_node *node = memory;
    node->next = head()->free[c];
    head()->free[c] = node;
}

void block_reset(void) {
    b3SetAllocator(take, give_back);
    memset(block, 0, head()->top > BLOCK_FIRST ? head()->top : BLOCK_FIRST);
    head()->top = BLOCK_FIRST;
    memset(&b3_worlds[0], 0, sizeof b3_worlds[0]);
    memset(&b3_worldCount, 0, sizeof b3_worldCount);
    b3_maxWorldCount = 0;
}

void *block_alloc(size_t size) {
    void *memory = take(size, BLOCK_ALIGN);
    memset(memory, 0, size);
    return memory;
}

size_t block_save_size(void) {
    return sizeof(save_head) + head()->top;
}

size_t block_save(void *to, size_t capacity) {
    size_t size = block_save_size();
    if (size > capacity) {
        return 0;
    }
    save_head saved;
    memset(&saved, 0, sizeof saved);
    saved.top = head()->top;
    memcpy(&saved.world_count, &b3_worldCount, sizeof saved.world_count);
    saved.max_world_count = b3_maxWorldCount;
    memcpy(&saved.world, &b3_worlds[0], sizeof saved.world);
    memcpy(to, &saved, sizeof saved);
    memcpy((unsigned char *)to + sizeof saved, block, saved.top);
    return size;
}

void block_restore(const void *from) {
    const save_head *saved = from;
    memcpy(&b3_worldCount, &saved->world_count, sizeof saved->world_count);
    b3_maxWorldCount = saved->max_world_count;
    memcpy(&b3_worlds[0], &saved->world, sizeof saved->world);
    memcpy(block, (const unsigned char *)from + sizeof *saved, saved->top);
}
