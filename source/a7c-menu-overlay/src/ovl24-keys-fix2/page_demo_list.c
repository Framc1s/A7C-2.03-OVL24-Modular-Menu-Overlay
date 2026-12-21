/* page_demo_list.c - read-only declarative LIST feature page (strict v1.1).
 * OVL24 scope: the fresh-QEMU demonstration entry is reduced to ONE row
 * ("只读项目 A" / "值01") per this round's instruction.  Multi-row/disabled/
 * scroll capability remains in the frozen host/ABI and OVL23 history; it is
 * not exercised by OVL24 fresh QEMU scenarios.  No callbacks: Menu Core owns
 * cursor; the backend paints via the OVL21 native row widget geometry. */
#include <stdint.h>
#include "page_abi.h"
#include "ovl22_page_util.h"
#include "ovl22_state.h"

#define LIST_N 1u
static const char k_label[LIST_N][24] = { "只读项目 A" };
static const char k_value[LIST_N][16] = { "值01" };

void page_demo_list_setup(ovl22_page_slot_t *s)
{
    static const char k_id[] = "mymenu.demo.list";
    static const char k_title[] = "标准列表";
    static const char k_parent[] = "mymenu";
    page_descriptor_t *d = &s->desc;
    page_decl_t *decl = &s->decl;
    uint32_t i;

    ovl22_set_desc(d, k_id, k_title, k_parent, 10, PAGE_TYPE_DECLARATIVE,
                   PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE, 0u, 0u,
                   PAGE_ARCHETYPE_STANDARD_LIST_GRID);
    decl->abi_version = PAGE_ABI_VERSION;
    decl->struct_size = PAGE_ABI_DECL_SIZE_V1;
    decl->layout = (uint16_t)PAGE_LAYOUT_LIST;
    decl->item_count = (uint16_t)LIST_N;
    decl->items = s->items;
    decl->grid_rows = 0u;
    decl->grid_cols = 0u;
    decl->visible_rows = 0u;
    decl->default_cursor = 0u;
    decl->reserved[0] = 0u;
    decl->reserved[1] = 0u;
    for (i = 0u; i < LIST_N; ++i) {
        s->items[i].label = k_label[i];
        s->items[i].value = k_value[i][0] ? k_value[i] : (const char *)0;
        s->items[i].target_page_id = (const char *)0;
        s->items[i].kind = (uint16_t)PAGE_DECL_ITEM_VALUE;
        s->items[i].row = 0u;
        s->items[i].col = 0u;
        s->items[i].colspan = 1u;
        s->items[i].flags = 0u;
    }
    d->decl = decl;
    ovl22_set_ops_header(&s->ops, 0u);
}