/* page_demo_standard_grid.c - declarative grid page, again with no page_ops_t.
 * Menu Core owns 2D cursor navigation; the backend merely paints the view. */
#include "page_abi.h"
#include "page_demo_fixtures.h"

static const page_decl_item_t g_standard_grid_items[] = {
    { .label = "Grid A", .value = "1", .target_page_id = (const char *)0,
      .kind = PAGE_DECL_ITEM_VALUE, .row = 0u, .col = 0u, .colspan = 1u,
      .flags = PAGE_DECL_ITEM_FLAG_NONE },
    { .label = "Grid B", .value = "2", .target_page_id = (const char *)0,
      .kind = PAGE_DECL_ITEM_VALUE, .row = 0u, .col = 1u, .colspan = 1u,
      .flags = PAGE_DECL_ITEM_FLAG_NONE },
    { .label = "Grid C", .value = "3", .target_page_id = (const char *)0,
      .kind = PAGE_DECL_ITEM_VALUE, .row = 1u, .col = 0u, .colspan = 1u,
      .flags = PAGE_DECL_ITEM_FLAG_NONE },
    { .label = "Grid D", .value = "4", .target_page_id = (const char *)0,
      .kind = PAGE_DECL_ITEM_VALUE, .row = 1u, .col = 1u, .colspan = 1u,
      .flags = PAGE_DECL_ITEM_FLAG_NONE }
};

static const page_decl_t g_standard_grid_decl = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_DECL_SIZE_V1,
    .layout = PAGE_LAYOUT_GRID,
    .item_count = 4u,
    .items = g_standard_grid_items,
    .grid_rows = 2u,
    .grid_cols = 2u,
    .visible_rows = 2u,
    .default_cursor = 0u,
    .reserved = { 0u, 0u }
};

const page_descriptor_t g_page_demo_standard_grid_desc = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_DESCRIPTOR_SIZE_V1,
    .page_id = "demo.grid",
    .title = "Demo Grid",
    .parent_id = (const char *)0,
    .sort_order = 20,
    .page_type = PAGE_TYPE_DECLARATIVE,
    .flags = PAGE_DESCRIPTOR_FLAG_NONE,
    .state_bytes = 0u,
    .allowed_actions = 0u,
    .resources = (const page_resource_req_t *)0,
    .resource_count = 0u,
    .reserved0 = 0u,
    .decl = &g_standard_grid_decl,
    .reserved1 = 0u
};