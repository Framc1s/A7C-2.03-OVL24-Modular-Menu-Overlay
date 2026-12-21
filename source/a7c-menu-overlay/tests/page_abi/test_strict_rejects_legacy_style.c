/* test_strict_rejects_legacy_style.c - strict_rejects_legacy_style category.
 *
 * Links the unchanged v1.0 demo.toggle source compiled against the current
 * v1.1 headers (via strict_rejects/legacy_v11_compat.h -> abi_version 1.1,
 * legacy V1_0 struct sizes). The registry routes it to the strict path and
 * legacy-only drawing is rejected instead of silently accepted.
 */
#include <stdio.h>
#include <string.h>
#include "page_abi.h"
#include "page_registry.h"
#include "page_core.h"
#include "page_demo_fixtures.h"
#include "mock_render.h"
#include "mock_platform.h"

static int g_fail;

static void expect_eq(long actual, long expected, const char *what, int line)
{
    if (actual != expected) {
        printf("FAIL line=%d what=%s actual=%ld expected=%ld\n",
               line, what, actual, expected);
        g_fail++;
    }
}

#define EXPECT_EQ(a, e, w) expect_eq((long)(a), (long)(e), (w), __LINE__)

static uint32_t strict_measure(void *ctx, uint16_t style, const char *utf8)
{
    (void)ctx;
    return mock_measure_font((uint32_t)style, utf8);
}

static void clear_panel(page_draw_panel_t *cmd, int16_t x, int16_t y,
                        uint16_t w, uint16_t h, uint16_t style,
                        uint16_t state)
{
    cmd->rect.x = x;
    cmd->rect.y = y;
    cmd->rect.w = w;
    cmd->rect.h = h;
    cmd->style = style;
    cmd->state = state;
    cmd->flags = 0u;
    cmd->reserved = 0u;
}

static void clear_text(page_draw_text_t *cmd, int16_t x, int16_t y,
                       uint16_t w, uint16_t h, uint16_t style,
                       uint16_t flags, const char *utf8)
{
    cmd->rect.x = x;
    cmd->rect.y = y;
    cmd->rect.w = w;
    cmd->rect.h = h;
    cmd->style = style;
    cmd->flags = flags;
    cmd->reserved = 0u;
    cmd->utf8 = utf8;
}

int main(void)
{
    static const page_registration_t entries[2] = {
        { &g_page_demo_standard_list_desc, (const page_ops_t *)0 },
        { &g_page_demo_custom_toggle_desc, &g_page_demo_custom_toggle_ops }
    };
    static const page_registry_image_t image = { entries, 2u };
    page_validation_context_t ctx;
    page_registry_t reg;
    page_core_t core;
    page_host_ops_t host;
    const page_validated_entry_t *v;
    const page_gfx_service_t *gfx;
    page_draw_panel_t panel;
    page_draw_selection_t sel;
    page_draw_text_t text;
    int32_t rc;

    mock_platform_reset();
    page_mock_reset();
    ctx.resources = mock_platform_resource_provider();
    ctx.measure_text = strict_measure;
    ctx.measure_ctx = (void *)0;
    EXPECT_EQ(page_registry_build(&image, &ctx, PAGE_REGISTRY_MODE_STRICT,
                                  &reg),
              PAGE_REGISTRY_OK, "strict registry with recompiled v1.0 source");
    EXPECT_EQ(reg.count, 2u, "registry page count");
    EXPECT_EQ(reg.quarantined_count, 0u, "no quarantine");
    v = page_registry_find(&reg, "demo.toggle");
    EXPECT_EQ(v != (const page_validated_entry_t *)0, 1, "toggle found");
    if (v != (const page_validated_entry_t *)0) {
        EXPECT_EQ(v->strict, 1u, "toggle routed to strict path (minor 1)");
        EXPECT_EQ(v->abi_minor, 1u, "toggle abi minor 1");
        EXPECT_EQ(v->abi_version, 0x00010001u, "toggle abi version 1.1");
        EXPECT_EQ(v->archetype, (uint32_t)PAGE_ARCHETYPE_STANDARD_LIST_GRID,
                  "V1_0 prefix default archetype");
        EXPECT_EQ(v->caps, 0u, "V1_0 prefix caps");
    }

    host = mock_platform_host_ops();
    EXPECT_EQ(page_core_init(&core, &reg, page_mock_backend(), &host),
              PAGE_CORE_RC_OK, "core init");
    EXPECT_EQ(page_core_open_root(&core, "demo.standard"), PAGE_CORE_RC_OK,
              "open declarative parent");
    EXPECT_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "render parent");
    EXPECT_EQ(page_core_dispatch(&core, PAGE_INPUT_RIGHT,
                                 PAGE_INPUT_SOURCE_KEY),
              PAGE_CORE_RC_PUSHED, "push strict toggle");
    rc = page_core_render(&core);
    EXPECT_EQ(rc, PAGE_CORE_ERR_PAGE_RENDER,
              "strict render rejects legacy-style body panel");
    EXPECT_EQ(page_mock_draw_ops_count(), 0u,
              "no legacy drawing reached backend");
    EXPECT_EQ(mock_platform_log_contains("panel:rejected:draw_region") != 0u,
              1, "strict panel rejection logged");

    /* Service-boundary probes inside a strict frame context: old page
     * coordinates/styles are rejected by the host, not by source scans. */
    gfx = &core.gfx_service;
    core.in_custom_render = 1u;
    core.render_strict = 1u;

    clear_panel(&panel, 136, 43, 504, 53, PAGE_PANEL_ROW, 0u);
    EXPECT_EQ(page_gfx_panel(gfx, &panel), PAGE_RC_ERR_USE_SUBMIT_ROW,
              "raw ROW rejected on strict path");
    clear_panel(&panel, 472, 86, 104, 28, PAGE_PANEL_TOGGLE_TRACK, 0u);
    EXPECT_EQ(page_gfx_panel(gfx, &panel), PAGE_RC_ERR_LEGACY_STYLE_ONLY,
              "TOGGLE_TRACK rejected on strict path");
    clear_panel(&panel, 40, 24, 560, 340, PAGE_PANEL_BODY, 0u);
    EXPECT_EQ(page_gfx_panel(gfx, &panel), PAGE_RC_ERR_DRAW_REGION,
              "legacy body rect outside archetype domain");
    clear_panel(&panel, 136, 100, 504, 300, PAGE_PANEL_BODY, 0u);
    EXPECT_EQ(page_gfx_panel(gfx, &panel), PAGE_RC_ERR_DRAW_REGION,
              "rect failing token snap rejected");
    clear_text(&text, 40, 30, 560, 24, PAGE_TEXT_TITLE, 0u, "Custom Toggle");
    EXPECT_EQ(page_gfx_text(gfx, &text), PAGE_RC_ERR_DRAW_REGION,
              "legacy title outside domain rejected");
    clear_text(&text, 150, 50, 300, 20, PAGE_TEXT_TITLE, 0u, "Custom Toggle");
    EXPECT_EQ(page_gfx_text(gfx, &text), PAGE_RC_ERR_USE_SUBMIT_ROW,
              "title rect in list row band rejected");
    sel.rect.x = 40;
    sel.rect.y = 76;
    sel.rect.w = 560u;
    sel.rect.h = 48u;
    sel.style = PAGE_SELECTION_FOCUS;
    sel.state = 1u;
    sel.flags = 0u;
    sel.reserved = 0u;
    EXPECT_EQ(page_gfx_selection(gfx, &sel), PAGE_RC_ERR_DRAW_REGION,
              "legacy selection outside domain rejected");
    core.in_custom_render = 0u;
    core.render_strict = 0u;

    EXPECT_EQ(mock_platform_log_contains("panel:rejected:use_submit_row") != 0u,
              1, "use_submit_row log");
    EXPECT_EQ(mock_platform_log_contains("panel:rejected:legacy_style_only") != 0u,
              1, "legacy_style_only log");
    page_core_deinit(&core);

    printf("strict_rejects_trace_begin\n%sstrict_rejects_trace_end\n",
           page_mock_trace());
    printf("strict_rejects_failures=%d\n", g_fail);
    return (g_fail == 0) ? 0 : 1;
}
