/* ovl22_bridge.c - OVL22 modular page bridge: ABI v1.1 host glue.
 *
 * Low-risk projection of the accepted ABI v1.1 host core onto the OVL21
 * menu.  All writable state lives in the OVL22 BSS carve-out.  The OVL21
 * menu state machine (menu_model.c / menu_image_data.c) is not modified:
 * the bridge only (a) appends one runtime-only MyMenu row, (b) intercepts
 * actions while an ABI page is visible or when its gateway row is activated,
 * and (c) renders through the existing native widget pool.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "ovl22_bridge.h"
#include "ovl22_backend.h"
#include "ovl22_pages.h"
#include "overlay_widget_fullmenu.h"
#include "ovl15_fullmenu.h"
#include "ovl18_api.h"
#include "ovl18_file.h"
#include "a7c2_pack.h"

#define OVL24_LOG_PATH   "/tmp/jiritsu/ovl24_events.log"
#define OVL22_PACK_PATH  "/tmp/images/a7c2_ui.pack"
#define OVL22_PACK_SIZE  84032u
#define OVL22_PACK_KEY   "rail.g02.i0476"

/* SHA-256 of pack record rail.g02.i0476 (54x48 RGBA4444, 5184 bytes). */
/* Exported for the offline build/evidence audit (read from ELF .rodata). */
__attribute__((used)) const uint32_t g_ovl22_bridge_rt_bytes = (uint32_t)sizeof(struct ovl22_bridge_rt);

static const uint8_t g_rail0_sha[32] = {
    0xf9,0x89,0x30,0xec,0x26,0x21,0xc0,0x1d,0x0f,0xf4,0x4f,0xc6,0x5a,0xaf,0x62,0x12,
    0x55,0xdc,0xee,0xaf,0xc6,0x7c,0xda,0xa7,0xe4,0x67,0x2e,0x03,0x32,0x07,0xb2,0x34
};

static int rt_streq(const char *a, const char *b)
{
    if (!a || !b) return a == b;
    while (*a && *b) { if (*a != *b) return 0; ++a; ++b; }
    return *a == *b;
}

/* ---------------- compact structured logger ------------------------------- */
struct o22_lb { char b[264]; unsigned n; };

static void lb_c(struct o22_lb *l, char c) { if (l->n + 1u < sizeof(l->b)) l->b[l->n++] = c; }
static void lb_s(struct o22_lb *l, const char *s) { if (!s) return; while (*s) lb_c(l, *s++); }
static void lb_u(struct o22_lb *l, uint32_t v)
{
    char t[12]; int n = 0;
    if (v == 0u) { lb_c(l, '0'); return; }
    while (v && n < 10) { t[n++] = (char)('0' + (v % 10u)); v /= 10u; }
    while (n > 0) lb_c(l, t[--n]);
}
static void lb_pair_u(struct o22_lb *l, const char *k, uint32_t v)
{
    if (!k) return;
    lb_c(l, ' '); lb_s(l, k); lb_c(l, '='); lb_u(l, v);
}
static void lb_emit(struct o22_lb *l)
{
    typedef int (*open3_fn)(const char *, int, int);
    typedef long (*write_fn)(int, const void *, unsigned long);
    typedef int (*close_fn)(int);
    open3_fn f_open = (open3_fn)(uintptr_t)OVL18_API_PTR(OVL18_API_LIBOBJ_OPEN);
    write_fn f_write = (write_fn)(uintptr_t)OVL18_API_PTR(OVL18_API_LIBOBJ_WRITE);
    close_fn f_close = (close_fn)(uintptr_t)OVL18_API_PTR(OVL18_API_LIBOBJ_CLOSE);
    int fd; unsigned off = 0;
    lb_c(l, '\n');
    fd = f_open(OVL24_LOG_PATH, 0x441 /* O_WRONLY|O_CREAT|O_APPEND */, 0644);
    if (fd < 0) return;
    while (off < l->n) {
        long n = f_write(fd, l->b + off, (unsigned long)(l->n - off));
        if (n <= 0) break;
        off += (unsigned)n;
    }
    (void)f_close(fd);
}

void ovl22_log(const char *tag,
               const char *k1, uint32_t v1,
               const char *k2, uint32_t v2,
               const char *k3, uint32_t v3,
               const char *k4, uint32_t v4)
{
    struct o22_lb l;
    l.n = 0;
    lb_s(&l, "OVL24 "); lb_s(&l, tag ? tag : "?");
    lb_pair_u(&l, k1, v1); lb_pair_u(&l, k2, v2);
    lb_pair_u(&l, k3, v3); lb_pair_u(&l, k4, v4);
    lb_emit(&l);
}

void ovl22_logs(const char *tag, const char *key, const char *text)
{
    struct o22_lb l;
    unsigned i = 0u;
    l.n = 0;
    lb_s(&l, "OVL24 "); lb_s(&l, tag ? tag : "?");
    lb_c(&l, ' '); lb_s(&l, key ? key : "text"); lb_c(&l, '=');
    if (text) {
        while (text[i] && i < 96u) {
            unsigned char c = (unsigned char)text[i++];
            if (c <= 0x20u || c == 0x7Fu) lb_c(&l, '_');
            else if (c == '=' || c == '"' || c == '\\') lb_c(&l, '_');
            else lb_c(&l, (char)c);
        }
    }
    lb_emit(&l);
}

/* ---------------- bounded page-scoped storage ----------------------------- */
static int32_t host_storage_get(void *ctx, const char *page_id, const char *key,
                                int32_t *out)
{
    struct ovl22_bridge_rt *rt = (struct ovl22_bridge_rt *)ctx;
    uint32_t i;
    (void)page_id;
    if (!rt || !key || !out) return PAGE_RC_ERR_ARG;
    for (i = 0u; i < rt->store_count && i < 4u; ++i) {
        if (rt_streq(rt->store_key[i], key)) { *out = rt->store_val[i]; return PAGE_RC_OK; }
    }
    return PAGE_RC_ERR_NOT_FOUND;
}

static int32_t host_storage_set(void *ctx, const char *page_id, const char *key,
                                int32_t value)
{
    struct ovl22_bridge_rt *rt = (struct ovl22_bridge_rt *)ctx;
    uint32_t i;
    unsigned k;
    (void)page_id;
    if (!rt || !key || !key[0]) return PAGE_RC_ERR_ARG;
    for (i = 0u; i < rt->store_count && i < 4u; ++i) {
        if (rt_streq(rt->store_key[i], key)) { rt->store_val[i] = value; return PAGE_RC_OK; }
    }
    if (rt->store_count >= 4u) return PAGE_RC_ERR_BUDGET;
    i = rt->store_count++;
    for (k = 0u; k < 32u && key[k]; ++k) rt->store_key[i][k] = key[k];
    rt->store_key[i][k] = 0;
    rt->store_val[i] = value;
    return PAGE_RC_OK;
}

static void host_log_write(void *ctx, uint32_t level, const char *page_id,
                           const char *message)
{
    struct o22_lb l;
    unsigned i = 0u;
    (void)ctx;
    l.n = 0;
    lb_s(&l, "OVL24 PAGE_LOG page=");
    if (page_id) { while (page_id[i] && i < 48u) { lb_c(&l, page_id[i++]); } }
    else lb_c(&l, '-');
    lb_pair_u(&l, "level", level);
    lb_s(&l, " msg=");
    i = 0u;
    if (message) {
        while (message[i] && i < 120u) {
            unsigned char c = (unsigned char)message[i++];
            if (c <= 0x20u || c == 0x7Fu || c == '=') lb_c(&l, '_');
            else lb_c(&l, (char)c);
        }
    }
    lb_emit(&l);
}

/* ---------------- read-only SD pack resource provider --------------------- */
static int32_t res_provider_get(void *ctx, const char *resource_id,
                                const uint8_t **data, uint32_t *size)
{
    struct ovl22_bridge_rt *rt = (struct ovl22_bridge_rt *)ctx;
    ovl18_file f;
    a7c2_pack pack;
    a7c2_pack_entry ent;
    a7c2_pack_io io;
    int rc;

    if (!rt || !resource_id || !data || !size) return PAGE_RC_ERR_ARG;
    *data = (const uint8_t *)0;
    *size = 0u;
    if (!rt_streq(resource_id, OVL22_RESOURCE_ID)) return PAGE_RC_ERR_NOT_DECLARED;
    if (ovl18_file_open(&f, OVL22_PACK_PATH) != 0) {
        rt->resource_ok = 0u;
        ovl22_log("RES_GET", "rc", 1001u, "size", 0u, "ok", 0u, "id", 0u);
        return PAGE_RC_ERR_IO;
    }
    if (f.size != OVL22_PACK_SIZE) {
        ovl18_file_close(&f);
        rt->resource_ok = 0u;
        ovl22_log("RES_GET", "rc", 1010u, "size", f.size, "ok", 0u, "id", 0u);
        return PAGE_RC_ERR_CORRUPT;
    }
    io.ctx = &f;
    io.read_at = ovl18_file_read_at;
    rc = (int)a7c2_pack_open(&pack, &io, f.size);
    if (rc == A7C2_OK) rc = (int)a7c2_pack_validate_index(&pack);
    if (rc == A7C2_OK) rc = (int)a7c2_pack_lookup(&pack, OVL22_PACK_KEY, &ent);
    if (rc != A7C2_OK || ent.data_size != OVL22_PACK_RECORD_BYTES ||
        ovl18_file_read_at(&f, ent.data_offset, rt->res_buf,
                           OVL22_PACK_RECORD_BYTES) != 0 ||
        a7c2_crc32(rt->res_buf, OVL22_PACK_RECORD_BYTES) != ent.data_crc32) {
        a7c2_pack_close(&pack);
        ovl18_file_close(&f);
        rt->resource_ok = 0u;
        ovl22_log("RES_GET", "rc", (uint32_t)((rc != A7C2_OK) ? (2000u + (uint32_t)(-rc)) : 2010u),
                  "size", ent.data_size, "ok", 0u, "id", 0u);
        return PAGE_RC_ERR_CORRUPT;
    }
    a7c2_pack_close(&pack);
    ovl18_file_close(&f);
    rt->resource_ok = 1u;
    *data = rt->res_buf;
    *size = OVL22_PACK_RECORD_BYTES;
    ovl22_log("RES_GET", "rc", 0u, "size", OVL22_PACK_RECORD_BYTES, "ok", 1u, "id", 0u);
    return PAGE_RC_OK;
}

/* ---------------- MyMenu gateway row (runtime-only) ----------------------- */
static void patch_mymenu(struct ovl22_bridge_rt *rt)
{
    menu_page_t *pg;
    int n, i;
    if (!rt->st || g_menu_category_count <= 0u || g_menu[0].page_count <= 1) return;
    pg = (menu_page_t *)(uintptr_t)&g_menu[0].pages[1];
    if (!pg->items && pg->item_count != 0) return;
    n = pg->item_count;
    if (n < 0 || n > 6) return;
    rt->orig_items = pg->items;
    rt->orig_count = n;
    for (i = 0; i < n; ++i) rt->mymenu_items[i] = pg->items[i];
    rt->mymenu_items[n].name = "模块化页面";
    rt->mymenu_items[n].value = (const char *)0;
    rt->mymenu_items[n].kind = ITEM_ARROW;
    rt->mymenu_items[n].has_icon = 0u;
    rt->mymenu_items[n].child = (const struct menu_page *)0;
    pg->items = rt->mymenu_items;
    pg->item_count = n + 1;
    rt->mymenu_patched = 1u;
    rt->page_generation = 0u;
    ovl22_log("MYMENU_PATCH", "items", (uint32_t)(n + 1), "entry", (uint32_t)n,
              "cat", 0u, "page", 1u);
}

static void unpatch_mymenu(struct ovl22_bridge_rt *rt)
{
    menu_page_t *pg;
    if (!rt->mymenu_patched) return;
    if (g_menu_category_count <= 0u || g_menu[0].page_count <= 1) return;
    pg = (menu_page_t *)(uintptr_t)&g_menu[0].pages[1];
    pg->items = rt->orig_items;
    pg->item_count = rt->orig_count;
    rt->mymenu_patched = 0u;
    ovl22_log("MYMENU_RESTORE", "items", (uint32_t)rt->orig_count, "ok", 1u, "cat", 0u, "page", 1u);
}

/* ---------------- page top / render --------------------------------------- */
static void update_top(struct ovl22_bridge_rt *rt)
{
    const char *pid = page_core_current_page_id(&rt->core);
    const page_validated_entry_t *v = (const page_validated_entry_t *)0;
    const char *title = "";
    uint32_t arch = 0u;
    if (pid) {
        v = page_registry_find(&rt->registry, pid);
        if (v) {
            arch = v->archetype;
            if (v->descriptor && v->descriptor->title) title = v->descriptor->title;
        }
    }
    if (!rt_streq(pid ? pid : "", rt->page_id_top ? rt->page_id_top : "")) {
        rt->pump.mode = 0u;
        rt->settle_ticks = 0u;
        rt->settle_at_ms = 0u;
        rt->pump.ticks = 0u;
        if (pid && rt_streq(pid, "mymenu.demo.progress")) {
            rt->pump.mode = 1u;
            rt->pump.ticks = 0u;
        }
    }
    rt->page_id_top = pid;
    rt->title_top = title;
    rt->archetype_top = arch;
}

#define OVL24_STAGE_TICKS 12u
#define OVL24_LABEL_POOL_LOGICAL 51u

static uint32_t bridge_page_hash16(const char *s)
{
    uint32_t h = 2166136261u;
    const unsigned char *p = (const unsigned char *)(s ? s : "");
    while (*p) { h ^= (uint32_t)*p++; h *= 16777619u; }
    return h & 0xFFFFu;
}

/* OVL24 fixed double-buffer label banks inside the 51 ABI-usable GEN_Label
 * slots (physical 0,1,16..64; physical 2..15 are reserved for the host
 * parent subtab rail: 7 icon-font badge digits + 7 CJK short labels).
 *   Bank A [0..31]  : every child page (observed max grid = 28 labels)
 *   Bank B [32..50] : the hub page (observed 16 labels)
 * A visible page keeps its own bank; the incoming page is pre-rendered in
 * the other bank.  The hub bank is never re-texted while a child is on top,
 * so returning to the hub is an instant re-show. */
#define OVL24_BANK_CHILD_BASE 0u
#define OVL24_BANK_CHILD_CAP  32u
#define OVL24_BANK_HUB_BASE   32u
#define OVL24_BANK_HUB_CAP    19u

static uint32_t page_label_cap(const char *pid)
{
    if (pid && rt_streq(pid, "mymenu")) return OVL24_BANK_HUB_CAP;
    return OVL24_BANK_CHILD_CAP;
}

static uint32_t page_label_base(const char *pid)
{
    if (pid && rt_streq(pid, "mymenu")) return OVL24_BANK_HUB_BASE;
    return OVL24_BANK_CHILD_BASE;
}
static void bridge_prev_all(struct ovl22_bridge_rt *rt)
{
    uint32_t w;
    for (w = 0u; w < 7u; ++w) rt->be_prev_panels[w] = 0xFFFFFFFFu;
    for (w = 0u; w < 3u; ++w) rt->be_prev_labels[w] = 0xFFFFFFFFu;
}

static int render_page(struct ovl22_bridge_rt *rt);
static int begin_stage(struct ovl22_bridge_rt *rt);
static void exit_page_to_ovl21(struct ovl22_bridge_rt *rt);
static int progress_is_top(const struct ovl22_bridge_rt *rt);
static void progress_live_step(struct ovl22_bridge_rt *rt);
static int32_t send_host_event(struct ovl22_bridge_rt *rt, uint32_t kind, int32_t value);

void ovl22_bridge_fail_closed(const char *where, int32_t rc)
{
    struct ovl22_bridge_rt *rt = ovl22_rt();
    uint32_t depth, used;
    if (!rt || rt->magic != OVL22_BRIDGE_MAGIC) return;
    rt->render_fail_count++;
    rt->fail_closed_count++;
    ovl22_logs("PAGE_FAIL_CLOSED_AT", "where", where ? where : "?");
    depth = page_core_stack_depth(&rt->core);
    used = page_core_arena_used(&rt->core);
    { const page_validated_entry_t *v = page_registry_find(&rt->registry, page_core_current_page_id(&rt->core));
      ovl22_log("PAGE_FAIL_CLOSED", "rc", (uint32_t)(rc < 0 ? -rc : rc),
                "depth", depth, "arena", used, "state", (v && v->descriptor) ? v->descriptor->state_bytes : 0xFFFFFFFFu);
      ovl22_logs("PAGE_FAIL_PAGE", "page", page_core_current_page_id(&rt->core) ? page_core_current_page_id(&rt->core) : "none"); }
    (void)page_core_return_to_native(&rt->core, PAGE_EXIT_NATIVE_FALLBACK);
    rt->page_active = 0u;
    rt->page_id_top = "";
    rt->title_top = "";
    rt->archetype_top = 0u;
    rt->pump.mode = 0u;
    rt->settle_ticks = 0u;
    rt->be_stage_only = 0u;
    rt->be_x_off = 0;
    rt->stage_ticks_left = 0u;
    rt->active_label_base = 0u;
    rt->active_label_cap = 0u;
    rt->active_page_hash = 0u;
    rt->hub_bank_ready = 0u;
    rt->hub_bank_cap = 0u;
    {
        uint32_t w;
        for (w = 0u; w < 7u; ++w) { rt->active_panels[w] = 0u; rt->be_keep_panels[w] = 0u; }
        for (w = 0u; w < 3u; ++w) { rt->active_labels[w] = 0u; rt->be_keep_labels[w] = 0u; }
    }
    ovl22_backend_hide_all(rt);
    ovw_fullmenu_bridge_reset_widgets();
    ovw_fullmenu_bridge_reset_cache();
    if (rt->st) {
        (void)ovw_fullmenu_refresh(rt->st);
        ovw_fullmenu_raise();
    }
    ovl22_log("PAGE_UNWIND", "depth", page_core_stack_depth(&rt->core),
              "arena", page_core_arena_used(&rt->core), "half", 0u, "ok", 1u);
}

static void exit_page_to_ovl21(struct ovl22_bridge_rt *rt)
{
    rt->page_active = 0u;
    rt->exit_page_count++;
    rt->page_id_top = "";
    rt->title_top = "";
    rt->archetype_top = 0u;
    rt->pump.mode = 0u;
    rt->settle_ticks = 0u;
    rt->be_stage_only = 0u;
    rt->be_x_off = 0;
    rt->stage_ticks_left = 0u;
    rt->active_label_cap = 0u;
    rt->active_label_base = 0u;
    rt->active_page_hash = 0u;
    rt->hub_bank_ready = 0u;
    rt->hub_bank_cap = 0u;
    {
        uint32_t w;
        for (w = 0u; w < 7u; ++w) { rt->active_panels[w] = 0u; rt->be_keep_panels[w] = 0u; }
        for (w = 0u; w < 3u; ++w) { rt->active_labels[w] = 0u; rt->be_keep_labels[w] = 0u; }
    }
    ovl22_backend_hide_all(rt);
    ovw_fullmenu_bridge_reset_widgets();
    ovw_fullmenu_bridge_reset_cache();
    if (rt->st) {
        (void)ovw_fullmenu_refresh(rt->st);
        ovw_fullmenu_raise();
    }
    ovl22_log("PAGE_EXIT", "reason", 1u /* native fallback/back */,
              "depth", page_core_stack_depth(&rt->core),
              "arena", page_core_arena_used(&rt->core), "exits", rt->exit_page_count);
}

static int render_page(struct ovl22_bridge_rt *rt)
{
    int32_t rc;
    uint32_t ops, bytes;
    if (!rt->attached || !rt->page_active) return 0;
    if (rt->in_bridge_render != 0u) {
        /* Native widget setters can pump the stock animation callback and
         * re-enter the OVL21 ticker; a nested render is dropped, never
         * treated as a backend failure. */
        rt->reentry_count++;
        ovl22_log("RENDER_REENTRY_DROP", "n", rt->reentry_count, "frame", rt->render_count,
                  "depth", page_core_stack_depth(&rt->core), "active", 1u);
        return 0;
    }
    update_top(rt);
    if (page_core_stack_depth(&rt->core) == 0u) {
        exit_page_to_ovl21(rt);
        return 0;
    }
    if (rt->be_stage_only) {
        rt->be_label_base = rt->stage_label_base;
        rt->be_label_limit = rt->stage_label_base + rt->stage_label_cap;
        rt->be_x_off = 0;
    } else {
        rt->be_label_base = rt->active_label_base;
        rt->be_label_limit = rt->active_label_base + rt->active_label_cap;
        rt->be_x_off = 0;
    }
    rt->render_count++;
    rt->in_bridge_render = 1u;
    rc = page_core_render(&rt->core);
    rt->in_bridge_render = 0u;
    ops = page_core_last_draw_ops(&rt->core);
    bytes = page_core_last_text_bytes(&rt->core);
    rt->last_ops = ops;
    rt->last_text_bytes = bytes;
    if (ops > rt->max_ops) rt->max_ops = ops;
    if (bytes > rt->max_text_bytes) rt->max_text_bytes = bytes;
    if (rc != PAGE_CORE_RC_OK) {
        ovl22_log("PAGE_RENDER_FAIL", "rc", (uint32_t)(rc < 0 ? -rc : rc),
                  "ops", ops, "bytes", bytes, "frame", rt->render_count);
        ovl22_bridge_fail_closed("render", rc);
        return (rc < 0) ? rc : -1;
    }
    ovw_fullmenu_raise();
    if (rt->be_stage_only) {
        ovl22_log("PAGE_STAGE_RENDER", "frame", rt->render_count, "page", rt->stage_page_hash,
                  "ticks", rt->stage_ticks_left, "labels", rt->be_label_next - rt->be_label_base);
        return 0;
    }
    {
        uint32_t w;
        for (w = 0u; w < 7u; ++w) rt->active_panels[w] = rt->be_used_panels[w];
        for (w = 0u; w < 3u; ++w) rt->active_labels[w] = rt->be_used_labels[w];
    }
    rt->active_label_base = rt->be_label_base;
    rt->active_label_cap = rt->be_label_next - rt->be_label_base;
    rt->active_page_hash = bridge_page_hash16(rt->page_id_top ? rt->page_id_top : "");
    if (rt->page_id_top && rt_streq(rt->page_id_top, "mymenu")) {
        rt->hub_bank_ready = 1u;
        rt->hub_bank_cap = rt->active_label_cap;
    }
    /* OVL24 staging supersedes the 45 ms text settle: a visible page is never
     * re-dirtied, because every text change was rasterised off-screen before
     * first display. */
    if (rt->in_settle == 0u) { rt->settle_ticks = 0u; }
    ovl22_log("PAGE_RENDER", "frame", rt->render_count, "ops", ops,
              "bytes", bytes, "depth", page_core_stack_depth(&rt->core));
    ovl22_log("PAGE_SHOW", "page", rt->active_page_hash, "base", rt->active_label_base,
              "cap", rt->active_label_cap, "reveals", rt->reveal_count);
    return 0;
}

static int begin_stage(struct ovl22_bridge_rt *rt)
{
    uint32_t need, base, w;
    int rrc;
    int is_hub;
    if (!rt || !rt->attached || !rt->page_active) return 0;
    if (page_core_stack_depth(&rt->core) == 0u) return 0;
    update_top(rt);
    is_hub = (rt->page_id_top && rt_streq(rt->page_id_top, "mymenu")) ? 1 : 0;
    /* Popping back to a hub whose bank is already rasterised needs no
     * staging: its texts were never changed while the child was on top. */
    if (is_hub && rt->hub_bank_ready) {
        rt->active_label_base = OVL24_BANK_HUB_BASE;
        rt->active_label_cap = rt->hub_bank_cap ? rt->hub_bank_cap : OVL24_BANK_HUB_CAP;
        rt->active_page_hash = bridge_page_hash16("mymenu");
        rt->be_stage_only = 0u;
        rt->be_x_off = 0;
        rt->stage_ticks_left = 0u;
        for (w = 0u; w < 7u; ++w) rt->be_keep_panels[w] = 0u;
        for (w = 0u; w < 3u; ++w) rt->be_keep_labels[w] = 0u;
        bridge_prev_all(rt);
        ovl22_log("PAGE_HUB_RESHOW", "page", rt->active_page_hash,
                  "base", rt->active_label_base, "cap", rt->active_label_cap, "ticks", 0u);
        return render_page(rt);
    }
    base = page_label_base(rt->page_id_top);
    need = page_label_cap(rt->page_id_top);
    /* Bank A is reused for every child; Bank B for the hub.  The visible
     * page lives in the other bank, so both never overlap. */
    if (rt->active_label_cap != 0u && rt->active_label_base == base) {
        ovl22_log("PAGE_STAGE_OVERLAP", "need", need, "abase", rt->active_label_base,
                  "acap", rt->active_label_cap, "depth", page_core_stack_depth(&rt->core));
    }
    for (w = 0u; w < 7u; ++w) rt->be_keep_panels[w] = rt->active_panels[w];
    for (w = 0u; w < 3u; ++w) rt->be_keep_labels[w] = rt->active_labels[w];
    rt->stage_label_base = base;
    rt->stage_label_cap = need;
    rt->stage_page_hash = bridge_page_hash16(rt->page_id_top ? rt->page_id_top : "");
    rt->stage_ticks_left = OVL24_STAGE_TICKS;
    rt->be_stage_only = 1u;
    rt->be_x_off = 0;
    rt->be_label_base = base;
    rt->be_label_limit = base + need;
    rt->stage_count++;
    ovl22_log("PAGE_STAGE", "page", rt->stage_page_hash, "base", base,
              "cap", need, "ticks", rt->stage_ticks_left);
    rrc = render_page(rt);
    return rrc;
}
int ovl22_bridge_refresh_hook(void)
{
    struct ovl22_bridge_rt *rt = ovl22_rt();
    int rc;
    if (!rt || rt->magic != OVL22_BRIDGE_MAGIC || !rt->attached || !rt->page_active) {
        return OVW_FM_BRIDGE_PASSTHROUGH;
    }
    if (page_core_mode(&rt->core) != PAGE_CORE_MODE_ACTIVE) {
        /* OVL21 show() during resume: layer is about to be activated; the
         * bridge resume hook performs the actual page-core render. */
        return OVW_FM_OK;
    }
    rc = render_page(rt);
    return (rc == 0) ? OVW_FM_OK : OVW_FM_ERR_STATE;
}

/* ---------------- lifecycle ----------------------------------------------- */
void ovl22_bridge_attach(const menu_state_t *st)
{
    struct ovl22_bridge_rt *rt = ovl22_rt();
    page_registry_image_t image;
    page_validation_context_t *vctx;
    uint32_t n;
    int32_t rc;

    memset(rt, 0, sizeof *rt);
    rt->magic = OVL22_BRIDGE_MAGIC;
    rt->st = st;
    rt->attach_count = 1u;
    ovl22_backend_bind(&rt->backend);
    n = ovl22_pages_build(rt);
    rt->res_provider.ctx = rt;
    rt->res_provider.get = res_provider_get;
    vctx = &rt->vctx;
    memset(vctx, 0, sizeof *vctx);
    vctx->resources = &rt->res_provider;
    vctx->measure_ctx = &rt->backend;
    ovl22_backend_bind_vctx(vctx);
    rt->host.ctx = rt;
    rt->host.resources = &rt->res_provider;
    rt->host.storage_get = host_storage_get;
    rt->host.storage_set = host_storage_set;
    rt->host.log_write = host_log_write;

    image.entries = rt->reg_image;
    image.count = n;
    rc = page_registry_build(&image, vctx, PAGE_REGISTRY_MODE_STRICT, &rt->registry);
    if (rc != PAGE_REGISTRY_OK) {
        uint32_t code = rt->registry.error_count > 0u ? rt->registry.diagnostics[0].code : 0u;
        uint32_t eidx = rt->registry.error_count > 0u ? rt->registry.diagnostics[0].entry_index : 0xFFFFFFFFu;
        rt->registry_ok = 0u;
        ovl22_log("REGISTRY_FAIL", "rc", (uint32_t)(rc < 0 ? -rc : rc),
                  "diag", code, "entry", eidx, "count", n);
        ovl22_logs("REGISTRY_FAIL_DETAIL", "detail",
                   rt->registry.error_count > 0u ? rt->registry.diagnostics[0].detail : "");
        rt->attached = 1u; /* detach still safe; no gateway row injected */
        return;
    }
    rt->registry_ok = 1u;
    rc = page_core_init(&rt->core, &rt->registry, &rt->backend, &rt->host);
    if (rc != PAGE_CORE_RC_OK) {
        rt->registry_ok = 0u;
        ovl22_log("CORE_INIT_FAIL", "rc", (uint32_t)(rc < 0 ? -rc : rc), "pages", rt->registry.count, "entries", n, "ok", 0u);
        rt->attached = 1u;
        return;
    }
    patch_mymenu(rt);
    ovw_fullmenu_bridge_set_refresh_hook(ovl22_bridge_refresh_hook);
    rt->attached = 1u;
    ovl22_log("ATTACH", "pages", rt->registry.count, "reg_ok", 1u,
              "res_ok", rt->resource_ok, "arena", 0u);
    ovl22_log("RESOURCE_VERIFY", "ok", rt->resource_ok, "count", 1u,
              "bytes", OVL22_PACK_RECORD_BYTES, "id", 0u);
}

void ovl22_bridge_detach(void)
{
    struct ovl22_bridge_rt *rt = ovl22_rt();
    uint32_t depth, used;
    if (!rt || rt->magic != OVL22_BRIDGE_MAGIC) return;
    ovw_fullmenu_bridge_set_refresh_hook((int (*)(void))0);
    if (!rt->attached) return;
    if (rt->page_active) {
        ovl22_log("PAGE_OFF_UNWIND", "depth", page_core_stack_depth(&rt->core),
                  "arena", page_core_arena_used(&rt->core), "active", 1u, "residue", 0u);
    }
    page_core_deinit(&rt->core);
    depth = page_core_stack_depth(&rt->core);
    used = page_core_arena_used(&rt->core);
    unpatch_mymenu(rt);
    rt->page_active = 0u;
    rt->registry_ok = 0u;
    rt->attached = 0u;
    rt->detach_count++;
    ovw_fullmenu_bridge_reset_cache();
    ovl22_log("DETACH", "depth", depth, "arena", used,
              "attached", 0u, "ok", 1u);
}

void ovl22_bridge_suspend(uint32_t why)
{
    struct ovl22_bridge_rt *rt = ovl22_rt();
    int32_t rc;
    if (!rt || rt->magic != OVL22_BRIDGE_MAGIC || !rt->attached || !rt->page_active) return;
    rc = page_core_dispatch(&rt->core, PAGE_INPUT_SUSPEND, PAGE_INPUT_SOURCE_SYNTHETIC);
    rt->suspend_flag = 1u;
    rt->settle_ticks = 0u;
    {
        int was_progress = progress_is_top(rt);
        if (was_progress) {
            /* Events arriving while the overlay is hidden: two progress
             * events in one burst must coalesce to the latest (900); the
             * FAILED event latches terminal; later DONE/PROGRESS are dropped
             * by the core; resume then delivers only the terminal snapshot. */
            (void)send_host_event(rt, PAGE_HOST_EVENT_PROGRESS, 600);
            (void)send_host_event(rt, PAGE_HOST_EVENT_PROGRESS, 900);
            (void)send_host_event(rt, PAGE_HOST_EVENT_FAILED, 42);
            rt->event_terminal++;
            (void)send_host_event(rt, PAGE_HOST_EVENT_DONE, 0);
            (void)send_host_event(rt, PAGE_HOST_EVENT_PROGRESS, 100);
            rt->pump.mode = 2u;
            ovl22_log("EVENT_SUSPEND_BURST", "sent", 5u, "terminal", rt->event_terminal,
                      "accepted", rt->event_accepted, "stage", rt->pump.ticks);
        }
    }
    ovl22_log("PAGE_SUSPEND", "why", why, "rc", (uint32_t)(rc < 0 ? -rc : rc),
              "depth", page_core_stack_depth(&rt->core), "pump", rt->pump.mode);
}

int ovl22_bridge_resume(uint32_t why)
{
    struct ovl22_bridge_rt *rt = ovl22_rt();
    int32_t rc;
    int rrc;
    if (!rt || rt->magic != OVL22_BRIDGE_MAGIC || !rt->attached || !rt->page_active) return 0;
    if (page_core_mode(&rt->core) != PAGE_CORE_MODE_SUSPENDED) return 0;
    rc = page_core_dispatch(&rt->core, PAGE_INPUT_RESUME, PAGE_INPUT_SOURCE_SYNTHETIC);
    ovl22_log("PAGE_RESUME", "why", why, "rc", (uint32_t)(rc < 0 ? -rc : rc),
              "mode", (uint32_t)page_core_mode(&rt->core), "depth", page_core_stack_depth(&rt->core));
    if (rc != PAGE_CORE_RC_RESUMED) {
        ovl22_bridge_fail_closed("resume", rc);
        return (rc < 0) ? rc : -1;
    }
    rt->suspend_flag = 0u;
    update_top(rt);
    if (rt->be_stage_only) {
        rt->active_label_base = rt->stage_label_base;
        rt->active_label_cap = rt->stage_label_cap;
        rt->active_page_hash = rt->stage_page_hash;
        rt->be_stage_only = 0u;
        rt->stage_ticks_left = 0u;
        rt->be_x_off = 0;
        {
            uint32_t w;
            for (w = 0u; w < 7u; ++w) rt->be_keep_panels[w] = 0u;
            for (w = 0u; w < 3u; ++w) rt->be_keep_labels[w] = 0u;
        }
    }
    rrc = render_page(rt);
    return rrc;
}

/* ---------------- host-event pump (offline, no side effects) -------------- */
static int32_t send_host_event(struct ovl22_bridge_rt *rt, uint32_t kind, int32_t value)
{
    page_host_event_t ev;
    int32_t rc;
    ev.abi_version = PAGE_ABI_VERSION;
    ev.struct_size = PAGE_ABI_HOST_EVENT_SIZE_V1_1;
    ev.kind = kind;
    ev.value = value;
    ev.seq = 0u;
    ev.reserved = 0u;
    rt->event_sent++;
    rc = page_core_host_event(&rt->core, &ev);
    if (rc == PAGE_CORE_RC_OK || rc == PAGE_CORE_RC_REDRAW) { rt->event_accepted++; if (rc == PAGE_CORE_RC_REDRAW) rt->event_delivered++; }
    else rt->event_dropped++;
    ovl22_log("EVENT_ENQ", "kind", kind, "value", (uint32_t)value,
              "rc", (uint32_t)(rc < 0 ? -rc : rc), "mode", (uint32_t)page_core_mode(&rt->core));
    return rc;
}

int ovl22_bridge_staging(void)
{
    struct ovl22_bridge_rt *rt = ovl22_rt();
    return (rt && rt->magic == OVL22_BRIDGE_MAGIC && rt->be_stage_only) ? 1 : 0;
}

int ovl22_bridge_tick(void)
{
    struct ovl22_bridge_rt *rt = ovl22_rt();
    int32_t rc;
    if (!rt || rt->magic != OVL22_BRIDGE_MAGIC || !rt->attached || !rt->page_active) return 0;
    if (rt->in_tick != 0u) {
        rt->reentry_count++;
        ovl22_log("TICK_REENTRY_DROP", "n", rt->reentry_count, "settle", rt->settle_ticks,
                  "frame", rt->render_count, "active", 1u);
        return 0;
    }
    rt->in_tick = 1u;
    rt->tick_count++;
    if (rt->stage_ticks_left > 0u) {
        rt->stage_ticks_left--;
        if (rt->stage_ticks_left > 0u) {
            ovl22_log("PAGE_STAGE_TICK", "page", rt->stage_page_hash, "ticks", rt->stage_ticks_left,
                      "frame", rt->render_count, "tick", rt->tick_count);
            rc = render_page(rt);
            rt->in_tick = 0u;
            return rc;
        } else {
            if (rt->be_stage_only) {
                rt->active_label_base = rt->stage_label_base;
                rt->active_label_cap = rt->stage_label_cap;
                rt->active_page_hash = rt->stage_page_hash;
                rt->be_stage_only = 0u;
                rt->be_x_off = 0;
                rt->be_label_base = rt->active_label_base;
                rt->be_label_limit = rt->active_label_base + rt->active_label_cap;
                {
                    uint32_t w;
                    for (w = 0u; w < 7u; ++w) rt->be_keep_panels[w] = 0u;
                    for (w = 0u; w < 3u; ++w) rt->be_keep_labels[w] = 0u;
                }
            }
            bridge_prev_all(rt);
            rt->reveal_count++;
            ovl22_log("PAGE_REVEAL", "page", rt->active_page_hash, "base", rt->active_label_base,
                      "cap", rt->active_label_cap, "n", rt->reveal_count);
            rc = render_page(rt);
            rt->in_tick = 0u;
            return rc;
        }
    }
    /* OVL24 one-shot settle render.  OVL22 decremented a raw tick counter,
     * which two ticker callbacks consumed in <1 ms -- before the first native
     * present after the key burst -- so the re-issued text never reached a
     * later frame.  Schedule by monotonic milliseconds like OVL21 (45 ms) and
     * only fire after the deadline.  With synchronous TextSprite commit in
     * the bridge this pass is a harmless belt-and-suspenders re-dirty. */
    if (rt->settle_ticks > 0u && page_core_mode(&rt->core) == PAGE_CORE_MODE_ACTIVE) {
        uint32_t now = ovl15_clock_ms();
        if (now != 0u && (int32_t)(now - rt->settle_at_ms) >= 0) {
            uint32_t due = rt->settle_at_ms;
            rt->settle_ticks = 0u;
            rt->in_settle = 1u;
            ovw_fullmenu_force_text(1);
            rc = render_page(rt);
            ovw_fullmenu_force_text(0);
            rt->in_settle = 0u;
            rt->settle_count++;
            ovl22_log("PAGE_SETTLE", "n", rt->settle_count, "frame", rt->render_count,
                      "due_ms", due, "now_ms", now);
            if (rc != 0) { rt->in_tick = 0u; return rc; }
        }
    }
    rt->in_tick = 0u;
    return 0;
}

/* ---------------- action routing ------------------------------------------
 * OVL24-fix2: action routing is canonical again.
 *
 * The inversion was never in this bridge: it was in the shared event->ACT
 * mapper (ovl15_fullmenu.h constants fed by ovl15_fullmenu_evq_push_hook).
 * OVL24-fix1 compensated only here, so every action that fell through to
 * menu_apply() -- the whole OVL21 parent context (category/subtab/list along
 * "MyMenu", before the gateway and after leaving an ABI page) and the other
 * factory columns -- stayed mirrored.  The mapper is now corrected at the
 * source (physical RIGHT press 0x15010072 -> ACT_RIGHT, physical LEFT press
 * 0x15010082 -> ACT_LEFT), so this bridge uses ACT_LEFT as LEFT and
 * ACT_RIGHT as RIGHT, exactly like menu_apply(). */
static page_input_t map_action(const menu_action_t *act, uint32_t *src)
{
    switch (act->type) {
    case ACT_UP:       *src = PAGE_INPUT_SOURCE_KEY;   return PAGE_INPUT_UP;
    case ACT_DOWN:     *src = PAGE_INPUT_SOURCE_KEY;   return PAGE_INPUT_DOWN;
    case ACT_LEFT:     *src = PAGE_INPUT_SOURCE_KEY;   return PAGE_INPUT_LEFT;
    case ACT_RIGHT:    *src = PAGE_INPUT_SOURCE_KEY;   return PAGE_INPUT_RIGHT;
    case ACT_ENTER:    *src = PAGE_INPUT_SOURCE_KEY;   return PAGE_INPUT_CONFIRM;
    case ACT_BACK:     *src = PAGE_INPUT_SOURCE_KEY;   return PAGE_INPUT_BACK;
    case ACT_WHEEL_CW: *src = PAGE_INPUT_SOURCE_WHEEL; return PAGE_INPUT_DOWN;
    case ACT_WHEEL_CCW:*src = PAGE_INPUT_SOURCE_WHEEL; return PAGE_INPUT_UP;
    default:           *src = PAGE_INPUT_SOURCE_KEY;   return PAGE_INPUT_NONE;
    }
}

static void open_hub(struct ovl22_bridge_rt *rt)
{
    int32_t rc;
    ovw_fullmenu_bridge_reset_cache();
    rt->page_active = 1u;
    rt->open_page_count++;
    rc = page_core_open_root(&rt->core, "mymenu");
    if (rc != PAGE_CORE_RC_OK) {
        ovl22_log("PAGE_OPEN_FAIL", "rc", (uint32_t)(rc < 0 ? -rc : rc), "ok", 0u, "depth", 0u, "arena", 0u);
        ovl22_bridge_fail_closed("open", rc);
        return;
    }
    /* OVL24: entering ABI page mode keeps the previous OVL21 page visible
     * through the invisible staging pass (so no blank main panel frame is
     * published).  The backend clears OVL21 page-specific widgets on the
     * first non-stage render before drawing the new ABI page; the structural
     * OVL21 parent screen (panels 0..35 / labels 2..15) is preserved. */
    ovw_fullmenu_bridge_reset_cache();
    rt->page_id_top = "";
    rt->title_top = "";
    rt->archetype_top = 0u;
    rt->active_label_base = 0u;
    rt->active_label_cap = 0u;
    rt->active_page_hash = 0u;
    rt->hub_bank_ready = 0u;
    rt->hub_bank_cap = 0u;
    rt->be_stage_only = 0u;
    rt->stage_ticks_left = 0u;
    rt->parent_rail_log_vis = 0xFFFFFFFFu;
    rt->parent_rail_log_cat = 0xFFFFFFFFu;
    rt->parent_rail_log_tab = 0xFFFFFFFFu;
    rt->parent_ctx_cleared = 0u;
    {
        uint32_t w;
        for (w = 0u; w < 7u; ++w) { rt->active_panels[w] = 0u; rt->be_keep_panels[w] = 0u; rt->be_prev_panels[w] = 0u; }
        for (w = 0u; w < 3u; ++w) { rt->active_labels[w] = 0u; rt->be_keep_labels[w] = 0u; rt->be_prev_labels[w] = 0u; }
    }
    update_top(rt);
    ovl22_log("PAGE_OPEN", "depth", page_core_stack_depth(&rt->core), "page", (uint32_t)rt->archetype_top,
              "arena", page_core_arena_used(&rt->core), "count", rt->open_page_count);
    (void)begin_stage(rt);
}

int ovl22_bridge_page_active(void)
{
    struct ovl22_bridge_rt *rt = ovl22_rt();
    return (rt && rt->magic == OVL22_BRIDGE_MAGIC && rt->attached && rt->page_active) ? 1 : 0;
}

static int progress_is_top(const struct ovl22_bridge_rt *rt)
{
    return (rt->page_id_top && rt_streq(rt->page_id_top, "mymenu.demo.progress")) ? 1 : 0;
}

/* Offline progress host-event source: emits the next scripted stage through
 * the real ABI host-event channel (PROGRESS 250 -> 620 -> DONE). */
static void progress_live_step(struct ovl22_bridge_rt *rt)
{
    int32_t rc;
    uint32_t stage = rt->pump.ticks;
    if (stage == 0u) rc = send_host_event(rt, PAGE_HOST_EVENT_PROGRESS, 250);
    else if (stage == 1u) rc = send_host_event(rt, PAGE_HOST_EVENT_PROGRESS, 620);
    else if (stage == 2u) rc = send_host_event(rt, PAGE_HOST_EVENT_DONE, 0);
    else rc = PAGE_CORE_RC_OK;
    if (stage < 3u) rt->pump.ticks = stage + 1u;
    ovl22_log("EVENT_STEP", "stage", rt->pump.ticks, "rc", (uint32_t)(rc < 0 ? -rc : rc),
              "sent", rt->event_sent, "delivered", rt->event_delivered);
    if (rc < 0) ovl22_bridge_fail_closed("event", rc);
}

int ovl22_bridge_handle_action(const menu_action_t *act)
{
    struct ovl22_bridge_rt *rt = ovl22_rt();
    page_input_t in;
    uint32_t src;
    int32_t rc;
    if (!rt || rt->magic != OVL22_BRIDGE_MAGIC || !rt->attached || !act) return 0;
    if (rt->in_bridge_render != 0u) {
        rt->reentry_count++;
        ovl22_log("ACTION_REENTRY_DROP", "n", rt->reentry_count, "type", (uint32_t)act->type,
                  "depth", page_core_stack_depth(&rt->core), "active", 1u);
        return 1;
    }

    if (!rt->page_active) {
        if (!rt->registry_ok || !rt->mymenu_patched || !rt->st) return 0;
        /* Canonical ACT: physical RIGHT (or ENTER) enters the modular hub;
         * every other row/column still falls through to menu_apply(). */
        if (act->type != ACT_ENTER && act->type != ACT_RIGHT) return 0;
        if (rt->st->category == 0 && rt->st->subtab == 1 && rt->st->depth == 0 &&
            rt->st->expand == EXPAND_LIST && rt->st->focus == FOCUS_LIST &&
            rt->st->cursor == rt->orig_count) {
            ovl22_log("GATEWAY", "cursor", (uint32_t)rt->st->cursor,
                      "entry", (uint32_t)rt->orig_count, "cat", (uint32_t)rt->st->category, "subtab", (uint32_t)rt->st->subtab);
            open_hub(rt);
            return 1;
        }
        return 0;
    }

    in = map_action(act, &src);
    if (in == PAGE_INPUT_NONE) return 1;
    rt->dispatch_count++;
    if (progress_is_top(rt) && (in == PAGE_INPUT_DOWN || in == PAGE_INPUT_RIGHT)) {
        /* Host adapter policy: on the progress page DOWN/RIGHT advance the
         * offline host-event demo one stage; the page itself declares only
         * CONFIRM. */
        ovl22_log("PAGE_EVENT_STEP", "in", (uint32_t)in, "stage", rt->pump.ticks,
                  "n", rt->dispatch_count, "sent", rt->event_sent);
        progress_live_step(rt);
        if (rt->page_active) { update_top(rt); (void)render_page(rt); }
        return 1;
    }
    rc = page_core_dispatch(&rt->core, in, src);
    ovl22_log("PAGE_DISPATCH", "in", (uint32_t)in, "rc", (uint32_t)(rc < 0 ? -rc : rc),
              "depth", page_core_stack_depth(&rt->core), "n", rt->dispatch_count);
    ovl22_log("PAGE_DIAG", "cursor", page_core_cursor(&rt->core), "arena_top", rt->core.arena.top,
              "arena_hw", rt->core.arena.high_water, "cur", (uint32_t)rt->archetype_top);
    if (rc == PAGE_CORE_RC_NOT_HANDLED && in == PAGE_INPUT_LEFT) {
        /* Host policy: LEFT is leaf-local first; an unhandled LEFT becomes
         * the ABI core BACK (pop / return to OVL21 MyMenu). */
        rc = page_core_dispatch(&rt->core, PAGE_INPUT_BACK, src);
        ovl22_log("PAGE_BACK_FALLBACK", "rc", (uint32_t)(rc < 0 ? -rc : rc),
                  "depth", page_core_stack_depth(&rt->core), "in", (uint32_t)in, "n", rt->dispatch_count);
    }
    if (rc < 0) {
        ovl22_bridge_fail_closed("dispatch", rc);
        return 1;
    }
    if (rc == PAGE_CORE_RC_NATIVE_FALLBACK) {
        exit_page_to_ovl21(rt);
        return 1;
    }
    if (rc == PAGE_CORE_RC_POPPED || rc == PAGE_CORE_RC_PUSHED ||
        rc == PAGE_CORE_RC_REDRAW || rc == PAGE_CORE_RC_OK ||
        rc == PAGE_CORE_RC_ITEM_ACTIVATED || rc == PAGE_CORE_RC_RESUMED) {
        uint32_t nh;
        update_top(rt);
        if (page_core_stack_depth(&rt->core) == 0u) {
            rt->be_stage_only = 0u;
            rt->stage_ticks_left = 0u;
            (void)render_page(rt);
            return 1;
        }
        nh = bridge_page_hash16(rt->page_id_top ? rt->page_id_top : "");
        if (nh != rt->active_page_hash || rt->active_label_cap == 0u) {
            (void)begin_stage(rt);
        } else {
            (void)render_page(rt);
        }
    }
    return 1;
}
