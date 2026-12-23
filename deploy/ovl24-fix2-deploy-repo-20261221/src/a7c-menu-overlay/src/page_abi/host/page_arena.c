/* page_arena.c - fixed-capacity aligned LIFO arena, no allocation. */
#include "page_arena.h"

static void page_arena_zero(void *ptr, uint32_t bytes)
{
    unsigned char *p = (unsigned char *)ptr;
    uint32_t i;
    for (i = 0u; i < bytes; ++i) {
        p[i] = 0u;
    }
}

uint32_t page_arena_align(uint32_t bytes)
{
    uint32_t align = PAGE_ABI_STATE_ALIGNMENT;
    uint32_t mask = align - 1u;
    if (bytes > (0xFFFFFFFFu - mask)) {
        return 0xFFFFFFFFu;
    }
    return (bytes + mask) & ~mask;
}

void page_arena_init(page_arena_t *arena)
{
    uint32_t i;
    if (arena == (page_arena_t *)0) {
        return;
    }
    arena->top = 0u;
    arena->used = 0u;
    arena->high_water = 0u;
    arena->alloc_count = 0u;
    arena->free_count = 0u;
    for (i = 0u; i < PAGE_ABI_MAX_STACK_DEPTH; ++i) {
        arena->prev_used[i] = 0u;
    }
}

void *page_arena_alloc(page_arena_t *arena, uint32_t bytes)
{
    uint32_t start;
    uint32_t end;
    unsigned char *base;
    unsigned char *slice;

    if (arena == (page_arena_t *)0 || bytes == 0u) {
        return (void *)0;
    }
    if (arena->top >= PAGE_ABI_MAX_STACK_DEPTH) {
        return (void *)0;
    }

    base = &arena->storage.bytes[0];
    /* The union carries 8-byte-aligned members so base is aligned on the
     * supported targets; verify defensively without relying on C11 alignof. */
    if ((((uintptr_t)base) & (uintptr_t)(PAGE_ABI_STATE_ALIGNMENT - 1u)) != 0u) {
        return (void *)0;
    }

    start = page_arena_align(arena->used);
    if (start == 0xFFFFFFFFu || start > PAGE_ABI_STATE_ARENA_BYTES ||
        bytes > (PAGE_ABI_STATE_ARENA_BYTES - start)) {
        return (void *)0;
    }
    end = page_arena_align(start + bytes);
    if (end == 0xFFFFFFFFu || end > PAGE_ABI_STATE_ARENA_BYTES) {
        return (void *)0;
    }

    slice = base + start;
    page_arena_zero(slice, bytes);
    arena->prev_used[arena->top] = arena->used;
    arena->top++;
    arena->used = end;
    if (end > arena->high_water) {
        arena->high_water = end;
    }
    arena->alloc_count++;
    return (void *)slice;
}

int page_arena_free_last(page_arena_t *arena)
{
    if (arena == (page_arena_t *)0 || arena->top == 0u) {
        return 0;
    }
    arena->top--;
    arena->used = arena->prev_used[arena->top];
    arena->free_count++;
    return 1;
}

uint32_t page_arena_used(const page_arena_t *arena)
{
    if (arena == (const page_arena_t *)0) {
        return 0u;
    }
    return arena->used;
}

uint32_t page_arena_high_water(const page_arena_t *arena)
{
    if (arena == (const page_arena_t *)0) {
        return 0u;
    }
    return arena->high_water;
}