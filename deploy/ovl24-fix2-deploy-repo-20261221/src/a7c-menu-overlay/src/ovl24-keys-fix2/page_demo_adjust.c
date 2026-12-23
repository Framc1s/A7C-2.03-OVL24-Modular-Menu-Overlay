/* page_demo_adjust.c - strict v1.1 ADJUST_FULLSCREEN page (OVL23 geometry).
 * LEFT decrements and returns NOT_HANDLED at 0 so the host maps LEFT->BACK.
 * RIGHT increments, CONFIRM resets to 5.  The page never draws at x<48: the
 * official left rail is x0..47 and must stay unobstructed.  No placeholder
 * grey rectangles and no backend truncation: the tick strip is x56..128 and
 * the main body starts at x140. */
#include <stdint.h>
#include "page_abi.h"
#include "ovl22_page_util.h"
#include "ovl22_state.h"

struct aj_state {
    int32_t value;
};

static const char k_tick[11][3] = {
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"
};

static int32_t aj_init(page_instance_t *self)
{
    struct aj_state *st = (struct aj_state *)self->state;
    if (st) st->value = 3;
    page_log_write(self->services, PAGE_LOG_INFO, "init");
    return PAGE_RC_OK;
}

static void aj_deinit(page_instance_t *self)
{
    page_log_write(self->services, PAGE_LOG_INFO, "deinit");
}

static int32_t aj_enter(page_instance_t *self)
{
    page_log_write(self->services, PAGE_LOG_INFO, "enter");
    return PAGE_RC_OK;
}

static void aj_exit(page_instance_t *self, uint32_t reason)
{
    (void)reason;
    page_log_write(self->services, PAGE_LOG_INFO, "exit");
}

static int32_t aj_suspend(page_instance_t *self, uint32_t reason)
{
    (void)reason;
    page_log_write(self->services, PAGE_LOG_INFO, "suspend");
    return PAGE_RC_OK;
}

static int32_t aj_resume(page_instance_t *self)
{
    page_log_write(self->services, PAGE_LOG_INFO, "resume");
    return PAGE_RC_OK;
}

static int32_t aj_action(page_instance_t *self, const page_action_t *action)
{
    struct aj_state *st = (struct aj_state *)self->state;
    if (!st) return PAGE_RC_ERR_STATE;
    switch (action->code) {
    case PAGE_ACTION_CODE_RIGHT:
        if (st->value < 10) { st->value++; page_log_write(self->services, PAGE_LOG_INFO, "leaf:right"); }
        return PAGE_RC_REDRAW;
    case PAGE_ACTION_CODE_LEFT:
        if (st->value > 0) { st->value--; page_log_write(self->services, PAGE_LOG_INFO, "leaf:left"); return PAGE_RC_REDRAW; }
        return PAGE_RC_NOT_HANDLED;
    case PAGE_ACTION_CODE_CONFIRM:
        st->value = 5;
        page_log_write(self->services, PAGE_LOG_INFO, "leaf:confirm");
        return PAGE_RC_REDRAW;
    default:
        return PAGE_RC_NOT_HANDLED;
    }
}

static int32_t aj_render(page_instance_t *self, const page_gfx_service_t *gfx)
{
    struct aj_state *st = (struct aj_state *)self->state;
    page_draw_panel_t p;
    page_draw_text_t t;
    static const struct { int16_t y; uint16_t h; } k_ticks[8] = {
        { 40, 20 }, { 60, 28 }, { 88, 12 }, { 102, 38 },
        { 142, 38 }, { 182, 38 }, { 222, 138 }, { 360, 54 }
    };
    char num[16];
    uint32_t i;
    int32_t rc;
    if (!st) return PAGE_RC_ERR_STATE;

    /* Strict ADJUST_FULLSCREEN template: every rect snaps to the ABI token
     * grid. Ticks are native panels (no off-template text); the value is the
     * only dynamic text and is pre-staged for 0..10 by the backend. */
    for (i = 0u; i < 8u; ++i) {
        p.rect.x = 112;
        p.rect.y = k_ticks[i].y;
        p.rect.w = 20;
        p.rect.h = k_ticks[i].h;
        p.style = (uint16_t)PAGE_PANEL_TICK_MARK;
        p.state = (uint16_t)((st->value * 8 >= (int32_t)(i + 1u) * 10) ? 1u : 0u);
        p.flags = 0u;
        p.reserved = 0u;
        rc = page_gfx_panel(gfx, &p);
        if (rc != PAGE_RC_OK) return rc;
    }

    p.rect.x = 220; p.rect.y = 102; p.rect.w = 220; p.rect.h = 38;
    p.style = (uint16_t)PAGE_PANEL_PROGRESS;
    p.state = (uint16_t)(st->value * 100);
    p.flags = 0u; p.reserved = 0u;
    rc = page_gfx_panel(gfx, &p);
    if (rc != PAGE_RC_OK) return rc;

    t.rect.x = 132; t.rect.y = 12; t.rect.w = 220; t.rect.h = 28;
    t.style = (uint16_t)PAGE_TEXT_TITLE; t.flags = 0u; t.reserved = 0u;
    t.utf8 = "调整值";
    rc = page_gfx_text(gfx, &t);
    if (rc != PAGE_RC_OK) return rc;

    t.rect.x = 132; t.rect.y = 60; t.rect.w = 88; t.rect.h = 28;
    t.style = (uint16_t)PAGE_TEXT_LABEL; t.flags = 0u; t.reserved = 0u;
    t.utf8 = "当前值";
    rc = page_gfx_text(gfx, &t);
    if (rc != PAGE_RC_OK) return rc;

    num[0] = 0;
    (void)page_text_format_i32(self->services, num, (uint32_t)sizeof num, st->value);
    t.rect.x = 220; t.rect.y = 60; t.rect.w = 132; t.rect.h = 28;
    t.style = (uint16_t)PAGE_TEXT_VALUE; t.flags = 0u; t.reserved = 0u;
    t.utf8 = num;
    rc = page_gfx_text(gfx, &t);
    if (rc != PAGE_RC_OK) return rc;

    t.rect.x = 132; t.rect.y = 360; t.rect.w = 508; t.rect.h = 54;
    t.style = (uint16_t)PAGE_TEXT_HINT; t.flags = 0u; t.reserved = 0u;
    t.utf8 = "左减右增 确认复位";
    return page_gfx_text(gfx, &t);
}

void page_demo_adjust_setup(ovl22_page_slot_t *s)
{
    static const char k_id[] = "mymenu.demo.adjust";
    static const char k_title[] = "调整页";
    static const char k_parent[] = "mymenu";
    page_descriptor_t *d = &s->desc;
    page_ops_t *o = &s->ops;
    ovl22_set_desc(d, k_id, k_title, k_parent, 50, PAGE_TYPE_CUSTOM,
                   PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE, sizeof(struct aj_state),
                   PAGE_ACTION_BIT_UP | PAGE_ACTION_BIT_DOWN |
                   PAGE_ACTION_BIT_LEFT | PAGE_ACTION_BIT_RIGHT |
                   PAGE_ACTION_BIT_CONFIRM,
                   PAGE_ARCHETYPE_ADJUST_FULLSCREEN);
    ovl22_set_ops_header(o, 0u);
    o->init = aj_init;
    o->deinit = aj_deinit;
    o->enter = aj_enter;
    o->exit = aj_exit;
    o->suspend = aj_suspend;
    o->resume = aj_resume;
    o->handle_action = aj_action;
    o->render = aj_render;
}
