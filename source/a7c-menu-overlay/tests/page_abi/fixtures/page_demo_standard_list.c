/* page_demo_standard_list.c - declarative standard page with no page_ops_t.
 *
 * This module proves that a normal list page only needs static declarative
 * data plus one line in the registry array. Menu Core owns cursor movement,
 * RIGHT/CONFIRM child entry and BACK/LEFT level exit; the host's existing
 * list renderer paints it through page_render_backend_t::present_declarative.
 */
#include "page_abi.h"
#include "page_demo_fixtures.h"

static const page_decl_item_t g_standard_list_items[] = {
    {
        .label = "Custom Toggle",
        .value = "OPEN",
        .target_page_id = "demo.toggle",
        .kind = PAGE_DECL_ITEM_ARROW,
        .row = 0u,
        .col = 0u,
        .colspan = 1u,
        .flags = PAGE_DECL_ITEM_FLAG_NONE
    },
    {
        .label = "ABI Version",
        .value = "1.0",
        .target_page_id = (const char *)0,
        .kind = PAGE_DECL_ITEM_VALUE,
        .row = 0u,
        .col = 0u,
        .colspan = 1u,
        .flags = PAGE_DECL_ITEM_FLAG_NONE
    }
};

static const page_decl_t g_standard_list_decl = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_DECL_SIZE_V1,
    .layout = PAGE_LAYOUT_LIST,
    .item_count = 2u,
    .items = g_standard_list_items,
    .grid_rows = 0u,
    .grid_cols = 0u,
    .visible_rows = 7u,
    .default_cursor = 0u,
    .reserved = { 0u, 0u }
};

const page_descriptor_t g_page_demo_standard_list_desc = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_DESCRIPTOR_SIZE_V1,
    .page_id = "demo.standard",
    .title = "Demo Menu",
    .parent_id = (const char *)0,
    .sort_order = 10,
    .page_type = PAGE_TYPE_DECLARATIVE,
    .flags = PAGE_DESCRIPTOR_FLAG_NONE,
    .state_bytes = 0u,
    .allowed_actions = 0u,
    .resources = (const page_resource_req_t *)0,
    .resource_count = 0u,
    .reserved0 = 0u,
    .decl = &g_standard_list_decl,
    .reserved1 = 0u
};