/* page_arena.h - fixed-size LIFO page state arena owned by Menu Core.
 *
 * Pages never allocate. Core allocates one slice per live page instance in
 * stack order and releases slices in reverse order. The arena has no heap
 * dependency and is a plain fixed BSS/struct member.
 */
#ifndef PAGE_ARENA_H
#define PAGE_ARENA_H

#include <stdint.h>
#include "page_abi_limits.h"

typedef union page_arena_storage {
    uint64_t align_u64;
    double align_double;
    void *align_ptr;
    unsigned char bytes[PAGE_ABI_STATE_ARENA_BYTES];
} page_arena_storage_t;

typedef struct page_arena {
    page_arena_storage_t storage;
    uint32_t prev_used[PAGE_ABI_MAX_STACK_DEPTH];
    uint32_t top;
    uint32_t used;
    uint32_t high_water;
    uint32_t alloc_count;
    uint32_t free_count;
} page_arena_t;

void page_arena_init(page_arena_t *arena);

/* Allocate a zeroed, PAGE_ABI_STATE_ALIGNMENT-aligned slice. Returns NULL if
 * bytes == 0, capacity is exhausted, or the LIFO depth cap is reached. */
void *page_arena_alloc(page_arena_t *arena, uint32_t bytes);

/* Release the most recently allocated slice. Returns 1 on success, 0 if the
 * arena is empty. */
int page_arena_free_last(page_arena_t *arena);

uint32_t page_arena_used(const page_arena_t *arena);
uint32_t page_arena_high_water(const page_arena_t *arena);

/* Rounds a state request up to the allocation alignment. Used by both the
 * host validator's chain-budget check and the arena itself. */
uint32_t page_arena_align(uint32_t bytes);

#endif /* PAGE_ARENA_H */