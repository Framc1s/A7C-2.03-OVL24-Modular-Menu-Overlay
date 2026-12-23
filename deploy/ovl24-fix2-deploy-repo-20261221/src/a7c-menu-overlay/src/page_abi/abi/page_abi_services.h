/* page_abi_services.h - host-provided service handles for page modules.
 *
 * Pages never receive renderer globals, widget-pool pointers, Sony device
 * addresses or font/image handles. They receive this versioned table of opaque
 * service handles. The official renderer backend (widget/font build or SD
 * composite-image build) sits behind the host implementation of these
 * services; replacing it must not change page source.
 */
#ifndef PAGE_ABI_SERVICES_H
#define PAGE_ABI_SERVICES_H

#include <stdint.h>
#include "page_abi_version.h"
#include "page_abi_status.h"
#include "page_abi_limits.h"

/* Logical rectangle in the 640x480 host frame. No pixel color, font id,
 * glyph id, texture handle or asset sheet id is part of this ABI. */
typedef struct page_rect {
    int16_t x;
    int16_t y;
    uint16_t w;
    uint16_t h;
} page_rect_t;

/* Semantic drawing styles. Values are fixed for ABI v1; new values may be
 * appended in a minor revision. The backend maps them to its own visuals.
 * v1.1 appends styles 5..11. ROW/OPTION_ROW/RADIO are expanded ONLY by the
 * host from submit_row on the strict path; pages must not send them through
 * raw page_gfx.panel there. TOGGLE_TRACK is legacy-only (minor=0 path). */
enum {
    PAGE_PANEL_BODY = 1,
    PAGE_PANEL_ROW = 2,
    PAGE_PANEL_TOGGLE_TRACK = 3,
    PAGE_PANEL_FOOTER = 4,
    /* ---- v1.1 appended ---- */
    PAGE_PANEL_OPTION_ROW = 5,
    PAGE_PANEL_RADIO = 6,
    PAGE_PANEL_OPTION_BOX = 7,
    PAGE_PANEL_PROGRESS = 8,
    PAGE_PANEL_BUTTON = 9,
    PAGE_PANEL_TRIANGLE = 10,
    PAGE_PANEL_TICK_MARK = 11
};

/* Host-internal markers on the expanded ROW primitive emitted by submit_row.
 * Raw page panel commands in the strict path must keep flags == 0. */
#define PAGE_PANEL_FLAG_ROW_ARROW (1u << 0) /* right arrow indicator */
#define PAGE_PANEL_FLAG_HOST_ROW  (1u << 1) /* expanded by submit_row (host-internal) */

enum {
    PAGE_TEXT_TITLE = 1,
    PAGE_TEXT_LABEL = 2,
    PAGE_TEXT_VALUE = 3,
    PAGE_TEXT_HINT = 4,
    /* ---- v1.1 appended ---- */
    PAGE_TEXT_DIALOG_TITLE = 5   /* MODAL_DIALOG unique title slot */
};

/* v1.1 text flags for raw page_gfx.text (strict path). Legacy ignores. */
#define PAGE_TEXT_FLAG_DISABLED (1u << 0)
#define PAGE_TEXT_FLAG_ALIGN_RIGHT (1u << 1)

enum {
    PAGE_SELECTION_FOCUS = 1
};

typedef struct page_draw_panel {
    page_rect_t rect;
    uint16_t style;      /* PAGE_PANEL_* */
    uint16_t state;      /* semantic state, e.g. 0/1 for a toggle track */
    uint16_t flags;      /* must be 0 for raw page strict commands */
    uint16_t reserved;
} page_draw_panel_t;

typedef struct page_draw_selection {
    page_rect_t rect;
    uint16_t style;      /* PAGE_SELECTION_* */
    uint16_t state;
    uint16_t flags;
    uint16_t reserved;
} page_draw_selection_t;

typedef struct page_draw_text {
    page_rect_t rect;
    uint16_t style;      /* PAGE_TEXT_* */
    uint16_t flags;      /* PAGE_TEXT_FLAG_* (v1.1) */
    uint32_t reserved;
    const char *utf8;    /* NUL-terminated UTF-8, owned by the page for the call */
} page_draw_text_t;

/* Bounded, immediate drawing handle valid only during page_ops.render().
 * Frame begin/end and command buffering are owned by Menu Core and the
 * renderer backend; pages cannot start frames, tickers or background work. */
typedef struct page_gfx_service {
    uint32_t abi_version;
    uint32_t struct_size;
    void *handle;        /* opaque host handle; pages must not dereference it */
    int32_t (*panel)(void *handle, const page_draw_panel_t *cmd);
    int32_t (*selection)(void *handle, const page_draw_selection_t *cmd);
    int32_t (*text)(void *handle, const page_draw_text_t *cmd);
} page_gfx_service_t;

/* Bounded UTF-8/text helpers. copy_utf8 never cuts a multi-byte sequence and
 * always NUL-terminates when dst_cap > 0. format_i32 writes a decimal int. */
typedef struct page_text_service {
    uint32_t abi_version;
    uint32_t struct_size;
    void *handle;
    int32_t (*copy_utf8)(void *handle, char *dst, uint32_t dst_cap,
                         const char *src);
    int32_t (*format_i32)(void *handle, char *dst, uint32_t dst_cap,
                          int32_t value);
} page_text_service_t;

/* Input source tags carried in page_action_t / page_input_snapshot_t. */
enum {
    PAGE_INPUT_SOURCE_KEY = 1,
    PAGE_INPUT_SOURCE_TOUCH = 2,
    PAGE_INPUT_SOURCE_WHEEL = 3,
    PAGE_INPUT_SOURCE_SYNTHETIC = 4
};

enum {
    PAGE_INPUT_FLAG_PAGE_FOCUSED = 1u << 0,
    PAGE_INPUT_FLAG_REPEAT = 1u << 1
};

/* Read-only snapshot of the action most recently delivered to this page.
 * Menu Core owns raw input arbitration. A page can inspect what was delivered
 * through handle_action(), but the input service cannot consume events, poll
 * hardware, or observe global BACK/OFF/SUSPEND/RESUME actions. */
typedef struct page_input_snapshot {
    uint32_t abi_version;
    uint32_t struct_size;
    uint32_t last_action;   /* PAGE_ACTION_CODE_* or PAGE_ACTION_NONE */
    uint32_t source;        /* PAGE_INPUT_SOURCE_* */
    uint32_t repeat_count;
    uint32_t flags;         /* PAGE_INPUT_FLAG_* */
} page_input_snapshot_t;

typedef struct page_input_service {
    uint32_t abi_version;
    uint32_t struct_size;
    void *handle;
    int32_t (*read_snapshot)(void *handle, page_input_snapshot_t *out);
} page_input_service_t;

/* Page-scoped 32-bit configuration storage. The host namespaces every key by
 * the current page_id; pages cannot name another page's namespace. */
typedef struct page_storage_service {
    uint32_t abi_version;
    uint32_t struct_size;
    void *handle;
    int32_t (*get_i32)(void *handle, const char *key, int32_t *out);
    int32_t (*set_i32)(void *handle, const char *key, int32_t value);
} page_storage_service_t;

/* Page-scoped read of a resource declared in this page's manifest. Requests
 * for undeclared ids fail with PAGE_RC_ERR_NOT_DECLARED. The host validates
 * presence and SHA-256 at build time and bounds the copy at runtime. */
typedef struct page_resource_service {
    uint32_t abi_version;
    uint32_t struct_size;
    void *handle;
    int32_t (*read)(void *handle, const char *resource_id, void *dst,
                    uint32_t dst_cap, uint32_t *out_size);
} page_resource_service_t;

enum {
    PAGE_LOG_DEBUG = 0,
    PAGE_LOG_INFO = 1,
    PAGE_LOG_WARN = 2,
    PAGE_LOG_ERROR = 3
};

typedef struct page_log_service {
    uint32_t abi_version;
    uint32_t struct_size;
    void *handle;
    void (*write)(void *handle, uint32_t level, const char *message);
} page_log_service_t;

/* v1.1 appended tail: ui service pointer (see page_abi_page.h for
 * page_ui_service_t). v1.0 pages were compiled with a shorter struct and never
 * read this field; v1.1 pages read it only when present (minor >= 1). */
struct page_ui_service;

typedef struct page_services {
    uint32_t abi_version;
    uint32_t struct_size;
    const page_gfx_service_t *gfx;
    const page_text_service_t *text;
    const page_input_service_t *input;
    const page_storage_service_t *storage;
    const page_resource_service_t *resources;
    const page_log_service_t *log;
    uint32_t host_flags;
    uint32_t reserved;
    /* ---- v1.1 appended ---- */
    const struct page_ui_service *ui;   /* semantic row submission (strict path) */
} page_services_t;

#endif /* PAGE_ABI_SERVICES_H */
