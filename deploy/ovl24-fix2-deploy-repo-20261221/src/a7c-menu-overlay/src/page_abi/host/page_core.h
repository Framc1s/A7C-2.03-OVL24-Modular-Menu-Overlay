/* page_core.h - host-side Menu Core: navigation stack, focus, suspend/resume,
 * OFF/native fallback, declarative navigation and bounded custom rendering.
 *
 * Host API only. Page modules never include this header and cannot call into
 * the core state machine. Core owns all lifecycle transitions; page callbacks
 * are invoked by the core and only receive leaf-local actions.
 */
#ifndef PAGE_CORE_H
#define PAGE_CORE_H

#include <stdint.h>
#include "page_abi.h"
#include "page_arena.h"
#include "page_registry.h"
#include "page_resource.h"
#include "page_backend.h"

/* Core result/event codes returned by page_core_dispatch() and
 * page_core_return_to_native(). Non-negative values are events the host menu
 * loop may react to; negative values are errors. */
#define PAGE_CORE_RC_OK 0
#define PAGE_CORE_RC_REDRAW 1
#define PAGE_CORE_RC_PUSHED 2
#define PAGE_CORE_RC_POPPED 3
#define PAGE_CORE_RC_SUSPENDED 4
#define PAGE_CORE_RC_RESUMED 5
#define PAGE_CORE_RC_NATIVE_FALLBACK 6
#define PAGE_CORE_RC_ITEM_ACTIVATED 7
#define PAGE_CORE_RC_NOT_HANDLED 8

#define PAGE_CORE_ERR_ARG (-1)
#define PAGE_CORE_ERR_STATE (-2)
#define PAGE_CORE_ERR_ARENA (-3)
#define PAGE_CORE_ERR_STACK_FULL (-4)
#define PAGE_CORE_ERR_PAGE_INIT (-5)
#define PAGE_CORE_ERR_PAGE_ENTER (-6)
#define PAGE_CORE_ERR_PAGE_ACTION (-7)
#define PAGE_CORE_ERR_PAGE_RENDER (-8)
#define PAGE_CORE_ERR_BAD_RESULT (-9)
#define PAGE_CORE_ERR_DRAW_BUDGET (-10)
#define PAGE_CORE_ERR_BACKEND (-11)
#define PAGE_CORE_ERR_NOT_FOUND (-12)
#define PAGE_CORE_ERR_NOT_ROOT (-13)
#define PAGE_CORE_ERR_NOT_OPEN (-14)

typedef enum page_core_mode {
    PAGE_CORE_MODE_EMPTY = 0,
    PAGE_CORE_MODE_ACTIVE = 1,
    PAGE_CORE_MODE_SUSPENDED = 2,
    PAGE_CORE_MODE_NATIVE_FALLBACK = 3
} page_core_mode_t;

/* Host adapters for storage, logging and resources. No allocator, no ticker
 * registration and no renderer/device addresses are exposed to pages. */
typedef struct page_host_ops {
    void *ctx;
    const page_resource_provider_t *resources;
    int32_t (*storage_get)(void *ctx, const char *page_id, const char *key,
                           int32_t *out);
    int32_t (*storage_set)(void *ctx, const char *page_id, const char *key,
                           int32_t value);
    void (*log_write)(void *ctx, uint32_t level, const char *page_id,
                      const char *message);
} page_host_ops_t;

typedef struct page_frame_ctx {
    uint32_t slot_mask_list;    /* bits 0..6: LIST slots submitted this frame */
    uint32_t slot_mask_option;  /* bits 0..5: OPTION slots submitted this frame */
    uint32_t focus_used;        /* 1 once template or page owns the single focus */
    uint32_t failed;            /* a command was rejected this frame */
} page_frame_ctx_t;

typedef struct page_event_binding {
    uint32_t active;            /* 1 while bound to a live generation */
    uint32_t generation;        /* host-issued binding generation */
    uint32_t next_seq;          /* next host-assigned seq (starts at 1) */
    uint32_t last_seq;          /* most recently enqueued seq */
    uint32_t has_progress;
    uint32_t progress_seq;
    int32_t progress_value;
    uint32_t has_terminal;
    uint32_t terminal_kind;
    uint32_t terminal_seq;
    int32_t terminal_value;
    uint32_t terminal_latched;  /* first terminal wins; later events dropped */
} page_event_binding_t;

typedef struct page_stack_entry {
    const page_validated_entry_t *validated;
    page_instance_t instance;
    uint32_t cursor;        /* declarative item index */
    uint32_t scroll;        /* declarative first visible row */
    uint32_t initialized;
    uint32_t entered;
    page_event_binding_t events; /* v1.1 per-binding event queue */
} page_stack_entry_t;

typedef struct page_core {
    const page_registry_t *registry;
    const page_render_backend_t *backend;
    page_host_ops_t host;
    page_arena_t arena;
    page_stack_entry_t stack[PAGE_ABI_MAX_STACK_DEPTH];
    uint32_t depth;
    page_core_mode_t mode;
    uint32_t focused;
    uint32_t frame_index;

    uint32_t last_draw_ops;
    uint32_t last_text_bytes;
    uint32_t frame_draw_ops;
    uint32_t frame_text_bytes;
    uint32_t frame_budget_exceeded;
    uint32_t in_custom_render;
    uint32_t backend_error;
    int32_t last_page_result;

    uint32_t last_input_code;
    uint32_t last_input_source;
    uint32_t last_input_repeat;

    /* Current page scope for service callbacks; points into stack[] during a
     * callback and is never page-writable. */
    const page_validated_entry_t *service_entry;

    /* ---- v1.1 strict path state (host-internal) ---- */
    page_frame_ctx_t frame;     /* implicit frame context, reset per render() */
    uint32_t in_action;         /* handle_action callback active */
    uint32_t in_event;          /* on_host_event callback active */
    uint32_t in_render;         /* strict render callback / frame active */
    uint32_t render_strict;     /* 1 while the active render belongs to strict path */
    uint32_t template_focus;    /* host template preset focus (1 = occupied) */
    uint32_t event_generation;  /* monotonically increasing binding generation */
    uint32_t reentrant_drops;   /* diagnostic counter */

    page_gfx_service_t gfx_service;
    page_gfx_service_t legacy_gfx_service;
    page_text_service_t text_service;
    page_input_service_t input_service;
    page_storage_service_t storage_service;
    page_resource_service_t resource_service;
    page_log_service_t log_service;
    page_ui_service_t ui_service;
    page_services_t services;
    uint32_t reserved;
} page_core_t;

int32_t page_core_init(page_core_t *core, const page_registry_t *registry,
                       const page_render_backend_t *backend,
                       const page_host_ops_t *host);

/* Tear down live pages (if any) and return the core to MODE_EMPTY. */
void page_core_deinit(page_core_t *core);

/* Open a root page (descriptor parent_id must be NULL/empty). Core allocates
 * state from its fixed arena, calls init and enter, and leaves rendering to a
 * separate page_core_render() call. */
int32_t page_core_open_root(page_core_t *core, const char *page_id);

/* Route one normalized input. BACK, SUSPEND, RESUME and OFF are always handled
 * by the core and never delivered to page_ops.handle_action(). */
int32_t page_core_dispatch(page_core_t *core, page_input_t input,
                           uint32_t source);

/* v1.1 host -> page event channel (L1-L11). Validates the event header,
 * enqueues into the current binding's bounded single-slot queues (progress
 * overwrite; terminal latched) and delivers one event when the page is top,
 * focused and not suspended. Returns PAGE_CORE_RC_OK, PAGE_CORE_RC_REDRAW
 * when on_host_event requested a redraw (host schedules one render after the
 * callback returns), PAGE_CORE_ERR_ARG for illegal events/logged rejects, or
 * PAGE_CORE_RC_NOT_HANDLED when no live binding exists. */
int32_t page_core_host_event(page_core_t *core,
                             const page_host_event_t *event);

/* Host template preset focus (e.g. primary button / modal template focus).
 * When set before render, the page's first focus command in that frame is
 * rejected as a second focus (implicit frame single-focus rule). */
void page_core_set_template_focus(page_core_t *core, uint32_t preset);

/* Draw the active page through the bound renderer backend. The caller invokes
 * this after an event that needs a repaint. Bounded drawing applies to custom
 * pages; declarative pages are handed to backend->present_declarative(). */
int32_t page_core_render(page_core_t *core);

/* Explicit OFF/stock fallback: unwind all pages top-down (exit if entered,
 * deinit, arena release) and enter MODE_NATIVE_FALLBACK. */
int32_t page_core_return_to_native(page_core_t *core, uint32_t reason);

/* Read-only session accessors. Indices are never persistent page identity. */
page_core_mode_t page_core_mode(const page_core_t *core);
uint32_t page_core_stack_depth(const page_core_t *core);
int page_core_is_focused(const page_core_t *core);
const char *page_core_current_page_id(const page_core_t *core);
const char *page_core_page_id_at(const page_core_t *core, uint32_t stack_index);
uint32_t page_core_cursor(const page_core_t *core);
uint32_t page_core_scroll(const page_core_t *core);
uint32_t page_core_frame_index(const page_core_t *core);
uint32_t page_core_last_draw_ops(const page_core_t *core);
uint32_t page_core_last_text_bytes(const page_core_t *core);
int32_t page_core_last_page_result(const page_core_t *core);
uint32_t page_core_arena_used(const page_core_t *core);

/* Sorted discovery helpers for the host's (future) root/child menu listing.
 * Entries are ordered by descriptor sort_order then page_id. */
const page_descriptor_t *page_core_root_at(const page_core_t *core,
                                            uint32_t index);
const page_descriptor_t *page_core_child_at(const page_core_t *core,
                                             const char *parent_id,
                                             uint32_t index);

#endif /* PAGE_CORE_H */