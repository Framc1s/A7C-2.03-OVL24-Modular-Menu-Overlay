/* page_demo_progress.c - strict v1.1 PROGRESS_RESULT + HOST_EVENTS page.
 * The host bridge emits an offline, side-effect-free progress sequence
 * (PROGRESS 250 -> 620 -> DONE).  A second suspended probe exercises the core
 * single-slot event merge and terminal latch; resume delivers only the
 * terminal snapshot.  No camera/USB/SD operation is performed.
 */
#include <stdint.h>
#include "page_abi.h"
#include "ovl22_page_util.h"
#include "ovl22_state.h"

struct pg_state {
    int32_t bar;
    int32_t status;      /* 0 progress, 1 done, 2 failed, 3 cancelled */
    int32_t last_value;
    uint32_t events;
};

static unsigned pg_append(char *d, unsigned n, unsigned cap, const char *s)
{
    while (s && *s && n + 1u < cap) d[n++] = *s++;
    if (cap > 0u) d[n] = 0;
    return n;
}

static int32_t pg_init(page_instance_t *self)
{
    page_log_write(self->services, PAGE_LOG_INFO, "init");
    return PAGE_RC_OK;
}

static void pg_deinit(page_instance_t *self)
{
    page_log_write(self->services, PAGE_LOG_INFO, "deinit");
}

static int32_t pg_enter(page_instance_t *self)
{
    page_log_write(self->services, PAGE_LOG_INFO, "enter");
    return PAGE_RC_OK;
}

static void pg_exit(page_instance_t *self, uint32_t reason)
{
    (void)reason;
    page_log_write(self->services, PAGE_LOG_INFO, "exit");
}

static int32_t pg_suspend(page_instance_t *self, uint32_t reason)
{
    (void)reason;
    page_log_write(self->services, PAGE_LOG_INFO, "suspend");
    return PAGE_RC_OK;
}

static int32_t pg_resume(page_instance_t *self)
{
    page_log_write(self->services, PAGE_LOG_INFO, "resume");
    return PAGE_RC_OK;
}

static int32_t pg_action(page_instance_t *self, const page_action_t *action)
{
    struct pg_state *st = (struct pg_state *)self->state;
    if (!st) return PAGE_RC_ERR_STATE;
    if (action->code == PAGE_ACTION_CODE_CONFIRM) {
        st->bar = 0;
        st->status = 0;
        st->last_value = 0;
        st->events = 0u;
        page_log_write(self->services, PAGE_LOG_INFO, "leaf:restart");
        return PAGE_RC_REDRAW;
    }
    return PAGE_RC_NOT_HANDLED;
}

static int32_t pg_event(page_instance_t *self, const page_host_event_t *event)
{
    struct pg_state *st = (struct pg_state *)self->state;
    char msg[64];
    char num[16];
    unsigned n;
    if (!st) return PAGE_RC_ERR_STATE;
    st->events++;
    switch (event->kind) {
    case PAGE_HOST_EVENT_PROGRESS:
        st->bar = event->value;
        st->status = 0;
        break;
    case PAGE_HOST_EVENT_DONE:
        st->bar = 1000;
        st->status = 1;
        break;
    case PAGE_HOST_EVENT_FAILED:
        st->status = 2;
        st->last_value = event->value;
        break;
    case PAGE_HOST_EVENT_CANCELLED:
        st->status = 3;
        break;
    default:
        break;
    }
    msg[0] = 0; n = 0u;
    n = pg_append(msg, n, (unsigned)sizeof msg, "ev:");
    num[0] = 0;
    (void)page_text_format_i32(self->services, num, (uint32_t)sizeof num, (int32_t)event->kind);
    n = pg_append(msg, n, (unsigned)sizeof msg, num);
    n = pg_append(msg, n, (unsigned)sizeof msg, ":v");
    num[0] = 0;
    (void)page_text_format_i32(self->services, num, (uint32_t)sizeof num, event->value);
    n = pg_append(msg, n, (unsigned)sizeof msg, num);
    n = pg_append(msg, n, (unsigned)sizeof msg, ":seq");
    num[0] = 0;
    (void)page_text_format_i32(self->services, num, (uint32_t)sizeof num, (int32_t)event->seq);
    (void)pg_append(msg, n, (unsigned)sizeof msg, num);
    page_log_write(self->services, PAGE_LOG_INFO, msg);
    return PAGE_RC_REDRAW;
}

static int32_t pg_render(page_instance_t *self, const page_gfx_service_t *gfx)
{
    struct pg_state *st = (struct pg_state *)self->state;
    page_draw_panel_t p;
    page_draw_text_t t;
    char val[32];
    char num[16];
    const char *hint;
    unsigned n;
    int32_t rc;
    if (!st) return PAGE_RC_ERR_STATE;

    /* Strict PROGRESS_RESULT template geometry (snapped to ABI tokens):
     *   title  (136, 60,400,28)  value (136, 88,238,22, right aligned)
     *   bar    (136,150,400,24)  tick  (136,110,238,4)
     *   hint   (136,220,504,56)
     * All slots keep the same y in every state, so nothing overlaps. */
    t.rect.x = 136; t.rect.y = 60; t.rect.w = 400; t.rect.h = 28;
    t.style = (uint16_t)PAGE_TEXT_TITLE; t.flags = 0u; t.reserved = 0u;
    t.utf8 = "离线进度示例";
    rc = page_gfx_text(gfx, &t);
    if (rc != PAGE_RC_OK) return rc;

    val[0] = 0; n = 0u;
    if (st->status == 1) {
        n = pg_append(val, n, (unsigned)sizeof val, "完成 1000");
    } else if (st->status == 2) {
        num[0] = 0;
        (void)page_text_format_i32(self->services, num, (uint32_t)sizeof num, st->last_value);
        n = pg_append(val, n, (unsigned)sizeof val, "失败 ");
        n = pg_append(val, n, (unsigned)sizeof val, num);
    } else if (st->status == 3) {
        n = pg_append(val, n, (unsigned)sizeof val, "已取消");
    } else {
        num[0] = 0;
        (void)page_text_format_i32(self->services, num, (uint32_t)sizeof num, st->bar);
        n = pg_append(val, n, (unsigned)sizeof val, num);
        (void)pg_append(val, n, (unsigned)sizeof val, "/1000");
    }
    t.rect.x = 136; t.rect.y = 88; t.rect.w = 238; t.rect.h = 22;
    t.style = (uint16_t)PAGE_TEXT_VALUE;
    t.flags = (uint16_t)PAGE_TEXT_FLAG_ALIGN_RIGHT; t.reserved = 0u;
    t.utf8 = val;
    rc = page_gfx_text(gfx, &t);
    if (rc != PAGE_RC_OK) return rc;

    p.rect.x = 136; p.rect.y = 150; p.rect.w = 400; p.rect.h = 24;
    p.style = (uint16_t)PAGE_PANEL_PROGRESS;
    p.state = (uint16_t)(st->bar < 0 ? 0 : (st->bar > 1000 ? 1000 : st->bar));
    p.flags = 0u; p.reserved = 0u;
    rc = page_gfx_panel(gfx, &p);
    if (rc != PAGE_RC_OK) return rc;

    p.rect.x = 136; p.rect.y = 110; p.rect.w = 238; p.rect.h = 4;
    p.style = (uint16_t)PAGE_PANEL_TICK_MARK;
    p.state = (uint16_t)(st->bar >= 1000 ? 1u : 0u);
    p.flags = 0u; p.reserved = 0u;
    rc = page_gfx_panel(gfx, &p);
    if (rc != PAGE_RC_OK) return rc;


    hint = (st->status == 1) ? "已完成" :
           (st->status == 2) ? "已失败，可按确认重试" :
           (st->status == 3) ? "已取消" : "离线模拟进度";
    t.rect.x = 136; t.rect.y = 220; t.rect.w = 504; t.rect.h = 56;
    t.style = (uint16_t)PAGE_TEXT_HINT; t.flags = 0u; t.reserved = 0u;
    t.utf8 = hint;
    return page_gfx_text(gfx, &t);
}

void page_demo_progress_setup(ovl22_page_slot_t *s)
{
    static const char k_id[] = "mymenu.demo.progress";
    static const char k_title[] = "进度与结果";
    static const char k_parent[] = "mymenu";
    page_descriptor_t *d = &s->desc;
    page_ops_t *o = &s->ops;
    ovl22_set_desc(d, k_id, k_title, k_parent, 60, PAGE_TYPE_CUSTOM,
                   PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE | PAGE_DESCRIPTOR_FLAG_HOST_EVENTS,
                   sizeof(struct pg_state),
                   0u, /* host-driven; progress is a one-shot binding */
                   PAGE_ARCHETYPE_PROGRESS_RESULT);
    ovl22_set_ops_header(o, 1u);
    o->init = pg_init;
    o->deinit = pg_deinit;
    o->enter = pg_enter;
    o->exit = pg_exit;
    o->suspend = pg_suspend;
    o->resume = pg_resume;
    o->handle_action = (page_action_fn)0;
    o->render = pg_render;
    o->on_host_event = pg_event;
}