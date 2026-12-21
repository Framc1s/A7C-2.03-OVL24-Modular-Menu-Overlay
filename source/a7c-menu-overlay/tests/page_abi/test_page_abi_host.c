/* test_page_abi_host.c - isolated host tests for the modular page ABI.
 *
 * Linked twice with the same test object and the same page fixture objects:
 * once against mock_render_a.c and once against mock_render_b.c. Page/fixture
 * code is identical between the two binaries.
 */
#include <stdio.h>
#include <string.h>
#include "page_abi.h"
#include "page_registry.h"
#include "page_core.h"
#include "page_arena.h"
#include "page_sha256.h"
#include "page_demo_fixtures.h"
#include "mock_render.h"
#include "mock_platform.h"

static int g_checks;
static int g_failures;
static const char *g_test_name = "init";

static void check_cond(int cond, const char *expr, const char *msg, int line)
{
    g_checks++;
    if (!cond) {
        g_failures++;
        printf("FAIL test=%s line=%d cond=%s msg=%s\n",
               g_test_name, line, expr, msg);
    }
}

#define CHECK(cond, msg) check_cond(!!(cond), #cond, (msg), __LINE__)
#define CHECK_EQ(actual, expected, msg) \
    check_cond((long)(actual) == (long)(expected), \
               #actual " == " #expected, (msg), __LINE__)

typedef void (*test_fn_t)(void);

static void run_one(const char *name, test_fn_t fn)
{
    int before = g_failures;
    g_test_name = name;
    fn();
    if (g_failures == before) {
        printf("PASS %s\n", name);
    }
}

static int has_diag(const page_registry_t *reg, uint32_t code)
{
    uint32_t i;
    uint32_t limit = (reg->error_count < PAGE_ABI_MAX_DIAGNOSTICS)
                         ? reg->error_count
                         : PAGE_ABI_MAX_DIAGNOSTICS;
    for (i = 0u; i < limit; ++i) {
        if (reg->diagnostics[i].code == code) {
            return 1;
        }
    }
    return 0;
}

static uint32_t test_strict_measure(void *ctx, uint16_t style,
                                    const char *utf8)
{
    (void)ctx;
    return mock_measure_font((uint32_t)style, utf8);
}

static int32_t build_demo_registry(page_registry_t *reg)
{
    page_validation_context_t ctx;
    ctx.resources = mock_platform_resource_provider();
    ctx.measure_text = test_strict_measure;
    ctx.measure_ctx = (void *)0;
    return page_registry_build(&g_page_demo_registry, &ctx,
                               PAGE_REGISTRY_MODE_STRICT, reg);
}

static int32_t setup_core(page_core_t *core, page_registry_t *reg)
{
    page_host_ops_t host;
    int32_t rc;
    mock_platform_reset();
    page_mock_reset();
    rc = build_demo_registry(reg);
    if (rc != PAGE_REGISTRY_OK) {
        return rc;
    }
    host = mock_platform_host_ops();
    return page_core_init(core, reg, page_mock_backend(), &host);
}

/* ---- test-only pages / callbacks ---------------------------------------- */

static int32_t test_render_ok(page_instance_t *self,
                              const page_gfx_service_t *gfx)
{
    (void)self;
    (void)gfx;
    return PAGE_RC_OK;
}

static int32_t test_action_ok(page_instance_t *self,
                              const page_action_t *action)
{
    (void)self;
    (void)action;
    return PAGE_RC_OK;
}

static uint32_t g_bad_action_calls;

static int32_t test_action_bad_result(page_instance_t *self,
                                      const page_action_t *action)
{
    (void)self;
    (void)action;
    g_bad_action_calls++;
    return 12345;
}

static int32_t test_render_flood(page_instance_t *self,
                                 const page_gfx_service_t *gfx)
{
    page_draw_panel_t cmd;
    uint32_t i;
    (void)self;
    cmd.rect.x = (int16_t)PAGE_ABI_CONTENT_X;
    cmd.rect.y = 96;
    cmd.rect.w = (uint16_t)PAGE_ABI_CONTENT_W;
    cmd.rect.h = 318u;
    cmd.style = PAGE_PANEL_BODY;
    cmd.state = 0u;
    cmd.flags = 0u;
    cmd.reserved = 0u;
    for (i = 0u; i < 100u; ++i) {
        (void)page_gfx_panel(gfx, &cmd);
    }
    return PAGE_RC_OK;
}

static const page_ops_t g_valid_custom_ops = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_OPS_SIZE_V1_1,
    .init = (page_init_fn)0,
    .deinit = (page_deinit_fn)0,
    .enter = (page_enter_fn)0,
    .exit = (page_exit_fn)0,
    .suspend = (page_suspend_fn)0,
    .resume = (page_resume_fn)0,
    .handle_action = test_action_ok,
    .render = test_render_ok
};

static const page_decl_item_t g_one_item[1] = {
    { .label = "One", .value = "1", .target_page_id = (const char *)0,
      .kind = PAGE_DECL_ITEM_VALUE, .row = 0u, .col = 0u, .colspan = 1u,
      .flags = PAGE_DECL_ITEM_FLAG_NONE }
};

static const page_decl_t g_one_item_decl = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_DECL_SIZE_V1,
    .layout = PAGE_LAYOUT_LIST,
    .item_count = 1u,
    .items = g_one_item,
    .grid_rows = 0u,
    .grid_cols = 0u,
    .visible_rows = 1u,
    .default_cursor = 0u,
    .reserved = { 0u, 0u }
};

static page_descriptor_t make_decl_desc(const char *page_id,
                                        const char *parent_id)
{
    page_descriptor_t d;
    memset(&d, 0, sizeof(d));
    d.abi_version = PAGE_ABI_VERSION;
    d.struct_size = PAGE_ABI_DESCRIPTOR_SIZE_V1_1;
    d.page_id = page_id;
    d.title = "Test Page";
    d.parent_id = parent_id;
    d.sort_order = 0;
    d.page_type = PAGE_TYPE_DECLARATIVE;
    d.flags = PAGE_DESCRIPTOR_FLAG_NONE;
    d.state_bytes = 0u;
    d.allowed_actions = 0u;
    d.resources = (const page_resource_req_t *)0;
    d.resource_count = 0u;
    d.reserved0 = 0u;
    d.decl = &g_one_item_decl;
    d.reserved1 = 0u;
    return d;
}

static page_descriptor_t make_custom_desc(const char *page_id,
                                          const char *parent_id,
                                          uint32_t state_bytes,
                                          uint32_t allowed_actions,
                                          const page_resource_req_t *resources,
                                          uint32_t resource_count)
{
    page_descriptor_t d;
    memset(&d, 0, sizeof(d));
    d.abi_version = PAGE_ABI_VERSION;
    d.struct_size = PAGE_ABI_DESCRIPTOR_SIZE_V1_1;
    d.page_id = page_id;
    d.title = "Test Custom";
    d.parent_id = parent_id;
    d.sort_order = 0;
    d.page_type = PAGE_TYPE_CUSTOM;
    d.flags = PAGE_DESCRIPTOR_FLAG_NONE;
    d.state_bytes = state_bytes;
    d.allowed_actions = allowed_actions;
    d.resources = resources;
    d.resource_count = resource_count;
    d.reserved0 = 0u;
    d.decl = (const page_decl_t *)0;
    d.reserved1 = 0u;
    return d;
}

static const uint8_t g_sha_abc[32] = {
    0xBAu, 0x78u, 0x16u, 0xBFu, 0x8Fu, 0x01u, 0xCFu, 0xEAu,
    0x41u, 0x41u, 0x40u, 0xDEu, 0x5Du, 0xAEu, 0x22u, 0x23u,
    0xB0u, 0x03u, 0x61u, 0xA3u, 0x96u, 0x17u, 0x7Au, 0x9Cu,
    0xB4u, 0x10u, 0xFFu, 0x61u, 0xF2u, 0x00u, 0x15u, 0xADu
};

static void fill_resource(page_resource_req_t *r, const char *id,
                          uint32_t size, const uint8_t sha[32])
{
    memset(r, 0, sizeof(*r));
    r->id = id;
    r->size = size;
    memcpy(r->sha256, sha, 32u);
}

#define TEST_BIG_RESOURCE_SIZE 12288u
static uint8_t g_big_blob[TEST_BIG_RESOURCE_SIZE];
static uint8_t g_big_sha[32];

static int32_t test_big_resource_get(void *ctx, const char *resource_id,
                                     const uint8_t **data, uint32_t *size)
{
    (void)ctx;
    if (resource_id == (const char *)0 ||
        strncmp(resource_id, "test.blob.", 10u) != 0) {
        return PAGE_RC_ERR_NOT_FOUND;
    }
    *data = g_big_blob;
    *size = TEST_BIG_RESOURCE_SIZE;
    return PAGE_RC_OK;
}

static const page_resource_provider_t g_big_resource_provider = {
    (void *)0,
    test_big_resource_get
};
static void expect_strict_reject(const page_registration_t *entries,
                                 uint32_t count, uint32_t code,
                                 const char *msg)
{
    page_registry_image_t image;
    page_validation_context_t ctx;
    page_registry_t reg;
    int32_t rc;
    image.entries = entries;
    image.count = count;
    ctx.resources = mock_platform_resource_provider();
    ctx.measure_text = test_strict_measure;
    ctx.measure_ctx = (void *)0;
    rc = page_registry_build(&image, &ctx, PAGE_REGISTRY_MODE_STRICT, &reg);
    CHECK_EQ(rc, PAGE_REGISTRY_ERR_REJECTED, msg);
    CHECK_EQ(reg.usable, 0u, msg);
    CHECK(has_diag(&reg, code), msg);
}

/* ---- tests --------------------------------------------------------------- */

static void test_version_and_sha(void)
{
    uint8_t digest[32];
    CHECK_EQ(PAGE_ABI_VERSION, 0x00010001u, "ABI v1.1 packed version");
    CHECK_EQ(PAGE_ABI_VERSION_MAJOR(PAGE_ABI_VERSION), 1u, "major");
    CHECK_EQ(PAGE_ABI_VERSION_MINOR(PAGE_ABI_VERSION), 1u, "minor");
    CHECK(page_abi_version_compatible(PAGE_ABI_VERSION, PAGE_ABI_VERSION),
          "same version compatible");
    CHECK(page_abi_version_compatible(PAGE_ABI_VERSION_MAKE(1u, 0u),
                                      PAGE_ABI_VERSION_MAKE(1u, 1u)),
          "older page minor accepted by newer host");
    CHECK(!page_abi_version_compatible(PAGE_ABI_VERSION_MAKE(1u, 2u),
                                       PAGE_ABI_VERSION),
          "newer page minor rejected by older host");
    CHECK(!page_abi_version_compatible(PAGE_ABI_VERSION_MAKE(2u, 0u),
                                       PAGE_ABI_VERSION),
          "major mismatch rejected");
    CHECK_EQ(sizeof(page_descriptor_t), (size_t)PAGE_ABI_DESCRIPTOR_SIZE_V1_1,
             "descriptor v1 size macro");
    CHECK_EQ(sizeof(page_ops_t), (size_t)PAGE_ABI_OPS_SIZE_V1_1,
             "ops v1 size macro");

    page_sha256((const uint8_t *)"abc", 3u, digest);
    CHECK(memcmp(digest, g_sha_abc, 32u) == 0, "SHA-256 abc vector");
}

static void test_arena_bounds(void)
{
    page_arena_t arena;
    unsigned char *a;
    unsigned char *b;
    uint32_t i;
    int zeros = 1;

    page_arena_init(&arena);
    a = (unsigned char *)page_arena_alloc(&arena, 3000u);
    CHECK(a != (unsigned char *)0, "first arena allocation");
    CHECK((((uintptr_t)a) & (PAGE_ABI_STATE_ALIGNMENT - 1u)) == 0u,
          "arena allocation aligned");
    for (i = 0u; i < 3000u; ++i) {
        if (a[i] != 0u) {
            zeros = 0;
            break;
        }
    }
    CHECK(zeros, "arena allocation zeroed");
    b = (unsigned char *)page_arena_alloc(&arena, 2000u);
    CHECK(b == (unsigned char *)0, "arena refuses over-capacity request");
    CHECK_EQ(page_arena_used(&arena), 3000u, "arena used tracks aligned size");
    CHECK_EQ(page_arena_free_last(&arena), 1, "arena LIFO free");
    CHECK_EQ(page_arena_used(&arena), 0u, "arena resets used");
    CHECK_EQ(page_arena_free_last(&arena), 0, "arena empty free fails");
    b = (unsigned char *)page_arena_alloc(&arena, 4096u);
    CHECK(b != (unsigned char *)0, "arena exact capacity");
    CHECK(page_arena_alloc(&arena, 1u) == (void *)0,
          "arena refuses allocation when full");
}

static void test_registry_demo_and_order(void)
{
    page_registry_t reg;
    page_core_t core;
    page_host_ops_t host;

    mock_platform_reset();
    page_mock_reset();
    CHECK_EQ(build_demo_registry(&reg), PAGE_REGISTRY_OK, "demo registry valid");
    CHECK_EQ(reg.count, 3u, "demo page count");
    CHECK_EQ(reg.quarantined_count, 0u, "no quarantined demo pages");
    CHECK_EQ(reg.error_count, 0u, "no demo diagnostics");
    CHECK(page_registry_find(&reg, "demo.standard") != (const page_validated_entry_t *)0,
          "lookup stable id demo.standard");
    CHECK(page_registry_find(&reg, "demo.grid") != (const page_validated_entry_t *)0,
          "lookup stable id demo.grid");
    CHECK(page_registry_find(&reg, "demo.toggle") != (const page_validated_entry_t *)0,
          "lookup stable id demo.toggle");
    CHECK(page_registry_find(&reg, "no.such.page") == (const page_validated_entry_t *)0,
          "unknown page id not found");
    CHECK(page_registry_find(&reg, "demo.standard")->ops == (const page_ops_t *)0,
          "declarative standard page has no ops");
    CHECK(page_registry_find(&reg, "demo.grid")->ops == (const page_ops_t *)0,
          "declarative grid page has no ops");
    CHECK(page_registry_find(&reg, "demo.toggle")->ops != (const page_ops_t *)0,
          "custom page has ops");

    host = mock_platform_host_ops();
    CHECK_EQ(page_core_init(&core, &reg, page_mock_backend(), &host),
             PAGE_CORE_RC_OK, "core init");
    CHECK(page_core_root_at(&core, 0u) == &g_page_demo_standard_list_desc,
          "root 0 sorted standard");
    CHECK(page_core_root_at(&core, 1u) == &g_page_demo_standard_grid_desc,
          "root 1 sorted grid");
    CHECK(page_core_root_at(&core, 2u) == (const page_descriptor_t *)0,
          "root end");
    CHECK(page_core_child_at(&core, "demo.standard", 0u) ==
              &g_page_demo_custom_toggle_desc,
          "child list by parent_id");
    CHECK(page_core_child_at(&core, "demo.standard", 1u) ==
              (const page_descriptor_t *)0,
          "child end");
    page_core_deinit(&core);
}

static void test_declarative_no_ops(void)
{
    page_registry_t reg;
    page_core_t core;

    CHECK_EQ(setup_core(&core, &reg), PAGE_CORE_RC_OK, "setup");
    CHECK_EQ(page_core_open_root(&core, "demo.standard"), PAGE_CORE_RC_OK,
             "open standard root");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "declarative render");
    CHECK_EQ(page_mock_decl_calls(), 1u, "declarative presenter called");
    CHECK_EQ(page_mock_draw_ops_count(), 0u, "no custom draw ops for declarative");
    CHECK_EQ(page_core_arena_used(&core), 0u, "declarative consumes no arena");
    CHECK(strstr(page_mock_trace(), "demo.standard") != (char *)0,
          "backend saw declarative page id");
    CHECK(strstr(page_mock_trace(), "cursor=0") != (char *)0,
          "backend saw initial cursor");

    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_DOWN, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "DOWN moves cursor");
    CHECK_EQ(page_core_cursor(&core), 1u, "cursor 1");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "render after DOWN");
    CHECK_EQ(page_mock_decl_calls(), 2u, "presenter called again");
    CHECK(strstr(page_mock_trace(), "cursor=1") != (char *)0,
          "backend saw cursor 1");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_CONFIRM, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_ITEM_ACTIVATED, "value item activation event");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_UP, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "UP moves cursor");
    CHECK_EQ(page_core_cursor(&core), 0u, "cursor back to 0");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_BACK, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_NATIVE_FALLBACK, "BACK at root falls back to native");
    CHECK_EQ(page_core_stack_depth(&core), 0u, "stack empty after fallback");
    CHECK_EQ(page_core_mode(&core), PAGE_CORE_MODE_NATIVE_FALLBACK,
             "native fallback mode");
    CHECK_EQ(page_mock_visible(), 0u, "backend hidden on fallback");
    page_core_deinit(&core);
}

static void test_grid_navigation(void)
{
    page_registry_t reg;
    page_core_t core;

    CHECK_EQ(setup_core(&core, &reg), PAGE_CORE_RC_OK, "setup");
    CHECK_EQ(page_core_open_root(&core, "demo.grid"), PAGE_CORE_RC_OK,
             "open grid root");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "grid render");
    CHECK_EQ(page_mock_decl_calls(), 1u, "grid presenter called");
    CHECK_EQ(page_mock_draw_ops_count(), 0u, "grid uses no custom ops");
    CHECK(strstr(page_mock_trace(), "demo.grid") != (char *)0,
          "backend saw grid page id");

    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_RIGHT, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "RIGHT grid");
    CHECK_EQ(page_core_cursor(&core), 1u, "grid cursor r0c1");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_DOWN, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "DOWN grid");
    CHECK_EQ(page_core_cursor(&core), 3u, "grid cursor r1c1");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "grid render 2");
    CHECK(strstr(page_mock_trace(), "cursor=3") != (char *)0,
          "backend saw grid cursor 3");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_LEFT, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "LEFT grid");
    CHECK_EQ(page_core_cursor(&core), 2u, "grid cursor r1c0");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_UP, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "UP grid");
    CHECK_EQ(page_core_cursor(&core), 0u, "grid cursor r0c0");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_LEFT, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_NATIVE_FALLBACK, "LEFT grid edge exits level");
    CHECK_EQ(page_core_stack_depth(&core), 0u, "grid exit empties stack");
    page_core_deinit(&core);
}

static void test_custom_toggle_lifecycle(void)
{
    page_registry_t reg;
    page_core_t core;
    int32_t stored = 0;
    uint32_t frames_before;
    uint32_t s_init, s_enter, s_exit, s_destroy, s_suspend, s_resume;
    uint32_t s_left, s_right, s_confirm;

    CHECK_EQ(setup_core(&core, &reg), PAGE_CORE_RC_OK, "setup");
    CHECK_EQ(page_core_open_root(&core, "demo.toggle"), PAGE_CORE_ERR_NOT_ROOT,
             "child cannot open as root");
    CHECK_EQ(page_core_open_root(&core, "demo.standard"), PAGE_CORE_RC_OK,
             "open standard root");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "render root list");
    CHECK(page_mock_trace()[0] != '\0', "backend trace nonempty");
    printf("trace_probe=%.24s\n", page_mock_trace());

    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_RIGHT, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_PUSHED, "RIGHT on arrow pushes child");
    CHECK_EQ(page_core_stack_depth(&core), 2u, "child on stack");
    CHECK(strcmp(page_core_current_page_id(&core), "demo.toggle") == 0,
          "custom page is top");
    CHECK_EQ(page_core_is_focused(&core), 1, "custom page focused");
    CHECK_EQ(page_core_arena_used(&core),
             g_page_demo_custom_toggle_desc.state_bytes,
             "arena holds custom state");
    CHECK_EQ(mock_platform_count_page_log("demo.toggle", "init"), 1u,
             "init called once on entry");
    CHECK_EQ(mock_platform_count_page_log("demo.toggle", "enter"), 1u,
             "enter called once on entry");
    CHECK_EQ(mock_platform_count_page_log("demo.toggle", "destroy"), 0u,
             "not destroyed before back");
    CHECK_EQ(mock_platform_storage_get("demo.toggle", "on", &stored), 1,
             "initial storage default persisted");
    CHECK_EQ(stored, 0, "toggle starts OFF from resource/storage");

    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "custom render");
    CHECK_EQ(page_core_last_draw_ops(&core), 9u, "custom frame draw count");
    CHECK_EQ(page_mock_draw_ops_count(), 9u, "backend received 9 draw ops");
    CHECK(page_core_last_text_bytes(&core) > 0u, "text budget consumed");
    CHECK(strstr(page_mock_trace(), "Custom Toggle") != (char *)0,
          "backend saw custom page title");

    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_RIGHT, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "RIGHT sets toggle ON");
    CHECK_EQ(mock_platform_storage_get("demo.toggle", "on", &stored), 1,
             "storage written after RIGHT");
    CHECK_EQ(stored, 1, "RIGHT stored ON");
    CHECK_EQ(mock_platform_count_page_log("demo.toggle", "action:right"), 1u,
             "page saw RIGHT intent");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "render after RIGHT");
    CHECK_EQ(page_mock_draw_ops_count(), 18u, "second custom frame 9 ops");

    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_LEFT, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "LEFT sets toggle OFF");
    CHECK_EQ(mock_platform_storage_get("demo.toggle", "on", &stored), 1,
             "storage written after LEFT");
    CHECK_EQ(stored, 0, "LEFT stored OFF");
    CHECK_EQ(mock_platform_count_page_log("demo.toggle", "action:left"), 1u,
             "page saw LEFT intent");

    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_CONFIRM, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "CONFIRM toggles");
    CHECK_EQ(mock_platform_storage_get("demo.toggle", "on", &stored), 1,
             "storage written after CONFIRM");
    CHECK_EQ(stored, 1, "CONFIRM stored ON");
    CHECK_EQ(mock_platform_count_page_log("demo.toggle", "action:confirm"), 1u,
             "page saw CONFIRM intent");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "render after CONFIRM");
    CHECK_EQ(page_mock_draw_ops_count(), 27u, "third custom frame 9 ops");

    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_SUSPEND, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_SUSPENDED, "PLAY/S1 suspend");
    CHECK_EQ(page_core_mode(&core), PAGE_CORE_MODE_SUSPENDED, "mode suspended");
    CHECK_EQ(page_core_is_focused(&core), 0, "focus cleared while hidden");
    CHECK_EQ(mock_platform_count_page_log("demo.toggle", "suspend"), 1u,
             "suspend callback delivered");
    CHECK_EQ(page_mock_visible(), 0u, "backend hidden while suspended");
    frames_before = page_mock_frames();
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "render while suspended");
    CHECK_EQ(page_mock_frames(), frames_before, "no frame while suspended");
    CHECK_EQ(mock_platform_storage_get("demo.toggle", "on", &stored), 1,
             "state preserved while suspended");
    CHECK_EQ(stored, 1, "toggle still ON while suspended");

    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_RESUME, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_RESUMED, "MENU resume");
    CHECK_EQ(page_core_mode(&core), PAGE_CORE_MODE_ACTIVE, "mode active after resume");
    CHECK_EQ(page_core_is_focused(&core), 1, "focus restored");
    CHECK_EQ(mock_platform_count_page_log("demo.toggle", "resume"), 1u,
             "resume callback delivered");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "render after resume");
    CHECK_EQ(page_mock_frames(), frames_before + 1u, "one frame after resume");
    CHECK_EQ(page_mock_visible(), 1u, "backend visible after resume");

    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_BACK, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_POPPED, "BACK pops custom child");
    CHECK_EQ(page_core_stack_depth(&core), 1u, "parent restored");
    CHECK(strcmp(page_core_current_page_id(&core), "demo.standard") == 0,
          "parent is current");
    CHECK_EQ(mock_platform_count_page_log("demo.toggle", "exit"), 1u,
             "exit callback delivered");
    CHECK_EQ(mock_platform_count_page_log("demo.toggle", "destroy"), 1u,
             "deinit/destroy delivered");
    CHECK_EQ(page_core_arena_used(&core), 0u, "arena released on pop");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "render restored parent");

    /* Re-enter: state must be freshly initialized from persistent storage. */
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_RIGHT, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_PUSHED, "re-enter custom child");
    CHECK_EQ(mock_platform_count_page_log("demo.toggle", "init"), 2u,
             "init called again on re-entry");
    CHECK_EQ(mock_platform_count_page_log("demo.toggle", "enter"), 2u,
             "enter called again on re-entry");
    CHECK_EQ(page_core_arena_used(&core),
             g_page_demo_custom_toggle_desc.state_bytes,
             "fresh arena slice allocated");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_CONFIRM, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "CONFIRM after persisted ON load");
    CHECK_EQ(mock_platform_storage_get("demo.toggle", "on", &stored), 1,
             "storage after reopen CONFIRM");
    CHECK_EQ(stored, 0, "was loaded ON then toggled OFF");
    CHECK_EQ(mock_platform_count_page_log("demo.toggle", "action:confirm"), 2u,
             "second confirm delivered after reopen");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_BACK, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_POPPED, "BACK after reopen");
    CHECK_EQ(mock_platform_count_page_log("demo.toggle", "destroy"), 2u,
             "second destroy callback");
    CHECK_EQ(page_core_arena_used(&core), 0u, "arena empty after second pop");

    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_OFF, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_NATIVE_FALLBACK, "OFF returns to native menu");
    CHECK_EQ(page_core_stack_depth(&core), 0u, "stack unwound on OFF");
    CHECK_EQ(page_core_mode(&core), PAGE_CORE_MODE_NATIVE_FALLBACK, "OFF mode");
    CHECK_EQ(page_core_is_focused(&core), 0, "focus cleared on OFF");
    CHECK_EQ(page_mock_visible(), 0u, "backend hidden on OFF");
    CHECK_EQ(page_core_open_root(&core, "demo.standard"), PAGE_CORE_RC_OK,
             "reopen after native fallback");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "render reopen");

    s_init = mock_platform_count_page_log("demo.toggle", "init");
    s_enter = mock_platform_count_page_log("demo.toggle", "enter");
    s_exit = mock_platform_count_page_log("demo.toggle", "exit");
    s_destroy = mock_platform_count_page_log("demo.toggle", "destroy");
    s_suspend = mock_platform_count_page_log("demo.toggle", "suspend");
    s_resume = mock_platform_count_page_log("demo.toggle", "resume");
    s_left = mock_platform_count_page_log("demo.toggle", "action:left");
    s_right = mock_platform_count_page_log("demo.toggle", "action:right");
    s_confirm = mock_platform_count_page_log("demo.toggle", "action:confirm");
    CHECK_EQ(s_init, 2u, "summary init");
    CHECK_EQ(s_enter, 2u, "summary enter");
    CHECK_EQ(s_exit, 2u, "summary exit");
    CHECK_EQ(s_destroy, 2u, "summary destroy");
    CHECK_EQ(s_suspend, 1u, "summary suspend");
    CHECK_EQ(s_resume, 1u, "summary resume");
    CHECK_EQ(s_left, 1u, "summary left");
    CHECK_EQ(s_right, 1u, "summary right");
    CHECK_EQ(s_confirm, 2u, "summary confirm");
    CHECK_EQ(mock_platform_storage_get("demo.toggle", "on", &stored), 1,
             "final storage read");
    printf("summary=toggle_on=%d,init=%u,enter=%u,exit=%u,destroy=%u,"
           "suspend=%u,resume=%u,left=%u,right=%u,confirm=%u\n",
           (int)stored, (unsigned)s_init, (unsigned)s_enter, (unsigned)s_exit,
           (unsigned)s_destroy, (unsigned)s_suspend, (unsigned)s_resume,
           (unsigned)s_left, (unsigned)s_right, (unsigned)s_confirm);
    page_core_deinit(&core);
}

static void test_reject_abi_and_duplicate(void)
{
    page_descriptor_t d0;
    page_descriptor_t d1;
    page_registration_t image[2];

    d0 = make_decl_desc("bad.abi", (const char *)0);
    d0.abi_version = PAGE_ABI_VERSION_MAKE(2u, 0u);
    image[0].descriptor = &d0;
    image[0].ops = (const page_ops_t *)0;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_ABI_INCOMPATIBLE,
                         "incompatible major rejected");

    d0 = make_decl_desc("bad.minor", (const char *)0);
    d0.abi_version = PAGE_ABI_VERSION_MAKE(1u, 2u);
    image[0].descriptor = &d0;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_ABI_INCOMPATIBLE,
                         "newer page minor rejected");

    d0 = make_decl_desc("bad.size", (const char *)0);
    d0.struct_size = PAGE_ABI_DESCRIPTOR_SIZE_V1_1 - 1u;
    image[0].descriptor = &d0;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_DESCRIPTOR_SIZE,
                         "short descriptor rejected");

    d0 = make_decl_desc("dup.page", (const char *)0);
    d1 = make_decl_desc("dup.page", (const char *)0);
    image[0].descriptor = &d0;
    image[0].ops = (const page_ops_t *)0;
    image[1].descriptor = &d1;
    image[1].ops = (const page_ops_t *)0;
    expect_strict_reject(image, 2u, PAGE_VALIDATE_ERR_PAGE_ID_DUPLICATE,
                         "duplicate page_id rejected");
}

static void test_reject_topology(void)
{
    page_descriptor_t d0;
    page_descriptor_t d1;
    page_registration_t image[2];

    d0 = make_decl_desc("dangling.page", "missing.parent");
    image[0].descriptor = &d0;
    image[0].ops = (const page_ops_t *)0;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_PARENT_DANGLING,
                         "dangling parent rejected");

    d0 = make_decl_desc("self.page", "self.page");
    image[0].descriptor = &d0;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_PARENT_SELF,
                         "self parent rejected");

    d0 = make_decl_desc("cycle.a", "cycle.b");
    d1 = make_decl_desc("cycle.b", "cycle.a");
    image[0].descriptor = &d0;
    image[0].ops = (const page_ops_t *)0;
    image[1].descriptor = &d1;
    image[1].ops = (const page_ops_t *)0;
    expect_strict_reject(image, 2u, PAGE_VALIDATE_ERR_PARENT_CYCLE,
                         "parent cycle rejected");
}

static void test_reject_quotas_and_resources(void)
{
    page_descriptor_t d0;
    page_descriptor_t d1;
    page_registration_t image[2];
    page_resource_req_t res[3];
    uint8_t bad_hash[32];
    uint32_t i;

    d0 = make_custom_desc("state.big", (const char *)0,
                          PAGE_ABI_STATE_ARENA_BYTES + 8u, 0u,
                          (const page_resource_req_t *)0, 0u);
    image[0].descriptor = &d0;
    image[0].ops = &g_valid_custom_ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_STATE_QUOTA,
                         "per-page state quota rejected");

    d0 = make_custom_desc("chain.parent", (const char *)0, 3072u, 0u,
                          (const page_resource_req_t *)0, 0u);
    d1 = make_custom_desc("chain.child", "chain.parent", 3072u, 0u,
                          (const page_resource_req_t *)0, 0u);
    image[0].descriptor = &d0;
    image[0].ops = &g_valid_custom_ops;
    image[1].descriptor = &d1;
    image[1].ops = &g_valid_custom_ops;
    expect_strict_reject(image, 2u, PAGE_VALIDATE_ERR_STATE_CHAIN_QUOTA,
                         "ancestor state chain over arena rejected");

    fill_resource(&res[0], "test.abc", 3u, g_sha_abc);
    d0 = make_custom_desc("resource.count", (const char *)0, 0u, 0u,
                          &res[0], PAGE_ABI_MAX_RESOURCES_PER_PAGE + 1u);
    image[0].descriptor = &d0;
    image[0].ops = &g_valid_custom_ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_RESOURCE_COUNT_QUOTA,
                         "resource count quota rejected");

    memset(res, 0, sizeof(res));
    for (i = 0u; i < 3u; ++i) {
        res[i].id = (i == 0u) ? "test.big0" :
                    ((i == 1u) ? "test.big1" : "test.big2");
        res[i].size = 12288u;
    }
    d0 = make_custom_desc("resource.budget", (const char *)0, 0u, 0u,
                          res, 3u);
    image[0].descriptor = &d0;
    image[0].ops = &g_valid_custom_ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_RESOURCE_BUDGET,
                         "per-page resource budget rejected");

    fill_resource(&res[0], "test.notfound", 3u, g_sha_abc);
    d0 = make_custom_desc("resource.missing", (const char *)0, 0u, 0u,
                          &res[0], 1u);
    image[0].descriptor = &d0;
    image[0].ops = &g_valid_custom_ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_RESOURCE_MISSING,
                         "missing resource rejected");

    memcpy(bad_hash, g_sha_abc, 32u);
    bad_hash[0] ^= 0x01u;
    fill_resource(&res[0], "test.abc", 3u, bad_hash);
    d0 = make_custom_desc("resource.hash", (const char *)0, 0u, 0u,
                          &res[0], 1u);
    image[0].descriptor = &d0;
    image[0].ops = &g_valid_custom_ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_RESOURCE_HASH,
                         "resource SHA-256 mismatch rejected");

    fill_resource(&res[0], "test.abc", 4u, g_sha_abc);
    d0 = make_custom_desc("resource.size", (const char *)0, 0u, 0u,
                          &res[0], 1u);
    image[0].descriptor = &d0;
    image[0].ops = &g_valid_custom_ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_RESOURCE_SIZE,
                         "resource size mismatch rejected");
}

static void test_reject_registry_resource_budget(void)
{
    static const char *const page_ids[6] = {
        "blob.page.0", "blob.page.1", "blob.page.2",
        "blob.page.3", "blob.page.4", "blob.page.5"
    };
    static const char *const resource_ids[6] = {
        "test.blob.0", "test.blob.1", "test.blob.2",
        "test.blob.3", "test.blob.4", "test.blob.5"
    };
    page_descriptor_t pages[6];
    page_resource_req_t reqs[6];
    page_registration_t entries[6];
    page_registry_image_t image;
    page_validation_context_t ctx;
    page_registry_t reg;
    uint32_t i;

    for (i = 0u; i < TEST_BIG_RESOURCE_SIZE; ++i) {
        g_big_blob[i] = (uint8_t)((i * 31u + 7u) & 0xFFu);
    }
    page_sha256(g_big_blob, (size_t)TEST_BIG_RESOURCE_SIZE, g_big_sha);
    for (i = 0u; i < 6u; ++i) {
        fill_resource(&reqs[i], resource_ids[i], TEST_BIG_RESOURCE_SIZE,
                      g_big_sha);
        pages[i] = make_custom_desc(page_ids[i], (const char *)0, 0u, 0u,
                                    &reqs[i], 1u);
        entries[i].descriptor = &pages[i];
        entries[i].ops = &g_valid_custom_ops;
    }
    image.entries = entries;
    image.count = 6u;
    ctx.resources = &g_big_resource_provider;

    CHECK_EQ(page_registry_build(&image, &ctx, PAGE_REGISTRY_MODE_STRICT,
                                 &reg),
             PAGE_REGISTRY_ERR_REJECTED,
             "registry-wide resource budget rejected in strict mode");
    CHECK(has_diag(&reg, PAGE_VALIDATE_ERR_RESOURCE_TOTAL_BUDGET),
          "registry resource budget diagnostic");

    CHECK_EQ(page_registry_build(&image, &ctx,
                                 PAGE_REGISTRY_MODE_QUARANTINE, &reg),
             PAGE_REGISTRY_OK,
             "quarantine keeps pages inside resource budget");
    CHECK_EQ(reg.count, 5u, "five resource pages fit registry budget");
    CHECK_EQ(reg.quarantined_count, 1u, "sixth resource page quarantined");
    CHECK(has_diag(&reg, PAGE_VALIDATE_ERR_RESOURCE_TOTAL_BUDGET),
          "quarantine preserves resource budget diagnostic");
}
static void test_reject_callbacks_and_actions(void)
{
    page_descriptor_t d;
    page_registration_t image[1];
    page_ops_t ops;

    d = make_custom_desc("ops.missing", (const char *)0, 0u, 0u,
                         (const page_resource_req_t *)0, 0u);
    image[0].descriptor = &d;
    image[0].ops = (const page_ops_t *)0;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_OPS_MISSING,
                         "custom page without ops rejected");

    ops = g_valid_custom_ops;
    ops.render = (page_render_fn)0;
    image[0].ops = &ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_RENDER_MISSING,
                         "custom page missing render rejected");

    ops = g_valid_custom_ops;
    ops.abi_version = PAGE_ABI_VERSION_MAKE(2u, 0u);
    image[0].ops = &ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_OPS_ABI_INCOMPATIBLE,
                         "incompatible ops ABI rejected");

    ops = g_valid_custom_ops;
    ops.struct_size = PAGE_ABI_OPS_SIZE_V1_1 - 1u;
    image[0].ops = &ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_OPS_SIZE,
                         "short ops struct rejected");

    d = make_custom_desc("action.mask", (const char *)0, 0u, 0x80000000u,
                         (const page_resource_req_t *)0, 0u);
    image[0].descriptor = &d;
    image[0].ops = &g_valid_custom_ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_ACTION_MASK_INVALID,
                         "illegal action mask rejected");

    ops = g_valid_custom_ops;
    ops.handle_action = (page_action_fn)0;
    d = make_custom_desc("action.handler", (const char *)0, 0u,
                         PAGE_ACTION_BIT_RIGHT,
                         (const page_resource_req_t *)0, 0u);
    image[0].descriptor = &d;
    image[0].ops = &ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_ACTION_HANDLER_MISSING,
                         "action mask without handler rejected");

    d = make_decl_desc("decl.with.ops", (const char *)0);
    image[0].descriptor = &d;
    image[0].ops = &g_valid_custom_ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_OPS_UNEXPECTED,
                         "declarative page with ops rejected");

    d = make_custom_desc("custom.with.decl", (const char *)0, 0u, 0u,
                         (const page_resource_req_t *)0, 0u);
    d.decl = &g_one_item_decl;
    image[0].descriptor = &d;
    image[0].ops = &g_valid_custom_ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_DECL_UNEXPECTED,
                         "custom page with declarative payload rejected");
}

static void test_quarantine_isolates_bad_page(void)
{
    page_descriptor_t bad;
    page_registration_t entries[4];
    page_registry_image_t image;
    page_validation_context_t ctx;
    page_registry_t reg;
    page_host_ops_t host;
    page_core_t core;

    mock_platform_reset();
    page_mock_reset();
    bad = make_decl_desc("bad.abi", (const char *)0);
    bad.abi_version = PAGE_ABI_VERSION_MAKE(2u, 0u);
    entries[0].descriptor = &g_page_demo_standard_list_desc;
    entries[0].ops = (const page_ops_t *)0;
    entries[1].descriptor = &g_page_demo_standard_grid_desc;
    entries[1].ops = (const page_ops_t *)0;
    entries[2].descriptor = &g_page_demo_custom_toggle_desc;
    entries[2].ops = &g_page_demo_custom_toggle_ops;
    entries[3].descriptor = &bad;
    entries[3].ops = (const page_ops_t *)0;
    image.entries = entries;
    image.count = 4u;
    ctx.resources = mock_platform_resource_provider();

    CHECK_EQ(page_registry_build(&image, &ctx, PAGE_REGISTRY_MODE_STRICT, &reg),
             PAGE_REGISTRY_ERR_REJECTED, "strict rejects image with bad page");
    CHECK_EQ(reg.usable, 0u, "strict registry unusable");
    CHECK(has_diag(&reg, PAGE_VALIDATE_ERR_ABI_INCOMPATIBLE),
          "strict diag names ABI mismatch");

    CHECK_EQ(page_registry_build(&image, &ctx, PAGE_REGISTRY_MODE_QUARANTINE,
                                 &reg),
             PAGE_REGISTRY_OK, "quarantine keeps valid pages");
    CHECK_EQ(reg.usable, 1u, "quarantine registry usable");
    CHECK_EQ(reg.count, 3u, "three valid pages survive");
    CHECK_EQ(reg.quarantined_count, 1u, "one page quarantined");
    CHECK(has_diag(&reg, PAGE_VALIDATE_ERR_ABI_INCOMPATIBLE),
          "quarantine diag preserved");
    CHECK(page_registry_find(&reg, "bad.abi") ==
              (const page_validated_entry_t *)0,
          "quarantined page not resolvable");

    host = mock_platform_host_ops();
    CHECK_EQ(page_core_init(&core, &reg, page_mock_backend(), &host),
             PAGE_CORE_RC_OK, "core uses quarantined registry");
    CHECK_EQ(page_core_open_root(&core, "demo.standard"), PAGE_CORE_RC_OK,
             "valid page still opens");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK,
             "valid page still renders");
    CHECK(strstr(page_mock_trace(), "demo.standard") != (char *)0,
          "valid page rendered after quarantine");
    page_core_deinit(&core);
}

static void test_runtime_bad_result_and_draw_budget(void)
{
    page_descriptor_t d;
    page_ops_t ops_bad;
    page_ops_t ops_flood;
    page_registration_t entry;
    page_registry_image_t image;
    page_validation_context_t ctx;
    page_registry_t reg;
    page_host_ops_t host;
    page_core_t core;

    mock_platform_reset();
    page_mock_reset();
    ops_bad = g_valid_custom_ops;
    ops_bad.handle_action = test_action_bad_result;
    d = make_custom_desc("runtime.bad", (const char *)0, 0u,
                         PAGE_ACTION_BIT_RIGHT,
                         (const page_resource_req_t *)0, 0u);
    entry.descriptor = &d;
    entry.ops = &ops_bad;
    image.entries = &entry;
    image.count = 1u;
    ctx.resources = mock_platform_resource_provider();
    CHECK_EQ(page_registry_build(&image, &ctx, PAGE_REGISTRY_MODE_STRICT, &reg),
             PAGE_REGISTRY_OK, "bad-result page structurally valid");
    host = mock_platform_host_ops();
    CHECK_EQ(page_core_init(&core, &reg, page_mock_backend(), &host),
             PAGE_CORE_RC_OK, "core init bad-result test");
    CHECK_EQ(page_core_open_root(&core, "runtime.bad"), PAGE_CORE_RC_OK,
             "open runtime.bad");
    g_bad_action_calls = 0u;
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_CONFIRM, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_NOT_HANDLED, "action not in mask is not delivered");
    CHECK_EQ(g_bad_action_calls, 0u, "handler not called for illegal action");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_RIGHT, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_ERR_BAD_RESULT, "illegal page result rejected");
    CHECK_EQ(g_bad_action_calls, 1u, "handler called for allowed action");
    CHECK_EQ(page_core_last_page_result(&core), 12345,
             "illegal result preserved for diagnostics");
    page_core_deinit(&core);

    mock_platform_reset();
    page_mock_reset();
    ops_flood = g_valid_custom_ops;
    ops_flood.render = test_render_flood;
    d = make_custom_desc("runtime.flood", (const char *)0, 0u, 0u,
                         (const page_resource_req_t *)0, 0u);
    entry.descriptor = &d;
    entry.ops = &ops_flood;
    CHECK_EQ(page_registry_build(&image, &ctx, PAGE_REGISTRY_MODE_STRICT, &reg),
             PAGE_REGISTRY_OK, "flood page structurally valid");
    host = mock_platform_host_ops();
    CHECK_EQ(page_core_init(&core, &reg, page_mock_backend(), &host),
             PAGE_CORE_RC_OK, "core init flood test");
    CHECK_EQ(page_core_open_root(&core, "runtime.flood"), PAGE_CORE_RC_OK,
             "open runtime.flood");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_ERR_DRAW_BUDGET,
             "draw budget overflow fails frame");
    CHECK_EQ(page_core_last_draw_ops(&core), PAGE_ABI_DRAW_BUDGET_OPS,
             "core reports bounded draw ops");
    CHECK_EQ(page_mock_draw_ops_count(), PAGE_ABI_DRAW_BUDGET_OPS,
             "backend receives no more than budget");
    page_core_deinit(&core);
}


/* ---- v1.1 helpers -------------------------------------------------------- */

typedef struct probe_expect {
    const char *label;
    int32_t rc;
} probe_expect_t;

static int32_t probe_lookup(uint32_t count, int32_t (*rc_at)(uint32_t),
                            const char *(*label_at)(uint32_t),
                            const char *label, int *found)
{
    uint32_t i;
    *found = 0;
    for (i = 0u; i < count; ++i) {
        if (strcmp(label_at(i), label) == 0) {
            *found = 1;
            return rc_at(i);
        }
    }
    return 0;
}

static void check_probes(const char *tag, uint32_t count,
                         int32_t (*rc_at)(uint32_t),
                         const char *(*label_at)(uint32_t),
                         const probe_expect_t *expect, uint32_t expect_count)
{
    uint32_t i;
    CHECK_EQ(count, expect_count, tag);
    for (i = 0u; i < expect_count; ++i) {
        int found = 0;
        int32_t rc = probe_lookup(count, rc_at, label_at, expect[i].label,
                                  &found);
        CHECK(found, expect[i].label);
        CHECK_EQ(rc, expect[i].rc, expect[i].label);
    }
    (void)tag;
}

static uint32_t count_substr(const char *hay, const char *needle)
{
    uint32_t n = 0u;
    size_t len = strlen(needle);
    const char *p = hay;
    if (len == 0u) {
        return 0u;
    }
    while ((p = strstr(p, needle)) != (const char *)0) {
        n++;
        p += len;
    }
    return n;
}

static char g_sem_buf[65536];

static void print_sem_digest(const char *tag)
{
    const char *trace = page_mock_trace();
    uint32_t len = 0u;
    uint32_t lines = 0u;
    uint32_t i = 0u;
    uint8_t digest[32];
    char hex[65];
    uint32_t k;
    while (trace[i] != '\0') {
        uint32_t start = i;
        uint32_t j;
        while (trace[i] != '\0' && trace[i] != '\n') {
            i++;
        }
        if (trace[i] == '\n') {
            i++;
        }
        if (i - start >= 4u && trace[start] == 'S' && trace[start + 1] == 'E' &&
            trace[start + 2] == 'M' && trace[start + 3] == '|') {
            for (j = start; j < i && len + 1u < (uint32_t)sizeof(g_sem_buf); ++j) {
                g_sem_buf[len++] = trace[j];
            }
            lines++;
        }
    }
    for (k = 0u; k < 64u; ++k) {
        hex[k] = '?';
    }
    page_sha256((const uint8_t *)g_sem_buf, (size_t)len, digest);
    for (k = 0u; k < 32u; ++k) {
        static const char digits[] = "0123456789abcdef";
        hex[2u * k] = digits[(digest[k] >> 4) & 0x0Fu];
        hex[2u * k + 1u] = digits[digest[k] & 0x0Fu];
    }
    hex[64] = '\0';
    printf("sem_%s=lines=%u,bytes=%u,sha256=%s\n", tag, (unsigned)lines,
           (unsigned)len, hex);
}

static uint32_t test_strict_measure(void *ctx, uint16_t style,
                                    const char *utf8);

static int32_t build_one(const page_descriptor_t *d, const page_ops_t *ops,
                         page_registry_t *reg_out, uint32_t mode)
{
    page_registration_t e;
    page_registry_image_t img;
    page_validation_context_t ctx;
    e.descriptor = d;
    e.ops = ops;
    img.entries = &e;
    img.count = 1u;
    ctx.resources = mock_platform_resource_provider();
    ctx.measure_text = test_strict_measure;
    ctx.measure_ctx = (void *)0;
    return page_registry_build(&img, &ctx, mode, reg_out);
}

static int32_t setup_image_core(const page_registry_image_t *image,
                                page_registry_t *reg, page_core_t *core)
{
    page_validation_context_t ctx;
    page_host_ops_t host;
    int32_t rc;
    mock_platform_reset();
    page_mock_reset();
    ctx.resources = mock_platform_resource_provider();
    ctx.measure_text = test_strict_measure;
    ctx.measure_ctx = (void *)0;
    rc = page_registry_build(image, &ctx, PAGE_REGISTRY_MODE_STRICT, reg);
    if (rc != PAGE_REGISTRY_OK) {
        return rc;
    }
    host = mock_platform_host_ops();
    return page_core_init(core, reg, page_mock_backend(), &host);
}

static void fill_test_decl(page_decl_t *decl, const page_decl_item_t *items,
                           uint16_t count)
{
    memset(decl, 0, sizeof(*decl));
    decl->abi_version = PAGE_ABI_VERSION;
    decl->struct_size = PAGE_ABI_DECL_SIZE_V1;
    decl->layout = PAGE_LAYOUT_LIST;
    decl->item_count = count;
    decl->items = items;
    decl->visible_rows = 1u;
}

static int32_t test_host_event_ok(page_instance_t *self,
                                  const page_host_event_t *event)
{
    (void)self;
    (void)event;
    return PAGE_RC_OK;
}

/* Test: v1.1 fixture registry metadata. */
static void test_v11_registry_metadata(void)
{
    page_validation_context_t ctx;
    page_registry_t reg;
    int32_t rc;

    mock_platform_reset();
    page_mock_reset();
    ctx.resources = mock_platform_resource_provider();
    ctx.measure_text = test_strict_measure;
    ctx.measure_ctx = (void *)0;
    rc = page_registry_build(&g_page_demo_v11_registry, &ctx,
                             PAGE_REGISTRY_MODE_STRICT, &reg);
    CHECK_EQ(rc, PAGE_REGISTRY_OK, "v11 registry builds strict");
    CHECK_EQ(reg.count, 4u, "four strict fixtures");
    CHECK_EQ(reg.quarantined_count, 0u, "no rejected strict fixtures");
    CHECK_EQ(reg.error_count, 0u, "no diagnostics strict fixtures");
    CHECK_EQ(page_registry_find(&reg, "demo.option_dialog")->strict, 1u,
             "option dialog strict route");
    CHECK_EQ(page_registry_find(&reg, "demo.option_dialog")->abi_minor, 1u,
             "option dialog minor 1");
    CHECK_EQ(page_registry_find(&reg, "demo.option_dialog")->abi_version,
             0x00010001u, "option dialog abi version 1.1");
    CHECK_EQ(page_registry_find(&reg, "demo.option_dialog")->archetype,
             (uint32_t)PAGE_ARCHETYPE_MODAL_DIALOG, "option dialog archetype");
    CHECK_EQ(page_registry_find(&reg, "demo.option_dialog")->caps,
             (uint32_t)(PAGE_ENTRY_CAP_OPS_V11 | PAGE_ENTRY_CAP_ARCHETYPE_V11),
             "option dialog caps");
    CHECK_EQ(page_registry_find(&reg, "demo.rows_strict")->archetype,
             (uint32_t)PAGE_ARCHETYPE_STANDARD_LIST_GRID, "rows archetype");
    CHECK_EQ(page_registry_find(&reg, "demo.rows_strict")->strict, 1u,
             "rows strict route");
    CHECK_EQ(page_registry_find(&reg, "demo.adjust")->archetype,
             (uint32_t)PAGE_ARCHETYPE_ADJUST_FULLSCREEN, "adjust archetype");
    CHECK_EQ(page_registry_find(&reg, "demo.adjust")->caps,
             (uint32_t)(PAGE_ENTRY_CAP_OPS_V11 | PAGE_ENTRY_CAP_ARCHETYPE_V11),
             "adjust caps");
    CHECK_EQ(page_registry_find(&reg, "demo.progress")->archetype,
             (uint32_t)PAGE_ARCHETYPE_PROGRESS_RESULT, "progress archetype");
    CHECK_EQ(page_registry_find(&reg, "demo.progress")->abi_version,
             0x00010001u, "progress abi version");
    CHECK(page_registry_find(&reg, "demo.progress")->ops !=
              (const page_ops_t *)0,
          "progress ops present");
    CHECK_EQ(page_registry_find(&reg, "demo.progress")->ops->on_host_event ==
                 (page_host_event_fn)0,
             0, "progress event handler present");

    /* Fallback measurement (no font callback) also accepts the fixtures. */
    ctx.measure_text = (uint32_t (*)(void *, uint16_t, const char *))0;
    rc = page_registry_build(&g_page_demo_v11_registry, &ctx,
                             PAGE_REGISTRY_MODE_STRICT, &reg);
    CHECK_EQ(rc, PAGE_REGISTRY_OK, "v11 registry without measure callback");

    /* Full mixed registry: legacy and strict entries carry distinct routing. */
    ctx.measure_text = test_strict_measure;
    rc = page_registry_build(&g_page_demo_full_registry, &ctx,
                             PAGE_REGISTRY_MODE_STRICT, &reg);
    CHECK_EQ(rc, PAGE_REGISTRY_OK, "full registry builds strict");
    CHECK_EQ(reg.count, 7u, "full registry page count");
    CHECK_EQ(reg.quarantined_count, 0u, "full registry no quarantine");
    CHECK_EQ(reg.error_count, 0u, "full registry no diagnostics");
    CHECK_EQ(page_registry_find(&reg, "demo.standard")->strict, 0u,
             "standard legacy route");
    CHECK_EQ(page_registry_find(&reg, "demo.standard")->abi_minor, 0u,
             "standard legacy minor");
    CHECK_EQ(page_registry_find(&reg, "demo.standard")->abi_version,
             0x00010000u, "standard legacy version");
    CHECK_EQ(page_registry_find(&reg, "demo.standard")->archetype, 0u,
             "standard legacy archetype");
    CHECK_EQ(page_registry_find(&reg, "demo.standard")->caps, 0u,
             "standard legacy caps");
    CHECK_EQ(page_registry_find(&reg, "demo.toggle")->strict, 0u,
             "toggle legacy route");
    CHECK_EQ(page_registry_find(&reg, "demo.toggle")->abi_version,
             0x00010000u, "toggle legacy version");
    CHECK_EQ(page_registry_find(&reg, "demo.adjust")->strict, 1u,
             "adjust strict in full registry");
    CHECK_EQ(page_registry_find(&reg, "demo.progress")->strict, 1u,
             "progress strict in full registry");
}

/* Fake submit_row callback for page_ui_submit_row wrapper tests. */
static int g_fake_submit_calls;
static int32_t fake_submit_row(page_instance_t *self,
                               const page_ui_row_t *row)
{
    (void)self;
    (void)row;
    g_fake_submit_calls++;
    return 77;
}

/* Test: r4 C version matrix, exact sizes and wrapper checks. */
static void test_r4c_versions_and_sizes(void)
{
    page_descriptor_t d;
    page_ops_t ops;
    page_registration_t image[1];
    page_registry_t reg;
    page_ui_service_t ui;
    page_ui_row_t row;
    page_instance_t inst;
    int32_t rc;

    memset(&inst, 0, sizeof(inst));
    memset(&row, 0, sizeof(row));
    row.struct_size = PAGE_ABI_UI_ROW_SIZE_V1_1;
    g_fake_submit_calls = 0;
    CHECK_EQ(page_ui_submit_row((const page_ui_service_t *)0, &inst, &row),
             PAGE_RC_ERR_UNSUPPORTED, "wrapper null service");
    ui.struct_size = PAGE_ABI_UI_SERVICE_SIZE_V1_1;
    ui.submit_row = (page_ui_submit_row_fn)0;
    CHECK_EQ(page_ui_submit_row(&ui, &inst, &row), PAGE_RC_ERR_UNSUPPORTED,
             "wrapper null submit_row");
    ui.submit_row = fake_submit_row;
    ui.struct_size = PAGE_ABI_UI_SERVICE_SIZE_V1_1 - 1u;
    CHECK_EQ(page_ui_submit_row(&ui, &inst, &row), PAGE_RC_ERR_ABI_SIZE,
             "wrapper short ui service");
    ui.struct_size = PAGE_ABI_UI_SERVICE_SIZE_V1_1 + 1u;
    CHECK_EQ(page_ui_submit_row(&ui, &inst, &row), PAGE_RC_ERR_ABI_SIZE,
             "wrapper long ui service");
    CHECK_EQ(g_fake_submit_calls, 0, "wrapper rejects before callback");
    ui.struct_size = PAGE_ABI_UI_SERVICE_SIZE_V1_1;
    CHECK_EQ(page_ui_submit_row(&ui, &inst, &row), 77, "wrapper forwards");
    CHECK_EQ(g_fake_submit_calls, 1, "wrapper callback invoked");

    /* (major/minor) >= (1,1) synthetic valid custom page. */
    d = make_custom_desc("ver.11", (const char *)0, 0u, 0u,
                         (const page_resource_req_t *)0, 0u);
    ops = g_valid_custom_ops;
    CHECK_EQ(build_one(&d, &ops, &reg, PAGE_REGISTRY_MODE_STRICT),
             PAGE_REGISTRY_OK, "desc 1.1 + ops 1.1 accepted");
    CHECK_EQ(reg.count, 1u, "version pair accepted count");
    CHECK_EQ(reg.entries[0].strict, 1u, "version pair strict");
    CHECK_EQ(reg.entries[0].abi_version, 0x00010001u, "version pair version");
    CHECK_EQ(reg.entries[0].caps,
             (uint32_t)(PAGE_ENTRY_CAP_OPS_V11 | PAGE_ENTRY_CAP_ARCHETYPE_V11),
             "version pair caps");

    /* Legacy fixtures compiled with frozen v1.0 headers: (minor 0, minor 0). */
    rc = build_demo_registry(&reg);
    CHECK_EQ(rc, PAGE_REGISTRY_OK, "legacy pair 1.0/1.0 accepted");
    CHECK_EQ(reg.count, 3u, "legacy pair count");
    CHECK_EQ(reg.entries[0].strict, 0u, "legacy pair entry legacy");
    CHECK_EQ(reg.entries[0].abi_minor, 0u, "legacy pair minor 0");

    /* Mismatched pairs: descriptor 1.0 + ops 1.1, descriptor 1.1 + ops 1.0. */
    d = make_custom_desc("ver.10.11", (const char *)0, 0u, 0u,
                         (const page_resource_req_t *)0, 0u);
    d.abi_version = PAGE_ABI_VERSION_MAKE(1u, 0u);
    d.struct_size = PAGE_ABI_DESCRIPTOR_SIZE_V1_0;
    ops = g_valid_custom_ops;
    image[0].descriptor = &d;
    image[0].ops = &ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_ABI_VERSION_MISMATCH,
                         "desc 1.0 + ops 1.1 mismatch");

    d = make_custom_desc("ver.11.10", (const char *)0, 0u, 0u,
                         (const page_resource_req_t *)0, 0u);
    ops = g_valid_custom_ops;
    ops.abi_version = PAGE_ABI_VERSION_MAKE(1u, 0u);
    ops.struct_size = PAGE_ABI_OPS_SIZE_V1_0;
    image[0].descriptor = &d;
    image[0].ops = &ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_ABI_VERSION_MISMATCH,
                         "desc 1.1 + ops 1.0 mismatch");

    /* Major/minor outside supported host range. */
    d = make_custom_desc("ver.major2", (const char *)0, 0u, 0u,
                         (const page_resource_req_t *)0, 0u);
    d.abi_version = PAGE_ABI_VERSION_MAKE(2u, 0u);
    image[0].descriptor = &d;
    image[0].ops = &g_valid_custom_ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_ABI_INCOMPATIBLE,
                         "desc major 2 rejected");
    d = make_custom_desc("ver.minor2", (const char *)0, 0u, 0u,
                         (const page_resource_req_t *)0, 0u);
    d.abi_version = PAGE_ABI_VERSION_MAKE(1u, 2u);
    image[0].descriptor = &d;
    image[0].ops = &g_valid_custom_ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_ABI_INCOMPATIBLE,
                         "desc minor 2 rejected");
    d = make_custom_desc("ver.opsmajor2", (const char *)0, 0u, 0u,
                         (const page_resource_req_t *)0, 0u);
    ops = g_valid_custom_ops;
    ops.abi_version = PAGE_ABI_VERSION_MAKE(2u, 0u);
    image[0].descriptor = &d;
    image[0].ops = &ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_OPS_ABI_INCOMPATIBLE,
                         "ops major 2 rejected");
    ops = g_valid_custom_ops;
    ops.abi_version = PAGE_ABI_VERSION_MAKE(1u, 2u);
    image[0].ops = &ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_OPS_ABI_INCOMPATIBLE,
                         "ops minor 2 rejected");

    /* Descriptor size: exact V1_0 or >= V1_1 (covering) accepted; intermediate
     * or oversized rejected. V1_0 prefix must not be read at the tail. */
    d = make_decl_desc("size.v10", (const char *)0);
    d.struct_size = PAGE_ABI_DESCRIPTOR_SIZE_V1_0;
    d.archetype = 99u; /* junk beyond V1_0 prefix: must not be read */
    CHECK_EQ(build_one(&d, (const page_ops_t *)0, &reg,
                       PAGE_REGISTRY_MODE_STRICT),
             PAGE_REGISTRY_OK, "V1_0 descriptor prefix accepted");
    CHECK_EQ(reg.entries[0].archetype,
             (uint32_t)PAGE_ARCHETYPE_STANDARD_LIST_GRID,
             "V1_0 descriptor default archetype");
    CHECK_EQ(reg.entries[0].caps, 0u, "V1_0 descriptor caps");
    d = make_decl_desc("size.plus4", (const char *)0);
    d.struct_size = PAGE_ABI_DESCRIPTOR_SIZE_V1_1 + 4u;
    CHECK_EQ(build_one(&d, (const page_ops_t *)0, &reg,
                       PAGE_REGISTRY_MODE_STRICT),
             PAGE_REGISTRY_OK, "covering larger descriptor accepted");
    CHECK_EQ(reg.entries[0].caps,
             (uint32_t)PAGE_ENTRY_CAP_ARCHETYPE_V11,
             "covering descriptor caps");
    d = make_decl_desc("size.mid", (const char *)0);
    d.struct_size = PAGE_ABI_DESCRIPTOR_SIZE_V1_0 + 1u;
    image[0].descriptor = &d;
    image[0].ops = (const page_ops_t *)0;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_DESCRIPTOR_SIZE,
                         "descriptor size between V1_0/V1_1 rejected");
    d = make_decl_desc("size.short", (const char *)0);
    d.struct_size = PAGE_ABI_DESCRIPTOR_SIZE_V1_1 - 1u;
    image[0].descriptor = &d;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_DESCRIPTOR_SIZE,
                         "descriptor size V1_1-1 rejected");
    d = make_decl_desc("size.huge", (const char *)0);
    d.struct_size = PAGE_ABI_MAX_STRUCT_SIZE + 1u;
    image[0].descriptor = &d;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_DESCRIPTOR_SIZE,
                         "descriptor size above max rejected");

    /* Ops size: V1_0 prefix with non-null junk tail is not read; flags stay 0.
     * Same page with HOST_EVENTS requires covering ops + handler. */
    d = make_custom_desc("ops.v10", (const char *)0, 0u, 0u,
                         (const page_resource_req_t *)0, 0u);
    ops = g_valid_custom_ops;
    ops.struct_size = PAGE_ABI_OPS_SIZE_V1_0;
    ops.on_host_event = test_host_event_ok;
    CHECK_EQ(build_one(&d, &ops, &reg, PAGE_REGISTRY_MODE_STRICT),
             PAGE_REGISTRY_OK, "V1_0 ops prefix accepted, tail ignored");
    CHECK_EQ(reg.entries[0].caps,
             (uint32_t)PAGE_ENTRY_CAP_ARCHETYPE_V11,
             "V1_0 ops prefix lacks ops cap");
    d.flags = (uint16_t)PAGE_DESCRIPTOR_FLAG_HOST_EVENTS;
    image[0].descriptor = &d;
    image[0].ops = &ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_BAD_FLAGS,
                         "HOST_EVENTS needs covering ops");
    d.flags = PAGE_DESCRIPTOR_FLAG_NONE;
    ops = g_valid_custom_ops;
    ops.on_host_event = test_host_event_ok;
    ops.struct_size = PAGE_ABI_OPS_SIZE_V1_0 + 4u;
    image[0].descriptor = &d;
    image[0].ops = &ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_OPS_SIZE,
                         "ops size between V1_0/V1_1 rejected");
    ops.struct_size = PAGE_ABI_OPS_SIZE_V1_1 - 1u;
    image[0].ops = &ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_OPS_SIZE,
                         "ops size V1_1-1 rejected");
    ops.struct_size = PAGE_ABI_MAX_STRUCT_SIZE + 1u;
    image[0].ops = &ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_OPS_SIZE,
                         "ops size above max rejected");
    ops.struct_size = PAGE_ABI_OPS_SIZE_V1_1 + 4u;
    ops.on_host_event = (page_host_event_fn)0;
    CHECK_EQ(build_one(&d, &ops, &reg, PAGE_REGISTRY_MODE_STRICT),
             PAGE_REGISTRY_OK, "covering larger ops accepted");
    CHECK_EQ(reg.entries[0].caps,
             (uint32_t)(PAGE_ENTRY_CAP_OPS_V11 |
                        PAGE_ENTRY_CAP_ARCHETYPE_V11),
             "covering ops caps");

    CHECK(strcmp(page_validate_code_name(PAGE_VALIDATE_ERR_ABI_VERSION_MISMATCH),
                 "ABI_VERSION") == 0, "code name ABI_VERSION");
    CHECK(strcmp(page_validate_code_name(PAGE_VALIDATE_ERR_DUP_ID),
                 "DUP_ID") == 0, "code name DUP_ID");
    CHECK(strcmp(page_validate_code_name(PAGE_VALIDATE_ERR_BAD_PARENT),
                 "BAD_PARENT") == 0, "code name BAD_PARENT");
    CHECK(strcmp(page_validate_code_name(PAGE_VALIDATE_ERR_BUSY),
                 "BUSY") == 0, "code name BUSY");
}

/* Test: descriptor flags, reserved, archetype and declarative pixel budget. */
static void test_v11_flags_archetype_and_budget(void)
{
    page_descriptor_t d;
    page_ops_t ops;
    page_registration_t image[1];
    page_registry_t reg;
    page_validation_context_t ctx;
    page_decl_t decl;
    page_decl_item_t items[2];
    page_registration_t ent[2];
    page_descriptor_t pages[2];
    page_registry_image_t img;
    int32_t rc;

    d = make_custom_desc("flags.unknown", (const char *)0, 0u, 0u,
                         (const page_resource_req_t *)0, 0u);
    d.flags = 0x0004u;
    image[0].descriptor = &d;
    image[0].ops = &g_valid_custom_ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_BAD_FLAGS,
                         "unknown descriptor flag rejected");

    d = make_decl_desc("flags.decl.events", (const char *)0);
    d.flags = (uint16_t)PAGE_DESCRIPTOR_FLAG_HOST_EVENTS;
    image[0].descriptor = &d;
    image[0].ops = (const page_ops_t *)0;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_BAD_FLAGS,
                         "declarative HOST_EVENTS rejected");

    d = make_custom_desc("flags.events.handler", (const char *)0, 0u, 0u,
                         (const page_resource_req_t *)0, 0u);
    d.flags = (uint16_t)PAGE_DESCRIPTOR_FLAG_HOST_EVENTS;
    image[0].descriptor = &d;
    image[0].ops = &g_valid_custom_ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_BAD_FLAGS,
                         "HOST_EVENTS without handler rejected");

    ops = g_valid_custom_ops;
    ops.on_host_event = test_host_event_ok;
    d.flags = PAGE_DESCRIPTOR_FLAG_NONE;
    image[0].ops = &ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_BAD_FLAGS,
                         "handler without HOST_EVENTS rejected");
    d.flags = (uint16_t)PAGE_DESCRIPTOR_FLAG_HOST_EVENTS;
    CHECK_EQ(build_one(&d, &ops, &reg, PAGE_REGISTRY_MODE_STRICT),
             PAGE_REGISTRY_OK, "HOST_EVENTS with covering handler accepted");
    CHECK_EQ(reg.entries[0].caps,
             (uint32_t)(PAGE_ENTRY_CAP_OPS_V11 | PAGE_ENTRY_CAP_ARCHETYPE_V11),
             "HOST_EVENTS caps");

    d = make_custom_desc("res0.page", (const char *)0, 0u, 0u,
                         (const page_resource_req_t *)0, 0u);
    d.reserved0 = 1u;
    image[0].descriptor = &d;
    image[0].ops = &g_valid_custom_ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_FLAGS_INVALID,
                         "descriptor reserved0 nonzero rejected");
    d = make_custom_desc("res1.page", (const char *)0, 0u, 0u,
                         (const page_resource_req_t *)0, 0u);
    d.reserved1 = 1u;
    image[0].descriptor = &d;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_FLAGS_INVALID,
                         "descriptor reserved1 nonzero rejected");

    d = make_custom_desc("arch.unknown", (const char *)0, 0u, 0u,
                         (const page_resource_req_t *)0, 0u);
    d.archetype = 99u;
    image[0].descriptor = &d;
    image[0].ops = &g_valid_custom_ops;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_ARCHETYPE_INVALID,
                         "unknown archetype rejected");
    d = make_decl_desc("arch.decl.modal", (const char *)0);
    d.archetype = (uint32_t)PAGE_ARCHETYPE_MODAL_DIALOG;
    image[0].descriptor = &d;
    image[0].ops = (const page_ops_t *)0;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_ARCHETYPE_INVALID,
                         "declarative non-standard archetype rejected");

    d = make_decl_desc("flags.feature.root", (const char *)0);
    d.flags = (uint16_t)PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE;
    image[0].descriptor = &d;
    expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_BAD_FLAGS,
                         "FEATURE_PAGE needs parent_id");

    /* Declarative pixel budget via context measure (mock font). */
    memset(items, 0, sizeof(items));
    memset(&decl, 0, sizeof(decl));
    {
        static const char w32[] = "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW";
        static const char i32[] = "iiiiiiiiiiiiiiiiiiiiiiiiiiiiiiii";
        static const char w30[] = "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWW";
        items[0].label = w32;
        items[0].kind = PAGE_DECL_ITEM_VALUE;
        items[0].colspan = 1u;
        fill_test_decl(&decl, items, 1u);
        d = make_decl_desc("budget.w32", (const char *)0);
        d.decl = &decl;
        image[0].descriptor = &d;
        image[0].ops = (const page_ops_t *)0;
        expect_strict_reject(image, 1u, PAGE_VALIDATE_ERR_TEXT_TOO_LONG,
                             "32 wide glyphs exceed row pixel budget");
        items[0].label = i32;
        fill_test_decl(&decl, items, 1u);
        d = make_decl_desc("budget.i32", (const char *)0);
        d.decl = &decl;
        CHECK_EQ(build_one(&d, (const page_ops_t *)0, &reg,
                           PAGE_REGISTRY_MODE_STRICT),
                 PAGE_REGISTRY_OK, "32 narrow glyphs fit row pixel budget");
        /* 30 W (450) + 10 + W value (15) = 475 fits without arrow. */
        items[0].label = w30;
        items[0].value = "W";
        items[0].kind = PAGE_DECL_ITEM_VALUE;
        fill_test_decl(&decl, items, 1u);
        d = make_decl_desc("budget.value.fit", (const char *)0);
        d.decl = &decl;
        CHECK_EQ(build_one(&d, (const page_ops_t *)0, &reg,
                           PAGE_REGISTRY_MODE_STRICT),
                 PAGE_REGISTRY_OK, "label+value without arrow fits 480px");
        /* Same row as ARROW adds 18+10 -> 503 > 480. */
        items[0].kind = PAGE_DECL_ITEM_ARROW;
        items[0].target_page_id = "budget.child";
        fill_test_decl(&decl, items, 1u);
        pages[0] = make_decl_desc("budget.root", (const char *)0);
        pages[0].decl = &decl;
        pages[1] = make_decl_desc("budget.child", "budget.root");
        ent[0].descriptor = &pages[0];
        ent[0].ops = (const page_ops_t *)0;
        ent[1].descriptor = &pages[1];
        ent[1].ops = (const page_ops_t *)0;
        img.entries = ent;
        img.count = 2u;
        ctx.resources = mock_platform_resource_provider();
        ctx.measure_text = test_strict_measure;
        ctx.measure_ctx = (void *)0;
        rc = page_registry_build(&img, &ctx, PAGE_REGISTRY_MODE_STRICT, &reg);
        CHECK_EQ(rc, PAGE_REGISTRY_ERR_REJECTED, "arrow row over budget");
        CHECK(has_diag(&reg, PAGE_VALIDATE_ERR_TEXT_TOO_LONG),
              "arrow row budget diagnostic");
        /* Fallback 8px/byte when measure_text is NULL: 50 A fit, 60 A fail. */
        {
            static const char a50[] =
                "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA";
            static const char a60[] =
                "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA";
            items[0].label = a50;
            items[0].value = (const char *)0;
            items[0].kind = PAGE_DECL_ITEM_VALUE;
            items[0].target_page_id = (const char *)0;
            fill_test_decl(&decl, items, 1u);
            d = make_decl_desc("budget.fallback.ok", (const char *)0);
            d.decl = &decl;
            ent[0].descriptor = &d;
            ent[0].ops = (const page_ops_t *)0;
            img.entries = ent;
            img.count = 1u;
            ctx.resources = mock_platform_resource_provider();
            ctx.measure_text =
                (uint32_t (*)(void *, uint16_t, const char *))0;
            ctx.measure_ctx = (void *)0;
            rc = page_registry_build(&img, &ctx, PAGE_REGISTRY_MODE_STRICT,
                                     &reg);
            CHECK_EQ(rc, PAGE_REGISTRY_OK, "fallback 50 bytes fit 480px");
            items[0].label = a60;
            fill_test_decl(&decl, items, 1u);
            d = make_decl_desc("budget.fallback.fail", (const char *)0);
            d.decl = &decl;
            ent[0].descriptor = &d;
            rc = page_registry_build(&img, &ctx, PAGE_REGISTRY_MODE_STRICT,
                                     &reg);
            CHECK_EQ(rc, PAGE_REGISTRY_ERR_REJECTED,
                     "fallback 60 bytes over budget");
            CHECK(has_diag(&reg, PAGE_VALIDATE_ERR_TEXT_TOO_LONG),
                  "fallback budget diagnostic");
        }
    }
    (void)ent;
}

/* Test: V11 FEATURE_PAGE ancestry, duplicate extra diagnostic, unregister. */
static void test_v11_feature_page_and_unregister(void)
{
    page_descriptor_t pages[8];
    page_registration_t entries[8];
    page_registry_image_t img;
    page_validation_context_t ctx;
    page_registry_t reg;
    uint32_t i;
    int32_t rc;

    ctx.resources = mock_platform_resource_provider();
    ctx.measure_text = test_strict_measure;
    ctx.measure_ctx = (void *)0;
    img.entries = entries;

    /* Direct anchor: root mymenu registered first, feature child directly
     * under it. */
    pages[0] = make_decl_desc("mymenu", (const char *)0);
    pages[1] = make_decl_desc("feat.direct", "mymenu");
    pages[1].flags = (uint16_t)PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE;
    entries[0].descriptor = &pages[0];
    entries[0].ops = (const page_ops_t *)0;
    entries[1].descriptor = &pages[1];
    entries[1].ops = (const page_ops_t *)0;
    img.count = 2u;
    rc = page_registry_build(&img, &ctx, PAGE_REGISTRY_MODE_STRICT, &reg);
    CHECK_EQ(rc, PAGE_REGISTRY_OK, "FEATURE_PAGE parent mymenu accepted");
    CHECK_EQ(reg.count, 2u, "feature direct count");

    /* Registered mymenu root plus grandchild chain. */
    pages[0] = make_decl_desc("mymenu", (const char *)0);
    pages[1] = make_decl_desc("feat.child", "mymenu");
    pages[1].flags = (uint16_t)PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE;
    pages[2] = make_decl_desc("feat.grand", "feat.child");
    pages[2].flags = (uint16_t)PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE;
    for (i = 0u; i < 3u; ++i) {
        entries[i].descriptor = &pages[i];
        entries[i].ops = (const page_ops_t *)0;
    }
    img.count = 3u;
    rc = page_registry_build(&img, &ctx, PAGE_REGISTRY_MODE_STRICT, &reg);
    CHECK_EQ(rc, PAGE_REGISTRY_OK, "FEATURE_PAGE chain reaches mymenu");
    CHECK_EQ(reg.count, 3u, "feature chain count");

    /* Chain that never reaches mymenu -> BAD_PARENT. */
    pages[0] = make_decl_desc("other.root", (const char *)0);
    pages[1] = make_decl_desc("feat.wrong", "other.root");
    pages[1].flags = (uint16_t)PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE;
    entries[0].descriptor = &pages[0];
    entries[1].descriptor = &pages[1];
    img.count = 2u;
    rc = page_registry_build(&img, &ctx, PAGE_REGISTRY_MODE_STRICT, &reg);
    CHECK_EQ(rc, PAGE_REGISTRY_ERR_REJECTED, "FEATURE_PAGE wrong chain");
    CHECK(has_diag(&reg, PAGE_VALIDATE_ERR_BAD_PARENT),
          "wrong chain BAD_PARENT diagnostic");

    /* Parent registered after child -> BAD_PARENT (order matters). */
    pages[0] = make_decl_desc("feat.late", "late.parent");
    pages[0].flags = (uint16_t)PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE;
    pages[1] = make_decl_desc("late.parent", (const char *)0);
    entries[0].descriptor = &pages[0];
    entries[1].descriptor = &pages[1];
    rc = page_registry_build(&img, &ctx, PAGE_REGISTRY_MODE_STRICT, &reg);
    CHECK_EQ(rc, PAGE_REGISTRY_ERR_REJECTED, "late parent rejected");
    CHECK(has_diag(&reg, PAGE_VALIDATE_ERR_BAD_PARENT),
          "late parent BAD_PARENT");

    /* Depth boundary: 4 registered ancestors + mymenu accepted. */
    pages[0] = make_decl_desc("mymenu", (const char *)0);
    pages[1] = make_decl_desc("d1", "mymenu");
    pages[2] = make_decl_desc("d2", "d1");
    pages[3] = make_decl_desc("d3", "d2");
    pages[4] = make_decl_desc("d4", "d3");
    pages[5] = make_decl_desc("feat.deep", "d4");
    pages[5].flags = (uint16_t)PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE;
    for (i = 0u; i < 6u; ++i) {
        entries[i].descriptor = &pages[i];
        entries[i].ops = (const page_ops_t *)0;
    }
    img.count = 6u;
    rc = page_registry_build(&img, &ctx, PAGE_REGISTRY_MODE_STRICT, &reg);
    CHECK_EQ(rc, PAGE_REGISTRY_OK, "4 ancestors + mymenu accepted");
    CHECK_EQ(reg.count, 6u, "deep accepted count");

    /* 5 registered ancestors exceeds depth limit -> BAD_PARENT. */
    pages[0] = make_decl_desc("mymenu", (const char *)0);
    pages[1] = make_decl_desc("a1", "mymenu");
    pages[2] = make_decl_desc("a2", "a1");
    pages[3] = make_decl_desc("a3", "a2");
    pages[4] = make_decl_desc("a4", "a3");
    pages[5] = make_decl_desc("a5", "a4");
    pages[6] = make_decl_desc("feat.too_deep", "a5");
    pages[6].flags = (uint16_t)PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE;
    for (i = 0u; i < 7u; ++i) {
        entries[i].descriptor = &pages[i];
        entries[i].ops = (const page_ops_t *)0;
    }
    img.count = 7u;
    rc = page_registry_build(&img, &ctx, PAGE_REGISTRY_MODE_STRICT, &reg);
    CHECK_EQ(rc, PAGE_REGISTRY_ERR_REJECTED, "5 ancestors too deep");
    CHECK(has_diag(&reg, PAGE_VALIDATE_ERR_BAD_PARENT),
          "too deep BAD_PARENT diagnostic");

    /* Cycle between FEATURE_PAGE entries -> PARENT_CYCLE. */
    pages[0] = make_decl_desc("feat.cyc.a", "feat.cyc.b");
    pages[0].flags = (uint16_t)PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE;
    pages[1] = make_decl_desc("feat.cyc.b", "feat.cyc.a");
    pages[1].flags = (uint16_t)PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE;
    entries[0].descriptor = &pages[0];
    entries[1].descriptor = &pages[1];
    img.count = 2u;
    rc = page_registry_build(&img, &ctx, PAGE_REGISTRY_MODE_STRICT, &reg);
    CHECK_EQ(rc, PAGE_REGISTRY_ERR_REJECTED, "feature cycle rejected");
    CHECK(has_diag(&reg, PAGE_VALIDATE_ERR_PARENT_CYCLE),
          "feature cycle diagnostic");

    /* Duplicate id in strict registry also appends DUP_ID diagnostic. */
    pages[0] = make_decl_desc("dup.v11", (const char *)0);
    pages[1] = make_decl_desc("dup.v11", (const char *)0);
    entries[0].descriptor = &pages[0];
    entries[1].descriptor = &pages[1];
    img.count = 2u;
    rc = page_registry_build(&img, &ctx, PAGE_REGISTRY_MODE_STRICT, &reg);
    CHECK_EQ(rc, PAGE_REGISTRY_ERR_REJECTED, "duplicate strict rejected");
    CHECK(has_diag(&reg, PAGE_VALIDATE_ERR_PAGE_ID_DUPLICATE),
          "duplicate legacy diagnostic");
    CHECK(has_diag(&reg, PAGE_VALIDATE_ERR_DUP_ID),
          "duplicate DUP_ID diagnostic");
    rc = page_registry_build(&img, &ctx, PAGE_REGISTRY_MODE_QUARANTINE, &reg);
    CHECK_EQ(rc, PAGE_REGISTRY_OK, "duplicate quarantine keeps first");
    CHECK_EQ(reg.count, 1u, "quarantine duplicate count");
    CHECK_EQ(reg.quarantined_count, 1u, "quarantine duplicate quarantined");
    CHECK(has_diag(&reg, PAGE_VALIDATE_ERR_DUP_ID),
          "quarantine duplicate DUP_ID diag");

    /* Self-bottom-up unregister. */
    CHECK_EQ(build_demo_registry(&reg), PAGE_REGISTRY_OK,
             "demo registry for unregister");
    CHECK_EQ(page_registry_unregister(&reg, "no.such.page"),
             PAGE_RC_ERR_NOT_FOUND, "unregister missing id");
    CHECK_EQ(page_registry_unregister(&reg, "demo.standard"),
             PAGE_RC_ERR_BUSY, "unregister page with child busy");
    CHECK_EQ(reg.count, 3u, "busy leaves count unchanged");
    CHECK(page_registry_find(&reg, "demo.standard") !=
              (const page_validated_entry_t *)0,
          "busy still resolvable");
    CHECK_EQ(page_registry_unregister(&reg, "demo.toggle"), PAGE_RC_OK,
             "unregister child ok");
    CHECK_EQ(reg.count, 2u, "count after child unregister");
    CHECK(page_registry_find(&reg, "demo.toggle") ==
              (const page_validated_entry_t *)0,
          "removed child not resolvable");
    CHECK_EQ(page_registry_unregister(&reg, "demo.standard"), PAGE_RC_OK,
             "unregister now-childless parent ok");
    CHECK_EQ(reg.count, 1u, "count after parent unregister");
    CHECK_EQ(page_registry_unregister(&reg, "demo.grid"), PAGE_RC_OK,
             "unregister last page ok");
    CHECK_EQ(reg.count, 0u, "count zero after last unregister");
    CHECK_EQ(reg.usable, 0u, "registry unusable after last unregister");
    CHECK_EQ(page_registry_unregister(&reg, "demo.grid"),
             PAGE_RC_ERR_NOT_FOUND, "unregister on unusable registry");
    CHECK_EQ(page_registry_unregister(&reg, (const char *)0),
             PAGE_RC_ERR_ARG, "unregister null id arg");
}

/* ---- v1.1 runtime tests -------------------------------------------------- */

static page_host_event_t make_host_event(uint32_t kind, int32_t value)
{
    page_host_event_t ev;
    ev.abi_version = PAGE_ABI_VERSION;
    ev.struct_size = PAGE_ABI_HOST_EVENT_SIZE_V1_1;
    ev.kind = kind;
    ev.value = value;
    ev.seq = 0u;
    ev.reserved = 0u;
    return ev;
}

/* Test: MODAL_DIALOG submit_row(OPTION) radio tri-state and strict probes. */
static void test_option_dialog_radio_tristate(void)
{
    static const probe_expect_t phase2_expect[] = {
        { "panel_option_row", PAGE_RC_ERR_USE_SUBMIT_ROW },
        { "panel_radio", PAGE_RC_ERR_USE_SUBMIT_ROW },
        { "panel_body_modal", PAGE_RC_ERR_DRAW_REGION },
        { "panel_option_box", PAGE_RC_ERR_DRAW_REGION },
        { "panel_footer", PAGE_RC_ERR_DRAW_REGION },
        { "selection_modal", PAGE_RC_ERR_DRAW_REGION },
        { "text_title_modal", PAGE_RC_ERR_DRAW_REGION },
        { "text_dialog_title_offx", PAGE_RC_ERR_DRAW_REGION },
        { "text_dialog_title_wide", PAGE_RC_ERR_DRAW_REGION },
        { "text_dialog_title_long", PAGE_RC_ERR_TEXT_TOO_LONG },
        { "text_dialog_title_badutf8", PAGE_RC_ERR_ARG },
        { "submit_option_slot6", PAGE_RC_ERR_ARG },
        { "submit_option_arrow", PAGE_RC_ERR_ARG },
        { "submit_option_long_label", PAGE_RC_ERR_TEXT_TOO_LONG },
        { "submit_option_empty_label", PAGE_RC_ERR_ARG },
        { "submit_option_bad_value", PAGE_RC_ERR_ARG },
        { "submit_option_reserved", PAGE_RC_ERR_ARG },
        { "submit_option_size_short", PAGE_RC_ERR_ABI_SIZE },
        { "submit_option_size_long", PAGE_RC_ERR_ABI_SIZE },
        { "ui_service_size_bad", PAGE_RC_ERR_ABI_SIZE },
        { "submit_option_slot0", PAGE_RC_OK },
        { "submit_option_dup_slot0", PAGE_RC_ERR_ARG },
        { "submit_option_slot5", PAGE_RC_OK }
    };
    static const probe_expect_t template_expect[] = {
        { "template_focus_focused", PAGE_RC_ERR_STATE },
        { "template_focus_plain", PAGE_RC_OK }
    };
    static const probe_expect_t template_after_expect[] = {
        { "template_focus_focused", PAGE_RC_OK },
        { "template_focus_plain", PAGE_RC_OK }
    };
    page_registry_t reg;
    page_core_t core;
    const char *trace;

    /* Phase 0: three radio rows, checked-not-focused / focused-not-checked /
     * unchecked-not-focused. */
    page_demo_option_set_phase(0u);
    CHECK_EQ(setup_image_core(&g_page_demo_v11_registry, &reg, &core),
             PAGE_REGISTRY_OK, "option p0 setup");
    CHECK_EQ(page_core_open_root(&core, "demo.option_dialog"),
             PAGE_CORE_RC_OK, "option p0 open");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "option p0 render");
    trace = page_mock_trace();
    CHECK_EQ(page_mock_draw_ops_count(), 11u, "option p0 draw ops");
    CHECK_EQ(count_substr(trace, "SEM|radio|"), 3u, "option p0 radio count");
    CHECK_EQ(count_substr(trace, "SEM|text|"), 2u, "option p0 sem text count");
    CHECK(strstr(trace, "SEM|text|style=5|flags=0|rect=77,28,300,38|Camera Setup") !=
              (const char *)0, "option p0 dialog title sem");
    CHECK(strstr(trace, "SEM|text|style=3|flags=2|rect=427,207,120,24|AF-S") !=
              (const char *)0, "option p0 value sem");
    CHECK(strstr(trace, "SEM|panel|OPTION_ROW|state=0|flags=0|rect=82,95,473,48") !=
              (const char *)0, "option p0 row0 panel");
    CHECK(strstr(trace, "SEM|panel|OPTION_ROW|state=1|flags=0|rect=82,145,473,48") !=
              (const char *)0, "option p0 row1 panel");
    CHECK(strstr(trace, "SEM|panel|OPTION_ROW|state=0|flags=0|rect=82,195,473,48") !=
              (const char *)0, "option p0 row2 panel");
    CHECK(strstr(trace, "SEM|panel|RADIO|state=1|flags=0|rect=90,107,24,24") !=
              (const char *)0, "option p0 radio0 panel");
    CHECK(strstr(trace, "SEM|panel|RADIO|state=0|flags=0|rect=90,157,24,24") !=
              (const char *)0, "option p0 radio1 panel");
    CHECK(strstr(trace, "SEM|panel|RADIO|state=0|flags=0|rect=90,207,24,24") !=
              (const char *)0, "option p0 radio2 panel");
    CHECK(strstr(trace,
                 "SEM|radio|checked=1|row_focused=0|appear=ring_dot|"
                 "disc=#BBBBBB|dot=#BB3300") != (const char *)0,
          "option p0 radio0 ring_dot");
    CHECK(strstr(trace,
                 "SEM|radio|checked=0|row_focused=1|appear=solid|"
                 "disc=#BBBBBB|dot=none") != (const char *)0,
          "option p0 radio1 focused solid");
    CHECK(strstr(trace,
                 "SEM|radio|checked=0|row_focused=0|appear=ring|"
                 "disc=#BBBBBB|dot=none") != (const char *)0,
          "option p0 radio2 ring");
    print_sem_digest("radio_p0");
    page_core_deinit(&core);

    /* Phase 1: focus moves onto the checked row -> solid only, no dot. */
    page_demo_option_set_phase(1u);
    CHECK_EQ(setup_image_core(&g_page_demo_v11_registry, &reg, &core),
             PAGE_REGISTRY_OK, "option p1 setup");
    CHECK_EQ(page_core_open_root(&core, "demo.option_dialog"),
             PAGE_CORE_RC_OK, "option p1 open");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "option p1 render");
    trace = page_mock_trace();
    CHECK_EQ(page_mock_draw_ops_count(), 11u, "option p1 draw ops");
    CHECK_EQ(count_substr(trace, "SEM|radio|"), 3u, "option p1 radio count");
    CHECK_EQ(count_substr(trace, "SEM|text|"), 2u, "option p1 sem text count");
    CHECK(strstr(trace, "SEM|panel|OPTION_ROW|state=0|flags=0|rect=82,95,473,48") !=
              (const char *)0, "option p1 row0 panel");
    CHECK(strstr(trace, "SEM|panel|OPTION_ROW|state=1|flags=0|rect=82,145,473,48") !=
              (const char *)0, "option p1 row1 panel");
    CHECK(strstr(trace, "SEM|panel|RADIO|state=0|flags=0|rect=90,107,24,24") !=
              (const char *)0, "option p1 radio0 panel");
    CHECK(strstr(trace, "SEM|panel|RADIO|state=1|flags=0|rect=90,157,24,24") !=
              (const char *)0, "option p1 radio1 panel");
    CHECK(strstr(trace, "SEM|panel|RADIO|state=0|flags=0|rect=90,207,24,24") !=
              (const char *)0, "option p1 radio2 panel");
    CHECK(strstr(trace,
                 "SEM|radio|checked=0|row_focused=0|appear=ring|"
                 "disc=#BBBBBB|dot=none") != (const char *)0,
          "option p1 radio0 ring");
    CHECK(strstr(trace,
                 "SEM|radio|checked=1|row_focused=1|appear=solid|"
                 "disc=#BBBBBB|dot=none") != (const char *)0,
          "option p1 radio1 focused solid");
    CHECK(strstr(trace, "SEM|text|style=3|flags=2|rect=427,207,120,24|AF-S") !=
              (const char *)0, "option p1 value sem");
    print_sem_digest("radio_p1");
    page_core_deinit(&core);

    /* Phase 2: strict rejection probes inside a rendered frame. */
    page_demo_option_set_phase(2u);
    CHECK_EQ(setup_image_core(&g_page_demo_v11_registry, &reg, &core),
             PAGE_REGISTRY_OK, "option p2 setup");
    CHECK_EQ(page_core_open_root(&core, "demo.option_dialog"),
             PAGE_CORE_RC_OK, "option p2 open");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "option p2 render");
    check_probes("option_p2", page_demo_option_probe_count(),
                 page_demo_option_probe_rc, page_demo_option_probe_label,
                 phase2_expect,
                 (uint32_t)(sizeof(phase2_expect) / sizeof(phase2_expect[0])));
    CHECK_EQ(core.frame.failed, 1u, "option p2 frame failed latch");
    CHECK(mock_platform_log_contains("submit_row:rejected:legacy_style_only") == 0u,
          "option p2 no legacy style log");
    CHECK(mock_platform_log_contains("submit_row:rejected:abi_size") != 0u,
          "option p2 abi size log");
    CHECK(mock_platform_log_contains("panel:rejected:use_submit_row") != 0u,
          "option p2 use submit row log");
    CHECK(mock_platform_log_contains("text:rejected:text_too_long") != 0u,
          "option p2 text too long log");
    page_core_deinit(&core);

    /* Phase 3: template preset focus rejects the page's first focus command
     * (one frame only) and is consumed by that frame. */
    page_demo_option_set_phase(3u);
    CHECK_EQ(setup_image_core(&g_page_demo_v11_registry, &reg, &core),
             PAGE_REGISTRY_OK, "option p3 setup");
    CHECK_EQ(page_core_open_root(&core, "demo.option_dialog"),
             PAGE_CORE_RC_OK, "option p3 open");
    page_core_set_template_focus(&core, 1u);
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "option p3 render");
    check_probes("option_p3_template", page_demo_option_probe_count(),
                 page_demo_option_probe_rc, page_demo_option_probe_label,
                 template_expect,
                 (uint32_t)(sizeof(template_expect) / sizeof(template_expect[0])));
    CHECK_EQ(core.template_focus, 0u, "option preset consumed by frame");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK,
             "option p3 second render");
    check_probes("option_p3_template_after", page_demo_option_probe_count(),
                 page_demo_option_probe_rc, page_demo_option_probe_label,
                 template_after_expect,
                 (uint32_t)(sizeof(template_after_expect) /
                            sizeof(template_after_expect[0])));
    page_core_deinit(&core);
}

/* Test: STANDARD_LIST_GRID 7-row submit_row(LIST) r4-A slots + focus. */
static void test_rows_strict_r4a_and_focus(void)
{
    static const probe_expect_t phase1_expect[] = {
        { "panel_row", PAGE_RC_ERR_USE_SUBMIT_ROW },
        { "panel_toggle_track", PAGE_RC_ERR_LEGACY_STYLE_ONLY },
        { "text_label_rowband", PAGE_RC_ERR_USE_SUBMIT_ROW },
        { "text_label_chevron_top", PAGE_RC_ERR_DRAW_REGION },
        { "text_label_chevron_bottom", PAGE_RC_ERR_DRAW_REGION },
        { "selection_rows", PAGE_RC_ERR_USE_SUBMIT_ROW },
        { "selection_chevron", PAGE_RC_ERR_DRAW_REGION },
        { "submit_list_slot7", PAGE_RC_ERR_ARG },
        { "submit_list_checked", PAGE_RC_ERR_ARG },
        { "submit_list_long_label", PAGE_RC_ERR_TEXT_TOO_LONG },
        { "submit_list_label_value_long", PAGE_RC_ERR_TEXT_TOO_LONG },
        { "submit_list_bad_value", PAGE_RC_ERR_ARG },
        { "submit_list_reserved", PAGE_RC_ERR_ARG },
        { "submit_list_size_bad", PAGE_RC_ERR_ABI_SIZE },
        { "submit_list_slot0_focus", PAGE_RC_OK },
        { "selection_after_focus", PAGE_RC_ERR_STATE },
        { "submit_list_slot1_focus", PAGE_RC_ERR_STATE },
        { "submit_list_dup_slot0", PAGE_RC_ERR_ARG },
        { "submit_list_slot2", PAGE_RC_OK },
        { "panel_body_ok", PAGE_RC_OK },
        { "panel_body_chevron", PAGE_RC_ERR_DRAW_REGION },
        { "panel_body_out_x", PAGE_RC_ERR_DRAW_REGION },
        { "panel_body_snap_fail", PAGE_RC_ERR_DRAW_REGION },
        { "panel_body_state_bad", PAGE_RC_ERR_ARG },
        { "text_bottom_chevron", PAGE_RC_ERR_DRAW_REGION },
        { "text_value_rowband", PAGE_RC_ERR_USE_SUBMIT_ROW }
    };
    static const probe_expect_t template_expect[] = {
        { "template_focus_focused", PAGE_RC_ERR_STATE },
        { "template_focus_plain", PAGE_RC_OK }
    };
    static const probe_expect_t template_after_expect[] = {
        { "template_focus_focused", PAGE_RC_OK },
        { "template_focus_plain", PAGE_RC_OK }
    };
    page_registry_t reg;
    page_core_t core;
    const char *trace;

    /* Phase 0: all seven row slots including slot 0 and slot 6 pass. */
    page_demo_rows_set_phase(0u);
    CHECK_EQ(setup_image_core(&g_page_demo_v11_registry, &reg, &core),
             PAGE_REGISTRY_OK, "rows p0 setup");
    CHECK_EQ(page_core_open_root(&core, "demo.rows_strict"),
             PAGE_CORE_RC_OK, "rows p0 open");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "rows p0 render");
    trace = page_mock_trace();
    CHECK_EQ(page_mock_draw_ops_count(), 20u, "rows p0 draw ops");
    CHECK_EQ(count_substr(trace, "SEM|panel|ROW|"), 7u, "rows p0 row count");
    CHECK_EQ(count_substr(trace, "SEM|text|"), 8u, "rows p0 sem text count");
    CHECK(strstr(trace, "SEM|panel|ROW|state=0|flags=3|rect=136,43,504,53") !=
              (const char *)0, "rows p0 slot0 arrow");
    CHECK(strstr(trace, "SEM|panel|ROW|state=0|flags=2|rect=136,96,504,53") !=
              (const char *)0, "rows p0 slot1");
    CHECK(strstr(trace, "SEM|panel|ROW|state=2|flags=2|rect=136,202,504,53") !=
              (const char *)0, "rows p0 slot3 disabled");
    CHECK(strstr(trace, "SEM|panel|ROW|state=3|flags=2|rect=136,308,504,53") !=
              (const char *)0, "rows p0 slot5 disabled focused");
    CHECK(strstr(trace, "SEM|panel|ROW|state=0|flags=3|rect=136,361,504,53") !=
              (const char *)0, "rows p0 slot6 arrow");
    CHECK(strstr(trace, "SEM|text|style=2|flags=1|rect=152,216,480,24|Picture Effect") !=
              (const char *)0, "rows p0 disabled label");
    CHECK(strstr(trace, "SEM|text|style=3|flags=2|rect=500,57,132,24|Auto") !=
              (const char *)0, "rows p0 slot0 value");
    CHECK(strstr(trace, "SEM|text|style=3|flags=3|rect=500,322,132,24|ST") !=
              (const char *)0, "rows p0 disabled value");
    CHECK(strstr(trace, "SEM|text|style=3|flags=2|rect=500,375,132,24|OK") !=
              (const char *)0, "rows p0 slot6 value");
    print_sem_digest("rows_p0");
    CHECK_EQ(core.frame.failed, 0u, "rows p0 frame clean");

    /* Second frame repeats all slots: implicit frame context resets. */
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "rows p0 render 2");
    trace = page_mock_trace();
    CHECK_EQ(page_mock_draw_ops_count(), 40u, "rows p0x2 draw ops");
    CHECK_EQ(count_substr(trace, "SEM|panel|ROW|"), 14u, "rows p0x2 row count");
    CHECK(strstr(trace, "SEM|panel|ROW|state=3|flags=2|rect=136,308,504,53") !=
              (const char *)0, "rows p0x2 focus row stays ok");
    print_sem_digest("rows_p0_x2");
    page_core_deinit(&core);

    /* Phase 1: rejection probes. */
    page_demo_rows_set_phase(1u);
    CHECK_EQ(setup_image_core(&g_page_demo_v11_registry, &reg, &core),
             PAGE_REGISTRY_OK, "rows p1 setup");
    CHECK_EQ(page_core_open_root(&core, "demo.rows_strict"),
             PAGE_CORE_RC_OK, "rows p1 open");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "rows p1 render");
    check_probes("rows_p1", page_demo_rows_probe_count(),
                 page_demo_rows_probe_rc, page_demo_rows_probe_label,
                 phase1_expect,
                 (uint32_t)(sizeof(phase1_expect) / sizeof(phase1_expect[0])));
    CHECK_EQ(core.frame.failed, 1u, "rows p1 frame failed latch");
    CHECK(mock_platform_log_contains("panel:rejected:legacy_style_only") != 0u,
          "rows p1 legacy style log");
    CHECK(mock_platform_log_contains("submit_row:rejected:text_too_long") != 0u,
          "rows p1 row text too long log");
    page_core_deinit(&core);

    /* Phase 2: template preset focus, consumed per frame. */
    page_demo_rows_set_phase(2u);
    CHECK_EQ(setup_image_core(&g_page_demo_v11_registry, &reg, &core),
             PAGE_REGISTRY_OK, "rows p2 setup");
    CHECK_EQ(page_core_open_root(&core, "demo.rows_strict"),
             PAGE_CORE_RC_OK, "rows p2 open");
    page_core_set_template_focus(&core, 1u);
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "rows p2 render");
    check_probes("rows_p2_template", page_demo_rows_probe_count(),
                 page_demo_rows_probe_rc, page_demo_rows_probe_label,
                 template_expect,
                 (uint32_t)(sizeof(template_expect) / sizeof(template_expect[0])));
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "rows p2 render 2");
    check_probes("rows_p2_after", page_demo_rows_probe_count(),
                 page_demo_rows_probe_rc, page_demo_rows_probe_label,
                 template_after_expect,
                 (uint32_t)(sizeof(template_after_expect) /
                            sizeof(template_after_expect[0])));
    page_core_deinit(&core);
}

/* Test: ADJUST_FULLSCREEN actions, state ranges and strict probes. */
static void test_adjust_archetype(void)
{
    static const probe_expect_t phase1_expect[] = {
        { "panel_body_out", PAGE_RC_ERR_DRAW_REGION },
        { "panel_body_snap", PAGE_RC_ERR_DRAW_REGION },
        { "panel_footer", PAGE_RC_ERR_DRAW_REGION },
        { "panel_body_state1", PAGE_RC_ERR_ARG },
        { "panel_triangle_state2", PAGE_RC_ERR_ARG },
        { "panel_tick_state2", PAGE_RC_ERR_ARG },
        { "panel_option_box_state2", PAGE_RC_ERR_ARG },
        { "panel_row", PAGE_RC_ERR_USE_SUBMIT_ROW },
        { "panel_toggle_track", PAGE_RC_ERR_LEGACY_STYLE_ONLY },
        { "panel_option_row", PAGE_RC_ERR_USE_SUBMIT_ROW },
        { "panel_radio", PAGE_RC_ERR_USE_SUBMIT_ROW },
        { "text_dialog_title", PAGE_RC_ERR_DRAW_REGION },
        { "text_title_long", PAGE_RC_ERR_TEXT_TOO_LONG },
        { "text_label_snap_fail", PAGE_RC_ERR_DRAW_REGION },
        { "text_value_bad_utf8", PAGE_RC_ERR_ARG },
        { "selection_state2", PAGE_RC_ERR_ARG },
        { "selection_first", PAGE_RC_OK },
        { "selection_second", PAGE_RC_ERR_STATE },
        { "submit_list_on_adjust", PAGE_RC_ERR_ARG },
        { "submit_option_on_adjust", PAGE_RC_ERR_ARG },
        { "panel_triangle_ok", PAGE_RC_OK }
    };
    page_registry_t reg;
    page_core_t core;
    const char *trace;

    page_demo_adjust_set_phase(0u);
    page_demo_adjust_set_level(0u);
    CHECK_EQ(setup_image_core(&g_page_demo_v11_registry, &reg, &core),
             PAGE_REGISTRY_OK, "adjust p0 setup");
    CHECK_EQ(page_core_open_root(&core, "demo.adjust"), PAGE_CORE_RC_OK,
             "adjust p0 open");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "adjust p0 render");
    trace = page_mock_trace();
    CHECK_EQ(page_mock_draw_ops_count(), 7u, "adjust p0 draw ops");
    CHECK_EQ(count_substr(trace, "SEM|panel|"), 3u, "adjust p0 sem panels");
    CHECK_EQ(count_substr(trace, "SEM|text|"), 1u, "adjust p0 sem text");
    CHECK(strstr(trace, "SEM|panel|TRIANGLE|state=0|flags=0|rect=16,60,16,28") !=
              (const char *)0, "adjust p0 triangle");
    CHECK(strstr(trace, "SEM|panel|TICK_MARK|state=0|flags=0|rect=32,60,80,28") !=
              (const char *)0, "adjust p0 tick");
    CHECK(strstr(trace, "SEM|panel|OPTION_BOX|state=0|flags=0|rect=132,88,240,54") !=
              (const char *)0, "adjust p0 option box");
    CHECK(strstr(trace, "SEM|text|style=3|flags=2|rect=132,60,220,28|0") !=
              (const char *)0, "adjust p0 value 0");

    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_RIGHT, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "adjust right 1");
    CHECK_EQ(page_demo_adjust_level(), 1u, "adjust level 1");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "adjust render l1");
    trace = page_mock_trace();
    CHECK(strstr(trace, "SEM|panel|TRIANGLE|state=1|flags=0|rect=16,60,16,28") !=
              (const char *)0, "adjust l1 triangle state");
    CHECK(strstr(trace, "SEM|text|style=3|flags=2|rect=132,60,220,28|1") !=
              (const char *)0, "adjust l1 value 1");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_RIGHT, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "adjust right 2");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_RIGHT, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "adjust right 3");
    CHECK_EQ(page_demo_adjust_level(), 3u, "adjust level clamped 3");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_RIGHT, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "adjust right at max");
    CHECK_EQ(page_demo_adjust_level(), 3u, "adjust level stays 3");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_LEFT, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "adjust left 1");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_LEFT, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "adjust left 2");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_LEFT, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "adjust left 3");
    CHECK_EQ(page_demo_adjust_level(), 0u, "adjust level back to 0");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_LEFT, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "adjust left at min");
    CHECK_EQ(page_demo_adjust_level(), 0u, "adjust level stays 0");

    page_demo_adjust_set_phase(1u);
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "adjust p1 render");
    check_probes("adjust_p1", page_demo_adjust_probe_count(),
                 page_demo_adjust_probe_rc, page_demo_adjust_probe_label,
                 phase1_expect,
                 (uint32_t)(sizeof(phase1_expect) / sizeof(phase1_expect[0])));
    CHECK_EQ(core.frame.failed, 1u, "adjust p1 frame failed latch");
    page_core_deinit(&core);
}

/* ---- reentrant render probe page (host-owned test fixture) ------------- */

static page_core_t *g_reentrant_core;
static int32_t g_reentrant_dispatch_rc;
static int32_t g_reentrant_render_rc;

static int32_t reentrant_render(page_instance_t *self,
                                const page_gfx_service_t *gfx)
{
    (void)self;
    (void)gfx;
    g_reentrant_dispatch_rc = page_core_dispatch(g_reentrant_core,
                                                 PAGE_INPUT_CONFIRM,
                                                 PAGE_INPUT_SOURCE_KEY);
    g_reentrant_render_rc = page_core_render(g_reentrant_core);
    return PAGE_RC_OK;
}

static const page_ops_t g_reentrant_page_ops = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_OPS_SIZE_V1_1,
    .init = (page_init_fn)0,
    .deinit = (page_deinit_fn)0,
    .enter = (page_enter_fn)0,
    .exit = (page_exit_fn)0,
    .suspend = (page_suspend_fn)0,
    .resume = (page_resume_fn)0,
    .handle_action = (page_action_fn)0,
    .render = reentrant_render,
    .on_host_event = (page_host_event_fn)0
};

static const page_descriptor_t g_reentrant_page_desc = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_DESCRIPTOR_SIZE_V1_1,
    .page_id = "test.reentrant",
    .title = "Reentrant",
    .parent_id = (const char *)0,
    .sort_order = 90,
    .page_type = PAGE_TYPE_CUSTOM,
    .flags = PAGE_DESCRIPTOR_FLAG_NONE,
    .state_bytes = 0u,
    .allowed_actions = 0u,
    .resources = (const page_resource_req_t *)0,
    .resource_count = 0u,
    .reserved0 = 0u,
    .decl = (const page_decl_t *)0,
    .reserved1 = 0u,
    .archetype = PAGE_ARCHETYPE_STANDARD_LIST_GRID
};

static const page_registration_t g_reentrant_registration = {
    &g_reentrant_page_desc, &g_reentrant_page_ops
};

static const page_registry_image_t g_reentrant_image = {
    &g_reentrant_registration, 1u
};

/* Test: PROGRESS_RESULT + HOST_EVENTS channel L1-L11 and frame guards. */
static void test_progress_events_l1_l11(void)
{
    static const probe_expect_t phase1_expect[] = {
        { "panel_progress_1001", PAGE_RC_ERR_ARG },
        { "panel_row", PAGE_RC_ERR_USE_SUBMIT_ROW },
        { "panel_option_row", PAGE_RC_ERR_USE_SUBMIT_ROW },
        { "panel_radio", PAGE_RC_ERR_USE_SUBMIT_ROW },
        { "panel_toggle_track", PAGE_RC_ERR_LEGACY_STYLE_ONLY },
        { "panel_option_box_state2", PAGE_RC_ERR_ARG },
        { "panel_footer", PAGE_RC_ERR_DRAW_REGION },
        { "panel_body_state1", PAGE_RC_ERR_ARG },
        { "panel_triangle_state2", PAGE_RC_ERR_ARG },
        { "panel_tick_state2", PAGE_RC_ERR_ARG },
        { "panel_progress_snap_fail", PAGE_RC_ERR_DRAW_REGION },
        { "text_dialog_title", PAGE_RC_ERR_DRAW_REGION },
        { "text_title_long", PAGE_RC_ERR_TEXT_TOO_LONG },
        { "text_hint_long", PAGE_RC_ERR_TEXT_TOO_LONG },
        { "text_value_bad_utf8", PAGE_RC_ERR_ARG },
        { "selection_first", PAGE_RC_OK },
        { "selection_second", PAGE_RC_ERR_STATE },
        { "submit_list_on_progress", PAGE_RC_ERR_ARG },
        { "submit_option_on_progress", PAGE_RC_ERR_ARG },
        { "panel_progress_ok", PAGE_RC_OK },
        { "panel_tick_ok", PAGE_RC_OK },
        { "text_hint_ok", PAGE_RC_OK }
    };
    page_registry_t reg;
    page_core_t core;
    page_host_event_t ev;
    const char *trace;
    uint32_t i;
    uint32_t frames_before;

    /* ---- L1/L2: header validation with no page on the stack ---------- */
    page_demo_progress_reset();
    CHECK_EQ(setup_image_core(&g_page_demo_v11_registry, &reg, &core),
             PAGE_REGISTRY_OK, "progress empty setup");
    ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, 0);
    ev.abi_version = 0x00020000u;
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_RC_ERR_ABI_VERSION,
             "event major mismatch");
    ev.abi_version = 0x00010002u;
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_RC_ERR_ABI_VERSION,
             "event minor future");
    ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, 0);
    ev.struct_size = PAGE_ABI_HOST_EVENT_SIZE_V1_1 - 4u;
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_RC_ERR_ABI_SIZE,
             "event size short");
    ev.struct_size = PAGE_ABI_HOST_EVENT_SIZE_V1_1 + 4u;
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_RC_ERR_ABI_SIZE,
             "event size long");
    ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, 0);
    ev.reserved = 1u;
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_RC_ERR_ARG,
             "event reserved");
    ev = make_host_event(0u, 0);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_RC_ERR_ARG,
             "event kind 0");
    ev = make_host_event(5u, 0);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_RC_ERR_ARG,
             "event kind 5");
    ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, -1);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_RC_ERR_ARG,
             "event progress -1");
    ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, 1001);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_RC_ERR_ARG,
             "event progress 1001");
    ev = make_host_event(PAGE_HOST_EVENT_DONE, 1);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_RC_ERR_ARG,
             "event done nonzero");
    ev = make_host_event(PAGE_HOST_EVENT_FAILED, 0);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_RC_ERR_ARG,
             "event failed zero");
    ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, 0);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_CORE_RC_NOT_HANDLED,
             "valid event on empty stack");
    CHECK(mock_platform_log_contains("host_event:rejected:abi_version") != 0u,
          "log event abi version");
    CHECK(mock_platform_log_contains("host_event:rejected:abi_size") != 0u,
          "log event abi size");
    CHECK(mock_platform_log_contains("host_event:rejected:arg") != 0u,
          "log event arg");
    page_core_deinit(&core);

    /* Valid event on a strict page without HOST_EVENTS opt-in. */
    page_demo_option_set_phase(0u);
    CHECK_EQ(setup_image_core(&g_page_demo_v11_registry, &reg, &core),
             PAGE_REGISTRY_OK, "progress optin setup");
    CHECK_EQ(page_core_open_root(&core, "demo.option_dialog"),
             PAGE_CORE_RC_OK, "progress optin open");
    ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, 100);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_CORE_RC_NOT_HANDLED,
             "event on page without HOST_EVENTS");
    page_core_deinit(&core);

    /* ---- L3/L4: active delivery order, seq, terminal latched drop ---- */
    page_demo_progress_reset();
    page_demo_progress_set_phase(0u);
    CHECK_EQ(setup_image_core(&g_page_demo_v11_registry, &reg, &core),
             PAGE_REGISTRY_OK, "progress p0 setup");
    CHECK_EQ(page_core_open_root(&core, "demo.progress"), PAGE_CORE_RC_OK,
             "progress p0 open");
    CHECK_EQ(page_demo_progress_slot_rc(PAGE_DEMO_PROGRESS_PROBE_INIT),
             PAGE_RC_ERR_OUT_OF_FRAME, "submit during init out of frame");
    CHECK_EQ(page_demo_progress_slot_rc(PAGE_DEMO_PROGRESS_PROBE_ENTER),
             PAGE_RC_ERR_OUT_OF_FRAME, "submit during enter out of frame");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "progress p0 render");
    trace = page_mock_trace();
    CHECK(strstr(trace, "SEM|panel|PROGRESS|state=0|flags=0|rect=136,150,400,24") !=
              (const char *)0, "progress p0 bar 0");
    CHECK_EQ(page_mock_draw_ops_count(), 2u, "progress p0 draw ops");

    ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, 0);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_CORE_RC_OK,
             "deliver progress 0");
    ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, 620);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_CORE_RC_OK,
             "deliver progress 620");
    ev = make_host_event(PAGE_HOST_EVENT_DONE, 0);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_CORE_RC_OK,
             "deliver done");
    CHECK_EQ(page_demo_progress_event_count(), 3u, "event count 3");
    CHECK_EQ(page_demo_progress_event_kind(0u), PAGE_HOST_EVENT_PROGRESS,
             "event0 kind");
    CHECK_EQ(page_demo_progress_event_value(0u), 0, "event0 value");
    CHECK_EQ(page_demo_progress_event_seq(0u), 1u, "event0 seq");
    CHECK_EQ(page_demo_progress_event_kind(1u), PAGE_HOST_EVENT_PROGRESS,
             "event1 kind");
    CHECK_EQ(page_demo_progress_event_value(1u), 620, "event1 value");
    CHECK_EQ(page_demo_progress_event_seq(1u), 2u, "event1 seq");
    CHECK_EQ(page_demo_progress_event_kind(2u), PAGE_HOST_EVENT_DONE,
             "event2 kind");
    CHECK_EQ(page_demo_progress_event_value(2u), 0, "event2 value");
    CHECK_EQ(page_demo_progress_event_seq(2u), 3u, "event2 seq");
    for (i = 0u; i < 3u; ++i) {
        CHECK_EQ(page_demo_progress_event_abi_ok(i), 1u, "event abi ok");
        CHECK_EQ(page_demo_progress_event_size_ok(i), 1u, "event size ok");
        CHECK_EQ(page_demo_progress_event_reserved_ok(i), 1u,
                 "event reserved ok");
    }
    CHECK_EQ(page_demo_progress_bar_value(), 1000u, "bar done mirror");
    CHECK_EQ(page_demo_progress_slot_rc(PAGE_DEMO_PROGRESS_PROBE_EVENT),
             PAGE_RC_ERR_OUT_OF_FRAME, "submit during event out of frame");
    CHECK_EQ(mock_platform_count_page_log("demo.progress", "event"), 3u,
             "event callback log count");
    CHECK(mock_platform_log_contains("submit_row:rejected:out_of_frame") != 0u,
             "out of frame log");

    ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, 500);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_CORE_RC_OK,
             "post-terminal progress dropped ok");
    ev = make_host_event(PAGE_HOST_EVENT_FAILED, 7);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_CORE_RC_OK,
             "post-terminal failed dropped ok");
    CHECK_EQ(page_demo_progress_event_count(), 3u,
             "terminal latch drops later events");
    CHECK(mock_platform_log_contains("host_event:dropped:terminal") != 0u,
          "terminal drop log");

    /* CONFIRM action inside frame context. */
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_CONFIRM,
                                PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_REDRAW, "progress confirm redraw");
    CHECK_EQ(page_demo_progress_slot_rc(PAGE_DEMO_PROGRESS_PROBE_ACTION),
             PAGE_RC_ERR_OUT_OF_FRAME, "submit during action out of frame");

    /* Root BACK unwinds, unbinds then exit; later events are not handled. */
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_BACK, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_NATIVE_FALLBACK, "progress root back");
    ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, 10);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_CORE_RC_NOT_HANDLED,
             "event after unbind/exit");
    CHECK_EQ(page_demo_progress_event_count(), 3u,
             "no delivery after unbind");
    page_core_deinit(&core);

    /* ---- L4/L5: suspend coalescing, 100 progress -> latest only ------ */
    page_demo_progress_reset();
    page_demo_progress_set_phase(0u);
    CHECK_EQ(setup_image_core(&g_page_demo_v11_registry, &reg, &core),
             PAGE_REGISTRY_OK, "progress suspend setup");
    CHECK_EQ(page_core_open_root(&core, "demo.progress"), PAGE_CORE_RC_OK,
             "progress suspend open");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_SUSPEND,
                                PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_SUSPENDED, "progress suspend");
    CHECK_EQ(page_demo_progress_slot_rc(PAGE_DEMO_PROGRESS_PROBE_SUSPEND),
             PAGE_RC_ERR_OUT_OF_FRAME, "submit during suspend out of frame");
    for (i = 1u; i <= 100u; ++i) {
        ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, (int32_t)i);
        CHECK_EQ(page_core_host_event(&core, &ev), PAGE_CORE_RC_OK,
                 "queued progress");
    }
    CHECK_EQ(page_demo_progress_event_count(), 0u,
             "no delivery while suspended");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_RESUME, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_RESUMED, "progress resume");
    CHECK_EQ(page_demo_progress_slot_rc(PAGE_DEMO_PROGRESS_PROBE_RESUME),
             PAGE_RC_ERR_OUT_OF_FRAME, "submit during resume out of frame");
    CHECK_EQ(page_demo_progress_event_count(), 1u,
             "resume snapshot delivers one coalesced progress");
    CHECK_EQ(page_demo_progress_event_kind(0u), PAGE_HOST_EVENT_PROGRESS,
             "coalesced kind");
    CHECK_EQ(page_demo_progress_event_value(0u), 100, "coalesced latest value");
    CHECK_EQ(page_demo_progress_event_seq(0u), 100u, "coalesced latest seq");
    CHECK_EQ(page_demo_progress_event_abi_ok(0u), 1u, "coalesced abi ok");
    CHECK_EQ(page_demo_progress_event_size_ok(0u), 1u, "coalesced size ok");
    CHECK_EQ(page_demo_progress_event_reserved_ok(0u), 1u,
             "coalesced reserved ok");
    CHECK_EQ(page_demo_progress_bar_value(), 100u, "coalesced bar mirror");
    page_core_deinit(&core);

    /* ---- L5: terminal priority over coalesced progress on resume ----- */
    page_demo_progress_reset();
    page_demo_progress_set_phase(0u);
    CHECK_EQ(setup_image_core(&g_page_demo_v11_registry, &reg, &core),
             PAGE_REGISTRY_OK, "progress term setup");
    CHECK_EQ(page_core_open_root(&core, "demo.progress"), PAGE_CORE_RC_OK,
             "progress term open");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_SUSPEND,
                                PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_SUSPENDED, "progress term suspend");
    ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, 10);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_CORE_RC_OK,
             "queued progress 10");
    ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, 20);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_CORE_RC_OK,
             "queued progress 20");
    ev = make_host_event(PAGE_HOST_EVENT_DONE, 0);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_CORE_RC_OK,
             "queued terminal done");
    CHECK_EQ(page_demo_progress_event_count(), 0u,
             "queued while suspended");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_RESUME, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_RESUMED, "progress term resume");
    CHECK_EQ(page_demo_progress_event_count(), 1u,
             "one snapshot on resume");
    CHECK_EQ(page_demo_progress_event_kind(0u), PAGE_HOST_EVENT_DONE,
             "terminal wins over progress");
    CHECK_EQ(page_demo_progress_event_value(0u), 0, "terminal value");
    CHECK_EQ(page_demo_progress_event_seq(0u), 3u, "terminal seq");
    CHECK_EQ(page_demo_progress_bar_value(), 1000u, "terminal bar mirror");
    ev = make_host_event(PAGE_HOST_EVENT_FAILED, 5);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_CORE_RC_OK,
             "terminal after resume dropped");
    CHECK_EQ(page_demo_progress_event_count(), 1u,
             "terminal latch persists");
    page_core_deinit(&core);

    /* ---- exit before delivery discards queued events ------------------ */
    page_demo_progress_reset();
    page_demo_progress_set_phase(0u);
    CHECK_EQ(setup_image_core(&g_page_demo_v11_registry, &reg, &core),
             PAGE_REGISTRY_OK, "progress exit setup");
    CHECK_EQ(page_core_open_root(&core, "demo.progress"), PAGE_CORE_RC_OK,
             "progress exit open");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_SUSPEND,
                                PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_SUSPENDED, "progress exit suspend");
    ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, 77);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_CORE_RC_OK,
             "progress queued before off");
    CHECK_EQ(page_core_dispatch(&core, PAGE_INPUT_OFF, PAGE_INPUT_SOURCE_KEY),
             PAGE_CORE_RC_NATIVE_FALLBACK, "progress off fallback");
    CHECK_EQ(mock_platform_count_page_log("demo.progress", "exit"), 1u,
             "exit logged on off");
    ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, 88);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_CORE_RC_NOT_HANDLED,
             "event after off not handled");
    CHECK_EQ(page_demo_progress_event_count(), 0u,
             "queued event discarded on exit");
    page_core_deinit(&core);

    /* ---- callback replies: REDRAW renders once; bad result rejected --- */
    page_demo_progress_reset();
    page_demo_progress_set_phase(0u);
    page_demo_progress_set_reply(1);
    CHECK_EQ(setup_image_core(&g_page_demo_v11_registry, &reg, &core),
             PAGE_REGISTRY_OK, "progress redraw setup");
    CHECK_EQ(page_core_open_root(&core, "demo.progress"), PAGE_CORE_RC_OK,
             "progress redraw open");
    frames_before = page_mock_frames();
    ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, 300);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_CORE_RC_REDRAW,
             "event callback redraw result");
    CHECK_EQ(page_mock_frames(), frames_before + 1u,
             "redraw event renders exactly once");
    trace = page_mock_trace();
    CHECK(strstr(trace, "SEM|panel|PROGRESS|state=300|flags=0|rect=136,150,400,24") !=
              (const char *)0, "redraw rendered latest bar");
    CHECK_EQ(page_demo_progress_event_count(), 1u, "redraw event delivered");
    page_demo_progress_set_reply(2);
    ev = make_host_event(PAGE_HOST_EVENT_PROGRESS, 400);
    CHECK_EQ(page_core_host_event(&core, &ev), PAGE_CORE_ERR_BAD_RESULT,
             "event callback bad result");
    CHECK(mock_platform_log_contains("event:rejected:bad_result") != 0u,
          "bad result log");
    CHECK_EQ(page_demo_progress_event_count(), 2u,
             "bad result event still delivered");
    CHECK_EQ(page_mock_frames(), frames_before + 1u,
             "bad result does not render");
    CHECK_EQ(page_demo_progress_bar_value(), 400u, "bad result bar mirror");
    page_core_deinit(&core);

    /* ---- phase 1 probes on PROGRESS_RESULT --------------------------- */
    page_demo_progress_reset();
    page_demo_progress_set_phase(1u);
    CHECK_EQ(setup_image_core(&g_page_demo_v11_registry, &reg, &core),
             PAGE_REGISTRY_OK, "progress p1 setup");
    CHECK_EQ(page_core_open_root(&core, "demo.progress"), PAGE_CORE_RC_OK,
             "progress p1 open");
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "progress p1 render");
    check_probes("progress_p1", page_demo_progress_rprobe_count(),
                 page_demo_progress_rprobe_rc,
                 page_demo_progress_rprobe_label, phase1_expect,
                 (uint32_t)(sizeof(phase1_expect) / sizeof(phase1_expect[0])));
    CHECK_EQ(core.frame.failed, 1u, "progress p1 frame failed latch");
    page_core_deinit(&core);

    /* ---- reentrancy: render -> dispatch / render are dropped --------- */
    CHECK_EQ(setup_image_core(&g_reentrant_image, &reg, &core),
             PAGE_REGISTRY_OK, "reentrant setup");
    CHECK_EQ(page_core_open_root(&core, "test.reentrant"), PAGE_CORE_RC_OK,
             "reentrant open");
    g_reentrant_dispatch_rc = 0;
    g_reentrant_render_rc = 0;
    g_reentrant_core = &core;
    CHECK_EQ(page_core_render(&core), PAGE_CORE_RC_OK, "reentrant outer render");
    CHECK_EQ(g_reentrant_dispatch_rc, PAGE_CORE_ERR_STATE,
             "nested dispatch rejected");
    CHECK_EQ(g_reentrant_render_rc, PAGE_CORE_ERR_STATE,
             "nested render rejected");
    CHECK_EQ(core.reentrant_drops, 2u, "reentrant drop counter");
    CHECK_EQ(page_mock_frames(), 1u, "only outer frame presented");
    CHECK(mock_platform_log_contains("dispatch:rejected:reentrant") != 0u,
          "reentrant dispatch log");
    CHECK(mock_platform_log_contains("render:rejected:reentrant") != 0u,
          "reentrant render log");
    g_reentrant_core = (page_core_t *)0;
    page_core_deinit(&core);
}

int main(void)
{
    setvbuf(stdout, (char *)0, _IONBF, 0u);
    printf("backend=%s\n", page_mock_backend()->name);
    run_one("version_and_sha", test_version_and_sha);
    run_one("arena_bounds", test_arena_bounds);
    run_one("registry_demo_and_order", test_registry_demo_and_order);
    run_one("declarative_no_ops", test_declarative_no_ops);
    run_one("grid_navigation", test_grid_navigation);
    run_one("custom_toggle_lifecycle", test_custom_toggle_lifecycle);
    run_one("reject_abi_and_duplicate", test_reject_abi_and_duplicate);
    run_one("reject_topology", test_reject_topology);
    run_one("reject_quotas_and_resources", test_reject_quotas_and_resources);
    run_one("reject_registry_resource_budget",
            test_reject_registry_resource_budget);
    run_one("reject_callbacks_and_actions", test_reject_callbacks_and_actions);
    run_one("quarantine_isolates_bad_page", test_quarantine_isolates_bad_page);
    run_one("runtime_bad_result_and_draw_budget",
            test_runtime_bad_result_and_draw_budget);
    run_one("v11_registry_metadata", test_v11_registry_metadata);
    run_one("r4c_versions_and_sizes", test_r4c_versions_and_sizes);
    run_one("v11_flags_archetype_and_budget",
            test_v11_flags_archetype_and_budget);
    run_one("v11_feature_page_and_unregister",
            test_v11_feature_page_and_unregister);
    run_one("option_dialog_radio_tristate", test_option_dialog_radio_tristate);
    run_one("rows_strict_r4a_and_focus", test_rows_strict_r4a_and_focus);
    run_one("adjust_archetype", test_adjust_archetype);
    run_one("progress_events_l1_l11", test_progress_events_l1_l11);

    if (g_failures == 0) {
        printf("RESULT: PASS (%d checks)\n", g_checks);
        return 0;
    }
    printf("RESULT: FAIL (checks=%d failures=%d)\n", g_checks, g_failures);
    return 1;
}