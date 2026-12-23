/* page_demo_dialog.c - strict v1.1 MODAL_DIALOG page using submit_row(OPTION).
 * One unique DIALOG_TITLE slot plus four option rows with host-expanded radio
 * semantics.  Q12 (non-focused unchecked radio appearance) remains OPEN: the
 * backend draws a documented host-template placeholder, not an official disc.
 */
#include <stdint.h>
#include "page_abi.h"
#include "ovl22_page_util.h"
#include "ovl22_state.h"

#define DL_OPTIONS 4u

struct dl_state {
    uint32_t focus;
    uint32_t checked;
};

static const char k_opt_label[DL_OPTIONS][16] = {
    "曝光模式", "白平衡", "对焦模式", "测光模式"
};
static const char k_opt_value[DL_OPTIONS][12] = {
    "自动", "自动", "AF-S", "多重"
};

static int32_t dl_init(page_instance_t *self)
{
    page_log_write(self->services, PAGE_LOG_INFO, "init");
    return PAGE_RC_OK;
}

static void dl_deinit(page_instance_t *self)
{
    page_log_write(self->services, PAGE_LOG_INFO, "deinit");
}

static int32_t dl_enter(page_instance_t *self)
{
    page_log_write(self->services, PAGE_LOG_INFO, "enter");
    return PAGE_RC_OK;
}

static void dl_exit(page_instance_t *self, uint32_t reason)
{
    (void)reason;
    page_log_write(self->services, PAGE_LOG_INFO, "exit");
}

static int32_t dl_suspend(page_instance_t *self, uint32_t reason)
{
    (void)reason;
    page_log_write(self->services, PAGE_LOG_INFO, "suspend");
    return PAGE_RC_OK;
}

static int32_t dl_resume(page_instance_t *self)
{
    page_log_write(self->services, PAGE_LOG_INFO, "resume");
    return PAGE_RC_OK;
}

static int32_t dl_action(page_instance_t *self, const page_action_t *action)
{
    struct dl_state *st = (struct dl_state *)self->state;
    if (!st) return PAGE_RC_ERR_STATE;
    switch (action->code) {
    case PAGE_ACTION_CODE_UP:
        st->focus = (st->focus == 0u) ? (DL_OPTIONS - 1u) : (st->focus - 1u);
        return PAGE_RC_REDRAW;
    case PAGE_ACTION_CODE_DOWN:
        st->focus = (st->focus + 1u) % DL_OPTIONS;
        return PAGE_RC_REDRAW;
    case PAGE_ACTION_CODE_RIGHT:
    case PAGE_ACTION_CODE_CONFIRM:
        st->checked = st->focus;
        page_log_write(self->services, PAGE_LOG_INFO, "leaf:select");
        return PAGE_RC_REDRAW;
    default:
        return PAGE_RC_NOT_HANDLED;
    }
}

static int32_t dl_render(page_instance_t *self, const page_gfx_service_t *gfx)
{
    struct dl_state *st = (struct dl_state *)self->state;
    const page_ui_service_t *ui = self->services->ui;
    page_draw_text_t title;
    uint32_t i;
    int32_t rc;
    if (!st) return PAGE_RC_ERR_STATE;
    title.rect.x = (int16_t)PAGE_ABI_DIALOG_TITLE_X;
    title.rect.y = (int16_t)PAGE_ABI_DIALOG_TITLE_Y;
    title.rect.w = (uint16_t)PAGE_ABI_DIALOG_TITLE_W;
    title.rect.h = (uint16_t)PAGE_ABI_DIALOG_TITLE_H;
    title.style = (uint16_t)PAGE_TEXT_DIALOG_TITLE;
    title.flags = 0u;
    title.reserved = 0u;
    title.utf8 = "选项对话框";
    rc = page_gfx_text(gfx, &title);
    if (rc != PAGE_RC_OK) return rc;
    for (i = 0u; i < DL_OPTIONS; ++i) {
        page_ui_row_t row;
        row.struct_size = PAGE_ABI_UI_ROW_SIZE_V1_1;
        row.style = (uint32_t)PAGE_UI_ROW_STYLE_OPTION;
        row.flags = 0u;
        if (i == st->focus) row.flags |= PAGE_UI_ROW_FLAG_FOCUSED;
        if (i == st->checked) row.flags |= PAGE_UI_ROW_FLAG_CHECKED;
        row.slot_index = i;
        row.label = k_opt_label[i];
        row.value = k_opt_value[i];
        row.reserved = 0u;
        rc = page_ui_submit_row(ui, self, &row);
        if (rc != PAGE_RC_OK) return rc;
    }
    return PAGE_RC_OK;
}

void page_demo_dialog_setup(ovl22_page_slot_t *s)
{
    static const char k_id[] = "mymenu.demo.dialog";
    static const char k_title[] = "选项对话框";
    static const char k_parent[] = "mymenu";
    page_descriptor_t *d = &s->desc;
    page_ops_t *o = &s->ops;
    ovl22_set_desc(d, k_id, k_title, k_parent, 40, PAGE_TYPE_CUSTOM,
                   PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE, sizeof(struct dl_state),
                   PAGE_ACTION_BIT_UP | PAGE_ACTION_BIT_DOWN |
                   PAGE_ACTION_BIT_RIGHT | PAGE_ACTION_BIT_CONFIRM,
                   PAGE_ARCHETYPE_MODAL_DIALOG);
    ovl22_set_ops_header(o, 0u);
    o->init = dl_init;
    o->deinit = dl_deinit;
    o->enter = dl_enter;
    o->exit = dl_exit;
    o->suspend = dl_suspend;
    o->resume = dl_resume;
    o->handle_action = dl_action;
    o->render = dl_render;
}