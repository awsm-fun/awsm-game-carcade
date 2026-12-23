// block.h — the one block of memory a match lives in.
//
// Box3D can't go back to an earlier moment, but it lets us provide its memory.
// So everything it allocates, and the match's own state beside it, is in one
// block that never moves. Copying the block out and back in later restores the
// match exactly, to the last bit.
//
// There is one block, so one match at a time. Never load a saved block that
// came from another player: it is full of pointers.

#ifndef SIM_BLOCK_H
#define SIM_BLOCK_H

#include <stddef.h>

// Empties the block and forgets every Box3D world, so that the next one is
// made exactly as the first one was. Call it before b3CreateWorld().
void block_reset(void);

// Zeroed memory in the block, for the match's own state. Gone with the next
// block_reset().
void *block_alloc(size_t size);

// Bytes block_save() writes now.
size_t block_save_size(void);

// Copies the match out. Returns the bytes written, or 0 if `capacity` is too
// small.
size_t block_save(void *to, size_t capacity);

// Puts back what block_save() wrote, in this run of the program.
void block_restore(const void *from);

#endif // SIM_BLOCK_H
