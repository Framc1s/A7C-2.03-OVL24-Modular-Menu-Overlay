/* page_demo_custom_list.c - strict v1.1 custom STANDARD_LIST_GRID page.
 *
 * Seven submit_row(LIST) slots fill the whole visible list (slot 0 and the
 * slot 6 boundary cross the host chevron reserved bands only via host-expanded
 * rows, as accepted by r4 A).  UP/DOWN move focus, RIGHT toggles a page-local
 * read-only flag, LEFT is returned NOT_HANDLED so the host maps it to the ABI
 * core BACK.  CONFIRM on slot 6 runs a deliberate backend-error probe which
 * must fail closed with no half frame and no residue.
 */
#include <stdint.h>
#include "page_abi.h"
#include "ovl22_page_util.h"
#include "ovl22_state.h"

#define CL_SLOTS 7u
#define CL_PROBE_SLOT 6u

struct cl_state {
    uint32_t focus;
    uint32_t toggles[CL_SLOTS];
    uint32_t probe;
};

static const char k_row_label[CL_SLOTS][20] = {
    "状态项 1", "状态项 2", "状态项 3", "状态项 4", "状态项 5", "状态项 6", "错误探针"
};
static const char k_on[] = "开";
static const char k_off[] = "关";

static int32_t cl_init(page_instance_t *self)
{
    (void)self;
    page_log_write(self->services, PAGE_LOG_INFO, "init");
    return PAGE_RC_OK;
}

static void cl_deinit(page_instance_t *self)
{
    page_log_write(self->services, PAGE_LOG_INFO, "deinit");
}

static int32_t cl_enter(page_instance_t *self)
{
    page_log_write(self->services, PAGE_LOG_INFO, "enter");
    return PAGE_RC_OK;
}

static void cl_exit(page_instance_t *self, uint32_t reason)
{
    (void)reason;
    page_log_write(self->services, PAGE_LOG_INFO, "exit");
}

static int32_t cl_suspend(page_instance_t *self, uint32_t reason)
{
    (void)reason;
    page_log_write(self->services, PAGE_LOG_INFO, "suspend");
    return PAGE_RC_OK;
}

static int32_t cl_resume(page_instance_t *self)
{
    page_log_write(self->services, PAGE_LOG_INFO, "resume");
    return PAGE_RC_OK;
}

static int32_t cl_action(page_instance_t *self, const page_action_t *action)
{
    struct cl_state *st = (struct cl_state *)self->state;
    if (!st) return PAGE_RC_ERR_STATE;
    switch (action->code) {
    case PAGE_ACTION_CODE_UP:
        if (st->focus > 0u) st->focus--;
        return PAGE_RC_REDRAW;
    case PAGE_ACTION_CODE_DOWN:
        if (st->focus + 1u < CL_SLOTS) st->focus++;
        return PAGE_RC_REDRAW;
    case PAGE_ACTION_CODE_RIGHT:
    case PAGE_ACTION_CODE_CONFIRM:
        if (st->focus < CL_PROBE_SLOT) {
            st->toggles[st->focus] ^= 1u;
            page_log_write(self->services, PAGE_LOG_INFO, "leaf:toggle");
            return PAGE_RC_REDRAW;
        }
        st->probe = 1u;
        page_log_write(self->services, PAGE_LOG_INFO, "leaf:probe");
        return PAGE_RC_REDRAW;
    case PAGE_ACTION_CODE_LEFT:
    default:
        return PAGE_RC_NOT_HANDLED;
    }
}

static int32_t cl_render(page_instance_t *self, const page_gfx_service_t *gfx)
{
    struct cl_state *st = (struct cl_state *)self->state;
    const page_ui_service_t *ui = self->services->ui;
    uint32_t i;
    if (!st) return PAGE_RC_ERR_STATE;
    if (st->probe != 0u) {
        /* Deliberate strict-path rejection probe: raw ROW panel is illegal.
         * The core rejects it, frame.failed is set and the render returns a
         * negative code; the OVL22 bridge must fail closed and restore the
         * OVL21 menu without any half frame. */
        page_draw_panel_t bad;
        bad.rect.x = (int16_t)PAGE_ABI_CONTENT_X;
        bad.rect.y = (int16_t)PAGE_ABI_CONTENT_Y;
        bad.rect.w = (uint16_t)PAGE_ABI_CONTENT_W;
        bad.rect.h = (uint16_t)PAGE_ABI_LIST_ROW_H;
        bad.style = (uint16_t)PAGE_PANEL_ROW;
        bad.state = 0u;
        bad.flags = 0u;
        bad.reserved = 0u;
        page_log_write(self->services, PAGE_LOG_WARN, "fault_probe");
        return page_gfx_panel(gfx, &bad);
    }
    for (i = 0u; i < CL_SLOTS; ++i) {
        page_ui_row_t row;
        int32_t rc;
        row.struct_size = PAGE_ABI_UI_ROW_SIZE_V1_1;
        row.style = (uint32_t)PAGE_UI_ROW_STYLE_LIST;
        row.flags = 0u;
        if (i == st->focus) row.flags |= PAGE_UI_ROW_FLAG_FOCUSED;
        if (i == CL_PROBE_SLOT || i == 5u) row.flags |= PAGE_UI_ROW_FLAG_ARROW;
        row.slot_index = i;
        row.label = k_row_label[i];
        row.value = (i < CL_PROBE_SLOT) ? (st->toggles[i] ? k_on : k_off) : (const char *)0;
        row.reserved = 0u;
        rc = page_ui_submit_row(ui, self, &row);
        if (rc != PAGE_RC_OK) return rc;
    }
    return PAGE_RC_OK;
}

void page_demo_custom_list_setup(ovl22_page_slot_t *s)
{
    static const char k_id[] = "mymenu.demo.custom";
    static const char k_title[] = "严格自定义页";
    static const char k_parent[] = "mymenu";
    page_descriptor_t *d = &s->desc;
    page_ops_t *o = &s->ops;
    ovl22_set_desc(d, k_id, k_title, k_parent, 30, PAGE_TYPE_CUSTOM,
                   PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE, sizeof(struct cl_state),
                   PAGE_ACTION_BIT_UP | PAGE_ACTION_BIT_DOWN |
                   PAGE_ACTION_BIT_LEFT | PAGE_ACTION_BIT_RIGHT |
                   PAGE_ACTION_BIT_CONFIRM,
                   PAGE_ARCHETYPE_STANDARD_LIST_GRID);
    ovl22_set_ops_header(o, 0u);
    o->init = cl_init;
    o->deinit = cl_deinit;
    o->enter = cl_enter;
    o->exit = cl_exit;
    o->suspend = cl_suspend;
    o->resume = cl_resume;
    o->handle_action = cl_action;
    o->render = cl_render;
}