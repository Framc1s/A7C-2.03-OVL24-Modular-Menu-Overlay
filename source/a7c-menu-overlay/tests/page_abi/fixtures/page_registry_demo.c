/* page_registry_demo.c - static registry images for the host demo.
 * g_page_demo_registry keeps the original three legacy (v1.0) fixtures so
 * the baseline tests and frozen old binary objects stay comparable.
 * g_page_demo_v11_registry registers the four v1.1 strict fixtures, and
 * g_page_demo_full_registry combines all seven pages. */
#include "page_abi.h"
#include "page_demo_fixtures.h"

static const page_registration_t g_demo_registration_entries[] = {
    { &g_page_demo_standard_list_desc, (const page_ops_t *)0 },
    { &g_page_demo_standard_grid_desc, (const page_ops_t *)0 },
    { &g_page_demo_custom_toggle_desc, &g_page_demo_custom_toggle_ops }
};

const page_registry_image_t g_page_demo_registry = {
    .entries = g_demo_registration_entries,
    .count = 3u
};

static const page_registration_t g_demo_v11_registration_entries[] = {
    { &g_page_demo_option_dialog_desc, &g_page_demo_option_dialog_ops },
    { &g_page_demo_rows_strict_desc, &g_page_demo_rows_strict_ops },
    { &g_page_demo_adjust_desc, &g_page_demo_adjust_ops },
    { &g_page_demo_progress_desc, &g_page_demo_progress_ops }
};

const page_registry_image_t g_page_demo_v11_registry = {
    .entries = g_demo_v11_registration_entries,
    .count = 4u
};

static const page_registration_t g_demo_full_registration_entries[] = {
    { &g_page_demo_standard_list_desc, (const page_ops_t *)0 },
    { &g_page_demo_standard_grid_desc, (const page_ops_t *)0 },
    { &g_page_demo_custom_toggle_desc, &g_page_demo_custom_toggle_ops },
    { &g_page_demo_option_dialog_desc, &g_page_demo_option_dialog_ops },
    { &g_page_demo_rows_strict_desc, &g_page_demo_rows_strict_ops },
    { &g_page_demo_adjust_desc, &g_page_demo_adjust_ops },
    { &g_page_demo_progress_desc, &g_page_demo_progress_ops }
};

const page_registry_image_t g_page_demo_full_registry = {
    .entries = g_demo_full_registration_entries,
    .count = 7u
};
