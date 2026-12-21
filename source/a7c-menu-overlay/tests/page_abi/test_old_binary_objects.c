/* test_old_binary_objects.c - links frozen v1.0 page/registry objects with
 * the v1.1 host. Both the frozen objects (old_binary_objects) and the same
 * v1.0 fixture sources recompiled against the frozen v1.0 headers
 * (old_source_recompiled) run this identical driver; their stdout must be
 * byte-identical and their legacy trace must match the v1.0 baseline.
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

static uint32_t old_measure(void *ctx, uint16_t style, const char *utf8)
{
    (void)ctx;
    return mock_measure_font((uint32_t)style, utf8);
}

int main(void)
{
    page_validation_context_t ctx;
    page_registry_t reg;
    page_core_t core;
    page_host_ops_t host;

    mock_platform_reset();
    page_mock_reset();
    ctx.resources = mock_platform_resource_provider();
    ctx.measure_text = old_measure;
    ctx.measure_ctx = (void *)0;

    EXPECT_EQ(page_registry_build(&g_page_demo_registry, &ctx,
                                  PAGE_REGISTRY_MODE_STRICT, &reg),
              PAGE_REGISTRY_OK, "legacy registry builds under v1.1 host");
    EXPECT_EQ(reg.count, 3u, "legacy registry page count");
    EXPECT_EQ(reg.quarantined_count, 0u, "legacy registry no quarantine");
    EXPECT_EQ(page_registry_find(&reg, "demo.standard")->strict, 0u,
              "legacy standard routed to legacy");
    EXPECT_EQ(page_registry_find(&reg, "demo.grid")->strict, 0u,
              "legacy grid routed to legacy");
    EXPECT_EQ(page_registry_find(&reg, "demo.toggle")->strict, 0u,
              "legacy toggle routed to legacy");
    EXPECT_EQ(page_registry_find(&reg, "demo.standard")->abi_minor, 0u,
              "legacy minor 0");
    EXPECT_EQ(page_registry_find(&reg, "demo.toggle")->abi_version,
              0x00010000u, "legacy entry reports 1.0");

    host = mock_platform_host_ops();
    EXPECT_EQ(page_core_init(&core, &reg, page_mock_backend(), &host),
              PAGE_CORE_RC_OK, "core init");
    EXPECT_EQ(page_core_open_root(&core, "demo.standard"), PAGE_CORE_RC_OK,
              "open legacy root");
    EXPECT_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "render standard");
    EXPECT_EQ(page_mock_decl_calls(), 1u, "declarative presenter calls");
    EXPECT_EQ(page_core_dispatch(&core, PAGE_INPUT_RIGHT, PAGE_INPUT_SOURCE_KEY),
              PAGE_CORE_RC_PUSHED, "push legacy toggle");
    EXPECT_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "render toggle");
    EXPECT_EQ(page_core_last_draw_ops(&core), 9u, "toggle draw ops");
    EXPECT_EQ(page_core_dispatch(&core, PAGE_INPUT_CONFIRM,
                                 PAGE_INPUT_SOURCE_KEY),
              PAGE_CORE_RC_REDRAW, "toggle confirm");
    EXPECT_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "render toggle 2");
    EXPECT_EQ(page_core_dispatch(&core, PAGE_INPUT_BACK, PAGE_INPUT_SOURCE_KEY),
              PAGE_CORE_RC_POPPED, "back to standard");
    EXPECT_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "render parent again");
    EXPECT_EQ(page_core_dispatch(&core, PAGE_INPUT_BACK, PAGE_INPUT_SOURCE_KEY),
              PAGE_CORE_RC_NATIVE_FALLBACK, "back at root falls back");
    EXPECT_EQ(page_core_open_root(&core, "demo.grid"), PAGE_CORE_RC_OK,
              "open legacy grid");
    EXPECT_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "render grid");
    EXPECT_EQ(page_core_dispatch(&core, PAGE_INPUT_RIGHT, PAGE_INPUT_SOURCE_KEY),
              PAGE_CORE_RC_REDRAW, "grid right");
    EXPECT_EQ(page_core_dispatch(&core, PAGE_INPUT_DOWN, PAGE_INPUT_SOURCE_KEY),
              PAGE_CORE_RC_REDRAW, "grid down");
    EXPECT_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "render grid 2");
    page_core_deinit(&core);

    printf("old_objects_trace_begin\n%sold_objects_trace_end\n",
           page_mock_trace());
    printf("old_objects_failures=%d\n", g_fail);
    return (g_fail == 0) ? 0 : 1;
}
