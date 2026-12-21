/* mock_render_b.c - "SD native composite image" renderer mock (host only).
 * Collects semantic commands for a frame and bakes them into composite-image
 * style asset/glyph entries at end_frame(). The page-facing commands are the
 * same as for mock A; only this host backend implementation differs.
 * Legacy output lines are frozen; v1.1 strict styles add SEM|... lines that
 * are byte-identical to backend A's canonical semantic lines. */
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "mock_render.h"

#define MOCK_TRACE_CAP 131072u
#define MOCK_PENDING_MAX 128u
#define MOCK_TEXT_MAX 256u

typedef struct pending_cmd {
    uint32_t kind; /* 1=panel, 2=selection, 3=text */
    uint16_t style;
    uint16_t state;
    uint16_t flags;
    page_rect_t rect;
    char text[MOCK_TEXT_MAX];
} pending_cmd_t;

static char g_trace[MOCK_TRACE_CAP];
static uint32_t g_trace_len;
static uint32_t g_draw_ops;
static uint32_t g_decl_calls;
static uint32_t g_frames;
static uint32_t g_visible;
static pending_cmd_t g_pending[MOCK_PENDING_MAX];
static uint32_t g_pending_count;

static void trace_append(const char *fmt, ...)
{
    char tmp[512];
    va_list ap;
    int n;
    uint32_t copy;
    uint32_t i;

    va_start(ap, fmt);
    n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n <= 0) {
        return;
    }
    copy = (uint32_t)n;
    if (copy >= (uint32_t)sizeof(tmp)) {
        copy = (uint32_t)sizeof(tmp) - 1u;
    }
    for (i = 0u; i < copy && g_trace_len + 1u < MOCK_TRACE_CAP; ++i) {
        g_trace[g_trace_len++] = tmp[i];
    }
    g_trace[g_trace_len] = '\0';
}

static void copy_text(char *dst, uint32_t cap, const char *src)
{
    uint32_t i = 0u;
    if (cap == 0u) {
        return;
    }
    if (src != (const char *)0) {
        while (src[i] != '\0' && i + 1u < cap) {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

static pending_cmd_t *pending_next(void)
{
    if (g_pending_count >= MOCK_PENDING_MAX) {
        return (pending_cmd_t *)0;
    }
    return &g_pending[g_pending_count++];
}

static const char *panel_style_name(uint16_t style)
{
    switch (style) {
    case PAGE_PANEL_BODY: return "BODY";
    case PAGE_PANEL_ROW: return "ROW";
    case PAGE_PANEL_TOGGLE_TRACK: return "TOGGLE_TRACK";
    case PAGE_PANEL_FOOTER: return "FOOTER";
    case PAGE_PANEL_OPTION_ROW: return "OPTION_ROW";
    case PAGE_PANEL_RADIO: return "RADIO";
    case PAGE_PANEL_OPTION_BOX: return "OPTION_BOX";
    case PAGE_PANEL_PROGRESS: return "PROGRESS";
    case PAGE_PANEL_BUTTON: return "BUTTON";
    case PAGE_PANEL_TRIANGLE: return "TRIANGLE";
    case PAGE_PANEL_TICK_MARK: return "TICK_MARK";
    default: return "UNKNOWN";
    }
}

static int32_t mock_begin_frame(void *ctx, const page_backend_frame_t *frame)
{
    (void)ctx;
    if (frame == (const page_backend_frame_t *)0) {
        return PAGE_RC_ERR_ARG;
    }
    g_frames++;
    g_pending_count = 0u;
    trace_append("B|comp_begin|idx=%u|type=%s|page=%s\n",
                 (unsigned)frame->frame_index,
                 (frame->page_type == PAGE_TYPE_DECLARATIVE) ? "decl" : "custom",
                 frame->page_id);
    return PAGE_RC_OK;
}

static int32_t mock_draw_panel(void *ctx, const page_draw_panel_t *cmd)
{
    pending_cmd_t *p;
    (void)ctx;
    g_draw_ops++;
    p = pending_next();
    if (p == (pending_cmd_t *)0) {
        return PAGE_RC_ERR_BUDGET;
    }
    p->kind = 1u;
    p->style = cmd->style;
    p->state = cmd->state;
    p->flags = cmd->flags;
    p->rect = cmd->rect;
    p->text[0] = '\0';
    return PAGE_RC_OK;
}

static int32_t mock_draw_selection(void *ctx,
                                   const page_draw_selection_t *cmd)
{
    pending_cmd_t *p;
    (void)ctx;
    g_draw_ops++;
    p = pending_next();
    if (p == (pending_cmd_t *)0) {
        return PAGE_RC_ERR_BUDGET;
    }
    p->kind = 2u;
    p->style = cmd->style;
    p->state = cmd->state;
    p->flags = cmd->flags;
    p->rect = cmd->rect;
    p->text[0] = '\0';
    return PAGE_RC_OK;
}

static int32_t mock_draw_text(void *ctx, const page_draw_text_t *cmd)
{
    pending_cmd_t *p;
    (void)ctx;
    g_draw_ops++;
    p = pending_next();
    if (p == (pending_cmd_t *)0) {
        return PAGE_RC_ERR_BUDGET;
    }
    p->kind = 3u;
    p->style = cmd->style;
    p->state = 0u;
    p->flags = cmd->flags;
    p->rect = cmd->rect;
    copy_text(p->text, MOCK_TEXT_MAX, cmd->utf8);
    return PAGE_RC_OK;
}

static int32_t mock_end_frame(void *ctx, int32_t result)
{
    uint32_t i;
    uint32_t last_option_focus = 0u;
    (void)ctx;
    trace_append("B|comp_bake|ops=%u|rc=%d\n",
                 (unsigned)g_pending_count, (int)result);
    for (i = 0u; i < g_pending_count; ++i) {
        const pending_cmd_t *p = &g_pending[i];
        if (p->kind == 1u) {
            if (p->style == PAGE_PANEL_OPTION_ROW) {
                last_option_focus = (p->state & 1u) ? 1u : 0u;
            }
            if (p->style >= PAGE_PANEL_OPTION_ROW || p->flags != 0u) {
                trace_append("SEM|panel|%s|state=%u|flags=%u|rect=%d,%d,%u,%u\n",
                             panel_style_name(p->style), (unsigned)p->state,
                             (unsigned)p->flags, (int)p->rect.x,
                             (int)p->rect.y, (unsigned)p->rect.w,
                             (unsigned)p->rect.h);
                if (p->style == PAGE_PANEL_RADIO) {
                    unsigned checked = p->state & 1u;
                    unsigned focused = last_option_focus;
                    const char *appear = focused ? "solid"
                                                 : (checked ? "ring_dot"
                                                            : "ring");
                    const char *dot = (!focused && checked) ? "#BB3300"
                                                            : "none";
                    trace_append(
                        "SEM|radio|checked=%u|row_focused=%u|appear=%s|disc=#BBBBBB|dot=%s\n",
                        checked, focused, appear, dot);
                }
            }
            trace_append("B|asset|panel_%s|state=%u|rect=%d,%d,%u,%u\n",
                         (p->style == PAGE_PANEL_TOGGLE_TRACK)
                             ? "toggle_track"
                             : ((p->style == PAGE_PANEL_BODY) ? "body" : "row"),
                         (unsigned)p->state, (int)p->rect.x, (int)p->rect.y,
                         (unsigned)p->rect.w, (unsigned)p->rect.h);
        } else if (p->kind == 2u) {
            trace_append("B|asset|focus_frame|style=%u|rect=%d,%d,%u,%u\n",
                         (unsigned)p->style, (int)p->rect.x, (int)p->rect.y,
                         (unsigned)p->rect.w, (unsigned)p->rect.h);
        } else {
            if (p->style >= PAGE_TEXT_DIALOG_TITLE || p->flags != 0u) {
                trace_append("SEM|text|style=%u|flags=%u|rect=%d,%d,%u,%u|%s\n",
                             (unsigned)p->style, (unsigned)p->flags,
                             (int)p->rect.x, (int)p->rect.y,
                             (unsigned)p->rect.w, (unsigned)p->rect.h,
                             p->text);
            }
            trace_append("B|glyphpack|style=%u|rect=%d,%d,%u,%u|%s\n",
                         (unsigned)p->style, (int)p->rect.x, (int)p->rect.y,
                         (unsigned)p->rect.w, (unsigned)p->rect.h, p->text);
        }
    }
    return PAGE_RC_OK;
}

static int32_t mock_present_declarative(void *ctx,
                                        const page_decl_view_t *view)
{
    (void)ctx;
    g_decl_calls++;
    trace_append("B|compose|bundle=%s|page=%s|cursor=%u|scroll=%u|items=%u|focused=%u\n",
                 (view->decl->layout == PAGE_LAYOUT_GRID) ? "sd_grid"
                                                          : "sd_list",
                 view->descriptor->page_id,
                 (unsigned)view->cursor, (unsigned)view->scroll,
                 (unsigned)view->decl->item_count,
                 (unsigned)view->focused);
    return PAGE_RC_OK;
}

static void mock_set_visible(void *ctx, uint32_t visible)
{
    (void)ctx;
    g_visible = visible;
    trace_append("B|layer|visible=%u\n", (unsigned)visible);
}

static void mock_reset(void *ctx)
{
    (void)ctx;
    page_mock_reset();
}

static uint32_t mock_measure_text(void *ctx, uint16_t style,
                                  const char *utf8)
{
    (void)ctx;
    return mock_measure_font((uint32_t)style, utf8);
}

static int32_t mock_final_check(void *ctx, const page_rect_t *rect,
                                uint32_t kind)
{
    (void)ctx;
    (void)kind;
    if (rect == (const page_rect_t *)0 || rect->w == 0u || rect->h == 0u) {
        return PAGE_RC_ERR_DRAW_REGION;
    }
    if ((int32_t)rect->x < 0 || (int32_t)rect->y < 0 ||
        (int32_t)rect->x + (int32_t)rect->w > (int32_t)PAGE_ABI_FRAME_W ||
        (int32_t)rect->y + (int32_t)rect->h > (int32_t)PAGE_ABI_FRAME_H) {
        return PAGE_RC_ERR_DRAW_REGION;
    }
    return PAGE_RC_OK;
}

static const page_render_backend_t g_backend = {
    "mock-b",
    (void *)0,
    mock_begin_frame,
    mock_draw_panel,
    mock_draw_selection,
    mock_draw_text,
    mock_end_frame,
    mock_present_declarative,
    mock_set_visible,
    mock_reset,
    mock_measure_text,
    mock_final_check
};

const page_render_backend_t *page_mock_backend(void)
{
    return &g_backend;
}

void page_mock_reset(void)
{
    memset(g_trace, 0, sizeof(g_trace));
    memset(g_pending, 0, sizeof(g_pending));
    g_trace_len = 0u;
    g_draw_ops = 0u;
    g_decl_calls = 0u;
    g_frames = 0u;
    g_visible = 0u;
    g_pending_count = 0u;
}

const char *page_mock_trace(void)
{
    return g_trace;
}

uint32_t page_mock_draw_ops_count(void)
{
    return g_draw_ops;
}

uint32_t page_mock_decl_calls(void)
{
    return g_decl_calls;
}

uint32_t page_mock_frames(void)
{
    return g_frames;
}

uint32_t page_mock_visible(void)
{
    return g_visible;
}
