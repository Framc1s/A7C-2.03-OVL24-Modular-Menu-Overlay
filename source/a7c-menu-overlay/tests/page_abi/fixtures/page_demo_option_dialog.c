/* page_demo_option_dialog.c - MODAL_DIALOG fixture using submit_row(OPTION).
 *
 * Strict v1.1 page (major 1 / minor 1). Renders three semantic option rows
 * through page_ui_service_t::submit_row plus the unique DIALOG_TITLE slot.
 * Phase 0 covers checked-not-focused, focused-not-checked and unselected
 * non-focused radios; phase 1 moves focus onto the checked row. Phase 2 runs
 * rejection probes for raw primitives and malformed submit_row calls.
 */
#include "page_abi.h"
#include "page_demo_fixtures.h"

#define OPTION_PROBE_MAX 32u

static uint32_t g_phase;
static uint32_t g_probe_count;
static int32_t g_probe_rc[OPTION_PROBE_MAX];
static const char *g_probe_label[OPTION_PROBE_MAX];

static const char g_wide30[] =
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWW";
static const char g_wide21[] =
    "WWWWWWWWWWWWWWWWWWWWW";
static const char g_bad_utf8[] = { (char)0xC0, (char)0x80, '\0' };

void page_demo_option_set_phase(uint32_t phase)
{
    g_phase = phase;
    g_probe_count = 0u;
}

uint32_t page_demo_option_probe_count(void)
{
    return g_probe_count;
}

int32_t page_demo_option_probe_rc(uint32_t index)
{
    if (index >= g_probe_count) {
        return 0;
    }
    return g_probe_rc[index];
}

const char *page_demo_option_probe_label(uint32_t index)
{
    if (index >= g_probe_count) {
        return "";
    }
    return g_probe_label[index];
}

static void option_probe(const char *label, int32_t rc)
{
    if (g_probe_count < OPTION_PROBE_MAX) {
        g_probe_label[g_probe_count] = label;
        g_probe_rc[g_probe_count] = rc;
        g_probe_count++;
    }
}

static int32_t option_init(page_instance_t *self)
{
    (void)self;
    g_probe_count = 0u;
    return PAGE_RC_OK;
}

static void option_deinit(page_instance_t *self)
{
    (void)self;
}

static void option_clear_panel(page_draw_panel_t *cmd, int16_t x, int16_t y,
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

static void option_clear_text(page_draw_text_t *cmd, int16_t x, int16_t y,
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

static void option_clear_row(page_ui_row_t *row, uint32_t flags,
                             uint32_t slot, const char *label,
                             const char *value)
{
    row->struct_size = PAGE_ABI_UI_ROW_SIZE_V1_1;
    row->style = PAGE_UI_ROW_STYLE_OPTION;
    row->flags = flags;
    row->slot_index = slot;
    row->label = label;
    row->value = value;
    row->reserved = 0u;
}

static void option_run_probes(page_instance_t *self,
                              const page_gfx_service_t *gfx)
{
    page_draw_panel_t panel;
    page_draw_selection_t sel;
    page_draw_text_t text;
    page_ui_row_t row;
    page_ui_service_t bad_ui;
    const page_ui_service_t *ui = self->services->ui;
    int32_t rc;

    /* Raw primitives on MODAL_DIALOG. */
    option_clear_panel(&panel, 82, 95, 473, 48, PAGE_PANEL_OPTION_ROW, 0u);
    option_probe("panel_option_row", page_gfx_panel(gfx, &panel));
    option_clear_panel(&panel, 90, 107, 24, 24, PAGE_PANEL_RADIO, 0u);
    option_probe("panel_radio", page_gfx_panel(gfx, &panel));
    option_clear_panel(&panel, 65, 73, 512, 331, PAGE_PANEL_BODY, 0u);
    option_probe("panel_body_modal", page_gfx_panel(gfx, &panel));
    option_clear_panel(&panel, 65, 73, 512, 331, PAGE_PANEL_OPTION_BOX, 0u);
    option_probe("panel_option_box", page_gfx_panel(gfx, &panel));
    option_clear_panel(&panel, 65, 404, 512, 53, PAGE_PANEL_FOOTER, 0u);
    option_probe("panel_footer", page_gfx_panel(gfx, &panel));

    sel.rect.x = 90;
    sel.rect.y = 107;
    sel.rect.w = 24u;
    sel.rect.h = 24u;
    sel.style = PAGE_SELECTION_FOCUS;
    sel.state = 1u;
    sel.flags = 0u;
    sel.reserved = 0u;
    option_probe("selection_modal", page_gfx_selection(gfx, &sel));

    option_clear_text(&text, 77, 28, 300, 38, PAGE_TEXT_TITLE, 0u, "x");
    option_probe("text_title_modal", page_gfx_text(gfx, &text));
    option_clear_text(&text, 80, 28, 300, 38, PAGE_TEXT_DIALOG_TITLE, 0u,
                      "x");
    option_probe("text_dialog_title_offx", page_gfx_text(gfx, &text));
    option_clear_text(&text, 77, 28, 330, 38, PAGE_TEXT_DIALOG_TITLE, 0u,
                      "x");
    option_probe("text_dialog_title_wide", page_gfx_text(gfx, &text));
    option_clear_text(&text, 77, 28, 300, 38, PAGE_TEXT_DIALOG_TITLE, 0u,
                      g_wide21);
    option_probe("text_dialog_title_long", page_gfx_text(gfx, &text));
    option_clear_text(&text, 77, 28, 300, 38, PAGE_TEXT_DIALOG_TITLE, 0u,
                      g_bad_utf8);
    option_probe("text_dialog_title_badutf8", page_gfx_text(gfx, &text));

    /* submit_row(OPTION) argument / size / budget rejections. */
    option_clear_row(&row, 0u, 6u, "Six", (const char *)0);
    option_probe("submit_option_slot6", page_ui_submit_row(ui, self, &row));
    option_clear_row(&row, PAGE_UI_ROW_FLAG_ARROW, 0u, "Arrow",
                     (const char *)0);
    option_probe("submit_option_arrow", page_ui_submit_row(ui, self, &row));
    option_clear_row(&row, 0u, 0u, g_wide30, (const char *)0);
    option_probe("submit_option_long_label",
                 page_ui_submit_row(ui, self, &row));
    option_clear_row(&row, 0u, 0u, "", (const char *)0);
    option_probe("submit_option_empty_label",
                 page_ui_submit_row(ui, self, &row));
    option_clear_row(&row, 0u, 0u, "Value", g_bad_utf8);
    option_probe("submit_option_bad_value",
                 page_ui_submit_row(ui, self, &row));
    option_clear_row(&row, 0u, 0u, "Reserved", (const char *)0);
    row.reserved = 1u;
    option_probe("submit_option_reserved",
                 page_ui_submit_row(ui, self, &row));
    option_clear_row(&row, 0u, 0u, "Size", (const char *)0);
    row.struct_size = PAGE_ABI_UI_ROW_SIZE_V1_1 - 4u;
    option_probe("submit_option_size_short",
                 page_ui_submit_row(ui, self, &row));
    row.struct_size = PAGE_ABI_UI_ROW_SIZE_V1_1 + 4u;
    option_probe("submit_option_size_long",
                 page_ui_submit_row(ui, self, &row));

    bad_ui = *ui;
    bad_ui.struct_size = PAGE_ABI_UI_SERVICE_SIZE_V1_1 - 1u;
    option_clear_row(&row, 0u, 0u, "Service", (const char *)0);
    option_probe("ui_service_size_bad",
                 page_ui_submit_row(&bad_ui, self, &row));

    /* Slot commit + duplicate slot within one frame. */
    option_clear_row(&row, 0u, 0u, "Slot Zero", (const char *)0);
    option_probe("submit_option_slot0", page_ui_submit_row(ui, self, &row));
    option_clear_row(&row, 0u, 0u, "Slot Zero Again", (const char *)0);
    option_probe("submit_option_dup_slot0",
                 page_ui_submit_row(ui, self, &row));
    option_clear_row(&row, 0u, 5u, "Slot Five", (const char *)0);
    option_probe("submit_option_slot5", page_ui_submit_row(ui, self, &row));
    (void)rc;
}

static int32_t option_render(page_instance_t *self,
                             const page_gfx_service_t *gfx)
{
    page_draw_text_t title;
    page_ui_row_t row;
    const page_ui_service_t *ui = self->services->ui;

    if (g_phase == 2u) {
        g_probe_count = 0u;
        option_run_probes(self, gfx);
        return PAGE_RC_OK;
    }
    if (g_phase >= 3u) {
        g_probe_count = 0u;
        option_clear_row(&row, PAGE_UI_ROW_FLAG_FOCUSED, 0u, "Template Focus",
                         (const char *)0);
        option_probe("template_focus_focused",
                     page_ui_submit_row(ui, self, &row));
        option_clear_row(&row, 0u, 1u, "Template Plain", (const char *)0);
        option_probe("template_focus_plain",
                     page_ui_submit_row(ui, self, &row));
        return PAGE_RC_OK;
    }

    option_clear_text(&title, (int16_t)PAGE_ABI_DIALOG_TITLE_X,
                      (int16_t)PAGE_ABI_DIALOG_TITLE_Y,
                      (uint16_t)PAGE_ABI_DIALOG_TITLE_W,
                      (uint16_t)PAGE_ABI_DIALOG_TITLE_H,
                      PAGE_TEXT_DIALOG_TITLE, 0u, "Camera Setup");
    if (page_gfx_text(gfx, &title) != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }

    if (g_phase == 0u) {
        /* slot0: CHECKED, not focused (current value row, ring + dot).
         * slot1: FOCUSED, not checked (focus on a non-current row).
         * slot2: unchecked, not focused (plain ring). */
        option_clear_row(&row, PAGE_UI_ROW_FLAG_CHECKED, 0u, "Exposure",
                         (const char *)0);
        if (page_ui_submit_row(ui, self, &row) != PAGE_RC_OK) {
            return PAGE_RC_ERR_IO;
        }
        option_clear_row(&row, PAGE_UI_ROW_FLAG_FOCUSED, 1u,
                         "White Balance", (const char *)0);
        if (page_ui_submit_row(ui, self, &row) != PAGE_RC_OK) {
            return PAGE_RC_ERR_IO;
        }
        option_clear_row(&row, 0u, 2u, "Focus Mode", "AF-S");
        if (page_ui_submit_row(ui, self, &row) != PAGE_RC_OK) {
            return PAGE_RC_ERR_IO;
        }
    } else {
        /* slot0: unchecked, not focused.
         * slot1: FOCUSED | CHECKED (focus on the current value row).
         * slot2: unchecked, not focused. */
        option_clear_row(&row, 0u, 0u, "Exposure", (const char *)0);
        if (page_ui_submit_row(ui, self, &row) != PAGE_RC_OK) {
            return PAGE_RC_ERR_IO;
        }
        option_clear_row(&row, PAGE_UI_ROW_FLAG_FOCUSED |
                              PAGE_UI_ROW_FLAG_CHECKED,
                         1u, "White Balance", (const char *)0);
        if (page_ui_submit_row(ui, self, &row) != PAGE_RC_OK) {
            return PAGE_RC_ERR_IO;
        }
        option_clear_row(&row, 0u, 2u, "Focus Mode", "AF-S");
        if (page_ui_submit_row(ui, self, &row) != PAGE_RC_OK) {
            return PAGE_RC_ERR_IO;
        }
    }
    return PAGE_RC_OK;
}

const page_ops_t g_page_demo_option_dialog_ops = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_OPS_SIZE_V1_1,
    .init = option_init,
    .deinit = option_deinit,
    .enter = (page_enter_fn)0,
    .exit = (page_exit_fn)0,
    .suspend = (page_suspend_fn)0,
    .resume = (page_resume_fn)0,
    .handle_action = (page_action_fn)0,
    .render = option_render,
    .on_host_event = (page_host_event_fn)0
};

const page_descriptor_t g_page_demo_option_dialog_desc = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_DESCRIPTOR_SIZE_V1_1,
    .page_id = "demo.option_dialog",
    .title = "Option Dialog",
    .parent_id = (const char *)0,
    .sort_order = 50,
    .page_type = PAGE_TYPE_CUSTOM,
    .flags = PAGE_DESCRIPTOR_FLAG_NONE,
    .state_bytes = 0u,
    .allowed_actions = 0u,
    .resources = (const page_resource_req_t *)0,
    .resource_count = 0u,
    .reserved0 = 0u,
    .decl = (const page_decl_t *)0,
    .reserved1 = 0u,
    .archetype = PAGE_ARCHETYPE_MODAL_DIALOG
};
