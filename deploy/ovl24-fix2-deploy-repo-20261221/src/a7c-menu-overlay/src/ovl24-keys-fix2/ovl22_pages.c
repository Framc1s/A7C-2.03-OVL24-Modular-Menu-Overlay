/* ovl22_pages.c - OVL22 static page registration image builder.
 *
 * Adding a new feature page = add one page_<name>.c module + one setup call
 * in ovl22_pages_build().  The declarative hub ("mymenu") automatically lists
 * every direct FEATURE_PAGE child in sort_order, so no hub or state-machine
 * edit is needed.  All descriptors/ops/decls are built into BSS at runtime:
 * the linked image carries no pointer initializers and therefore no
 * R_ARM_RELATIVE/ABS32 relocations.
 */
#include <stdint.h>
#include <string.h>
#include "ovl22_pages.h"
#include "page_abi.h"

static int p_streq(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *b) { if (*a != *b) return 0; ++a; ++b; }
    return *a == *b;
}

uint32_t ovl22_pages_build(struct ovl22_bridge_rt *rt)
{
    uint32_t n = 0u;
    uint32_t i, k;
    uint32_t child_idx[OVL22_PAGE_ITEMS];
    uint32_t child_count = 0u;
    ovl22_page_slot_t *hub;

    memset(rt->pages, 0, sizeof rt->pages);

    /* ---- registration entries: one module + one call each ---------------- */
    page_mymenu_setup(&rt->pages[n]); n++;
    page_demo_list_setup(&rt->pages[n]); n++;
    page_demo_grid_setup(&rt->pages[n]); n++;
    page_demo_custom_list_setup(&rt->pages[n]); n++;
    page_demo_dialog_setup(&rt->pages[n]); n++;
    page_demo_adjust_setup(&rt->pages[n]); n++;
    page_demo_progress_setup(&rt->pages[n]); n++;
    if (n > OVL22_PAGE_SLOTS) n = OVL22_PAGE_SLOTS;

    /* ---- hub item list: auto-discovered direct FEATURE_PAGE children ----- */
    for (k = 1u; k < n && child_count < OVL22_PAGE_ITEMS; ++k) {
        const page_descriptor_t *cd = &rt->pages[k].desc;
        if ((cd->flags & PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE) != 0u &&
            cd->parent_id && p_streq(cd->parent_id, "mymenu")) {
            child_idx[child_count++] = k;
        }
    }
    /* insertion sort by (sort_order, page_id) */
    for (i = 1u; i < child_count; ++i) {
        uint32_t cur = child_idx[i];
        uint32_t j = i;
        while (j > 0u) {
            const page_descriptor_t *pj = &rt->pages[child_idx[j - 1u]].desc;
            const page_descriptor_t *pc = &rt->pages[cur].desc;
            int before = 0;
            if (pc->sort_order < pj->sort_order) before = 1;
            else if (pc->sort_order == pj->sort_order && p_streq(pc->page_id, pj->page_id) == 0) {
                const char *a = pc->page_id, *b = pj->page_id;
                while (*a && *b && *a == *b) { ++a; ++b; }
                before = (*a < *b) ? 1 : 0;
            }
            if (!before) break;
            child_idx[j] = child_idx[j - 1u];
            --j;
        }
        child_idx[j] = cur;
    }

    hub = &rt->pages[0];
    for (i = 0u; i < child_count; ++i) {
        const page_descriptor_t *cd = &rt->pages[child_idx[i]].desc;
        page_decl_item_t *it = &hub->items[i];
        it->label = cd->title;
        it->value = (const char *)0;
        it->target_page_id = cd->page_id;
        it->kind = (uint16_t)PAGE_DECL_ITEM_ARROW;
        it->row = 0u;
        it->col = 0u;
        it->colspan = 1u;
        it->flags = 0u;
    }
    hub->decl.abi_version = PAGE_ABI_VERSION;
    hub->decl.struct_size = PAGE_ABI_DECL_SIZE_V1;
    hub->decl.layout = (uint16_t)PAGE_LAYOUT_LIST;
    hub->decl.item_count = (uint16_t)child_count;
    hub->decl.items = hub->items;
    hub->decl.grid_rows = 0u;
    hub->decl.grid_cols = 0u;
    hub->decl.visible_rows = 0u;
    hub->decl.default_cursor = 0u;
    hub->decl.reserved[0] = 0u;
    hub->decl.reserved[1] = 0u;
    hub->desc.decl = &hub->decl;

    /* ---- static registration image --------------------------------------- */
    for (i = 0u; i < n; ++i) {
        page_descriptor_t *d = &rt->pages[i].desc;
        rt->reg_image[i].descriptor = d;
        rt->reg_image[i].ops = (d->page_type == PAGE_TYPE_CUSTOM) ? &rt->pages[i].ops
                                                                 : (const page_ops_t *)0;
    }
    return n;
}