/* page_abi_limits.h - fixed host policy limits for the v1 page ABI.
 *
 * These constants describe the host build's bounded resources. They are not
 * embedded in page structs and may be raised by a host without breaking an
 * existing page binary. Lowering a limit can cause previously valid pages to be
 * rejected by the host validator, so it is a host policy change that needs the
 * same review as a page-table change.
 */
#ifndef PAGE_ABI_LIMITS_H
#define PAGE_ABI_LIMITS_H

/* Logical host frame. Drawing commands use these coordinates; the host
 * renderer backend is free to scale or map them to its own UI primitives. */
#define PAGE_ABI_FRAME_WIDTH 640u
#define PAGE_ABI_FRAME_HEIGHT 480u

/* Fixed page state arena owned by Menu Core. The validator checks both the
 * per-page request and the worst-case root-to-child chain against this size;
 * page_arena_alloc() enforces it again at runtime. */
#define PAGE_ABI_STATE_ARENA_BYTES 4096u
#define PAGE_ABI_STATE_ALIGNMENT 8u

#define PAGE_ABI_MAX_PAGES 32u
#define PAGE_ABI_MAX_STACK_DEPTH 8u
#define PAGE_ABI_MAX_PAGE_ID_LEN 48u
#define PAGE_ABI_MAX_TITLE_LEN 96u
#define PAGE_ABI_MAX_STORAGE_KEY_LEN 32u

/* Declarative page limits (the host still renders via its existing list/grid
 * renderer; these only bound descriptor validation). */
#define PAGE_ABI_MAX_DECL_ITEMS 32u
#define PAGE_ABI_MAX_DECL_GRID_ROWS 16u
#define PAGE_ABI_MAX_DECL_GRID_COLS 8u

/* Per-page resource manifest and global registry resource policy. */
#define PAGE_ABI_MAX_RESOURCES_PER_PAGE 8u
#define PAGE_ABI_MAX_RESOURCE_BYTES 16384u
#define PAGE_ABI_PAGE_RESOURCE_BUDGET_BYTES 32768u
#define PAGE_ABI_REGISTRY_RESOURCE_BUDGET_BYTES 65536u

/* Bounded drawing budget for one custom-page frame. Exceeding either budget
 * fails the frame and stops further backend calls; the page cannot allocate or
 * start a ticker to escape this budget. */
#define PAGE_ABI_DRAW_BUDGET_OPS 48u
#define PAGE_ABI_DRAW_BUDGET_TEXT_BYTES 768u

#endif /* PAGE_ABI_LIMITS_H */