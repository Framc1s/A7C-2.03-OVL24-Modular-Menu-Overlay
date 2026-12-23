/* page_registry.h - static page registry builder and host-side validator.
 *
 * This is a host builder API, not part of the page-facing ABI. The registry
 * image is a static array of {descriptor, ops} pairs supplied by the linked
 * image. The builder reads it once at build/startup, validates every entry and
 * produces a bounded, immutable page_registry_t. It never allocates.
 *
 * Two policies are supported:
 *   PAGE_REGISTRY_MODE_STRICT      - any invalid/quarantined entry fails the
 *                                    build (PAGE_REGISTRY_ERR_REJECTED).
 *   PAGE_REGISTRY_MODE_QUARANTINE  - invalid entries are excluded with
 *                                    diagnostics; valid pages remain usable.
 * Either mode rejects incompatible pages explicitly; quarantine exists so an
 * optional page cannot take down the rest of the menu at runtime.
 */
#ifndef PAGE_REGISTRY_H
#define PAGE_REGISTRY_H

#include <stdint.h>
#include "page_abi.h"
#include "page_resource.h"

#define PAGE_ABI_MAX_DIAGNOSTICS 48u

#define PAGE_REGISTRY_MODE_STRICT 1u
#define PAGE_REGISTRY_MODE_QUARANTINE 2u

#define PAGE_REGISTRY_OK 0
#define PAGE_REGISTRY_ERR_ARG (-1)
#define PAGE_REGISTRY_ERR_REJECTED (-2)
#define PAGE_REGISTRY_ERR_EMPTY (-3)
#define PAGE_REGISTRY_ERR_TOO_MANY_PAGES (-4)

typedef enum page_validate_code {
    PAGE_VALIDATE_OK = 0,
    PAGE_VALIDATE_ERR_NULL_ENTRY,
    PAGE_VALIDATE_ERR_NULL_DESCRIPTOR,
    PAGE_VALIDATE_ERR_ABI_INCOMPATIBLE,
    PAGE_VALIDATE_ERR_DESCRIPTOR_SIZE,
    PAGE_VALIDATE_ERR_OPS_ABI_INCOMPATIBLE,
    PAGE_VALIDATE_ERR_OPS_SIZE,
    PAGE_VALIDATE_ERR_PAGE_ID_MISSING,
    PAGE_VALIDATE_ERR_PAGE_ID_INVALID,
    PAGE_VALIDATE_ERR_PAGE_ID_DUPLICATE,
    PAGE_VALIDATE_ERR_TITLE_MISSING,
    PAGE_VALIDATE_ERR_TITLE_INVALID,
    PAGE_VALIDATE_ERR_TYPE_INVALID,
    PAGE_VALIDATE_ERR_FLAGS_INVALID,
    PAGE_VALIDATE_ERR_PARENT_ID_INVALID,
    PAGE_VALIDATE_ERR_STATE_INVALID,
    PAGE_VALIDATE_ERR_STATE_QUOTA,
    PAGE_VALIDATE_ERR_STATE_CHAIN_QUOTA,
    PAGE_VALIDATE_ERR_ACTION_MASK_INVALID,
    PAGE_VALIDATE_ERR_ACTION_HANDLER_MISSING,
    PAGE_VALIDATE_ERR_DECL_MISSING,
    PAGE_VALIDATE_ERR_DECL_UNEXPECTED,
    PAGE_VALIDATE_ERR_DECL_ABI_INCOMPATIBLE,
    PAGE_VALIDATE_ERR_DECL_SIZE,
    PAGE_VALIDATE_ERR_DECL_LAYOUT_INVALID,
    PAGE_VALIDATE_ERR_DECL_ITEMS_MISSING,
    PAGE_VALIDATE_ERR_DECL_ITEM_COUNT_INVALID,
    PAGE_VALIDATE_ERR_DECL_ITEM_INVALID,
    PAGE_VALIDATE_ERR_DECL_GRID_INVALID,
    PAGE_VALIDATE_ERR_OPS_MISSING,
    PAGE_VALIDATE_ERR_OPS_UNEXPECTED,
    PAGE_VALIDATE_ERR_RENDER_MISSING,
    PAGE_VALIDATE_ERR_RESOURCE_COUNT_QUOTA,
    PAGE_VALIDATE_ERR_RESOURCE_DESCRIPTOR_INVALID,
    PAGE_VALIDATE_ERR_RESOURCE_BUDGET,
    PAGE_VALIDATE_ERR_RESOURCE_MISSING,
    PAGE_VALIDATE_ERR_RESOURCE_SIZE,
    PAGE_VALIDATE_ERR_RESOURCE_HASH,
    PAGE_VALIDATE_ERR_RESOURCE_TOTAL_BUDGET,
    PAGE_VALIDATE_ERR_PARENT_DANGLING,
    PAGE_VALIDATE_ERR_PARENT_SELF,
    PAGE_VALIDATE_ERR_PARENT_CYCLE,
    PAGE_VALIDATE_ERR_CHILD_MISSING,
    PAGE_VALIDATE_ERR_CHILD_PARENT_MISMATCH,
    PAGE_VALIDATE_ERR_PAGE_LIMIT,
    PAGE_VALIDATE_ERR_EMPTY_REGISTRY,
    PAGE_VALIDATE_ERR_DIAGNOSTICS_OVERFLOW,
    /* ---- v1.1 appended (strict path / V11) ---- */
    PAGE_VALIDATE_ERR_BAD_FLAGS,
    PAGE_VALIDATE_ERR_ARCHETYPE_INVALID,
    PAGE_VALIDATE_ERR_TEXT_TOO_LONG,
    PAGE_VALIDATE_ERR_ABI_VERSION_MISMATCH,
    PAGE_VALIDATE_ERR_DUP_ID,
    PAGE_VALIDATE_ERR_BAD_PARENT,
    PAGE_VALIDATE_ERR_BUSY
} page_validate_code_t;

typedef struct page_diag {
    uint32_t entry_index;       /* index in input image; 0xFFFFFFFF = global */
    uint32_t code;              /* page_validate_code_t */
    char detail[96];            /* bounded human-readable context */
} page_diag_t;

typedef struct page_validated_entry {
    const page_descriptor_t *descriptor;
    const page_ops_t *ops;      /* NULL for declarative pages */
    uint32_t registration_index;/* original static image position, diagnostics only */
    /* ---- v1.1 host-internal routing metadata ---- */
    uint32_t abi_version;       /* common descriptor/ops version (0x00010000/01) */
    uint32_t abi_minor;         /* common descriptor/ops minor (0 legacy, 1 strict) */
    uint32_t strict;            /* 1 = strict v1.1 path, 0 = frozen legacy path */
    uint32_t archetype;         /* PAGE_ARCHETYPE_* (0 for legacy/default) */
    uint32_t caps;              /* bit0: ops covers on_host_event; bit1: descriptor covers archetype */
} page_validated_entry_t;

#define PAGE_ENTRY_CAP_OPS_V11      (1u << 0)
#define PAGE_ENTRY_CAP_ARCHETYPE_V11 (1u << 1)

typedef struct page_registry {
    uint32_t built;             /* 1 after page_registry_build() */
    uint32_t usable;            /* 1 when caller may use entries[] */
    uint32_t count;             /* valid entries, sorted by sort_order/page_id */
    uint32_t quarantined_count; /* input entries rejected */
    uint32_t error_count;       /* total diagnostics produced, may exceed capacity */
    uint32_t reserved;
    page_validated_entry_t entries[PAGE_ABI_MAX_PAGES];
    page_diag_t diagnostics[PAGE_ABI_MAX_DIAGNOSTICS];
} page_registry_t;

typedef struct page_validation_context {
    const page_resource_provider_t *resources; /* required only if pages declare resources */
    /* Host font metrics used by the strict path for static declarative budgets.
     * Not part of the page ABI; may be NULL (deterministic 8px/byte fallback). */
    uint32_t (*measure_text)(void *ctx, uint16_t style, const char *utf8);
    void *measure_ctx;
} page_validation_context_t;

int32_t page_registry_build(const page_registry_image_t *image,
                            const page_validation_context_t *context,
                            uint32_t mode,
                            page_registry_t *out);

/* Persistent lookup is by stable page_id string, never by array index. */
const page_validated_entry_t *page_registry_find(const page_registry_t *registry,
                                                 const char *page_id);

const char *page_validate_code_name(uint32_t code);

/* v1.1 V11: self-bottom-up deregistration. Removing a page that still has a
 * registered child returns PAGE_RC_ERR_BUSY; missing id returns
 * PAGE_RC_ERR_NOT_FOUND; success shifts entries[] and returns PAGE_RC_OK. */
int32_t page_registry_unregister(page_registry_t *registry,
                                 const char *page_id);

#endif /* PAGE_REGISTRY_H */