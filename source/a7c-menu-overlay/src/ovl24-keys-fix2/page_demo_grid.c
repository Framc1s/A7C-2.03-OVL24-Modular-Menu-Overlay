/* page_demo_grid.c - read-only declarative GRID feature page (strict v1.1). */
#include <stdint.h>
#include "page_abi.h"
#include "ovl22_page_util.h"
#include "ovl22_state.h"

#define GRID_N 12u
static const char k_label[GRID_N][16] = {
    "ISO", "光圈", "快门", "曝光",
    "白平衡", "对焦", "测光", "创意",
    "色彩", "降噪", "动态", "画质"
};
static const char k_value[GRID_N][16] = {
    "自动", "F2.8", "1/250", "±0.0",
    "自动", "AF-S", "多重", "标准",
    "sRGB", "标准", "关", "超精细"
};

void page_demo_grid_setup(ovl22_page_slot_t *s)
{
    static const char k_id[] = "mymenu.demo.grid";
    static const char k_title[] = "网格总览";
    static const char k_parent[] = "mymenu";
    page_descriptor_t *d = &s->desc;
    page_decl_t *decl = &s->decl;
    uint32_t i;

    ovl22_set_desc(d, k_id, k_title, k_parent, 20, PAGE_TYPE_DECLARATIVE,
                   PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE, 0u, 0u,
                   PAGE_ARCHETYPE_STANDARD_LIST_GRID);
    decl->abi_version = PAGE_ABI_VERSION;
    decl->struct_size = PAGE_ABI_DECL_SIZE_V1;
    decl->layout = (uint16_t)PAGE_LAYOUT_GRID;
    decl->item_count = (uint16_t)GRID_N;
    decl->items = s->items;
    decl->grid_rows = 3u;
    decl->grid_cols = 4u;
    decl->visible_rows = 3u;
    decl->default_cursor = 0u;
    decl->reserved[0] = 0u;
    decl->reserved[1] = 0u;
    for (i = 0u; i < GRID_N; ++i) {
        s->items[i].label = k_label[i];
        s->items[i].value = k_value[i];
        s->items[i].target_page_id = (const char *)0;
        s->items[i].kind = (uint16_t)PAGE_DECL_ITEM_VALUE;
        s->items[i].row = (uint16_t)(i / 4u);
        s->items[i].col = (uint16_t)(i % 4u);
        s->items[i].colspan = 1u;
        s->items[i].flags = 0u;
    }
    d->decl = decl;
    ovl22_set_ops_header(&s->ops, 0u);
}