/* page_abi_page.h - page descriptors, declarative payload, callbacks, instance.
 *
 * Stable page-facing ABI (major 1). A page module supplies one immutable
 * page_descriptor_t and, only if it is PAGE_TYPE_CUSTOM, one page_ops_t. The
 * two objects are bound by a page_registration_t in a static registry image.
 * Persistent identity is page_id (a stable string), never a registry index.
 */
#ifndef PAGE_ABI_PAGE_H
#define PAGE_ABI_PAGE_H

#include <stdint.h>
#include "page_abi_version.h"
#include "page_abi_status.h"
#include "page_abi_limits.h"
#include "page_abi_services.h"

/* ---- Resource manifest -------------------------------------------------- */

typedef struct page_resource_req {
    const char *id;          /* stable resource id, e.g. "demo.toggle.default" */
    uint32_t size;           /* exact expected byte size in v1 */
    uint8_t sha256[32];      /* SHA-256 of the exact bytes */
    uint8_t flags;           /* must be 0 in v1 */
    uint8_t reserved[3];     /* must be 0 in v1 */
} page_resource_req_t;

/* ---- Declarative list / grid payload (no callbacks) --------------------- */

enum {
    PAGE_LAYOUT_LIST = 1,
    PAGE_LAYOUT_GRID = 2
};

enum {
    PAGE_DECL_ITEM_VALUE = 1,   /* display-only row/value */
    PAGE_DECL_ITEM_ARROW = 2    /* navigable item; target_page_id required */
};

enum {
    PAGE_DECL_ITEM_FLAG_NONE = 0,
    PAGE_DECL_ITEM_FLAG_DISABLED = 1u << 0
};

typedef struct page_decl_item {
    const char *label;          /* required, non-empty */
    const char *value;          /* optional, may be NULL */
    const char *target_page_id; /* optional except for ARROW; stable page id */
    uint16_t kind;              /* PAGE_DECL_ITEM_* */
    uint16_t row;               /* grid row (ignored for LIST) */
    uint16_t col;               /* grid column (ignored for LIST) */
    uint16_t colspan;           /* grid span >= 1 (ignored for LIST) */
    uint32_t flags;             /* PAGE_DECL_ITEM_FLAG_* */
} page_decl_item_t;

typedef struct page_decl {
    uint32_t abi_version;
    uint32_t struct_size;
    uint16_t layout;            /* PAGE_LAYOUT_LIST / PAGE_LAYOUT_GRID */
    uint16_t item_count;
    const page_decl_item_t *items;
    uint16_t grid_rows;         /* GRID only */
    uint16_t grid_cols;         /* GRID only */
    uint16_t visible_rows;      /* LIST: 0 = all; GRID: 1..grid_rows */
    uint16_t default_cursor;    /* item index, < item_count */
    uint32_t reserved[2];       /* must be 0 in v1 */
} page_decl_t;

/* ---- Page descriptor ---------------------------------------------------- */

enum {
    PAGE_TYPE_DECLARATIVE = 1,  /* decl != NULL, ops == NULL */
    PAGE_TYPE_CUSTOM = 2        /* decl == NULL, ops != NULL, ops->render */
};

/* v1.1 (minor>=1) descriptor flags. In v1.0 (minor=0) flags must remain 0. */
#define PAGE_DESCRIPTOR_FLAG_NONE 0
#define PAGE_DESCRIPTOR_FLAG_HOST_EVENTS (1u << 0)  /* opt-in host event stream */
#define PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE (1u << 1) /* ancestry must reach mymenu */

/* v1.1 strict-path layout archetype (descriptor tail field). Only read when
 * minor>=1 and struct_size covers the trailing archetype field; otherwise the
 * documented default PAGE_ARCHETYPE_STANDARD_LIST_GRID applies. */
enum {
    PAGE_ARCHETYPE_STANDARD_LIST_GRID = 0,
    PAGE_ARCHETYPE_MODAL_DIALOG = 1,
    PAGE_ARCHETYPE_ADJUST_FULLSCREEN = 2,
    PAGE_ARCHETYPE_PROGRESS_RESULT = 3
};

typedef struct page_descriptor {
    uint32_t abi_version;
    uint32_t struct_size;
    const char *page_id;        /* stable ASCII id: [a-z0-9._-], <= 48 chars */
    const char *title;          /* non-empty host-display title */
    const char *parent_id;      /* NULL/"" for a root page, else stable page id */
    int32_t sort_order;         /* ascending order among siblings; ties by page_id */
    uint16_t page_type;         /* PAGE_TYPE_* */
    uint16_t flags;             /* PAGE_DESCRIPTOR_FLAG_* (0 in v1.0) */
    uint32_t state_bytes;       /* custom page state request; 0 for declarative */
    uint32_t allowed_actions;   /* PAGE_ACTION_BIT_* mask; 0 for declarative */
    const page_resource_req_t *resources;
    uint32_t resource_count;
    uint32_t reserved0;         /* must be 0 in v1.1 */
    const page_decl_t *decl;    /* declarative only; NULL for custom */
    uint32_t reserved1;         /* must be 0 in v1.1 */
    /* ---- v1.1 appended ---- */
    uint32_t archetype;         /* PAGE_ARCHETYPE_* (minor>=1, size covers) */
} page_descriptor_t;

/* ---- Page-local actions delivered to a custom page --------------------- */

/* Global menu actions (BACK, OFF/native fallback, PLAY/S1 suspend, MENU
 * resume) are consumed by Menu Core and are never delivered to a page. These
 * are leaf-local content intents only. Bit positions are fixed for ABI v1. */
#define PAGE_ACTION_NONE 0u
#define PAGE_ACTION_CODE_UP 1u
#define PAGE_ACTION_CODE_DOWN 2u
#define PAGE_ACTION_CODE_LEFT 3u
#define PAGE_ACTION_CODE_RIGHT 4u
#define PAGE_ACTION_CODE_CONFIRM 5u

#define PAGE_ACTION_BIT_UP (1u << 0)
#define PAGE_ACTION_BIT_DOWN (1u << 1)
#define PAGE_ACTION_BIT_LEFT (1u << 2)
#define PAGE_ACTION_BIT_RIGHT (1u << 3)
#define PAGE_ACTION_BIT_CONFIRM (1u << 4)
#define PAGE_ACTION_MASK_VALID \
    (PAGE_ACTION_BIT_UP | PAGE_ACTION_BIT_DOWN | PAGE_ACTION_BIT_LEFT | \
     PAGE_ACTION_BIT_RIGHT | PAGE_ACTION_BIT_CONFIRM)

typedef struct page_action {
    uint32_t abi_version;
    uint32_t struct_size;
    uint32_t code;              /* PAGE_ACTION_CODE_* */
    uint32_t source;            /* PAGE_INPUT_SOURCE_* */
    uint32_t repeat_count;
    uint32_t flags;
} page_action_t;

/* Raw host input. Menu Core decides which of these become page-local actions;
 * pages never receive PAGE_INPUT_BACK, SUSPEND, RESUME or OFF. */
typedef enum {
    PAGE_INPUT_NONE = 0,
    PAGE_INPUT_UP = 1,
    PAGE_INPUT_DOWN = 2,
    PAGE_INPUT_LEFT = 3,
    PAGE_INPUT_RIGHT = 4,
    PAGE_INPUT_CONFIRM = 5,
    PAGE_INPUT_BACK = 6,
    PAGE_INPUT_SUSPEND = 7,     /* PLAY/S1 temporary hide */
    PAGE_INPUT_RESUME = 8,      /* MENU restore */
    PAGE_INPUT_OFF = 9          /* OFF / return to native menu */
} page_input_t;

enum {
    PAGE_EXIT_POP = 1,
    PAGE_EXIT_PUSH = 2,
    PAGE_EXIT_NATIVE_FALLBACK = 3,
    PAGE_EXIT_CORE_SHUTDOWN = 4
};

enum {
    PAGE_SUSPEND_USER_HIDE = 1,
    PAGE_SUSPEND_HOST = 2
};

enum {
    PAGE_INSTANCE_FLAG_FOCUSED = 1u << 0,
    PAGE_INSTANCE_FLAG_SUSPENDED = 1u << 1
};

/* ---- Page callbacks ----------------------------------------------------- */

struct page_instance;

typedef int32_t (*page_init_fn)(struct page_instance *self);
typedef void (*page_deinit_fn)(struct page_instance *self);
typedef int32_t (*page_enter_fn)(struct page_instance *self);
typedef void (*page_exit_fn)(struct page_instance *self, uint32_t reason);
typedef int32_t (*page_suspend_fn)(struct page_instance *self, uint32_t reason);
typedef int32_t (*page_resume_fn)(struct page_instance *self);
typedef int32_t (*page_action_fn)(struct page_instance *self,
                                  const page_action_t *action);
typedef int32_t (*page_render_fn)(struct page_instance *self,
                                  const page_gfx_service_t *gfx);

/* ---- v1.1 host -> page event channel (append-only) ---------------------- */

enum {
    PAGE_HOST_EVENT_NONE = 0,
    PAGE_HOST_EVENT_PROGRESS = 1,   /* value: 0..1000 permille */
    PAGE_HOST_EVENT_DONE = 2,       /* value: 0 */
    PAGE_HOST_EVENT_FAILED = 3,     /* value: page-defined error code, != 0 */
    PAGE_HOST_EVENT_CANCELLED = 4   /* value: 0 */
};

/* Exact v1.1 struct; hosts reject any other struct_size (smaller or larger).
 * seq is assigned by the host binding and strictly increases within it. */
typedef struct page_host_event {
    uint32_t abi_version;   /* = PAGE_ABI_VERSION */
    uint32_t struct_size;   /* = PAGE_ABI_HOST_EVENT_SIZE_V1_1 */
    uint32_t kind;          /* PAGE_HOST_EVENT_* */
    int32_t value;          /* kind-specific */
    uint32_t seq;           /* host-assigned within binding */
    uint32_t reserved;      /* must be 0 */
} page_host_event_t;

typedef int32_t (*page_host_event_fn)(struct page_instance *self,
                                      const page_host_event_t *event);

/* Only callbacks that do real work are populated. A declarative page has no
 * page_ops_t at all. A custom page may omit any optional callback; render is
 * mandatory so the host never has to guess how to draw unknown content.
 * on_host_event was appended in v1.1; hosts read it only when minor>=1 and
 * struct_size covers PAGE_ABI_OPS_SIZE_V1_1. */
typedef struct page_ops {
    uint32_t abi_version;
    uint32_t struct_size;
    page_init_fn init;          /* fixed-memory create; core zeroes state first */
    page_deinit_fn deinit;      /* fixed-memory destroy; no failure result */
    page_enter_fn enter;        /* becomes visible/focused top page */
    page_exit_fn exit;          /* stops being top; reason is PAGE_EXIT_* */
    page_suspend_fn suspend;    /* whole overlay temporarily hidden */
    page_resume_fn resume;      /* overlay restored to the same page */
    page_action_fn handle_action; /* leaf-local action only */
    page_render_fn render;      /* required for custom pages */
    /* ---- v1.1 appended ---- */
    page_host_event_fn on_host_event; /* optional; requires HOST_EVENTS flag */
} page_ops_t;

/* Host-created, host-owned view of one live page instance. Pages may read the
 * fields and use the state slice of state_bytes bytes; they must not modify host fields. */
typedef struct page_instance {
    uint32_t abi_version;
    uint32_t struct_size;
    const page_descriptor_t *descriptor;
    const page_services_t *services;
    void *state;                /* 8-byte aligned zeroed arena slice, or NULL */
    uint32_t state_bytes;       /* requested size (state is valid for this many) */
    uint32_t depth;             /* 1-based menu stack depth (session-local) */
    uint32_t flags;             /* PAGE_INSTANCE_FLAG_* */
    uint32_t reserved;
} page_instance_t;

/* ---- Semantic row submission (v1.1 strict path) ------------------------- */

enum {
    PAGE_UI_ROW_STYLE_LIST = 1,   /* 53px list row, slot_index 0..6 */
    PAGE_UI_ROW_STYLE_OPTION = 2  /* 48px dialog option row, slot_index 0..n-1 */
};

#define PAGE_UI_ROW_FLAG_FOCUSED (1u << 0)  /* cursor row */
#define PAGE_UI_ROW_FLAG_DISABLED (1u << 1) /* focusable, not activatable */
#define PAGE_UI_ROW_FLAG_ARROW (1u << 2)    /* right arrow; LIST only */
#define PAGE_UI_ROW_FLAG_CHECKED (1u << 3)  /* current value -> radio CHECKED; OPTION only */

/* The page supplies semantic data only; the host template computes geometry,
 * performs the joint pixel-width budget and expands into backend primitives. */
typedef struct page_ui_row {
    uint32_t struct_size;   /* exact PAGE_ABI_UI_ROW_SIZE_V1_1 */
    uint32_t style;         /* PAGE_UI_ROW_STYLE_* */
    uint32_t flags;         /* PAGE_UI_ROW_FLAG_*, all other bits 0 */
    uint32_t slot_index;    /* LIST 0..6; OPTION 0..n-1 within template */
    const char *label;      /* required, non-empty UTF-8 */
    const char *value;      /* optional UTF-8 or NULL */
    uint32_t reserved;      /* must be 0 */
} page_ui_row_t;

typedef int32_t (*page_ui_submit_row_fn)(struct page_instance *self,
                                         const page_ui_row_t *row);

/* Exact struct; page_ui_service_t.struct_size must equal sizeof(page_ui_service_t).
 * submit_row is legal ONLY during the page's render callback (implicit frame). */
typedef struct page_ui_service {
    uint32_t struct_size;
    page_ui_submit_row_fn submit_row;
} page_ui_service_t;

/* ---- Static registration image ----------------------------------------- */

typedef struct page_registration {
    const page_descriptor_t *descriptor;
    const page_ops_t *ops;      /* NULL for declarative pages */
} page_registration_t;

typedef struct page_registry_image {
    const page_registration_t *entries;
    uint32_t count;
} page_registry_image_t;

#endif /* PAGE_ABI_PAGE_H */