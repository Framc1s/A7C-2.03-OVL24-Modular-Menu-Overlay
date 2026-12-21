/* page_demo_rows_strict.c - STANDARD_LIST_GRID 7-row submit_row(LIST) fixture.
 *
 * Phase 0 renders all seven LIST slots (slot_index 0..6) including arrow,
 * disabled and disabled+focused rows. Phase 1 runs rejection probes for raw
 * primitives, row-band text, chevron reserved bands and malformed rows.
 * The row slots are host-expanded by submit_row and must not be rejected by
 * the chevron band check (r4 A): slot 0 and slot 6 pass.
 */
#include "page_abi.h"
#include "page_demo_fixtures.h"

#define ROWS_PROBE_MAX 32u

static uint32_t g_phase;
static uint32_t g_probe_count;
static int32_t g_probe_rc[ROWS_PROBE_MAX];
static const char *g_probe_label[ROWS_PROBE_MAX];

static const char g_wide40[] =
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW";
static const char g_wide30[] =
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWW";
static const char g_wide2[] = "WW";
static const char g_bad_utf8[] = { (char)0xC0, (char)0x80, '\0' };

void page_demo_rows_set_phase(uint32_t phase)
{
    g_phase = phase;
    g_probe_count = 0u;
}

uint32_t page_demo_rows_probe_count(void)
{
    return g_probe_count;
}

int32_t page_demo_rows_probe_rc(uint32_t index)
{
    if (index >= g_probe_count) {
        return 0;
    }
    return g_probe_rc[index];
}

const char *page_demo_rows_probe_label(uint32_t index)
{
    if (index >= g_probe_count) {
        return "";
    }
    return g_probe_label[index];
}

static void rows_probe(const char *label, int32_t rc)
{
    if (g_probe_count < ROWS_PROBE_MAX) {
        g_probe_label[g_probe_count] = label;
        g_probe_rc[g_probe_count] = rc;
        g_probe_count++;
    }
}

static int32_t rows_init(page_instance_t *self)
{
    (void)self;
    g_probe_count = 0u;
    return PAGE_RC_OK;
}

static void rows_deinit(page_instance_t *self)
{
    (void)self;
}

static void rows_clear_panel(page_draw_panel_t *cmd, int16_t x, int16_t y,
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

static void rows_clear_text(page_draw_text_t *cmd, int16_t x, int16_t y,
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

static void rows_clear_row(page_ui_row_t *row, uint32_t flags,
                           uint32_t slot, const char *label,
                           const char *value)
{
    row->struct_size = PAGE_ABI_UI_ROW_SIZE_V1_1;
    row->style = PAGE_UI_ROW_STYLE_LIST;
    row->flags = flags;
    row->slot_index = slot;
    row->label = label;
    row->value = value;
    row->reserved = 0u;
}

static void rows_run_probes(page_instance_t *self,
                            const page_gfx_service_t *gfx)
{
    page_draw_panel_t panel;
    page_draw_selection_t sel;
    page_draw_text_t text;
    page_ui_row_t row;
    const page_ui_service_t *ui = self->services->ui;

    rows_clear_panel(&panel, 136, 43, 504, 53, PAGE_PANEL_ROW, 0u);
    rows_probe("panel_row", page_gfx_panel(gfx, &panel));
    rows_clear_panel(&panel, 136, 96, 80, 24, PAGE_PANEL_TOGGLE_TRACK, 1u);
    rows_probe("panel_toggle_track", page_gfx_panel(gfx, &panel));

    rows_clear_text(&text, 152, 57, 480, 24, PAGE_TEXT_LABEL, 0u, "Row");
    rows_probe("text_label_rowband", page_gfx_text(gfx, &text));
    rows_clear_text(&text, 378, 43, 18, 6, PAGE_TEXT_LABEL, 0u, "x");
    rows_probe("text_label_chevron_top", page_gfx_text(gfx, &text));
    rows_clear_text(&text, 378, 421, 18, 6, PAGE_TEXT_LABEL, 0u, "x");
    rows_probe("text_label_chevron_bottom", page_gfx_text(gfx, &text));

    sel.rect.x = 140;
    sel.rect.y = 60;
    sel.rect.w = 100u;
    sel.rect.h = 40u;
    sel.style = PAGE_SELECTION_FOCUS;
    sel.state = 1u;
    sel.flags = 0u;
    sel.reserved = 0u;
    rows_probe("selection_rows", page_gfx_selection(gfx, &sel));
    sel.rect.x = 378;
    sel.rect.y = 43;
    sel.rect.w = 18u;
    sel.rect.h = 6u;
    rows_probe("selection_chevron", page_gfx_selection(gfx, &sel));

    (void)ui;
    rows_clear_row(&row, 0u, 7u, "Seven", (const char *)0);
    rows_probe("submit_list_slot7", page_ui_submit_row(ui, self, &row));
    rows_clear_row(&row, PAGE_UI_ROW_FLAG_CHECKED, 0u, "Checked",
                   (const char *)0);
    rows_probe("submit_list_checked", page_ui_submit_row(ui, self, &row));
    rows_clear_row(&row, 0u, 0u, g_wide40, (const char *)0);
    rows_probe("submit_list_long_label", page_ui_submit_row(ui, self, &row));
    rows_clear_row(&row, 0u, 0u, g_wide30, g_wide2);
    rows_probe("submit_list_label_value_long",
               page_ui_submit_row(ui, self, &row));
    rows_clear_row(&row, 0u, 0u, "Bad", g_bad_utf8);
    rows_probe("submit_list_bad_value", page_ui_submit_row(ui, self, &row));
    rows_clear_row(&row, 0u, 0u, "Reserved", (const char *)0);
    row.reserved = 1u;
    rows_probe("submit_list_reserved", page_ui_submit_row(ui, self, &row));
    rows_clear_row(&row, 0u, 0u, "Size", (const char *)0);
    row.struct_size = PAGE_ABI_UI_ROW_SIZE_V1_1 - 1u;
    rows_probe("submit_list_size_bad", page_ui_submit_row(ui, self, &row));

    /* Focus acquired through submit_row; later focus commands must fail. */
    rows_clear_row(&row, PAGE_UI_ROW_FLAG_FOCUSED, 0u, "A", (const char *)0);
    rows_probe("submit_list_slot0_focus",
               page_ui_submit_row(ui, self, &row));
    sel.rect.x = 140;
    sel.rect.y = 60;
    sel.rect.w = 100u;
    sel.rect.h = 40u;
    rows_probe("selection_after_focus", page_gfx_selection(gfx, &sel));
    rows_clear_row(&row, PAGE_UI_ROW_FLAG_FOCUSED, 1u, "B", (const char *)0);
    rows_probe("submit_list_slot1_focus",
               page_ui_submit_row(ui, self, &row));
    rows_clear_row(&row, 0u, 0u, "C", (const char *)0);
    rows_probe("submit_list_dup_slot0", page_ui_submit_row(ui, self, &row));
    rows_clear_row(&row, 0u, 2u, "D", (const char *)0);
    rows_probe("submit_list_slot2", page_ui_submit_row(ui, self, &row));

    /* Raw region / snap / chevron checks after the row slots are committed. */
    rows_clear_panel(&panel, 136, 96, 504, 318, PAGE_PANEL_BODY, 0u);
    rows_probe("panel_body_ok", page_gfx_panel(gfx, &panel));
    rows_clear_panel(&panel, 136, 43, 504, 383, PAGE_PANEL_BODY, 0u);
    rows_probe("panel_body_chevron", page_gfx_panel(gfx, &panel));
    rows_clear_panel(&panel, 100, 96, 200, 100, PAGE_PANEL_BODY, 0u);
    rows_probe("panel_body_out_x", page_gfx_panel(gfx, &panel));
    rows_clear_panel(&panel, 136, 100, 504, 300, PAGE_PANEL_BODY, 0u);
    rows_probe("panel_body_snap_fail", page_gfx_panel(gfx, &panel));
    rows_clear_panel(&panel, 136, 96, 504, 318, PAGE_PANEL_BODY, 1u);
    rows_probe("panel_body_state_bad", page_gfx_panel(gfx, &panel));

    rows_clear_text(&text, 136, 414, 504, 12, PAGE_TEXT_HINT, 0u, "x");
    rows_probe("text_bottom_chevron", page_gfx_text(gfx, &text));
    rows_clear_text(&text, 152, 57, 480, 24, PAGE_TEXT_VALUE,
                    PAGE_TEXT_FLAG_ALIGN_RIGHT, "v");
    rows_probe("text_value_rowband", page_gfx_text(gfx, &text));
}

static int32_t rows_render(page_instance_t *self,
                           const page_gfx_service_t *gfx)
{
    const page_ui_service_t *ui = self->services->ui;
    page_ui_row_t row;

    if (g_phase == 1u) {
        g_probe_count = 0u;
        rows_run_probes(self, gfx);
        return PAGE_RC_OK;
    }
    if (g_phase >= 2u) {
        g_probe_count = 0u;
        rows_clear_row(&row, PAGE_UI_ROW_FLAG_FOCUSED, 0u, "Template Focus",
                       (const char *)0);
        rows_probe("template_focus_focused",
                   page_ui_submit_row(ui, self, &row));
        rows_clear_row(&row, 0u, 1u, "Template Plain", (const char *)0);
        rows_probe("template_focus_plain",
                   page_ui_submit_row(ui, self, &row));
        return PAGE_RC_OK;
    }

    rows_clear_row(&row, PAGE_UI_ROW_FLAG_ARROW, 0u, "Display", "Auto");
    if (page_ui_submit_row(ui, self, &row) != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }
    rows_clear_row(&row, 0u, 1u, "Brightness", "7");
    if (page_ui_submit_row(ui, self, &row) != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }
    rows_clear_row(&row, 0u, 2u, "Color Temp", "5600K");
    if (page_ui_submit_row(ui, self, &row) != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }
    rows_clear_row(&row, PAGE_UI_ROW_FLAG_DISABLED, 3u, "Picture Effect",
                   (const char *)0);
    if (page_ui_submit_row(ui, self, &row) != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }
    rows_clear_row(&row, 0u, 4u, "Dynamic Range", "Off");
    if (page_ui_submit_row(ui, self, &row) != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }
    rows_clear_row(&row, PAGE_UI_ROW_FLAG_DISABLED |
                         PAGE_UI_ROW_FLAG_FOCUSED,
                   5u, "Custom Look", "ST");
    if (page_ui_submit_row(ui, self, &row) != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }
    rows_clear_row(&row, PAGE_UI_ROW_FLAG_ARROW, 6u, "Reset", "OK");
    if (page_ui_submit_row(ui, self, &row) != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }
    return PAGE_RC_OK;
}

const page_ops_t g_page_demo_rows_strict_ops = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_OPS_SIZE_V1_1,
    .init = rows_init,
    .deinit = rows_deinit,
    .enter = (page_enter_fn)0,
    .exit = (page_exit_fn)0,
    .suspend = (page_suspend_fn)0,
    .resume = (page_resume_fn)0,
    .handle_action = (page_action_fn)0,
    .render = rows_render,
    .on_host_event = (page_host_event_fn)0
};

const page_descriptor_t g_page_demo_rows_strict_desc = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_DESCRIPTOR_SIZE_V1_1,
    .page_id = "demo.rows_strict",
    .title = "Strict Rows",
    .parent_id = (const char *)0,
    .sort_order = 60,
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
