/* ovl22_state.h - OVL22 modular bridge writable state, placed entirely in
 * the SMOD v2 --bss carve-out (OVL22_BRIDGE_BSS_OFF).  No C file-scope
 * mutable data is emitted in .bss/.data, so the SMOD v2 linker rule
 * (SIZEOF(.bss)==0) and the zero-relocation gate both hold.
 */
#ifndef OVL22_STATE_H
#define OVL22_STATE_H

#include <stdint.h>
#include "menu_types.h"
#include "page_abi.h"
#include "page_core.h"
#include "page_registry.h"
#include "page_backend.h"
#include "ovl15_bss.h"

#define OVL22_BRIDGE_MAGIC        0x4F564C32u /* "OVL2" */
#define OVL22_PAGE_SLOTS          8u
#define OVL22_PAGE_ITEMS          12u
#define OVL22_PACK_RECORD_BYTES   5184u
#define OVL22_RESOURCE_ID         "pack.record.rail0"

typedef struct ovl22_page_slot {
    page_descriptor_t desc;
    page_ops_t ops;
    page_decl_t decl;
    page_decl_item_t items[OVL22_PAGE_ITEMS];
    page_resource_req_t res[1];
} ovl22_page_slot_t;

/* Offline progress host-event pump (no device I/O, no camera side effects). */
struct ovl22_pump {
    uint32_t mode;      /* 0 idle, 1 live, 2 suspended coalesce probe, 3 done */
    uint32_t ticks;
    uint32_t base_ms;
    uint32_t live_restarts;
    uint32_t probe_events;
    uint32_t probe_drops;
};

struct be_audit_rect {
    int16_t x, y, w, h;
    uint8_t kind;   /* 1=panel 2=label 3=value 4=arrow */
    uint8_t slot;
    uint16_t aux;
};

struct ovl22_bridge_rt {
    uint32_t magic;
    uint32_t attached;
    uint32_t page_active;
    uint32_t registry_ok;
    uint32_t resource_ok;

    uint32_t attach_count;
    uint32_t detach_count;
    uint32_t open_page_count;
    uint32_t exit_page_count;
    uint32_t fail_closed_count;
    uint32_t dispatch_count;
    uint32_t render_count;
    uint32_t render_fail_count;
    uint32_t backend_err_count;
    uint32_t reentry_count;

    uint32_t frame_index;
    uint32_t last_ops;
    uint32_t last_text_bytes;
    uint32_t max_ops;
    uint32_t max_text_bytes;

    uint32_t event_sent;
    uint32_t event_accepted;
    uint32_t event_delivered;
    uint32_t event_dropped;
    uint32_t event_terminal;

    uint32_t tick_count;
    uint32_t suspend_flag;
    uint32_t page_generation;
    uint32_t settle_ticks;
    uint32_t settle_count;
    uint32_t in_settle;
    uint32_t in_tick;
    uint32_t in_bridge_render;
    uint32_t settle_at_ms;       /* OVL24: monotonic deadline for delayed settle */

    const menu_state_t *st;
    const menu_item_t *orig_items;
    int32_t orig_count;
    uint32_t mymenu_patched;
    menu_item_t mymenu_items[8];

    /* ABI v1.1 host objects (fixed size, no heap, no ticker). */
    page_registry_t registry;
    page_core_t core;
    page_render_backend_t backend;
    page_validation_context_t vctx;
    page_host_ops_t host;
    page_resource_provider_t res_provider;
    page_stack_entry_t dummy_unused;

    uint32_t archetype_top;
    const char *page_id_top;
    const char *title_top;

    /* Backend per-frame widget-pool allocation state. */
    uint32_t be_panel_next;
    uint32_t be_label_next;
    /* OVL24 parent-context occlusion log latch (state-change only). */
    uint32_t parent_rail_log_vis;
    uint32_t parent_rail_log_cat;
    uint32_t parent_rail_log_tab;
    /* One-shot per ABI activation: old OVL21 page content is cleared on the
     * first visible (non-stage) ABI frame, not at open_hub, so staging keeps
     * the previous valid page intact (no blank main-panel transition). */
    uint32_t parent_ctx_cleared;
    uint32_t be_used_panels[7];
    uint32_t be_used_labels[3];
    uint32_t be_prev_panels[7];
    uint32_t be_prev_labels[3];
    uint32_t be_frame_active;
    int32_t be_focus_x, be_focus_y, be_focus_w, be_focus_h;
    uint32_t be_has_focus;
    /* OVL24: last semantic row/option rect so row text can be mapped onto
     * the shared native visual slot irrespective of declarative/custom page. */
    int32_t be_row_x, be_row_y, be_row_w, be_row_h;
    uint32_t be_row_flags;
    uint32_t be_row_state;
    uint32_t be_row_kind;     /* 1=list row, 2=dialog option row */
    uint32_t be_row_has;
    uint32_t be_progress_seen;
    uint32_t be_progress_val;
    /* OVL24 calibrated layout audit counters (reset each frame). */
    uint32_t be_shrink_count;
    uint32_t be_overflow_count;
    uint32_t be_audit_rects;
uint32_t be_audit_drop;
    /* OVL24 persistent label text storage: native GEN_Label may keep the
     * text pointer until the TextSprite is rasterised; never point it at a
     * render stack frame.  Logical label slots 0..57 (58 usable CJK slots). */
    char be_text[58][96];
    struct be_audit_rect be_audit[96];
    uint32_t be_abort_count;
    uint32_t be_widget_fail;
    /* OVL24 double-buffered page reveal: while the currently visible page
     * stays on screen, the incoming page is rendered with its labels at their
     * final coordinates but shifted off-screen (be_x_off) so the native text
     * pipeline can rasterise every new glyph texture before first display.
     * The visible page's masks are preserved (keep) so end_frame never hides
     * it during staging.  Panels are skipped while staging. */
    uint32_t be_label_base;
    uint32_t be_label_limit;
    int32_t  be_x_off;
    uint32_t be_stage_only;
    uint32_t be_keep_panels[7];
    uint32_t be_keep_labels[3];
    uint32_t active_label_base;
    uint32_t active_label_cap;
    uint32_t active_panels[7];
    uint32_t active_labels[3];
    uint32_t active_page_hash;
    uint32_t stage_label_base;
    uint32_t stage_label_cap;
    uint32_t stage_page_hash;
    uint32_t stage_ticks_left;
    uint32_t stage_count;
    uint32_t reveal_count;
    uint32_t hub_bank_ready;
    uint32_t hub_bank_cap;

    /* Bounded page-scoped 32-bit storage (4 keys). */
    uint32_t store_count;
    int32_t store_val[4];
    char store_key[4][33];

    struct ovl22_pump pump;

    /* Borrowed pack-record scratch for the resource provider. */
    uint8_t res_buf[OVL22_PACK_RECORD_BYTES] __attribute__((aligned(8)));

    /* Page descriptors / ops / declarative payloads (runtime-built, pointer
     * free in the image so no R_ARM_RELATIVE/ABS32 enters the zero-reloc
     * segment). */
    ovl22_page_slot_t pages[OVL22_PAGE_SLOTS];
    page_registration_t reg_image[OVL22_PAGE_SLOTS];
};

_Static_assert(sizeof(struct ovl22_bridge_rt) + 8u <= OVL22_BRIDGE_BSS_SIZE,
               "OVL22 bridge runtime (+8 align slack) exceeds its BSS carve-out");
_Static_assert((offsetof(struct ovl22_bridge_rt, core) & 7u) == 0u,
               "page_core_t must be 8-byte aligned inside the bridge runtime");
_Static_assert(((offsetof(struct ovl22_bridge_rt, core) +
                 offsetof(page_core_t, arena)) & 7u) == 0u,
               "page_arena_t must be 8-byte aligned for page_arena_alloc");

/* mod_v2.ld places __smod_bss on an ALIGN(4) boundary, so the runtime base
 * can be 4 mod 8.  The ABI fixed arena (page_arena_alloc) defensively
 * requires 8-byte alignment; align the bridge runtime base up at runtime. */
static __inline struct ovl22_bridge_rt *ovl22_rt(void)
{
    uintptr_t p = (uintptr_t)OVL15_BSS_PTR(OVL22_BRIDGE_BSS_OFF);
    p = (p + 7u) & ~(uintptr_t)7u;
    return (struct ovl22_bridge_rt *)p;
}

#endif /* OVL22_STATE_H */