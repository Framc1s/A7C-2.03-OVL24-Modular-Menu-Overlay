/* page_core.c - Menu Core reference implementation (host side, no allocation). */
#include "page_core.h"
#include "page_host_policy.h"
#include "page_legacy_v1_0.h"

/* ---- small bounded string helpers (no libc allocation) ------------------ */

static void core_zero(void *ptr, uint32_t bytes)
{
    unsigned char *p = (unsigned char *)ptr;
    uint32_t i;
    for (i = 0u; i < bytes; ++i) {
        p[i] = 0u;
    }
}

static int core_streq(const char *a, const char *b)
{
    uint32_t i = 0u;
    if (a == (const char *)0 || b == (const char *)0) {
        return a == b;
    }
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) {
            return 0;
        }
        ++i;
    }
    return a[i] == b[i];
}

static uint32_t core_strlen_limit(const char *s, uint32_t cap)
{
    uint32_t i = 0u;
    if (s == (const char *)0) {
        return 0u;
    }
    while (i < cap && s[i] != '\0') {
        ++i;
    }
    return i;
}

static uint32_t core_utf8_seq_len(unsigned char c)
{
    if (c < 0x80u) {
        return 1u;
    }
    if (c >= 0xC2u && c <= 0xDFu) {
        return 2u;
    }
    if (c >= 0xE0u && c <= 0xEFu) {
        return 3u;
    }
    if (c >= 0xF0u && c <= 0xF4u) {
        return 4u;
    }
    return 0u; /* invalid lead/continuation: copy as one byte */
}

/* ---- host logging / strict-path runtime helpers (v1.1) ------------------- */

static void core_log_msg(page_core_t *core, uint32_t level, const char *msg)
{
    const char *pid = "host";
    if (core == (page_core_t *)0 || msg == (const char *)0) {
        return;
    }
    if (core->host.log_write == 0) {
        return;
    }
    if (core->service_entry != (const page_validated_entry_t *)0 &&
        core->service_entry->descriptor != (const page_descriptor_t *)0 &&
        core->service_entry->descriptor->page_id != (const char *)0) {
        pid = core->service_entry->descriptor->page_id;
    }
    core->host.log_write(core->host.ctx, level, pid, msg);
}

static uint32_t core_strlen_bounded(const char *s, uint32_t cap)
{
    uint32_t i = 0u;
    if (s == (const char *)0) {
        return 0u;
    }
    while (i < cap && s[i] != '\0') {
        ++i;
    }
    return i;
}

static int core_utf8_valid(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    if (s == (const char *)0) {
        return 0;
    }
    while (*p != 0u) {
        uint32_t c = (uint32_t)*p;
        uint32_t n;
        uint32_t cp;
        uint32_t k;
        if (c < 0x80u) {
            n = 1u;
            cp = c;
        } else if ((c & 0xE0u) == 0xC0u) {
            n = 2u;
            cp = c & 0x1Fu;
        } else if ((c & 0xF0u) == 0xE0u) {
            n = 3u;
            cp = c & 0x0Fu;
        } else if ((c & 0xF8u) == 0xF0u) {
            n = 4u;
            cp = c & 0x07u;
        } else {
            return 0;
        }
        p++;
        for (k = 1u; k < n; ++k) {
            if (((uint32_t)*p & 0xC0u) != 0x80u) {
                return 0;
            }
            cp = (cp << 6) | ((uint32_t)*p & 0x3Fu);
            p++;
        }
        if ((n == 2u && cp < 0x80u) || (n == 3u && cp < 0x800u) ||
            (n == 4u && (cp < 0x10000u || cp > 0x10FFFFu)) ||
            (cp >= 0xD800u && cp <= 0xDFFFu)) {
            return 0;
        }
    }
    return 1;
}

static uint32_t core_measure_text(page_core_t *core, uint16_t style,
                                  const char *utf8)
{
    if (utf8 == (const char *)0) {
        return 0u;
    }
    if (core->backend != (const page_render_backend_t *)0 &&
        core->backend->measure_text != 0) {
        return core->backend->measure_text(core->backend->ctx, style, utf8);
    }
    return core_strlen_bounded(utf8, 65535u) * 8u;
}

static int core_rect_intersect(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                               int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    int32_t ax1 = ax + aw;
    int32_t ay1 = ay + ah;
    int32_t bx1 = bx + bw;
    int32_t by1 = by + bh;
    if (aw <= 0 || ah <= 0 || bw <= 0 || bh <= 0) {
        return 0;
    }
    return ax < bx1 && bx < ax1 && ay < by1 && by < ay1;
}

static int core_rect_in_domain(const page_rect_t *r,
                               int32_t dx, int32_t dy, int32_t dw, int32_t dh)
{
    int32_t x1;
    int32_t y1;
    if (r->w == 0u || r->h == 0u) {
        return 0;
    }
    x1 = (int32_t)r->x + (int32_t)r->w;
    y1 = (int32_t)r->y + (int32_t)r->h;
    return (int32_t)r->x >= dx && (int32_t)r->y >= dy &&
           x1 <= dx + dw && y1 <= dy + dh;
}

static int core_rect_hits_chevron(const page_rect_t *r)
{
    /* Reserved bands (378,43,18,6) and (378,421,18,6) with 1px margin. */
    if (core_rect_intersect(r->x, r->y, r->w, r->h,
                            (int32_t)PAGE_ABI_SCROLL_TOP_X - 1,
                            (int32_t)PAGE_ABI_SCROLL_TOP_Y - 1,
                            (int32_t)PAGE_ABI_SCROLL_CHEVRON_W + 2,
                            (int32_t)PAGE_ABI_SCROLL_CHEVRON_H + 2)) {
        return 1;
    }
    if (core_rect_intersect(r->x, r->y, r->w, r->h,
                            (int32_t)PAGE_ABI_SCROLL_BOTTOM_X - 1,
                            (int32_t)PAGE_ABI_SCROLL_BOTTOM_Y - 1,
                            (int32_t)PAGE_ABI_SCROLL_CHEVRON_W + 2,
                            (int32_t)PAGE_ABI_SCROLL_CHEVRON_H + 2)) {
        return 1;
    }
    return 0;
}

static int core_rect_hits_list_rows(const page_rect_t *r)
{
    int32_t rows_h = (int32_t)PAGE_ABI_LIST_ROW_H *
                     (int32_t)PAGE_ABI_LIST_VISIBLE_ROWS;
    return core_rect_intersect(r->x, r->y, r->w, r->h,
                               (int32_t)PAGE_ABI_CONTENT_X,
                               (int32_t)PAGE_ABI_CONTENT_Y,
                               (int32_t)PAGE_ABI_CONTENT_W, rows_h);
}

static const int16_t g_tok_std_x[] = { 136, 640 };
static const int16_t g_tok_std_y[] = {
    43, 96, 149, 202, 255, 308, 361, 414, 426
};
static const int16_t g_tok_modal_x[] = {
    65, 77, 82, 90, 114, 377, 555, 577
};
static const int16_t g_tok_modal_y[] = {
    28, 66, 73, 95, 107, 131, 143, 145, 195, 245, 295, 345, 404
};
static const int16_t g_tok_adjust_x[] = {
    0, 16, 32, 112, 132, 220, 352, 372, 400, 440, 640
};
static const int16_t g_tok_adjust_y[] = {
    0, 12, 40, 60, 88, 100, 102, 140, 142, 180, 182, 220, 222,
    360, 414, 427
};
static const int16_t g_tok_progress_x[] = {
    136, 374, 436, 512, 536, 640
};
static const int16_t g_tok_progress_y[] = {
    43, 60, 88, 110, 114, 150, 174, 220, 276, 426
};

static int core_snap_edge(int32_t v, const int16_t *toks, uint32_t n,
                          int32_t *out)
{
    uint32_t i;
    int found = 0;
    int32_t best = v;
    int32_t best_d = 0x7FFFFFFF;
    for (i = 0u; i < n; ++i) {
        int32_t d = v - (int32_t)toks[i];
        if (d < 0) {
            d = -d;
        }
        if (d < best_d) {
            best_d = d;
            best = (int32_t)toks[i];
        }
    }
    if (best_d <= (int32_t)PAGE_HOST_POLICY_SNAP_TOL_PX) {
        found = 1;
    }
    if (found) {
        *out = best;
    }
    return found;
}

/* Snap a rect to the archetype token grid within host policy tolerance.
 * Returns 1 and writes the snapped rect on success. */
static int core_snap_rect(uint32_t archetype, const page_rect_t *in,
                          page_rect_t *out)
{
    const int16_t *tx;
    const int16_t *ty;
    uint32_t nx;
    uint32_t ny;
    int32_t x0;
    int32_t x1;
    int32_t y0;
    int32_t y1;
    switch (archetype) {
    case PAGE_ARCHETYPE_MODAL_DIALOG:
        tx = g_tok_modal_x; nx = (uint32_t)(sizeof(g_tok_modal_x) / sizeof(g_tok_modal_x[0]));
        ty = g_tok_modal_y; ny = (uint32_t)(sizeof(g_tok_modal_y) / sizeof(g_tok_modal_y[0]));
        break;
    case PAGE_ARCHETYPE_ADJUST_FULLSCREEN:
        tx = g_tok_adjust_x; nx = (uint32_t)(sizeof(g_tok_adjust_x) / sizeof(g_tok_adjust_x[0]));
        ty = g_tok_adjust_y; ny = (uint32_t)(sizeof(g_tok_adjust_y) / sizeof(g_tok_adjust_y[0]));
        break;
    case PAGE_ARCHETYPE_PROGRESS_RESULT:
        tx = g_tok_progress_x; nx = (uint32_t)(sizeof(g_tok_progress_x) / sizeof(g_tok_progress_x[0]));
        ty = g_tok_progress_y; ny = (uint32_t)(sizeof(g_tok_progress_y) / sizeof(g_tok_progress_y[0]));
        break;
    default:
        tx = g_tok_std_x; nx = (uint32_t)(sizeof(g_tok_std_x) / sizeof(g_tok_std_x[0]));
        ty = g_tok_std_y; ny = (uint32_t)(sizeof(g_tok_std_y) / sizeof(g_tok_std_y[0]));
        break;
    }
    if (in->w == 0u || in->h == 0u) {
        return 0;
    }
    if (!core_snap_edge((int32_t)in->x, tx, nx, &x0) ||
        !core_snap_edge((int32_t)in->x + (int32_t)in->w, tx, nx, &x1) ||
        !core_snap_edge((int32_t)in->y, ty, ny, &y0) ||
        !core_snap_edge((int32_t)in->y + (int32_t)in->h, ty, ny, &y1)) {
        return 0;
    }
    if (x1 <= x0 || y1 <= y0) {
        return 0;
    }
    out->x = (int16_t)x0;
    out->y = (int16_t)y0;
    out->w = (uint16_t)(x1 - x0);
    out->h = (uint16_t)(y1 - y0);
    return 1;
}

static int core_strict_domain(const page_rect_t *r, uint32_t archetype)
{
    switch (archetype) {
    case PAGE_ARCHETYPE_ADJUST_FULLSCREEN:
        return core_rect_in_domain(r, (int32_t)PAGE_ABI_ADJUST_X,
                                   (int32_t)PAGE_ABI_ADJUST_Y,
                                   (int32_t)PAGE_ABI_ADJUST_W,
                                   (int32_t)PAGE_ABI_ADJUST_H);
    case PAGE_ARCHETYPE_STANDARD_LIST_GRID:
    case PAGE_ARCHETYPE_PROGRESS_RESULT:
        return core_rect_in_domain(r, (int32_t)PAGE_ABI_CONTENT_X,
                                   (int32_t)PAGE_ABI_CONTENT_Y,
                                   (int32_t)PAGE_ABI_CONTENT_W,
                                   (int32_t)PAGE_ABI_CONTENT_H);
    default:
        return 0;
    }
}

static int32_t core_backend_final_check(page_core_t *core,
                                        const page_rect_t *rect,
                                        uint32_t kind)
{
    if (core->backend == (const page_render_backend_t *)0 ||
        core->backend->final_check == 0) {
        return PAGE_RC_OK;
    }
    return core->backend->final_check(core->backend->ctx, rect, kind);
}

static int32_t core_strict_emit_panel(page_core_t *core,
                                      const page_draw_panel_t *cmd)
{
    int32_t rc;
    if (core->backend == (const page_render_backend_t *)0 ||
        core->backend->draw_panel == 0) {
        core->backend_error = 1u;
        return PAGE_RC_ERR_UNSUPPORTED;
    }
    core->frame_draw_ops++;
    rc = core->backend->draw_panel(core->backend->ctx, cmd);
    if (rc != PAGE_RC_OK) {
        core->backend_error = 1u;
        return PAGE_RC_ERR_IO;
    }
    return PAGE_RC_OK;
}

static int32_t core_strict_emit_selection(page_core_t *core,
                                          const page_draw_selection_t *cmd)
{
    int32_t rc;
    if (core->backend == (const page_render_backend_t *)0 ||
        core->backend->draw_selection == 0) {
        core->backend_error = 1u;
        return PAGE_RC_ERR_UNSUPPORTED;
    }
    core->frame_draw_ops++;
    rc = core->backend->draw_selection(core->backend->ctx, cmd);
    if (rc != PAGE_RC_OK) {
        core->backend_error = 1u;
        return PAGE_RC_ERR_IO;
    }
    return PAGE_RC_OK;
}

static int32_t core_strict_emit_text(page_core_t *core,
                                     const page_draw_text_t *cmd,
                                     uint32_t len)
{
    int32_t rc;
    if (core->backend == (const page_render_backend_t *)0 ||
        core->backend->draw_text == 0) {
        core->backend_error = 1u;
        return PAGE_RC_ERR_UNSUPPORTED;
    }
    core->frame_draw_ops++;
    core->frame_text_bytes += len;
    rc = core->backend->draw_text(core->backend->ctx, cmd);
    if (rc != PAGE_RC_OK) {
        core->backend_error = 1u;
        return PAGE_RC_ERR_IO;
    }
    return PAGE_RC_OK;
}

static uint32_t core_text_budget(uint16_t style, uint32_t archetype)
{
    switch (style) {
    case PAGE_TEXT_DIALOG_TITLE:
        return PAGE_HOST_POLICY_TEXT_BUDGET_DIALOG;
    case PAGE_TEXT_TITLE:
        return (archetype == PAGE_ARCHETYPE_ADJUST_FULLSCREEN)
                   ? PAGE_HOST_POLICY_TEXT_BUDGET_ADJUST
                   : PAGE_HOST_POLICY_TEXT_BUDGET_TITLE;
    case PAGE_TEXT_LABEL:
        return (archetype == PAGE_ARCHETYPE_ADJUST_FULLSCREEN)
                   ? PAGE_HOST_POLICY_TEXT_BUDGET_ADJUST
                   : PAGE_HOST_POLICY_TEXT_BUDGET_LABEL;
    case PAGE_TEXT_VALUE:
        return (archetype == PAGE_ARCHETYPE_ADJUST_FULLSCREEN)
                   ? PAGE_HOST_POLICY_TEXT_BUDGET_ADJUST
                   : PAGE_HOST_POLICY_TEXT_BUDGET_VALUE;
    case PAGE_TEXT_HINT:
        return PAGE_HOST_POLICY_TEXT_BUDGET_HINT;
    default:
        return 0u;
    }
}

static uint32_t core_entry_archetype(const page_core_t *core)
{
    if (core->depth == 0u || core->service_entry == (const page_validated_entry_t *)0) {
        return (uint32_t)PAGE_ARCHETYPE_STANDARD_LIST_GRID;
    }
    return core->service_entry->archetype;
}

/* ---- strict raw page_gfx.panel ------------------------------------------ */

static int32_t core_gfx_panel(void *handle, const page_draw_panel_t *cmd)
{
    page_core_t *core = (page_core_t *)handle;
    uint32_t archetype;
    page_rect_t snapped;
    page_draw_panel_t out;
    int32_t rc;

    if (core == (page_core_t *)0 || cmd == (const page_draw_panel_t *)0) {
        return PAGE_RC_ERR_ARG;
    }
    if (core->in_custom_render == 0u) {
        return PAGE_RC_ERR_STATE;
    }
    if (core->render_strict == 0u) {
        return page_legacy_gfx_panel(handle, cmd);
    }
    if (cmd->reserved != 0u || cmd->flags != 0u) {
        core_log_msg(core, PAGE_LOG_ERROR, "panel:rejected:arg");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_ARG;
    }
    if (cmd->style == PAGE_PANEL_ROW ||
        cmd->style == PAGE_PANEL_OPTION_ROW ||
        cmd->style == PAGE_PANEL_RADIO) {
        core_log_msg(core, PAGE_LOG_ERROR, "panel:rejected:use_submit_row");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_USE_SUBMIT_ROW;
    }
    if (cmd->style == PAGE_PANEL_TOGGLE_TRACK) {
        core_log_msg(core, PAGE_LOG_ERROR, "panel:rejected:legacy_style_only");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_LEGACY_STYLE_ONLY;
    }
    switch (cmd->style) {
    case PAGE_PANEL_BODY:
        if (cmd->state != 0u) {
            core_log_msg(core, PAGE_LOG_ERROR, "panel:rejected:arg");
            core->frame.failed = 1u;
            return PAGE_RC_ERR_ARG;
        }
        break;
    case PAGE_PANEL_OPTION_BOX:
    case PAGE_PANEL_BUTTON:
    case PAGE_PANEL_TRIANGLE:
        if (cmd->state > 1u) {
            core_log_msg(core, PAGE_LOG_ERROR, "panel:rejected:arg");
            core->frame.failed = 1u;
            return PAGE_RC_ERR_ARG;
        }
        break;
    case PAGE_PANEL_PROGRESS:
        if (cmd->state > 1000u) {
            core_log_msg(core, PAGE_LOG_ERROR, "panel:rejected:arg");
            core->frame.failed = 1u;
            return PAGE_RC_ERR_ARG;
        }
        break;
    case PAGE_PANEL_TICK_MARK:
        if ((cmd->state & ~1u) != 0u) {
            core_log_msg(core, PAGE_LOG_ERROR, "panel:rejected:arg");
            core->frame.failed = 1u;
            return PAGE_RC_ERR_ARG;
        }
        break;
    case PAGE_PANEL_FOOTER:
        core_log_msg(core, PAGE_LOG_ERROR, "panel:rejected:draw_region");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_DRAW_REGION;
    default:
        core_log_msg(core, PAGE_LOG_ERROR, "panel:rejected:arg");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_ARG;
    }
    archetype = core_entry_archetype(core);
    if (archetype == PAGE_ARCHETYPE_MODAL_DIALOG) {
        core_log_msg(core, PAGE_LOG_ERROR, "panel:rejected:draw_region");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_DRAW_REGION;
    }
    if (!core_strict_domain(&cmd->rect, archetype)) {
        core_log_msg(core, PAGE_LOG_ERROR, "panel:rejected:draw_region");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_DRAW_REGION;
    }
    if (archetype == PAGE_ARCHETYPE_STANDARD_LIST_GRID &&
        core_rect_hits_chevron(&cmd->rect)) {
        core_log_msg(core, PAGE_LOG_ERROR, "panel:rejected:draw_region");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_DRAW_REGION;
    }
    if (!core_snap_rect(archetype, &cmd->rect, &snapped)) {
        core_log_msg(core, PAGE_LOG_ERROR, "panel:rejected:draw_region");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_DRAW_REGION;
    }
    if (core_backend_final_check(core, &snapped, 1u) != PAGE_RC_OK) {
        core_log_msg(core, PAGE_LOG_ERROR, "panel:rejected:draw_region");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_DRAW_REGION;
    }
    if (core->frame_draw_ops >= PAGE_ABI_DRAW_BUDGET_OPS) {
        core->frame_budget_exceeded = 1u;
        core->frame.failed = 1u;
        core_log_msg(core, PAGE_LOG_ERROR, "panel:rejected:budget");
        return PAGE_RC_ERR_BUDGET;
    }
    out = *cmd;
    out.rect = snapped;
    rc = core_strict_emit_panel(core, &out);
    if (rc != PAGE_RC_OK) {
        core->frame.failed = 1u;
    }
    return rc;
}

/* ---- strict raw page_gfx.selection -------------------------------------- */

static int32_t core_gfx_selection(void *handle,
                                  const page_draw_selection_t *cmd)
{
    page_core_t *core = (page_core_t *)handle;
    uint32_t archetype;
    page_rect_t snapped;
    page_draw_selection_t out;
    int32_t rc;

    if (core == (page_core_t *)0 ||
        cmd == (const page_draw_selection_t *)0) {
        return PAGE_RC_ERR_ARG;
    }
    if (core->in_custom_render == 0u) {
        return PAGE_RC_ERR_STATE;
    }
    if (core->render_strict == 0u) {
        return page_legacy_gfx_selection(handle, cmd);
    }
    if (cmd->reserved != 0u || cmd->flags != 0u ||
        cmd->style != PAGE_SELECTION_FOCUS || cmd->state > 1u) {
        core_log_msg(core, PAGE_LOG_ERROR, "selection:rejected:arg");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_ARG;
    }
    if (core->frame.focus_used != 0u) {
        core_log_msg(core, PAGE_LOG_ERROR, "selection:rejected:state");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_STATE;
    }
    archetype = core_entry_archetype(core);
    if (archetype == PAGE_ARCHETYPE_MODAL_DIALOG) {
        core_log_msg(core, PAGE_LOG_ERROR, "selection:rejected:draw_region");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_DRAW_REGION;
    }
    if (!core_strict_domain(&cmd->rect, archetype)) {
        core_log_msg(core, PAGE_LOG_ERROR, "selection:rejected:draw_region");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_DRAW_REGION;
    }
    if (archetype == PAGE_ARCHETYPE_STANDARD_LIST_GRID) {
        if (core_rect_hits_chevron(&cmd->rect)) {
            core_log_msg(core, PAGE_LOG_ERROR, "selection:rejected:draw_region");
            core->frame.failed = 1u;
            return PAGE_RC_ERR_DRAW_REGION;
        }
        if (core_rect_hits_list_rows(&cmd->rect)) {
            core_log_msg(core, PAGE_LOG_ERROR, "selection:rejected:use_submit_row");
            core->frame.failed = 1u;
            return PAGE_RC_ERR_USE_SUBMIT_ROW;
        }
    }
    if (!core_snap_rect(archetype, &cmd->rect, &snapped)) {
        core_log_msg(core, PAGE_LOG_ERROR, "selection:rejected:draw_region");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_DRAW_REGION;
    }
    if (core_backend_final_check(core, &snapped, 2u) != PAGE_RC_OK) {
        core_log_msg(core, PAGE_LOG_ERROR, "selection:rejected:draw_region");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_DRAW_REGION;
    }
    if (core->frame_draw_ops >= PAGE_ABI_DRAW_BUDGET_OPS) {
        core->frame_budget_exceeded = 1u;
        core->frame.failed = 1u;
        core_log_msg(core, PAGE_LOG_ERROR, "selection:rejected:budget");
        return PAGE_RC_ERR_BUDGET;
    }
    core->frame.focus_used = 1u;
    out = *cmd;
    out.rect = snapped;
    rc = core_strict_emit_selection(core, &out);
    if (rc != PAGE_RC_OK) {
        core->frame.failed = 1u;
    }
    return rc;
}

/* ---- strict raw page_gfx.text ------------------------------------------- */

static int32_t core_gfx_text(void *handle, const page_draw_text_t *cmd)
{
    page_core_t *core = (page_core_t *)handle;
    uint32_t archetype;
    uint32_t style;
    uint32_t budget;
    uint32_t width;
    uint32_t len;
    uint32_t bytes;
    page_rect_t snapped;
    page_draw_text_t out;
    int32_t rc;

    if (core == (page_core_t *)0 || cmd == (const page_draw_text_t *)0 ||
        cmd->utf8 == (const char *)0) {
        return PAGE_RC_ERR_ARG;
    }
    if (core->in_custom_render == 0u) {
        return PAGE_RC_ERR_STATE;
    }
    if (core->render_strict == 0u) {
        return page_legacy_gfx_text(handle, cmd);
    }
    if (cmd->reserved != 0u ||
        (cmd->flags & ~((uint32_t)(PAGE_TEXT_FLAG_DISABLED |
                                   PAGE_TEXT_FLAG_ALIGN_RIGHT))) != 0u) {
        core_log_msg(core, PAGE_LOG_ERROR, "text:rejected:arg");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_ARG;
    }
    if (cmd->style < PAGE_TEXT_TITLE || cmd->style > PAGE_TEXT_DIALOG_TITLE) {
        core_log_msg(core, PAGE_LOG_ERROR, "text:rejected:arg");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_ARG;
    }
    if (!core_utf8_valid(cmd->utf8)) {
        core_log_msg(core, PAGE_LOG_ERROR, "text:rejected:arg");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_ARG;
    }
    archetype = core_entry_archetype(core);
    style = cmd->style;
    if (archetype == PAGE_ARCHETYPE_MODAL_DIALOG) {
        /* MODAL_DIALOG: only the unique DIALOG_TITLE slot is page-writable. */
        if (style != PAGE_TEXT_DIALOG_TITLE) {
            core_log_msg(core, PAGE_LOG_ERROR, "text:rejected:draw_region");
            core->frame.failed = 1u;
            return PAGE_RC_ERR_DRAW_REGION;
        }
        if ((int32_t)cmd->rect.x < (int32_t)PAGE_ABI_DIALOG_TITLE_X - (int32_t)PAGE_HOST_POLICY_SNAP_TOL_PX ||
            (int32_t)cmd->rect.x > (int32_t)PAGE_ABI_DIALOG_TITLE_X + (int32_t)PAGE_HOST_POLICY_SNAP_TOL_PX ||
            (int32_t)cmd->rect.y < (int32_t)PAGE_ABI_DIALOG_TITLE_Y - (int32_t)PAGE_HOST_POLICY_SNAP_TOL_PX ||
            (int32_t)cmd->rect.y > (int32_t)PAGE_ABI_DIALOG_TITLE_Y + (int32_t)PAGE_HOST_POLICY_SNAP_TOL_PX ||
            (int32_t)cmd->rect.w < (int32_t)PAGE_ABI_DIALOG_TITLE_W - (int32_t)PAGE_HOST_POLICY_SNAP_TOL_PX ||
            (int32_t)cmd->rect.w > (int32_t)PAGE_ABI_DIALOG_TITLE_W + (int32_t)PAGE_HOST_POLICY_SNAP_TOL_PX ||
            (int32_t)cmd->rect.h < (int32_t)PAGE_ABI_DIALOG_TITLE_H - (int32_t)PAGE_HOST_POLICY_SNAP_TOL_PX ||
            (int32_t)cmd->rect.h > (int32_t)PAGE_ABI_DIALOG_TITLE_H + (int32_t)PAGE_HOST_POLICY_SNAP_TOL_PX) {
            core_log_msg(core, PAGE_LOG_ERROR, "text:rejected:draw_region");
            core->frame.failed = 1u;
            return PAGE_RC_ERR_DRAW_REGION;
        }
        snapped.x = (int16_t)PAGE_ABI_DIALOG_TITLE_X;
        snapped.y = (int16_t)PAGE_ABI_DIALOG_TITLE_Y;
        snapped.w = (uint16_t)PAGE_ABI_DIALOG_TITLE_W;
        snapped.h = (uint16_t)PAGE_ABI_DIALOG_TITLE_H;
    } else {
        if (style == PAGE_TEXT_DIALOG_TITLE) {
            core_log_msg(core, PAGE_LOG_ERROR, "text:rejected:draw_region");
            core->frame.failed = 1u;
            return PAGE_RC_ERR_DRAW_REGION;
        }
        if (!core_strict_domain(&cmd->rect, archetype)) {
            core_log_msg(core, PAGE_LOG_ERROR, "text:rejected:draw_region");
            core->frame.failed = 1u;
            return PAGE_RC_ERR_DRAW_REGION;
        }
        if (archetype == PAGE_ARCHETYPE_STANDARD_LIST_GRID) {
            if (core_rect_hits_chevron(&cmd->rect)) {
                core_log_msg(core, PAGE_LOG_ERROR, "text:rejected:draw_region");
                core->frame.failed = 1u;
                return PAGE_RC_ERR_DRAW_REGION;
            }
            if (core_rect_hits_list_rows(&cmd->rect)) {
                core_log_msg(core, PAGE_LOG_ERROR,
                             "text:rejected:use_submit_row");
                core->frame.failed = 1u;
                return PAGE_RC_ERR_USE_SUBMIT_ROW;
            }
        }
        if (!core_snap_rect(archetype, &cmd->rect, &snapped)) {
            core_log_msg(core, PAGE_LOG_ERROR, "text:rejected:draw_region");
            core->frame.failed = 1u;
            return PAGE_RC_ERR_DRAW_REGION;
        }
    }
    if (core_backend_final_check(core, &snapped, 3u) != PAGE_RC_OK) {
        core_log_msg(core, PAGE_LOG_ERROR, "text:rejected:draw_region");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_DRAW_REGION;
    }
    budget = core_text_budget((uint16_t)style, archetype);
    width = core_measure_text(core, (uint16_t)style, cmd->utf8);
    if (budget == 0u || width > budget) {
        core_log_msg(core, PAGE_LOG_ERROR, "text:rejected:text_too_long");
        core->frame.failed = 1u;
        return PAGE_RC_ERR_TEXT_TOO_LONG;
    }
    if (core->frame_draw_ops >= PAGE_ABI_DRAW_BUDGET_OPS) {
        core->frame_budget_exceeded = 1u;
        core->frame.failed = 1u;
        core_log_msg(core, PAGE_LOG_ERROR, "text:rejected:budget");
        return PAGE_RC_ERR_BUDGET;
    }
    len = core_strlen_bounded(cmd->utf8, PAGE_ABI_DRAW_BUDGET_TEXT_BYTES + 1u);
    bytes = (core->frame_text_bytes > PAGE_ABI_DRAW_BUDGET_TEXT_BYTES)
                ? (PAGE_ABI_DRAW_BUDGET_TEXT_BYTES + 1u)
                : (core->frame_text_bytes + len);
    if (len > PAGE_ABI_DRAW_BUDGET_TEXT_BYTES ||
        bytes > PAGE_ABI_DRAW_BUDGET_TEXT_BYTES) {
        core->frame_budget_exceeded = 1u;
        core->frame.failed = 1u;
        core_log_msg(core, PAGE_LOG_ERROR, "text:rejected:budget");
        return PAGE_RC_ERR_BUDGET;
    }
    out = *cmd;
    out.rect = snapped;
    rc = core_strict_emit_text(core, &out, len);
    if (rc != PAGE_RC_OK) {
        core->frame.failed = 1u;
    }
    return rc;
}

/* ---- strict semantic row submission (submit_row) ------------------------ */

static page_core_t *core_from_instance(page_instance_t *self)
{
    page_core_t *core;
    uint32_t i;
    uint32_t limit;
    if (self == (page_instance_t *)0 ||
        self->services == (const page_services_t *)0) {
        return (page_core_t *)0;
    }
    core = (page_core_t *)((char *)self->services -
                           offsetof(page_core_t, services));
    /* Accept the live top instance and also the entry being initialized or
     * entered (core->depth not yet incremented for those). The frame guard
     * in core_ui_submit_row turns those cases into ERR_OUT_OF_FRAME. */
    limit = (core->depth < PAGE_ABI_MAX_STACK_DEPTH) ? core->depth : 0u;
    if (core->depth >= PAGE_ABI_MAX_STACK_DEPTH) {
        return (page_core_t *)0;
    }
    for (i = 0u; i <= limit; ++i) {
        if (self == &core->stack[i].instance) {
            return core;
        }
    }
    return (page_core_t *)0;
}

static int32_t core_submit_row_emit_list(page_core_t *core,
                                         const page_ui_row_t *row,
                                         uint32_t slot, uint32_t flags,
                                         uint32_t label_px, uint32_t value_px)
{
    page_draw_panel_t panel;
    page_draw_text_t text;
    int32_t rc;
    int disabled = (flags & PAGE_UI_ROW_FLAG_DISABLED) != 0u;
    int has_value = (row->value != (const char *)0 && row->value[0] != '\0');

    (void)label_px;
    (void)value_px;
    core_zero(&panel, (uint32_t)sizeof(panel));
    panel.rect.x = (int16_t)PAGE_ABI_CONTENT_X;
    panel.rect.y = (int16_t)(PAGE_ABI_CONTENT_Y +
                             slot * PAGE_ABI_LIST_ROW_H);
    panel.rect.w = (uint16_t)PAGE_ABI_CONTENT_W;
    panel.rect.h = (uint16_t)PAGE_ABI_LIST_ROW_H;
    panel.style = (uint16_t)PAGE_PANEL_ROW;
    panel.state = (uint16_t)(((flags & PAGE_UI_ROW_FLAG_FOCUSED) ? 1u : 0u) |
                             (disabled ? 2u : 0u));
    panel.flags = (uint16_t)(PAGE_PANEL_FLAG_HOST_ROW |
                             ((flags & PAGE_UI_ROW_FLAG_ARROW)
                                  ? PAGE_PANEL_FLAG_ROW_ARROW
                                  : 0u));
    rc = core_strict_emit_panel(core, &panel);
    if (rc != PAGE_RC_OK) {
        return rc;
    }

    core_zero(&text, (uint32_t)sizeof(text));
    text.rect.x = (int16_t)(PAGE_ABI_CONTENT_X + 16);
    text.rect.y = (int16_t)(PAGE_ABI_CONTENT_Y + slot * PAGE_ABI_LIST_ROW_H + 14);
    text.rect.w = (uint16_t)PAGE_HOST_POLICY_ROW_INNER_W;
    text.rect.h = 24u;
    text.style = (uint16_t)PAGE_TEXT_LABEL;
    text.flags = disabled ? (uint16_t)PAGE_TEXT_FLAG_DISABLED : 0u;
    text.utf8 = row->label;
    rc = core_strict_emit_text(core, &text,
                               core_strlen_bounded(row->label, 65535u));
    if (rc != PAGE_RC_OK) {
        return rc;
    }

    if (has_value) {
        core_zero(&text, (uint32_t)sizeof(text));
        text.rect.x = (int16_t)(PAGE_ABI_CONTENT_X + PAGE_ABI_CONTENT_W - 8 - 132);
        text.rect.y = (int16_t)(PAGE_ABI_CONTENT_Y + slot * PAGE_ABI_LIST_ROW_H + 14);
        text.rect.w = 132u;
        text.rect.h = 24u;
        text.style = (uint16_t)PAGE_TEXT_VALUE;
        text.flags = (uint16_t)((disabled ? PAGE_TEXT_FLAG_DISABLED : 0u) |
                                PAGE_TEXT_FLAG_ALIGN_RIGHT);
        text.utf8 = row->value;
        rc = core_strict_emit_text(core, &text,
                                   core_strlen_bounded(row->value, 65535u));
        if (rc != PAGE_RC_OK) {
            return rc;
        }
    }
    return PAGE_RC_OK;
}

static int32_t core_submit_row_emit_option(page_core_t *core,
                                           const page_ui_row_t *row,
                                           uint32_t slot, uint32_t flags,
                                           uint32_t label_px, uint32_t value_px)
{
    page_draw_panel_t panel;
    page_draw_text_t text;
    int32_t rc;
    int disabled = (flags & PAGE_UI_ROW_FLAG_DISABLED) != 0u;
    int checked = (flags & PAGE_UI_ROW_FLAG_CHECKED) != 0u;
    int has_value = (row->value != (const char *)0 && row->value[0] != '\0');
    int16_t row_y = (int16_t)(PAGE_ABI_OPTION_Y0 +
                              slot * PAGE_HOST_POLICY_OPTION_PITCH);

    (void)label_px;
    (void)value_px;
    core_zero(&panel, (uint32_t)sizeof(panel));
    panel.rect.x = (int16_t)PAGE_ABI_OPTION_X;
    panel.rect.y = row_y;
    panel.rect.w = (uint16_t)PAGE_ABI_OPTION_W;
    panel.rect.h = (uint16_t)PAGE_ABI_OPTION_H;
    panel.style = (uint16_t)PAGE_PANEL_OPTION_ROW;
    panel.state = (uint16_t)(((flags & PAGE_UI_ROW_FLAG_FOCUSED) ? 1u : 0u) |
                             (disabled ? 2u : 0u));
    panel.flags = 0u;
    rc = core_strict_emit_panel(core, &panel);
    if (rc != PAGE_RC_OK) {
        return rc;
    }

    core_zero(&panel, (uint32_t)sizeof(panel));
    panel.rect.x = (int16_t)PAGE_ABI_RADIO_X;
    panel.rect.y = (int16_t)(row_y + (int16_t)PAGE_ABI_RADIO_Y_OFFSET);
    panel.rect.w = (uint16_t)PAGE_ABI_RADIO_W;
    panel.rect.h = (uint16_t)PAGE_ABI_RADIO_H;
    panel.style = (uint16_t)PAGE_PANEL_RADIO;
    panel.state = checked ? 1u : 0u;
    panel.flags = 0u;
    rc = core_strict_emit_panel(core, &panel);
    if (rc != PAGE_RC_OK) {
        return rc;
    }

    core_zero(&text, (uint32_t)sizeof(text));
    text.rect.x = (int16_t)(PAGE_ABI_OPTION_X + PAGE_HOST_POLICY_OPTION_RADIO_SLOT_W);
    text.rect.y = (int16_t)(row_y + 12);
    text.rect.w = (uint16_t)PAGE_HOST_POLICY_OPTION_TEXT_W;
    text.rect.h = 24u;
    text.style = (uint16_t)PAGE_TEXT_LABEL;
    text.flags = disabled ? (uint16_t)PAGE_TEXT_FLAG_DISABLED : 0u;
    text.utf8 = row->label;
    rc = core_strict_emit_text(core, &text,
                               core_strlen_bounded(row->label, 65535u));
    if (rc != PAGE_RC_OK) {
        return rc;
    }
    if (has_value) {
        core_zero(&text, (uint32_t)sizeof(text));
        text.rect.x = (int16_t)(PAGE_ABI_OPTION_X + PAGE_ABI_OPTION_W - 8 - 120);
        text.rect.y = (int16_t)(row_y + 12);
        text.rect.w = 120u;
        text.rect.h = 24u;
        text.style = (uint16_t)PAGE_TEXT_VALUE;
        text.flags = (uint16_t)((disabled ? PAGE_TEXT_FLAG_DISABLED : 0u) |
                                PAGE_TEXT_FLAG_ALIGN_RIGHT);
        text.utf8 = row->value;
        rc = core_strict_emit_text(core, &text,
                                   core_strlen_bounded(row->value, 65535u));
        if (rc != PAGE_RC_OK) {
            return rc;
        }
    }
    return PAGE_RC_OK;
}

static int32_t core_ui_submit_row(page_instance_t *self,
                                  const page_ui_row_t *row)
{
    page_core_t *core;
    const page_validated_entry_t *validated;
    page_frame_ctx_t *frame;
    uint32_t style;
    uint32_t flags;
    uint32_t slot;
    uint32_t slot_bit;
    uint32_t which_mask;
    uint32_t avail;
    uint32_t label_px;
    uint32_t value_px;
    uint32_t total_px;
    uint32_t n_ops;
    uint32_t text_bytes;
    uint32_t archetype;
    int has_value;
    int arrow;
    int disabled;
    int has_focus;
    int32_t rc;

    if (self == (page_instance_t *)0 || row == (const page_ui_row_t *)0) {
        return PAGE_RC_ERR_ARG;
    }
    core = core_from_instance(self);
    if (core == (page_core_t *)0) {
        return PAGE_RC_ERR_ARG;
    }
    if (core->ui_service.struct_size != PAGE_ABI_UI_SERVICE_SIZE_V1_1) {
        core_log_msg(core, PAGE_LOG_ERROR, "submit_row:rejected:abi_size");
        return PAGE_RC_ERR_ABI_SIZE;
    }
    if (core->in_render == 0u || core->render_strict == 0u ||
        core->in_custom_render == 0u || core->in_action != 0u ||
        core->in_event != 0u) {
        core_log_msg(core, PAGE_LOG_ERROR, "submit_row:rejected:out_of_frame");
        return PAGE_RC_ERR_OUT_OF_FRAME;
    }
    if (row->struct_size != PAGE_ABI_UI_ROW_SIZE_V1_1) {
        core_log_msg(core, PAGE_LOG_ERROR, "submit_row:rejected:abi_size");
        return PAGE_RC_ERR_ABI_SIZE;
    }
    frame = &core->frame;
    validated = core->stack[core->depth - 1u].validated;
    archetype = validated->archetype;

    if (row->reserved != 0u) {
        core_log_msg(core, PAGE_LOG_ERROR, "submit_row:rejected:arg");
        frame->failed = 1u;
        return PAGE_RC_ERR_ARG;
    }
    style = row->style;
    flags = row->flags;
    if (style == PAGE_UI_ROW_STYLE_LIST) {
        if (archetype != (uint32_t)PAGE_ARCHETYPE_STANDARD_LIST_GRID ||
            (flags & ~((uint32_t)(PAGE_UI_ROW_FLAG_FOCUSED |
                                  PAGE_UI_ROW_FLAG_DISABLED |
                                  PAGE_UI_ROW_FLAG_ARROW))) != 0u) {
            core_log_msg(core, PAGE_LOG_ERROR, "submit_row:rejected:arg");
            frame->failed = 1u;
            return PAGE_RC_ERR_ARG;
        }
        if (row->slot_index >= PAGE_ABI_LIST_VISIBLE_ROWS) {
            core_log_msg(core, PAGE_LOG_ERROR, "submit_row:rejected:arg");
            frame->failed = 1u;
            return PAGE_RC_ERR_ARG;
        }
        which_mask = 1u;
        avail = PAGE_HOST_POLICY_ROW_INNER_W;
        slot = row->slot_index;
        arrow = (flags & PAGE_UI_ROW_FLAG_ARROW) != 0u;
    } else if (style == PAGE_UI_ROW_STYLE_OPTION) {
        if (archetype != (uint32_t)PAGE_ARCHETYPE_MODAL_DIALOG ||
            (flags & ~((uint32_t)(PAGE_UI_ROW_FLAG_FOCUSED |
                                  PAGE_UI_ROW_FLAG_DISABLED |
                                  PAGE_UI_ROW_FLAG_CHECKED))) != 0u) {
            core_log_msg(core, PAGE_LOG_ERROR, "submit_row:rejected:arg");
            frame->failed = 1u;
            return PAGE_RC_ERR_ARG;
        }
        if (row->slot_index >= PAGE_HOST_POLICY_OPTION_ROWS_MAX) {
            core_log_msg(core, PAGE_LOG_ERROR, "submit_row:rejected:arg");
            frame->failed = 1u;
            return PAGE_RC_ERR_ARG;
        }
        which_mask = 2u;
        avail = PAGE_HOST_POLICY_OPTION_TEXT_W;
        slot = row->slot_index;
        arrow = 0;
    } else {
        core_log_msg(core, PAGE_LOG_ERROR, "submit_row:rejected:arg");
        frame->failed = 1u;
        return PAGE_RC_ERR_ARG;
    }

    slot_bit = 1u << slot;
    if (which_mask == 1u) {
        if ((frame->slot_mask_list & slot_bit) != 0u) {
            core_log_msg(core, PAGE_LOG_ERROR, "submit_row:rejected:arg");
            frame->failed = 1u;
            return PAGE_RC_ERR_ARG;
        }
    } else {
        if ((frame->slot_mask_option & slot_bit) != 0u) {
            core_log_msg(core, PAGE_LOG_ERROR, "submit_row:rejected:arg");
            frame->failed = 1u;
            return PAGE_RC_ERR_ARG;
        }
    }

    if (row->label == (const char *)0 || row->label[0] == '\0' ||
        !core_utf8_valid(row->label)) {
        core_log_msg(core, PAGE_LOG_ERROR, "submit_row:rejected:arg");
        frame->failed = 1u;
        return PAGE_RC_ERR_ARG;
    }
    has_value = (row->value != (const char *)0 && row->value[0] != '\0');
    if (has_value && !core_utf8_valid(row->value)) {
        core_log_msg(core, PAGE_LOG_ERROR, "submit_row:rejected:arg");
        frame->failed = 1u;
        return PAGE_RC_ERR_ARG;
    }
    disabled = (flags & PAGE_UI_ROW_FLAG_DISABLED) != 0u;
    has_focus = (flags & PAGE_UI_ROW_FLAG_FOCUSED) != 0u;

    if (has_focus && frame->focus_used != 0u) {
        core_log_msg(core, PAGE_LOG_ERROR, "submit_row:rejected:state");
        frame->failed = 1u;
        return PAGE_RC_ERR_STATE;
    }

    label_px = core_measure_text(core, (uint16_t)PAGE_TEXT_LABEL, row->label);
    value_px = has_value
                   ? core_measure_text(core, (uint16_t)PAGE_TEXT_VALUE,
                                       row->value)
                   : 0u;
    total_px = label_px + PAGE_HOST_POLICY_ROW_GAP_MIN_PX;
    if (has_value) {
        total_px += value_px;
    }
    if (arrow) {
        total_px += 18u + PAGE_HOST_POLICY_ROW_GAP_MIN_PX;
    }
    if (total_px > avail) {
        core_log_msg(core, PAGE_LOG_ERROR, "submit_row:rejected:text_too_long");
        frame->failed = 1u;
        return PAGE_RC_ERR_TEXT_TOO_LONG;
    }

    n_ops = (style == PAGE_UI_ROW_STYLE_LIST) ? 2u : 3u;
    if (has_value) {
        n_ops++;
    }
    text_bytes = core_strlen_bounded(row->label, 65535u) +
                 (has_value ? core_strlen_bounded(row->value, 65535u) : 0u);
    if (core->frame_draw_ops + n_ops > PAGE_ABI_DRAW_BUDGET_OPS ||
        core->frame_text_bytes + text_bytes > PAGE_ABI_DRAW_BUDGET_TEXT_BYTES) {
        core->frame_budget_exceeded = 1u;
        frame->failed = 1u;
        core_log_msg(core, PAGE_LOG_ERROR, "submit_row:rejected:budget");
        return PAGE_RC_ERR_BUDGET;
    }

    /* Commit frame state only after every check passed. */
    if (which_mask == 1u) {
        frame->slot_mask_list |= slot_bit;
    } else {
        frame->slot_mask_option |= slot_bit;
    }
    if (has_focus) {
        frame->focus_used = 1u;
    }
    (void)disabled;
    if (style == PAGE_UI_ROW_STYLE_LIST) {
        rc = core_submit_row_emit_list(core, row, slot, flags, label_px,
                                       value_px);
    } else {
        rc = core_submit_row_emit_option(core, row, slot, flags, label_px,
                                         value_px);
    }
    if (rc != PAGE_RC_OK) {
        frame->failed = 1u;
    }
    return rc;
}

static int32_t core_text_copy_utf8(void *handle, char *dst, uint32_t dst_cap,
                                   const char *src)
{
    uint32_t i = 0u;
    (void)handle;
    if (dst == (char *)0 || dst_cap == 0u || src == (const char *)0) {
        return PAGE_RC_ERR_ARG;
    }
    while (src[i] != '\0' && i + 1u < dst_cap) {
        uint32_t seq = core_utf8_seq_len((unsigned char)src[i]);
        uint32_t actual = 0u;
        uint32_t j;
        if (seq == 0u) {
            seq = 1u;
        }
        if (i + seq > dst_cap - 1u) {
            break; /* never cut a multi-byte sequence */
        }
        while (actual < seq && src[i + actual] != '\0') {
            ++actual;
        }
        for (j = 0u; j < actual; ++j) {
            dst[i + j] = src[i + j];
        }
        i += actual;
        if (actual < seq) {
            break;
        }
    }
    dst[i] = '\0';
    return (int32_t)i;
}

static int32_t core_text_format_i32(void *handle, char *dst, uint32_t dst_cap,
                                    int32_t value)
{
    char tmp[12];
    uint32_t n = 0u;
    uint32_t i = 0u;
    uint32_t pos = 0u;
    uint32_t mag;
    int neg = (value < 0) ? 1 : 0;
    (void)handle;
    if (dst == (char *)0 || dst_cap == 0u) {
        return PAGE_RC_ERR_ARG;
    }
    if (neg) {
        mag = (uint32_t)(-(value + 1));
        mag += 1u;
    } else {
        mag = (uint32_t)value;
    }
    do {
        tmp[n++] = (char)('0' + (int)(mag % 10u));
        mag /= 10u;
    } while (mag != 0u);
    if (n + (uint32_t)neg + 1u > dst_cap) {
        dst[0] = '\0';
        return PAGE_RC_ERR_BUDGET;
    }
    if (neg) {
        dst[pos++] = '-';
    }
    for (i = 0u; i < n; ++i) {
        dst[pos++] = tmp[n - 1u - i];
    }
    dst[pos] = '\0';
    return (int32_t)pos;
}

static int32_t core_input_read_snapshot(void *handle,
                                        page_input_snapshot_t *out)
{
    page_core_t *core = (page_core_t *)handle;
    if (core == (page_core_t *)0 ||
        out == (page_input_snapshot_t *)0) {
        return PAGE_RC_ERR_ARG;
    }
    out->abi_version = (core->service_entry != (const page_validated_entry_t *)0 &&
                        core->service_entry->abi_version != 0u)
                           ? core->service_entry->abi_version
                           : PAGE_ABI_VERSION;
    out->struct_size = PAGE_ABI_INPUT_SNAPSHOT_SIZE_V1;
    out->last_action = core->last_input_code;
    out->source = core->last_input_source;
    out->repeat_count = core->last_input_repeat;
    out->flags = (core->focused != 0u) ? PAGE_INPUT_FLAG_PAGE_FOCUSED : 0u;
    if (core->last_input_repeat > 0u) {
        out->flags |= PAGE_INPUT_FLAG_REPEAT;
    }
    return PAGE_RC_OK;
}

static const char *core_scope_page_id(const page_core_t *core)
{
    if (core == (const page_core_t *)0 ||
        core->service_entry == (const page_validated_entry_t *)0 ||
        core->service_entry->descriptor == (const page_descriptor_t *)0) {
        return (const char *)0;
    }
    return core->service_entry->descriptor->page_id;
}

static int32_t core_storage_get_i32(void *handle, const char *key,
                                    int32_t *out)
{
    page_core_t *core = (page_core_t *)handle;
    const char *page_id;
    uint32_t len;
    if (core == (page_core_t *)0 || key == (const char *)0 ||
        out == (int32_t *)0) {
        return PAGE_RC_ERR_ARG;
    }
    if (core->host.storage_get == 0) {
        return PAGE_RC_ERR_UNSUPPORTED;
    }
    len = core_strlen_limit(key, PAGE_ABI_MAX_STORAGE_KEY_LEN + 1u);
    if (len == 0u || len > PAGE_ABI_MAX_STORAGE_KEY_LEN) {
        return PAGE_RC_ERR_ARG;
    }
    page_id = core_scope_page_id(core);
    if (page_id == (const char *)0) {
        return PAGE_RC_ERR_STATE;
    }
    return core->host.storage_get(core->host.ctx, page_id, key, out);
}

static int32_t core_storage_set_i32(void *handle, const char *key,
                                    int32_t value)
{
    page_core_t *core = (page_core_t *)handle;
    const char *page_id;
    uint32_t len;
    if (core == (page_core_t *)0 || key == (const char *)0) {
        return PAGE_RC_ERR_ARG;
    }
    if (core->host.storage_set == 0) {
        return PAGE_RC_ERR_UNSUPPORTED;
    }
    len = core_strlen_limit(key, PAGE_ABI_MAX_STORAGE_KEY_LEN + 1u);
    if (len == 0u || len > PAGE_ABI_MAX_STORAGE_KEY_LEN) {
        return PAGE_RC_ERR_ARG;
    }
    page_id = core_scope_page_id(core);
    if (page_id == (const char *)0) {
        return PAGE_RC_ERR_STATE;
    }
    return core->host.storage_set(core->host.ctx, page_id, key, value);
}

static int32_t core_resource_read(void *handle, const char *resource_id,
                                  void *dst, uint32_t dst_cap,
                                  uint32_t *out_size)
{
    page_core_t *core = (page_core_t *)handle;
    const page_descriptor_t *desc;
    const page_resource_req_t *req = (const page_resource_req_t *)0;
    const uint8_t *data = (const uint8_t *)0;
    uint32_t size = 0u;
    uint32_t i;
    int32_t rc;

    if (core == (page_core_t *)0 || resource_id == (const char *)0 ||
        (dst == (void *)0 && dst_cap > 0u)) {
        return PAGE_RC_ERR_ARG;
    }
    if (core->service_entry == (const page_validated_entry_t *)0) {
        return PAGE_RC_ERR_STATE;
    }
    desc = core->service_entry->descriptor;
    for (i = 0u; i < desc->resource_count; ++i) {
        if (desc->resources[i].id != (const char *)0 &&
            core_streq(desc->resources[i].id, resource_id)) {
            req = &desc->resources[i];
            break;
        }
    }
    if (req == (const page_resource_req_t *)0) {
        return PAGE_RC_ERR_NOT_DECLARED;
    }
    if (core->host.resources == (const page_resource_provider_t *)0 ||
        core->host.resources->get == 0) {
        return PAGE_RC_ERR_NOT_FOUND;
    }
    rc = core->host.resources->get(core->host.resources->ctx, req->id,
                                   &data, &size);
    if (rc == PAGE_RC_ERR_NOT_FOUND || rc == PAGE_RC_ERR_NOT_DECLARED) {
        return PAGE_RC_ERR_NOT_FOUND;
    }
    if (rc != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }
    if (data == (const uint8_t *)0) {
        return PAGE_RC_ERR_NOT_FOUND;
    }
    if (size != req->size) {
        return PAGE_RC_ERR_CORRUPT;
    }
    if (out_size != (uint32_t *)0) {
        *out_size = req->size;
    }
    if (dst_cap < req->size) {
        return PAGE_RC_ERR_BUDGET;
    }
    if (req->size > 0u) {
        unsigned char *out = (unsigned char *)dst;
        for (i = 0u; i < req->size; ++i) {
            out[i] = data[i];
        }
    }
    return PAGE_RC_OK;
}

static void core_log_write(void *handle, uint32_t level, const char *message)
{
    page_core_t *core = (page_core_t *)handle;
    const char *page_id;
    if (core == (page_core_t *)0 || message == (const char *)0) {
        return;
    }
    if (core->host.log_write == 0) {
        return;
    }
    page_id = core_scope_page_id(core);
    if (page_id == (const char *)0) {
        return;
    }
    core->host.log_write(core->host.ctx, level, page_id, message);
}

/* ---- declarative navigation --------------------------------------------- */

static uint32_t decl_visible_rows(const page_decl_t *decl)
{
    if (decl->layout == PAGE_LAYOUT_LIST) {
        return (decl->visible_rows == 0u) ? decl->item_count
                                          : (uint32_t)decl->visible_rows;
    }
    return (uint32_t)decl->visible_rows;
}

static void decl_update_scroll(page_stack_entry_t *entry)
{
    const page_decl_t *decl = entry->validated->descriptor->decl;
    uint32_t vis = decl_visible_rows(decl);
    uint32_t row;
    uint32_t rows_total;

    if (vis == 0u) {
        entry->scroll = 0u;
        return;
    }
    if (decl->layout == PAGE_LAYOUT_LIST) {
        row = entry->cursor;
        rows_total = decl->item_count;
    } else {
        row = (uint32_t)decl->items[entry->cursor].row;
        rows_total = (uint32_t)decl->grid_rows;
    }
    if (row < entry->scroll) {
        entry->scroll = row;
    } else if (row >= entry->scroll + vis) {
        entry->scroll = row - vis + 1u;
    }
    if (entry->scroll + vis > rows_total) {
        entry->scroll = (rows_total > vis) ? (rows_total - vis) : 0u;
    }
}

static int32_t decl_grid_find_horizontal(const page_decl_t *decl,
                                         uint32_t cur, int dir)
{
    uint32_t cur_row = decl->items[cur].row;
    uint32_t cur_col = decl->items[cur].col;
    int32_t best = -1;
    uint32_t best_col = 0u;
    uint32_t i;

    for (i = 0u; i < decl->item_count; ++i) {
        const page_decl_item_t *it = &decl->items[i];
        if (i == cur || it->row != cur_row) {
            continue;
        }
        if (dir > 0) {
            if (it->col > cur_col &&
                (best < 0 || it->col < best_col)) {
                best = (int32_t)i;
                best_col = it->col;
            }
        } else {
            if (it->col < cur_col &&
                (best < 0 || it->col > best_col)) {
                best = (int32_t)i;
                best_col = it->col;
            }
        }
    }
    return best;
}

static int32_t decl_grid_find_vertical(const page_decl_t *decl,
                                       uint32_t cur, int dir)
{
    uint32_t cur_row = decl->items[cur].row;
    uint32_t cur_col = decl->items[cur].col;
    uint32_t target_row = 0u;
    int have_target = 0;
    uint32_t i;
    int32_t best = -1;
    uint32_t best_delta = 0u;
    uint32_t best_col = 0u;

    for (i = 0u; i < decl->item_count; ++i) {
        uint32_t r = decl->items[i].row;
        if (dir > 0) {
            if (r > cur_row && (!have_target || r < target_row)) {
                target_row = r;
                have_target = 1;
            }
        } else {
            if (r < cur_row && (!have_target || r > target_row)) {
                target_row = r;
                have_target = 1;
            }
        }
    }
    if (!have_target) {
        return -1;
    }
    for (i = 0u; i < decl->item_count; ++i) {
        const page_decl_item_t *it = &decl->items[i];
        uint32_t delta;
        if (it->row != target_row) {
            continue;
        }
        delta = (it->col > cur_col) ? ((uint32_t)it->col - cur_col)
                                    : (cur_col - (uint32_t)it->col);
        if (best < 0 || delta < best_delta ||
            (delta == best_delta && it->col < best_col)) {
            best = (int32_t)i;
            best_delta = delta;
            best_col = it->col;
        }
    }
    return best;
}

/* Forward declarations for lifecycle helpers. */
static int32_t core_push_entry(page_core_t *core,
                               const page_validated_entry_t *validated);
static int32_t core_pop_top(page_core_t *core, uint32_t reason);
static void core_unwind(page_core_t *core, uint32_t reason,
                        page_core_mode_t final_mode);

static int32_t core_leave_declarative_level(page_core_t *core)
{
    int32_t rc;
    if (core->depth > 1u) {
        rc = core_pop_top(core, PAGE_EXIT_POP);
        if (rc != PAGE_CORE_RC_OK) {
            return rc;
        }
        return PAGE_CORE_RC_POPPED;
    }
    (void)page_core_return_to_native(core, PAGE_EXIT_NATIVE_FALLBACK);
    return PAGE_CORE_RC_NATIVE_FALLBACK;
}

static int32_t core_decl_activate(page_core_t *core, page_stack_entry_t *entry,
                                  const page_decl_item_t *item)
{
    if ((item->flags & PAGE_DECL_ITEM_FLAG_DISABLED) != 0u) {
        return PAGE_CORE_RC_NOT_HANDLED;
    }
    if (item->target_page_id != (const char *)0 &&
        item->target_page_id[0] != '\0') {
        const page_validated_entry_t *target =
            page_registry_find(core->registry, item->target_page_id);
        int32_t rc;
        if (target == (const page_validated_entry_t *)0) {
            return PAGE_CORE_ERR_NOT_FOUND;
        }
        rc = core_push_entry(core, target);
        if (rc != PAGE_CORE_RC_OK) {
            return rc;
        }
        return PAGE_CORE_RC_PUSHED;
    }
    (void)entry;
    return PAGE_CORE_RC_ITEM_ACTIVATED;
}

static int32_t core_decl_dispatch(page_core_t *core, page_input_t input)
{
    page_stack_entry_t *entry = &core->stack[core->depth - 1u];
    const page_decl_t *decl = entry->validated->descriptor->decl;
    const page_decl_item_t *item;

    if (decl->layout == PAGE_LAYOUT_LIST) {
        switch (input) {
        case PAGE_INPUT_UP:
            if (entry->cursor > 0u) {
                entry->cursor--;
                decl_update_scroll(entry);
                return PAGE_CORE_RC_REDRAW;
            }
            return PAGE_CORE_RC_OK;
        case PAGE_INPUT_DOWN:
            if (entry->cursor + 1u < decl->item_count) {
                entry->cursor++;
                decl_update_scroll(entry);
                return PAGE_CORE_RC_REDRAW;
            }
            return PAGE_CORE_RC_OK;
        case PAGE_INPUT_LEFT:
            return core_leave_declarative_level(core);
        case PAGE_INPUT_RIGHT:
        case PAGE_INPUT_CONFIRM:
            item = &decl->items[entry->cursor];
            return core_decl_activate(core, entry, item);
        default:
            return PAGE_CORE_RC_NOT_HANDLED;
        }
    }

    /* Grid: Menu Core owns 2D cursor movement and edge collapse. */
    switch (input) {
    case PAGE_INPUT_UP:
    case PAGE_INPUT_DOWN:
    case PAGE_INPUT_LEFT:
    case PAGE_INPUT_RIGHT: {
        int32_t next;
        if (input == PAGE_INPUT_LEFT || input == PAGE_INPUT_RIGHT) {
            int dir = (input == PAGE_INPUT_RIGHT) ? 1 : -1;
            next = decl_grid_find_horizontal(decl, entry->cursor, dir);
            if (next < 0) {
                if (dir < 0) {
                    return core_leave_declarative_level(core);
                }
                return PAGE_CORE_RC_OK;
            }
        } else {
            int dir = (input == PAGE_INPUT_DOWN) ? 1 : -1;
            next = decl_grid_find_vertical(decl, entry->cursor, dir);
            if (next < 0) {
                return PAGE_CORE_RC_OK;
            }
        }
        entry->cursor = (uint32_t)next;
        decl_update_scroll(entry);
        return PAGE_CORE_RC_REDRAW;
    }
    case PAGE_INPUT_CONFIRM:
        item = &decl->items[entry->cursor];
        return core_decl_activate(core, entry, item);
    default:
        return PAGE_CORE_RC_NOT_HANDLED;
    }
}

/* ---- custom page action delivery ---------------------------------------- */

static int core_input_to_action_code(page_input_t input, uint32_t *code,
                                     uint32_t *bit)
{
    switch (input) {
    case PAGE_INPUT_UP:
        *code = PAGE_ACTION_CODE_UP; *bit = PAGE_ACTION_BIT_UP; return 1;
    case PAGE_INPUT_DOWN:
        *code = PAGE_ACTION_CODE_DOWN; *bit = PAGE_ACTION_BIT_DOWN; return 1;
    case PAGE_INPUT_LEFT:
        *code = PAGE_ACTION_CODE_LEFT; *bit = PAGE_ACTION_BIT_LEFT; return 1;
    case PAGE_INPUT_RIGHT:
        *code = PAGE_ACTION_CODE_RIGHT; *bit = PAGE_ACTION_BIT_RIGHT; return 1;
    case PAGE_INPUT_CONFIRM:
        *code = PAGE_ACTION_CODE_CONFIRM; *bit = PAGE_ACTION_BIT_CONFIRM; return 1;
    default:
        return 0;
    }
}

static int32_t core_custom_dispatch(page_core_t *core, page_stack_entry_t *entry,
                                    page_input_t input, uint32_t source)
{
    const page_descriptor_t *desc = entry->validated->descriptor;
    const page_ops_t *ops = entry->validated->ops;
    page_action_t action;
    uint32_t code = PAGE_ACTION_NONE;
    uint32_t bit = 0u;
    int32_t rc;

    if (!core_input_to_action_code(input, &code, &bit)) {
        return PAGE_CORE_RC_NOT_HANDLED;
    }
    if ((desc->allowed_actions & bit) == 0u) {
        return PAGE_CORE_RC_NOT_HANDLED;
    }
    if (ops == (const page_ops_t *)0 || ops->handle_action == 0) {
        return PAGE_CORE_RC_NOT_HANDLED;
    }

    core->last_input_code = code;
    core->last_input_source = source;
    core->last_input_repeat = 0u;
    core->service_entry = entry->validated;

    core_zero(&action, (uint32_t)sizeof(action));
    action.abi_version = (entry->validated->abi_version != 0u)
                             ? entry->validated->abi_version
                             : PAGE_ABI_VERSION;
    action.struct_size = PAGE_ABI_ACTION_SIZE_V1;
    action.code = code;
    action.source = source;
    action.repeat_count = 0u;
    action.flags = 0u;

    core->in_action = 1u;
    rc = ops->handle_action(&entry->instance, &action);
    core->in_action = 0u;
    core->last_page_result = rc;
    if (rc == PAGE_RC_OK) {
        return PAGE_CORE_RC_OK;
    }
    if (rc == PAGE_RC_REDRAW) {
        return PAGE_CORE_RC_REDRAW;
    }
    if (rc == PAGE_RC_NOT_HANDLED) {
        return PAGE_CORE_RC_NOT_HANDLED;
    }
    return (rc < 0) ? PAGE_CORE_ERR_PAGE_ACTION : PAGE_CORE_ERR_BAD_RESULT;
}

/* ---- host -> page event channel (v1.1 strict path, L1-L11) -------------- */

static int core_event_eligible(const page_validated_entry_t *v)
{
    if (v == (const page_validated_entry_t *)0 || v->strict == 0u ||
        v->ops == (const page_ops_t *)0 ||
        v->descriptor == (const page_descriptor_t *)0) {
        return 0;
    }
    if ((v->descriptor->flags & PAGE_DESCRIPTOR_FLAG_HOST_EVENTS) == 0u) {
        return 0;
    }
    if ((v->caps & PAGE_ENTRY_CAP_OPS_V11) == 0u) {
        return 0;
    }
    return v->ops->on_host_event != 0;
}

static void core_event_unbind(page_stack_entry_t *entry)
{
    page_event_binding_t *b = &entry->events;
    b->active = 0u;
    b->generation = 0u;
    b->next_seq = 0u;
    b->last_seq = 0u;
    b->has_progress = 0u;
    b->progress_seq = 0u;
    b->progress_value = 0;
    b->has_terminal = 0u;
    b->terminal_kind = 0u;
    b->terminal_seq = 0u;
    b->terminal_value = 0;
    b->terminal_latched = 0u;
}

static void core_event_bind(page_core_t *core, page_stack_entry_t *entry)
{
    core_event_unbind(entry);
    if (!core_event_eligible(entry->validated)) {
        return;
    }
    core->event_generation++;
    entry->events.active = 1u;
    entry->events.generation = core->event_generation;
    entry->events.next_seq = 1u;
}

static int core_event_pending(const page_event_binding_t *b)
{
    return b->has_terminal != 0u || b->has_progress != 0u;
}

/* Deliver at most one queued event. Terminal has priority over progress.
 * The slot is cleared before the callback so a re-entrant post only queues. */
static int32_t core_event_deliver_one(page_core_t *core,
                                      page_stack_entry_t *entry,
                                      int *delivered)
{
    page_event_binding_t *b = &entry->events;
    const page_ops_t *ops;
    page_host_event_t ev;
    uint32_t kind = 0u;
    int32_t value = 0;
    uint32_t seq = 0u;
    int have = 0;
    int32_t rc;

    *delivered = 0;
    if (b->active == 0u || entry->validated == (const page_validated_entry_t *)0) {
        return PAGE_CORE_RC_OK;
    }
    ops = entry->validated->ops;
    if (ops == (const page_ops_t *)0 || ops->on_host_event == 0) {
        return PAGE_CORE_RC_OK;
    }
    if (b->has_terminal != 0u) {
        kind = b->terminal_kind;
        value = b->terminal_value;
        seq = b->terminal_seq;
        b->has_terminal = 0u;
        have = 1;
    } else if (b->has_progress != 0u) {
        kind = (uint32_t)PAGE_HOST_EVENT_PROGRESS;
        value = b->progress_value;
        seq = b->progress_seq;
        b->has_progress = 0u;
        have = 1;
    }
    if (!have) {
        return PAGE_CORE_RC_OK;
    }
    core_zero(&ev, (uint32_t)sizeof(ev));
    ev.abi_version = PAGE_ABI_VERSION;
    ev.struct_size = PAGE_ABI_HOST_EVENT_SIZE_V1_1;
    ev.kind = kind;
    ev.value = value;
    ev.seq = seq;
    ev.reserved = 0u;

    core->service_entry = entry->validated;
    core->in_event = 1u;
    rc = ops->on_host_event(&entry->instance, &ev);
    core->in_event = 0u;
    *delivered = 1;
    core->last_page_result = rc;
    if (rc == PAGE_RC_OK) {
        return PAGE_CORE_RC_OK;
    }
    if (rc == PAGE_RC_REDRAW) {
        if (core->depth > 0u &&
            &core->stack[core->depth - 1u] == entry &&
            core->mode == PAGE_CORE_MODE_ACTIVE && core->focused != 0u &&
            (entry->instance.flags & PAGE_INSTANCE_FLAG_SUSPENDED) == 0u) {
            int32_t rrc = page_core_render(core);
            if (rrc != PAGE_CORE_RC_OK) {
                core_log_msg(core, PAGE_LOG_ERROR,
                             "event:redraw:render_failed");
            }
        }
        return PAGE_CORE_RC_REDRAW;
    }
    core_log_msg(core, PAGE_LOG_ERROR, "event:rejected:bad_result");
    return PAGE_CORE_ERR_BAD_RESULT;
}

int32_t page_core_host_event(page_core_t *core,
                             const page_host_event_t *event)
{
    page_stack_entry_t *entry;
    page_event_binding_t *b;
    uint32_t seq;
    int32_t result = PAGE_CORE_RC_OK;
    uint32_t n;

    if (core == (page_core_t *)0 || event == (const page_host_event_t *)0) {
        return PAGE_CORE_ERR_ARG;
    }
    if (core->depth > 0u) {
        core->service_entry = core->stack[core->depth - 1u].validated;
    }
    if (PAGE_ABI_VERSION_MAJOR(event->abi_version) != PAGE_ABI_MAJOR ||
        PAGE_ABI_VERSION_MINOR(event->abi_version) > PAGE_ABI_MINOR) {
        core_log_msg(core, PAGE_LOG_ERROR, "host_event:rejected:abi_version");
        return PAGE_RC_ERR_ABI_VERSION;
    }
    if (event->struct_size != PAGE_ABI_HOST_EVENT_SIZE_V1_1) {
        core_log_msg(core, PAGE_LOG_ERROR, "host_event:rejected:abi_size");
        return PAGE_RC_ERR_ABI_SIZE;
    }
    if (event->reserved != 0u) {
        core_log_msg(core, PAGE_LOG_ERROR, "host_event:rejected:arg");
        return PAGE_RC_ERR_ARG;
    }
    if (event->kind < (uint32_t)PAGE_HOST_EVENT_PROGRESS ||
        event->kind > (uint32_t)PAGE_HOST_EVENT_CANCELLED) {
        core_log_msg(core, PAGE_LOG_ERROR, "host_event:rejected:arg");
        return PAGE_RC_ERR_ARG;
    }
    if (event->kind == (uint32_t)PAGE_HOST_EVENT_PROGRESS) {
        if (event->value < 0 || event->value > 1000) {
            core_log_msg(core, PAGE_LOG_ERROR, "host_event:rejected:arg");
            return PAGE_RC_ERR_ARG;
        }
    } else if (event->kind == (uint32_t)PAGE_HOST_EVENT_FAILED) {
        if (event->value == 0) {
            core_log_msg(core, PAGE_LOG_ERROR, "host_event:rejected:arg");
            return PAGE_RC_ERR_ARG;
        }
    } else if (event->value != 0) {
        core_log_msg(core, PAGE_LOG_ERROR, "host_event:rejected:arg");
        return PAGE_RC_ERR_ARG;
    }

    if (core->depth == 0u) {
        return PAGE_CORE_RC_NOT_HANDLED;
    }
    entry = &core->stack[core->depth - 1u];
    b = &entry->events;
    if (b->active == 0u) {
        return PAGE_CORE_RC_NOT_HANDLED;
    }

    if (b->terminal_latched != 0u) {
        core_log_msg(core, PAGE_LOG_ERROR, "host_event:dropped:terminal");
        return PAGE_CORE_RC_OK;
    }
    if (event->kind == (uint32_t)PAGE_HOST_EVENT_PROGRESS) {
        if (b->has_terminal != 0u) {
            core_log_msg(core, PAGE_LOG_ERROR, "host_event:dropped:terminal");
            return PAGE_CORE_RC_OK;
        }
        seq = b->next_seq++;
        b->last_seq = seq;
        b->has_progress = 1u;
        b->progress_seq = seq;
        b->progress_value = event->value;
    } else {
        if (b->has_terminal != 0u) {
            core_log_msg(core, PAGE_LOG_ERROR, "host_event:dropped:terminal");
            return PAGE_CORE_RC_OK;
        }
        seq = b->next_seq++;
        b->last_seq = seq;
        b->has_terminal = 1u;
        b->terminal_kind = event->kind;
        b->terminal_seq = seq;
        b->terminal_value = event->value;
        b->terminal_latched = 1u;
        b->has_progress = 0u;
    }

    if (core->in_event != 0u) {
        return PAGE_CORE_RC_OK; /* queued during callback, no nested callback */
    }
    if (core->mode != PAGE_CORE_MODE_ACTIVE || core->focused == 0u ||
        (entry->instance.flags & PAGE_INSTANCE_FLAG_SUSPENDED) != 0u ||
        core->in_custom_render != 0u || core->in_action != 0u) {
        return PAGE_CORE_RC_OK; /* merged; resume snapshot / later delivery */
    }

    for (n = 0u; n < 4u && core_event_pending(b); ++n) {
        int delivered = 0;
        int32_t drc = core_event_deliver_one(core, entry, &delivered);
        if (drc != PAGE_CORE_RC_OK) {
            result = drc;
        }
        if (!delivered || drc == PAGE_CORE_ERR_BAD_RESULT) {
            break;
        }
        if (core->depth == 0u || &core->stack[core->depth - 1u] != entry ||
            b->active == 0u || core->mode != PAGE_CORE_MODE_ACTIVE ||
            core->focused == 0u ||
            (entry->instance.flags & PAGE_INSTANCE_FLAG_SUSPENDED) != 0u) {
            break;
        }
    }
    return result;
}

void page_core_set_template_focus(page_core_t *core, uint32_t preset)
{
    if (core != (page_core_t *)0) {
        core->template_focus = (preset != 0u) ? 1u : 0u;
    }
}

/* ---- lifecycle ----------------------------------------------------------- */

static void core_instance_focus(page_instance_t *instance, int focused)
{
    if (focused) {
        instance->flags |= PAGE_INSTANCE_FLAG_FOCUSED;
        instance->flags &= ~PAGE_INSTANCE_FLAG_SUSPENDED;
    } else {
        instance->flags &= ~PAGE_INSTANCE_FLAG_FOCUSED;
    }
}

static int32_t core_push_entry(page_core_t *core,
                               const page_validated_entry_t *validated)
{
    page_stack_entry_t *entry;
    page_stack_entry_t *parent = (page_stack_entry_t *)0;
    const page_descriptor_t *desc;
    const page_ops_t *ops;
    const page_validated_entry_t *previous_scope;
    void *state = (void *)0;
    uint32_t index;
    int parent_was_entered = 0;
    int32_t rc;

    if (core == (page_core_t *)0 ||
        validated == (const page_validated_entry_t *)0 ||
        validated->descriptor == (const page_descriptor_t *)0) {
        return PAGE_CORE_ERR_ARG;
    }
    if (core->depth >= PAGE_ABI_MAX_STACK_DEPTH) {
        return PAGE_CORE_ERR_STACK_FULL;
    }

    index = core->depth;
    entry = &core->stack[index];
    core_zero(entry, (uint32_t)sizeof(*entry));
    desc = validated->descriptor;
    ops = validated->ops;

    if (desc->state_bytes > 0u) {
        state = page_arena_alloc(&core->arena, desc->state_bytes);
        if (state == (void *)0) {
            return PAGE_CORE_ERR_ARENA;
        }
    }

    entry->validated = validated;
    entry->instance.abi_version = (validated->abi_version != 0u)
                                      ? validated->abi_version
                                      : PAGE_ABI_VERSION;
    entry->instance.struct_size = PAGE_ABI_INSTANCE_SIZE_V1;
    entry->instance.descriptor = desc;
    entry->instance.services = &core->services;
    entry->instance.state = state;
    entry->instance.state_bytes = desc->state_bytes;
    entry->instance.depth = index + 1u;
    entry->instance.flags = 0u;
    entry->instance.reserved = 0u;

    if (desc->page_type == PAGE_TYPE_DECLARATIVE) {
        const page_decl_t *decl = desc->decl;
        entry->cursor = (uint32_t)decl->default_cursor;
        entry->scroll = 0u;
        decl_update_scroll(entry);
    } else {
        entry->cursor = 0u;
        entry->scroll = 0u;
    }

    previous_scope = core->service_entry;
    core->service_entry = validated;

    if (ops != (const page_ops_t *)0 && ops->init != 0) {
        rc = ops->init(&entry->instance);
        if (rc != PAGE_RC_OK) {
            core->last_page_result = rc;
            core->service_entry = previous_scope;
            if (state != (void *)0) {
                (void)page_arena_free_last(&core->arena);
            }
            core_zero(entry, (uint32_t)sizeof(*entry));
            return (rc < 0) ? PAGE_CORE_ERR_PAGE_INIT
                            : PAGE_CORE_ERR_BAD_RESULT;
        }
    }
    entry->initialized = 1u;

    if (core->depth > 0u) {
        parent = &core->stack[core->depth - 1u];
        if (parent->entered != 0u) {
            parent_was_entered = 1;
            parent->entered = 0u;
            core_instance_focus(&parent->instance, 0);
            core_event_unbind(parent);
            core->service_entry = parent->validated;
            if (parent->validated->ops != (const page_ops_t *)0 &&
                parent->validated->ops->exit != 0) {
                parent->validated->ops->exit(&parent->instance,
                                             PAGE_EXIT_PUSH);
            }
        }
    }

    core_instance_focus(&entry->instance, 1);
    core->service_entry = validated;
    core_event_bind(core, entry);
    if (ops != (const page_ops_t *)0 && ops->enter != 0) {
        rc = ops->enter(&entry->instance);
        if (rc != PAGE_RC_OK) {
            core->last_page_result = rc;
            core_event_unbind(entry);
            if (ops->deinit != 0) {
                ops->deinit(&entry->instance);
            }
            if (state != (void *)0) {
                (void)page_arena_free_last(&core->arena);
            }
            core_zero(entry, (uint32_t)sizeof(*entry));
            if (parent_was_entered != 0 && parent != (page_stack_entry_t *)0) {
                parent->entered = 1u;
                core_instance_focus(&parent->instance, 1);
                core->service_entry = parent->validated;
                core_event_bind(core, parent);
                if (parent->validated->ops != (const page_ops_t *)0 &&
                    parent->validated->ops->enter != 0) {
                    int32_t prc = parent->validated->ops->enter(
                        &parent->instance);
                    if (prc != PAGE_RC_OK) {
                        core->last_page_result = prc;
                        core->service_entry = previous_scope;
                        return (prc < 0) ? PAGE_CORE_ERR_PAGE_ENTER
                                         : PAGE_CORE_ERR_BAD_RESULT;
                    }
                }
            } else {
                core->service_entry = previous_scope;
            }
            return (rc < 0) ? PAGE_CORE_ERR_PAGE_ENTER
                            : PAGE_CORE_ERR_BAD_RESULT;
        }
    }

    entry->entered = 1u;
    core_instance_focus(&entry->instance, 1);
    core->depth++;
    core->mode = PAGE_CORE_MODE_ACTIVE;
    core->focused = 1u;
    core->service_entry = validated;
    core->last_input_code = PAGE_ACTION_NONE;
    core->last_input_source = PAGE_INPUT_SOURCE_SYNTHETIC;
    core->last_input_repeat = 0u;
    return PAGE_CORE_RC_OK;
}

static int32_t core_pop_top(page_core_t *core, uint32_t reason)
{
    page_stack_entry_t *entry;
    const page_descriptor_t *desc;
    const page_ops_t *ops;
    int32_t rc;

    if (core == (page_core_t *)0 || core->depth == 0u) {
        return PAGE_CORE_ERR_NOT_OPEN;
    }
    entry = &core->stack[core->depth - 1u];
    desc = entry->validated->descriptor;
    ops = entry->validated->ops;
    core->service_entry = entry->validated;

    if (entry->entered != 0u) {
        core_instance_focus(&entry->instance, 0);
        core_event_unbind(entry);
        if (ops != (const page_ops_t *)0 && ops->exit != 0) {
            ops->exit(&entry->instance, reason);
        }
        entry->entered = 0u;
    } else {
        core_event_unbind(entry);
    }
    if (entry->initialized != 0u) {
        if (ops != (const page_ops_t *)0 && ops->deinit != 0) {
            ops->deinit(&entry->instance);
        }
        entry->initialized = 0u;
    }
    if (desc->state_bytes > 0u) {
        (void)page_arena_free_last(&core->arena);
    }
    core_zero(entry, (uint32_t)sizeof(*entry));
    core->depth--;

    if (core->depth == 0u) {
        core->service_entry = (const page_validated_entry_t *)0;
        core->focused = 0u;
        return PAGE_CORE_RC_OK;
    }

    entry = &core->stack[core->depth - 1u];
    entry->entered = 1u;
    core_instance_focus(&entry->instance, 1);
    core->service_entry = entry->validated;
    core->focused = 1u;
    core_event_bind(core, entry);
    if (entry->validated->ops != (const page_ops_t *)0 &&
        entry->validated->ops->enter != 0) {
        rc = entry->validated->ops->enter(&entry->instance);
        if (rc != PAGE_RC_OK) {
            core->last_page_result = rc;
            return (rc < 0) ? PAGE_CORE_ERR_PAGE_ENTER
                            : PAGE_CORE_ERR_BAD_RESULT;
        }
    }
    return PAGE_CORE_RC_OK;
}

static void core_unwind(page_core_t *core, uint32_t reason,
                        page_core_mode_t final_mode)
{
    if (core == (page_core_t *)0) {
        return;
    }
    while (core->depth > 0u) {
        page_stack_entry_t *entry = &core->stack[core->depth - 1u];
        const page_descriptor_t *desc = entry->validated->descriptor;
        const page_ops_t *ops = entry->validated->ops;

        core->service_entry = entry->validated;
        core_event_unbind(entry);
        if (entry->entered != 0u) {
            core_instance_focus(&entry->instance, 0);
            if (ops != (const page_ops_t *)0 && ops->exit != 0) {
                ops->exit(&entry->instance, reason);
            }
            entry->entered = 0u;
        }
        if (entry->initialized != 0u) {
            if (ops != (const page_ops_t *)0 && ops->deinit != 0) {
                ops->deinit(&entry->instance);
            }
            entry->initialized = 0u;
        }
        if (desc->state_bytes > 0u) {
            (void)page_arena_free_last(&core->arena);
        }
        core_zero(entry, (uint32_t)sizeof(*entry));
        core->depth--;
    }
    core->mode = final_mode;
    core->focused = 0u;
    core->service_entry = (const page_validated_entry_t *)0;
    if (core->backend != (const page_render_backend_t *)0 &&
        core->backend->set_visible != 0) {
        core->backend->set_visible(core->backend->ctx, 0u);
    }
}

/* ---- public core API ----------------------------------------------------- */

int32_t page_core_init(page_core_t *core, const page_registry_t *registry,
                       const page_render_backend_t *backend,
                       const page_host_ops_t *host)
{
    if (core == (page_core_t *)0 ||
        registry == (const page_registry_t *)0 ||
        registry->usable == 0u ||
        backend == (const page_render_backend_t *)0) {
        return PAGE_CORE_ERR_ARG;
    }
    core_zero(core, (uint32_t)sizeof(*core));
    core->registry = registry;
    core->backend = backend;
    if (host != (const page_host_ops_t *)0) {
        core->host = *host;
    }
    page_arena_init(&core->arena);
    core->mode = PAGE_CORE_MODE_EMPTY;

    core->gfx_service.abi_version = PAGE_ABI_VERSION;
    core->gfx_service.struct_size = PAGE_ABI_GFX_SERVICE_SIZE_V1;
    core->gfx_service.handle = (void *)core;
    core->gfx_service.panel = core_gfx_panel;
    core->gfx_service.selection = core_gfx_selection;
    core->gfx_service.text = core_gfx_text;

    core->legacy_gfx_service.abi_version =
        PAGE_ABI_VERSION_MAKE(PAGE_ABI_MAJOR, 0u);
    core->legacy_gfx_service.struct_size = PAGE_ABI_GFX_SERVICE_SIZE_V1;
    core->legacy_gfx_service.handle = (void *)core;
    core->legacy_gfx_service.panel = page_legacy_gfx_panel;
    core->legacy_gfx_service.selection = page_legacy_gfx_selection;
    core->legacy_gfx_service.text = page_legacy_gfx_text;

    core->ui_service.struct_size = PAGE_ABI_UI_SERVICE_SIZE_V1_1;
    core->ui_service.submit_row = core_ui_submit_row;

    core->text_service.abi_version = PAGE_ABI_VERSION;
    core->text_service.struct_size = PAGE_ABI_TEXT_SERVICE_SIZE_V1;
    core->text_service.handle = (void *)core;
    core->text_service.copy_utf8 = core_text_copy_utf8;
    core->text_service.format_i32 = core_text_format_i32;

    core->input_service.abi_version = PAGE_ABI_VERSION;
    core->input_service.struct_size = PAGE_ABI_INPUT_SERVICE_SIZE_V1;
    core->input_service.handle = (void *)core;
    core->input_service.read_snapshot = core_input_read_snapshot;

    core->storage_service.abi_version = PAGE_ABI_VERSION;
    core->storage_service.struct_size = PAGE_ABI_STORAGE_SERVICE_SIZE_V1;
    core->storage_service.handle = (void *)core;
    core->storage_service.get_i32 = core_storage_get_i32;
    core->storage_service.set_i32 = core_storage_set_i32;

    core->resource_service.abi_version = PAGE_ABI_VERSION;
    core->resource_service.struct_size = PAGE_ABI_RESOURCE_SERVICE_SIZE_V1;
    core->resource_service.handle = (void *)core;
    core->resource_service.read = core_resource_read;

    core->log_service.abi_version = PAGE_ABI_VERSION;
    core->log_service.struct_size = PAGE_ABI_LOG_SERVICE_SIZE_V1;
    core->log_service.handle = (void *)core;
    core->log_service.write = core_log_write;

    core->services.abi_version = PAGE_ABI_VERSION;
    core->services.struct_size = (uint32_t)sizeof(page_services_t);
    core->services.gfx = &core->gfx_service;
    core->services.text = &core->text_service;
    core->services.input = &core->input_service;
    core->services.storage = &core->storage_service;
    core->services.resources = &core->resource_service;
    core->services.log = &core->log_service;
    core->services.ui = &core->ui_service;
    return PAGE_CORE_RC_OK;
}

void page_core_deinit(page_core_t *core)
{
    if (core == (page_core_t *)0) {
        return;
    }
    core_unwind(core, PAGE_EXIT_CORE_SHUTDOWN, PAGE_CORE_MODE_EMPTY);
    core->depth = 0u;
    core->focused = 0u;
    core->service_entry = (const page_validated_entry_t *)0;
}

int32_t page_core_open_root(page_core_t *core, const char *page_id)
{
    const page_validated_entry_t *validated;
    int32_t rc;

    if (core == (page_core_t *)0 ||
        core->registry == (const page_registry_t *)0 ||
        page_id == (const char *)0) {
        return PAGE_CORE_ERR_ARG;
    }
    if ((core->mode != PAGE_CORE_MODE_EMPTY &&
         core->mode != PAGE_CORE_MODE_NATIVE_FALLBACK) ||
        core->depth != 0u) {
        return PAGE_CORE_ERR_STATE;
    }
    validated = page_registry_find(core->registry, page_id);
    if (validated == (const page_validated_entry_t *)0) {
        return PAGE_CORE_ERR_NOT_FOUND;
    }
    if (validated->descriptor->parent_id != (const char *)0 &&
        validated->descriptor->parent_id[0] != '\0') {
        return PAGE_CORE_ERR_NOT_ROOT;
    }
    rc = core_push_entry(core, validated);
    if (rc != PAGE_CORE_RC_OK) {
        return rc;
    }
    return PAGE_CORE_RC_OK;
}

int32_t page_core_dispatch(page_core_t *core, page_input_t input,
                           uint32_t source)
{
    page_stack_entry_t *entry;
    const page_descriptor_t *desc;
    const page_ops_t *ops;
    int32_t rc;

    if (core == (page_core_t *)0) {
        return PAGE_CORE_ERR_ARG;
    }
    if (core->in_render != 0u || core->in_action != 0u ||
        core->in_event != 0u) {
        core_log_msg(core, PAGE_LOG_ERROR, "dispatch:rejected:reentrant");
        core->reentrant_drops++;
        return PAGE_CORE_ERR_STATE;
    }

    if (core->mode == PAGE_CORE_MODE_SUSPENDED) {
        if (input == PAGE_INPUT_RESUME) {
            if (core->depth == 0u) {
                return PAGE_CORE_ERR_STATE;
            }
            entry = &core->stack[core->depth - 1u];
            ops = entry->validated->ops;
            core->service_entry = entry->validated;
            core_instance_focus(&entry->instance, 1);
            core->mode = PAGE_CORE_MODE_ACTIVE;
            core->focused = 1u;
            if (ops != (const page_ops_t *)0 && ops->resume != 0) {
                core->in_action = 1u;
                rc = ops->resume(&entry->instance);
                core->in_action = 0u;
                core->last_page_result = rc;
                if (rc != PAGE_RC_OK) {
                    core_event_unbind(entry);
                    return (rc < 0) ? PAGE_CORE_ERR_PAGE_ACTION
                                    : PAGE_CORE_ERR_BAD_RESULT;
                }
            }
            /* L5: resume snapshot (terminal first, else latest progress). */
            if (core->in_event == 0u && core->depth > 0u &&
                &core->stack[core->depth - 1u] == entry) {
                int delivered = 0;
                (void)core_event_deliver_one(core, entry, &delivered);
            }
            return PAGE_CORE_RC_RESUMED;
        }
        if (input == PAGE_INPUT_OFF) {
            return page_core_return_to_native(core,
                                              PAGE_EXIT_NATIVE_FALLBACK);
        }
        return PAGE_CORE_RC_NOT_HANDLED;
    }

    if (core->mode != PAGE_CORE_MODE_ACTIVE || core->depth == 0u) {
        return PAGE_CORE_RC_NOT_HANDLED;
    }

    entry = &core->stack[core->depth - 1u];
    desc = entry->validated->descriptor;
    ops = entry->validated->ops;
    core->service_entry = entry->validated;

    switch (input) {
    case PAGE_INPUT_SUSPEND:
        entry->instance.flags |= PAGE_INSTANCE_FLAG_SUSPENDED;
        core_instance_focus(&entry->instance, 0);
        if (ops != (const page_ops_t *)0 && ops->suspend != 0) {
            core->in_action = 1u;
            rc = ops->suspend(&entry->instance, PAGE_SUSPEND_USER_HIDE);
            core->in_action = 0u;
            core->last_page_result = rc;
        }
        core->mode = PAGE_CORE_MODE_SUSPENDED;
        core->focused = 0u;
        if (core->backend != (const page_render_backend_t *)0 &&
            core->backend->set_visible != 0) {
            core->backend->set_visible(core->backend->ctx, 0u);
        }
        return PAGE_CORE_RC_SUSPENDED;

    case PAGE_INPUT_OFF:
        return page_core_return_to_native(core,
                                          PAGE_EXIT_NATIVE_FALLBACK);

    case PAGE_INPUT_BACK:
        if (core->depth > 1u) {
            rc = core_pop_top(core, PAGE_EXIT_POP);
            if (rc != PAGE_CORE_RC_OK) {
                return rc;
            }
            return PAGE_CORE_RC_POPPED;
        }
        return page_core_return_to_native(core,
                                          PAGE_EXIT_NATIVE_FALLBACK);

    case PAGE_INPUT_UP:
    case PAGE_INPUT_DOWN:
    case PAGE_INPUT_LEFT:
    case PAGE_INPUT_RIGHT:
    case PAGE_INPUT_CONFIRM:
        if (desc->page_type == PAGE_TYPE_DECLARATIVE) {
            return core_decl_dispatch(core, input);
        }
        return core_custom_dispatch(core, entry, input, source);

    default:
        return PAGE_CORE_RC_NOT_HANDLED;
    }
}

int32_t page_core_render(page_core_t *core)
{
    page_stack_entry_t *entry;
    const page_descriptor_t *desc;
    page_backend_frame_t frame;
    int32_t page_rc = PAGE_CORE_RC_OK;
    int32_t end_rc;
    int strict;

    if (core == (page_core_t *)0 ||
        core->backend == (const page_render_backend_t *)0) {
        return PAGE_CORE_ERR_ARG;
    }
    if (core->in_render != 0u || core->in_action != 0u ||
        core->in_event != 0u) {
        core_log_msg(core, PAGE_LOG_ERROR, "render:rejected:reentrant");
        core->reentrant_drops++;
        return PAGE_CORE_ERR_STATE;
    }
    if (core->mode != PAGE_CORE_MODE_ACTIVE || core->depth == 0u) {
        if (core->backend->set_visible != 0) {
            core->backend->set_visible(core->backend->ctx, 0u);
        }
        return PAGE_CORE_RC_OK;
    }

    entry = &core->stack[core->depth - 1u];
    desc = entry->validated->descriptor;
    strict = (entry->validated->strict != 0u) ? 1 : 0;
    core->service_entry = entry->validated;
    core->frame_index++;
    core->frame_draw_ops = 0u;
    core->frame_text_bytes = 0u;
    core->frame_budget_exceeded = 0u;
    core->backend_error = 0u;
    core->last_page_result = PAGE_RC_OK;

    core_zero(&frame, (uint32_t)sizeof(frame));
    frame.abi_version = (entry->validated->abi_version != 0u)
                            ? entry->validated->abi_version
                            : PAGE_ABI_VERSION;
    frame.struct_size = (uint32_t)sizeof(frame);
    frame.width = PAGE_ABI_FRAME_WIDTH;
    frame.height = PAGE_ABI_FRAME_HEIGHT;
    frame.frame_index = core->frame_index;
    frame.page_type = desc->page_type;
    frame.page_id = desc->page_id;
    frame.title = desc->title;

    if (core->backend->begin_frame == 0) {
        return PAGE_CORE_ERR_BACKEND;
    }
    if (core->backend->begin_frame(core->backend->ctx, &frame) != PAGE_RC_OK) {
        return PAGE_CORE_ERR_BACKEND;
    }

    if (desc->page_type == PAGE_TYPE_DECLARATIVE) {
        page_decl_view_t view;
        core_zero(&view, (uint32_t)sizeof(view));
        view.descriptor = desc;
        view.decl = desc->decl;
        view.cursor = entry->cursor;
        view.scroll = entry->scroll;
        view.focused = 1u;
        view.frame_index = core->frame_index;
        if (core->backend->present_declarative == 0) {
            core->backend_error = 1u;
        } else if (core->backend->present_declarative(core->backend->ctx,
                                                       &view) != PAGE_RC_OK) {
            core->backend_error = 1u;
        }
        page_rc = PAGE_CORE_RC_OK;
    } else {
        const page_ops_t *ops = entry->validated->ops;
        int32_t rc;
        core->in_custom_render = 1u;
        core->in_render = 1u;
        core->render_strict = (uint32_t)strict;
        if (strict != 0) {
            /* Implicit frame transaction (r4 B/D): fresh context per call. */
            core->frame.slot_mask_list = 0u;
            core->frame.slot_mask_option = 0u;
            core->frame.failed = 0u;
            core->frame.focus_used = (core->template_focus != 0u) ? 1u : 0u;
            core->template_focus = 0u;
            if (ops == (const page_ops_t *)0 || ops->render == 0) {
                rc = PAGE_RC_ERR_UNSUPPORTED;
            } else {
                rc = ops->render(&entry->instance, &core->gfx_service);
            }
        } else {
            core->legacy_gfx_service.abi_version =
                (entry->validated->abi_version != 0u)
                    ? entry->validated->abi_version
                    : PAGE_ABI_VERSION_MAKE(PAGE_ABI_MAJOR, 0u);
            if (ops == (const page_ops_t *)0 || ops->render == 0) {
                rc = PAGE_RC_ERR_UNSUPPORTED;
            } else {
                rc = ops->render(&entry->instance,
                                 &core->legacy_gfx_service);
            }
        }
        core->in_custom_render = 0u;
        core->in_render = 0u;
        core->render_strict = 0u;
        core->last_page_result = rc;
        if (rc == PAGE_RC_OK || rc == PAGE_RC_REDRAW) {
            page_rc = PAGE_CORE_RC_OK;
        } else if (rc == PAGE_RC_ERR_BUDGET) {
            page_rc = PAGE_CORE_ERR_DRAW_BUDGET;
        } else if (rc < 0) {
            page_rc = PAGE_CORE_ERR_PAGE_RENDER;
        } else {
            page_rc = PAGE_CORE_ERR_BAD_RESULT;
        }
    }

    if (core->frame_budget_exceeded != 0u) {
        page_rc = PAGE_CORE_ERR_DRAW_BUDGET;
    } else if (core->backend_error != 0u) {
        page_rc = PAGE_CORE_ERR_BACKEND;
    }

    core->last_draw_ops = core->frame_draw_ops;
    core->last_text_bytes = core->frame_text_bytes;
    end_rc = (core->backend->end_frame != 0)
                 ? core->backend->end_frame(core->backend->ctx, page_rc)
                 : PAGE_RC_ERR_UNSUPPORTED;
    if (end_rc != PAGE_RC_OK && page_rc == PAGE_CORE_RC_OK) {
        page_rc = PAGE_CORE_ERR_BACKEND;
    }
    if (page_rc == PAGE_CORE_RC_OK && core->backend->set_visible != 0) {
        core->backend->set_visible(core->backend->ctx, 1u);
    }
    return page_rc;
}

int32_t page_core_return_to_native(page_core_t *core, uint32_t reason)
{
    if (core == (page_core_t *)0) {
        return PAGE_CORE_ERR_ARG;
    }
    core_unwind(core, reason, PAGE_CORE_MODE_NATIVE_FALLBACK);
    return PAGE_CORE_RC_NATIVE_FALLBACK;
}

page_core_mode_t page_core_mode(const page_core_t *core)
{
    return (core != (const page_core_t *)0) ? core->mode
                                            : PAGE_CORE_MODE_EMPTY;
}

uint32_t page_core_stack_depth(const page_core_t *core)
{
    return (core != (const page_core_t *)0) ? core->depth : 0u;
}

int page_core_is_focused(const page_core_t *core)
{
    return (core != (const page_core_t *)0 &&
            core->mode == PAGE_CORE_MODE_ACTIVE && core->depth > 0u &&
            core->focused != 0u)
               ? 1
               : 0;
}

const char *page_core_current_page_id(const page_core_t *core)
{
    if (core == (const page_core_t *)0 || core->depth == 0u) {
        return (const char *)0;
    }
    return core->stack[core->depth - 1u].validated->descriptor->page_id;
}

const char *page_core_page_id_at(const page_core_t *core, uint32_t stack_index)
{
    if (core == (const page_core_t *)0 || stack_index >= core->depth) {
        return (const char *)0;
    }
    return core->stack[stack_index].validated->descriptor->page_id;
}

uint32_t page_core_cursor(const page_core_t *core)
{
    if (core == (const page_core_t *)0 || core->depth == 0u) {
        return 0u;
    }
    return core->stack[core->depth - 1u].cursor;
}

uint32_t page_core_scroll(const page_core_t *core)
{
    if (core == (const page_core_t *)0 || core->depth == 0u) {
        return 0u;
    }
    return core->stack[core->depth - 1u].scroll;
}

uint32_t page_core_frame_index(const page_core_t *core)
{
    return (core != (const page_core_t *)0) ? core->frame_index : 0u;
}

uint32_t page_core_last_draw_ops(const page_core_t *core)
{
    return (core != (const page_core_t *)0) ? core->last_draw_ops : 0u;
}

uint32_t page_core_last_text_bytes(const page_core_t *core)
{
    return (core != (const page_core_t *)0) ? core->last_text_bytes : 0u;
}

int32_t page_core_last_page_result(const page_core_t *core)
{
    return (core != (const page_core_t *)0) ? core->last_page_result
                                            : PAGE_RC_ERR_STATE;
}

uint32_t page_core_arena_used(const page_core_t *core)
{
    return (core != (const page_core_t *)0) ? page_arena_used(&core->arena)
                                            : 0u;
}

const page_descriptor_t *page_core_root_at(const page_core_t *core,
                                            uint32_t index)
{
    uint32_t i;
    uint32_t seen = 0u;
    if (core == (const page_core_t *)0 ||
        core->registry == (const page_registry_t *)0) {
        return (const page_descriptor_t *)0;
    }
    for (i = 0u; i < core->registry->count; ++i) {
        const page_descriptor_t *d = core->registry->entries[i].descriptor;
        if (d->parent_id == (const char *)0 || d->parent_id[0] == '\0') {
            if (seen == index) {
                return d;
            }
            seen++;
        }
    }
    return (const page_descriptor_t *)0;
}

const page_descriptor_t *page_core_child_at(const page_core_t *core,
                                             const char *parent_id,
                                             uint32_t index)
{
    uint32_t i;
    uint32_t seen = 0u;
    if (core == (const page_core_t *)0 ||
        core->registry == (const page_registry_t *)0 ||
        parent_id == (const char *)0) {
        return (const page_descriptor_t *)0;
    }
    for (i = 0u; i < core->registry->count; ++i) {
        const page_descriptor_t *d = core->registry->entries[i].descriptor;
        if (d->parent_id != (const char *)0 &&
            core_streq(d->parent_id, parent_id)) {
            if (seen == index) {
                return d;
            }
            seen++;
        }
    }
    return (const page_descriptor_t *)0;
}