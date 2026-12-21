/* page_demo_adjust_page.c - ADJUST_FULLSCREEN strict fixture.
 *
 * Raw primitives inside the granted full-screen adjust domain (0,0,640,427):
 * BODY background, TRIANGLE, TICK_MARK, TITLE, VALUE, OPTION_BOX and one
 * selection. Four levels 0..3 are driven by LEFT/RIGHT page-local actions.
 * Phase 1 runs rejection probes (domain, snap, state range, style misuse).
 */
#include "page_abi.h"
#include "page_demo_fixtures.h"

#define ADJUST_PROBE_MAX 32u

static uint32_t g_phase;
static uint32_t g_probe_count;
static int32_t g_probe_rc[ADJUST_PROBE_MAX];
static const char *g_probe_label[ADJUST_PROBE_MAX];
static uint32_t g_level_mirror;
static const char g_wide21[] = "WWWWWWWWWWWWWWWWWWWWW";
static const char g_bad_utf8[] = { (char)0xC0, (char)0x80, '\0' };

void page_demo_adjust_set_phase(uint32_t phase)
{
    g_phase = phase;
    g_probe_count = 0u;
}

uint32_t page_demo_adjust_probe_count(void)
{
    return g_probe_count;
}

int32_t page_demo_adjust_probe_rc(uint32_t index)
{
    if (index >= g_probe_count) {
        return 0;
    }
    return g_probe_rc[index];
}

const char *page_demo_adjust_probe_label(uint32_t index)
{
    if (index >= g_probe_count) {
        return "";
    }
    return g_probe_label[index];
}

static void adjust_probe(const char *label, int32_t rc)
{
    if (g_probe_count < ADJUST_PROBE_MAX) {
        g_probe_label[g_probe_count] = label;
        g_probe_rc[g_probe_count] = rc;
        g_probe_count++;
    }
}

uint32_t page_demo_adjust_level(void)
{
    return g_level_mirror;
}

void page_demo_adjust_set_level(uint32_t level)
{
    g_level_mirror = (level <= 3u) ? level : 3u;
}

static int32_t adjust_init(page_instance_t *self)
{
    uint32_t *level = (uint32_t *)self->state;
    if (level != (uint32_t *)0 && self->state_bytes >= 4u) {
        *level = g_level_mirror;
    }
    g_probe_count = 0u;
    return PAGE_RC_OK;
}

static void adjust_deinit(page_instance_t *self)
{
    (void)self;
}

static int32_t adjust_action(page_instance_t *self,
                             const page_action_t *action)
{
    uint32_t *level = (uint32_t *)self->state;
    if (action == (const page_action_t *)0 ||
        level == (uint32_t *)0 || self->state_bytes < 4u) {
        return PAGE_RC_ERR_ARG;
    }
    if (action->code == (uint32_t)PAGE_ACTION_CODE_LEFT) {
        if (*level > 0u) {
            (*level)--;
        }
    } else if (action->code == (uint32_t)PAGE_ACTION_CODE_RIGHT) {
        if (*level < 3u) {
            (*level)++;
        }
    } else {
        return PAGE_RC_NOT_HANDLED;
    }
    g_level_mirror = *level;
    return PAGE_RC_REDRAW;
}

static void adjust_clear_panel(page_draw_panel_t *cmd, int16_t x, int16_t y,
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

static void adjust_clear_text(page_draw_text_t *cmd, int16_t x, int16_t y,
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

static void adjust_run_probes(page_instance_t *self,
                              const page_gfx_service_t *gfx)
{
    page_draw_panel_t panel;
    page_draw_selection_t sel;
    page_draw_text_t text;
    page_ui_row_t row;

    adjust_clear_panel(&panel, 0, 0, 640, 480, PAGE_PANEL_BODY, 0u);
    adjust_probe("panel_body_out", page_gfx_panel(gfx, &panel));
    adjust_clear_panel(&panel, 0, 0, 333, 200, PAGE_PANEL_BODY, 0u);
    adjust_probe("panel_body_snap", page_gfx_panel(gfx, &panel));
    adjust_clear_panel(&panel, 0, 427, 640, 53, PAGE_PANEL_FOOTER, 0u);
    adjust_probe("panel_footer", page_gfx_panel(gfx, &panel));
    adjust_clear_panel(&panel, 132, 140, 220, 40, PAGE_PANEL_BODY, 1u);
    adjust_probe("panel_body_state1", page_gfx_panel(gfx, &panel));
    adjust_clear_panel(&panel, 16, 60, 16, 28, PAGE_PANEL_TRIANGLE, 2u);
    adjust_probe("panel_triangle_state2", page_gfx_panel(gfx, &panel));
    adjust_clear_panel(&panel, 32, 60, 80, 28, PAGE_PANEL_TICK_MARK, 2u);
    adjust_probe("panel_tick_state2", page_gfx_panel(gfx, &panel));
    adjust_clear_panel(&panel, 132, 88, 240, 54, PAGE_PANEL_OPTION_BOX, 2u);
    adjust_probe("panel_option_box_state2", page_gfx_panel(gfx, &panel));
    adjust_clear_panel(&panel, 132, 140, 220, 40, PAGE_PANEL_ROW, 0u);
    adjust_probe("panel_row", page_gfx_panel(gfx, &panel));
    adjust_clear_panel(&panel, 132, 140, 220, 40,
                       PAGE_PANEL_TOGGLE_TRACK, 0u);
    adjust_probe("panel_toggle_track", page_gfx_panel(gfx, &panel));
    adjust_clear_panel(&panel, 132, 140, 220, 40, PAGE_PANEL_OPTION_ROW, 0u);
    adjust_probe("panel_option_row", page_gfx_panel(gfx, &panel));
    adjust_clear_panel(&panel, 132, 140, 220, 40, PAGE_PANEL_RADIO, 0u);
    adjust_probe("panel_radio", page_gfx_panel(gfx, &panel));

    adjust_clear_text(&text, 132, 12, 220, 28, PAGE_TEXT_DIALOG_TITLE, 0u,
                      "x");
    adjust_probe("text_dialog_title", page_gfx_text(gfx, &text));
    adjust_clear_text(&text, 132, 12, 220, 28, PAGE_TEXT_TITLE, 0u,
                      g_wide21);
    adjust_probe("text_title_long", page_gfx_text(gfx, &text));
    adjust_clear_text(&text, 132, 380, 220, 40, PAGE_TEXT_LABEL, 0u, "x");
    adjust_probe("text_label_snap_fail", page_gfx_text(gfx, &text));
    adjust_clear_text(&text, 132, 60, 220, 28, PAGE_TEXT_VALUE, 0u,
                      g_bad_utf8);
    adjust_probe("text_value_bad_utf8", page_gfx_text(gfx, &text));

    sel.rect.x = 132;
    sel.rect.y = 140;
    sel.rect.w = 220u;
    sel.rect.h = 40u;
    sel.style = PAGE_SELECTION_FOCUS;
    sel.state = 2u;
    sel.flags = 0u;
    sel.reserved = 0u;
    adjust_probe("selection_state2", page_gfx_selection(gfx, &sel));
    sel.state = 1u;
    adjust_probe("selection_first", page_gfx_selection(gfx, &sel));
    adjust_probe("selection_second", page_gfx_selection(gfx, &sel));

    row.struct_size = PAGE_ABI_UI_ROW_SIZE_V1_1;
    row.style = PAGE_UI_ROW_STYLE_LIST;
    row.flags = 0u;
    row.slot_index = 0u;
    row.label = "A";
    row.value = (const char *)0;
    row.reserved = 0u;
    adjust_probe("submit_list_on_adjust",
                 page_ui_submit_row(self->services->ui, self, &row));
    row.style = PAGE_UI_ROW_STYLE_OPTION;
    adjust_probe("submit_option_on_adjust",
                 page_ui_submit_row(self->services->ui, self, &row));

    adjust_clear_panel(&panel, 16, 60, 16, 28, PAGE_PANEL_TRIANGLE, 1u);
    adjust_probe("panel_triangle_ok", page_gfx_panel(gfx, &panel));
}

static int32_t adjust_render(page_instance_t *self,
                             const page_gfx_service_t *gfx)
{
    page_draw_panel_t panel;
    page_draw_selection_t sel;
    page_draw_text_t text;
    uint32_t *level_ptr = (uint32_t *)self->state;
    uint32_t level = (level_ptr != (uint32_t *)0) ? *level_ptr : 0u;
    char value[16];
    int32_t rc;

    if (g_phase >= 1u) {
        g_probe_count = 0u;
        adjust_run_probes(self, gfx);
        return PAGE_RC_OK;
    }
    g_level_mirror = level;

    adjust_clear_panel(&panel, 0, 0, 640, 427, PAGE_PANEL_BODY, 0u);
    if (page_gfx_panel(gfx, &panel) != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }
    adjust_clear_text(&text, 132, 12, 220, 28, PAGE_TEXT_TITLE, 0u,
                      "Contrast");
    if (page_gfx_text(gfx, &text) != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }
    rc = self->services->text->format_i32(self->services->text->handle,
                                          value, (uint32_t)sizeof(value),
                                          (int32_t)level);
    if (rc < 0) {
        return rc;
    }
    adjust_clear_text(&text, 132, 60, 220, 28, PAGE_TEXT_VALUE,
                      PAGE_TEXT_FLAG_ALIGN_RIGHT, value);
    if (page_gfx_text(gfx, &text) != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }
    adjust_clear_panel(&panel, 16, 60, 16, 28, PAGE_PANEL_TRIANGLE,
                       (uint16_t)(level & 1u));
    if (page_gfx_panel(gfx, &panel) != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }
    adjust_clear_panel(&panel, 32, 60, 80, 28, PAGE_PANEL_TICK_MARK,
                       (uint16_t)(level & 1u));
    if (page_gfx_panel(gfx, &panel) != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }
    adjust_clear_panel(&panel, 132, 88, 240, 54, PAGE_PANEL_OPTION_BOX,
                       (uint16_t)(level > 0u ? 1u : 0u));
    if (page_gfx_panel(gfx, &panel) != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }
    sel.rect.x = 132;
    sel.rect.y = 140;
    sel.rect.w = 220u;
    sel.rect.h = 40u;
    sel.style = PAGE_SELECTION_FOCUS;
    sel.state = 1u;
    sel.flags = 0u;
    sel.reserved = 0u;
    if (page_gfx_selection(gfx, &sel) != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }
    return PAGE_RC_OK;
}

const page_ops_t g_page_demo_adjust_ops = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_OPS_SIZE_V1_1,
    .init = adjust_init,
    .deinit = adjust_deinit,
    .enter = (page_enter_fn)0,
    .exit = (page_exit_fn)0,
    .suspend = (page_suspend_fn)0,
    .resume = (page_resume_fn)0,
    .handle_action = adjust_action,
    .render = adjust_render,
    .on_host_event = (page_host_event_fn)0
};

const page_descriptor_t g_page_demo_adjust_desc = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_DESCRIPTOR_SIZE_V1_1,
    .page_id = "demo.adjust",
    .title = "Adjust",
    .parent_id = (const char *)0,
    .sort_order = 70,
    .page_type = PAGE_TYPE_CUSTOM,
    .flags = PAGE_DESCRIPTOR_FLAG_NONE,
    .state_bytes = 4u,
    .allowed_actions = PAGE_ACTION_BIT_LEFT | PAGE_ACTION_BIT_RIGHT,
    .resources = (const page_resource_req_t *)0,
    .resource_count = 0u,
    .reserved0 = 0u,
    .decl = (const page_decl_t *)0,
    .reserved1 = 0u,
    .archetype = PAGE_ARCHETYPE_ADJUST_FULLSCREEN
};
