/* page_backend.h - host-internal renderer backend interface (NOT page ABI).
 *
 * Pages only see the stable service vtable in page_abi_services.h. Menu Core
 * translates custom-page semantic draw calls and declarative page views into
 * this host-owned backend interface. Replacing the OVL19 font/widget backend
 * with an SD composite-image backend means implementing a new
 * page_render_backend_t and rebinding core->backend; page modules do not change.
 */
#ifndef PAGE_BACKEND_H
#define PAGE_BACKEND_H

#include <stdint.h>
#include "page_abi.h"

typedef struct page_backend_frame {
    uint32_t abi_version;
    uint32_t struct_size;
    uint32_t width;
    uint32_t height;
    uint32_t frame_index;
    uint32_t page_type;     /* PAGE_TYPE_* */
    const char *page_id;
    const char *title;
} page_backend_frame_t;

/* Read-only declarative page view for the host's existing list/grid renderer.
 * Menu Core owns cursor/scroll/focus; the backend only paints. */
typedef struct page_decl_view {
    const page_descriptor_t *descriptor;
    const page_decl_t *decl;
    uint32_t cursor;        /* item index in decl->items */
    uint32_t scroll;        /* first visible row for list or grid */
    uint32_t focused;       /* 0 when hidden/suspended */
    uint32_t frame_index;
} page_decl_view_t;

typedef struct page_render_backend {
    const char *name;
    void *ctx;
    int32_t (*begin_frame)(void *ctx, const page_backend_frame_t *frame);
    int32_t (*draw_panel)(void *ctx, const page_draw_panel_t *cmd);
    int32_t (*draw_selection)(void *ctx, const page_draw_selection_t *cmd);
    int32_t (*draw_text)(void *ctx, const page_draw_text_t *cmd);
    int32_t (*end_frame)(void *ctx, int32_t result);
    int32_t (*present_declarative)(void *ctx, const page_decl_view_t *view);
    void (*set_visible)(void *ctx, uint32_t visible);
    void (*reset)(void *ctx);
    /* ---- v1.1 appended host-internal helpers ---- */
    uint32_t (*measure_text)(void *ctx, uint16_t style, const char *utf8);
    int32_t (*final_check)(void *ctx, const page_rect_t *rect, uint32_t kind);
} page_render_backend_t;

#endif /* PAGE_BACKEND_H */