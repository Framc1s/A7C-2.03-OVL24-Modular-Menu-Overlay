/* page_demo_progress.c - PROGRESS_RESULT + HOST_EVENTS strict fixture.
 *
 * Renders a PROGRESS bar (state 0..1000 permille) and a HINT line. Host
 * events are delivered through on_host_event (PROGRESS 0 -> 620 -> DONE).
 * Lifecycle callbacks also attempt submit_row outside render to verify the
 * implicit-frame guard returns PAGE_RC_ERR_OUT_OF_FRAME (r4 B).
 */
#include "page_abi.h"
#include "page_demo_fixtures.h"

#define PROGRESS_EVENT_MAX 16u
#define PROGRESS_RPROBE_MAX 32u

static uint32_t g_phase;
static int32_t g_reply_mode;
static uint32_t g_event_count;
static int32_t g_event_kind[PROGRESS_EVENT_MAX];
static int32_t g_event_value[PROGRESS_EVENT_MAX];
static uint32_t g_event_seq[PROGRESS_EVENT_MAX];
static uint32_t g_event_abi_ok[PROGRESS_EVENT_MAX];
static uint32_t g_event_size_ok[PROGRESS_EVENT_MAX];
static uint32_t g_event_reserved_ok[PROGRESS_EVENT_MAX];
static int32_t g_slot_rc[PAGE_DEMO_PROGRESS_PROBE_SLOTS];
static uint32_t g_rprobe_count;
static int32_t g_rprobe_rc[PROGRESS_RPROBE_MAX];
static const char *g_rprobe_label[PROGRESS_RPROBE_MAX];
static uint32_t g_bar_mirror;

static const char g_wide40[] =
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW";
static const char g_bad_utf8[] = { (char)0xC0, (char)0x80, '\0' };

void page_demo_progress_reset(void)
{
    uint32_t i;
    g_phase = 0u;
    g_reply_mode = 0;
    g_event_count = 0u;
    g_rprobe_count = 0u;
    g_bar_mirror = 0u;
    for (i = 0u; i < PAGE_DEMO_PROGRESS_PROBE_SLOTS; ++i) {
        g_slot_rc[i] = 0;
    }
}

void page_demo_progress_set_phase(uint32_t phase)
{
    g_phase = phase;
    g_rprobe_count = 0u;
}

void page_demo_progress_set_reply(int32_t mode)
{
    g_reply_mode = mode;
}

uint32_t page_demo_progress_event_count(void)
{
    return g_event_count;
}

int32_t page_demo_progress_event_kind(uint32_t index)
{
    return (index < g_event_count) ? g_event_kind[index] : -1;
}

int32_t page_demo_progress_event_value(uint32_t index)
{
    return (index < g_event_count) ? g_event_value[index] : 0;
}

uint32_t page_demo_progress_event_seq(uint32_t index)
{
    return (index < g_event_count) ? g_event_seq[index] : 0u;
}

uint32_t page_demo_progress_event_abi_ok(uint32_t index)
{
    return (index < g_event_count) ? g_event_abi_ok[index] : 0u;
}

uint32_t page_demo_progress_event_size_ok(uint32_t index)
{
    return (index < g_event_count) ? g_event_size_ok[index] : 0u;
}

uint32_t page_demo_progress_event_reserved_ok(uint32_t index)
{
    return (index < g_event_count) ? g_event_reserved_ok[index] : 0u;
}

uint32_t page_demo_progress_probe_rc_slots(void)
{
    return PAGE_DEMO_PROGRESS_PROBE_SLOTS;
}

int32_t page_demo_progress_slot_rc(uint32_t slot)
{
    return (slot < PAGE_DEMO_PROGRESS_PROBE_SLOTS) ? g_slot_rc[slot] : 0;
}

uint32_t page_demo_progress_rprobe_count(void)
{
    return g_rprobe_count;
}

int32_t page_demo_progress_rprobe_rc(uint32_t index)
{
    return (index < g_rprobe_count) ? g_rprobe_rc[index] : 0;
}

const char *page_demo_progress_rprobe_label(uint32_t index)
{
    return (index < g_rprobe_count) ? g_rprobe_label[index] : "";
}

uint32_t page_demo_progress_bar_value(void)
{
    return g_bar_mirror;
}

static void progress_probe(const char *label, int32_t rc)
{
    if (g_rprobe_count < PROGRESS_RPROBE_MAX) {
        g_rprobe_label[g_rprobe_count] = label;
        g_rprobe_rc[g_rprobe_count] = rc;
        g_rprobe_count++;
    }
}

static void progress_log(page_instance_t *self, const char *message)
{
    const page_log_service_t *log = self->services->log;
    if (log != (const page_log_service_t *)0 && log->write != 0) {
        log->write(log->handle, PAGE_LOG_INFO, message);
    }
}

static int32_t progress_illegal_submit(page_instance_t *self)
{
    page_ui_row_t row;
    row.struct_size = PAGE_ABI_UI_ROW_SIZE_V1_1;
    row.style = PAGE_UI_ROW_STYLE_LIST;
    row.flags = 0u;
    row.slot_index = 0u;
    row.label = "Probe";
    row.value = (const char *)0;
    row.reserved = 0u;
    return page_ui_submit_row(self->services->ui, self, &row);
}

static int32_t progress_init(page_instance_t *self)
{
    uint32_t i;
    uint32_t *bar = (uint32_t *)self->state;
    g_event_count = 0u;
    g_rprobe_count = 0u;
    for (i = 0u; i < PAGE_DEMO_PROGRESS_PROBE_SLOTS; ++i) {
        g_slot_rc[i] = 0;
    }
    if (bar != (uint32_t *)0 && self->state_bytes >= 4u) {
        *bar = 0u;
    }
    g_bar_mirror = 0u;
    g_slot_rc[PAGE_DEMO_PROGRESS_PROBE_INIT] = progress_illegal_submit(self);
    progress_log(self, "init");
    return PAGE_RC_OK;
}

static void progress_deinit(page_instance_t *self)
{
    progress_log(self, "deinit");
}

static int32_t progress_enter(page_instance_t *self)
{
    g_slot_rc[PAGE_DEMO_PROGRESS_PROBE_ENTER] = progress_illegal_submit(self);
    progress_log(self, "enter");
    return PAGE_RC_OK;
}

static void progress_exit(page_instance_t *self, uint32_t reason)
{
    (void)reason;
    progress_log(self, "exit");
}

static int32_t progress_suspend(page_instance_t *self, uint32_t reason)
{
    (void)reason;
    g_slot_rc[PAGE_DEMO_PROGRESS_PROBE_SUSPEND] =
        progress_illegal_submit(self);
    progress_log(self, "suspend");
    return PAGE_RC_OK;
}

static int32_t progress_resume(page_instance_t *self)
{
    g_slot_rc[PAGE_DEMO_PROGRESS_PROBE_RESUME] = progress_illegal_submit(self);
    progress_log(self, "resume");
    return PAGE_RC_OK;
}

static int32_t progress_action(page_instance_t *self,
                               const page_action_t *action)
{
    (void)action;
    g_slot_rc[PAGE_DEMO_PROGRESS_PROBE_ACTION] = progress_illegal_submit(self);
    progress_log(self, "action:confirm");
    return PAGE_RC_REDRAW;
}

static int32_t progress_host_event(page_instance_t *self,
                                   const page_host_event_t *event)
{
    uint32_t *bar = (uint32_t *)self->state;

    if (g_event_count < PROGRESS_EVENT_MAX) {
        uint32_t i = g_event_count;
        g_event_kind[i] = (int32_t)event->kind;
        g_event_value[i] = event->value;
        g_event_seq[i] = event->seq;
        g_event_abi_ok[i] = (event->abi_version == PAGE_ABI_VERSION) ? 1u : 0u;
        g_event_size_ok[i] =
            (event->struct_size == PAGE_ABI_HOST_EVENT_SIZE_V1_1) ? 1u : 0u;
        g_event_reserved_ok[i] = (event->reserved == 0u) ? 1u : 0u;
        g_event_count++;
    }
    if (bar != (uint32_t *)0 && self->state_bytes >= 4u) {
        if (event->kind == (uint32_t)PAGE_HOST_EVENT_PROGRESS) {
            *bar = (uint32_t)event->value;
        } else if (event->kind == (uint32_t)PAGE_HOST_EVENT_DONE) {
            *bar = 1000u;
        }
        g_bar_mirror = *bar;
    }
    g_slot_rc[PAGE_DEMO_PROGRESS_PROBE_EVENT] = progress_illegal_submit(self);
    progress_log(self, "event");
    if (g_reply_mode == 1) {
        return PAGE_RC_REDRAW;
    }
    if (g_reply_mode == 2) {
        return 42;
    }
    return PAGE_RC_OK;
}

static void progress_clear_panel(page_draw_panel_t *cmd, int16_t x, int16_t y,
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

static void progress_clear_text(page_draw_text_t *cmd, int16_t x, int16_t y,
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

static void progress_run_probes(page_instance_t *self,
                                const page_gfx_service_t *gfx)
{
    page_draw_panel_t panel;
    page_draw_selection_t sel;
    page_draw_text_t text;
    page_ui_row_t row;

    progress_clear_panel(&panel, 136, 150, 400, 24, PAGE_PANEL_PROGRESS,
                         1001u);
    progress_probe("panel_progress_1001", page_gfx_panel(gfx, &panel));
    progress_clear_panel(&panel, 136, 150, 400, 24, PAGE_PANEL_ROW, 0u);
    progress_probe("panel_row", page_gfx_panel(gfx, &panel));
    progress_clear_panel(&panel, 136, 150, 400, 24, PAGE_PANEL_OPTION_ROW,
                         0u);
    progress_probe("panel_option_row", page_gfx_panel(gfx, &panel));
    progress_clear_panel(&panel, 136, 150, 400, 24, PAGE_PANEL_RADIO, 0u);
    progress_probe("panel_radio", page_gfx_panel(gfx, &panel));
    progress_clear_panel(&panel, 136, 150, 400, 24,
                         PAGE_PANEL_TOGGLE_TRACK, 0u);
    progress_probe("panel_toggle_track", page_gfx_panel(gfx, &panel));
    progress_clear_panel(&panel, 136, 150, 240, 54, PAGE_PANEL_OPTION_BOX,
                         2u);
    progress_probe("panel_option_box_state2", page_gfx_panel(gfx, &panel));
    progress_clear_panel(&panel, 136, 150, 400, 24, PAGE_PANEL_FOOTER, 0u);
    progress_probe("panel_footer", page_gfx_panel(gfx, &panel));
    progress_clear_panel(&panel, 136, 150, 400, 24, PAGE_PANEL_BODY, 1u);
    progress_probe("panel_body_state1", page_gfx_panel(gfx, &panel));
    progress_clear_panel(&panel, 136, 150, 400, 24, PAGE_PANEL_TRIANGLE,
                         2u);
    progress_probe("panel_triangle_state2", page_gfx_panel(gfx, &panel));
    progress_clear_panel(&panel, 136, 150, 400, 24, PAGE_PANEL_TICK_MARK,
                         2u);
    progress_probe("panel_tick_state2", page_gfx_panel(gfx, &panel));
    progress_clear_panel(&panel, 136, 150, 410, 24, PAGE_PANEL_PROGRESS,
                         500u);
    progress_probe("panel_progress_snap_fail",
                   page_gfx_panel(gfx, &panel));

    progress_clear_text(&text, 136, 88, 400, 22, PAGE_TEXT_DIALOG_TITLE, 0u,
                        "x");
    progress_probe("text_dialog_title", page_gfx_text(gfx, &text));
    progress_clear_text(&text, 136, 88, 400, 22, PAGE_TEXT_TITLE, 0u,
                        g_wide40);
    progress_probe("text_title_long", page_gfx_text(gfx, &text));
    progress_clear_text(&text, 136, 88, 400, 22, PAGE_TEXT_HINT, 0u,
                        g_wide40);
    progress_probe("text_hint_long", page_gfx_text(gfx, &text));
    progress_clear_text(&text, 136, 88, 400, 22, PAGE_TEXT_VALUE, 0u,
                        g_bad_utf8);
    progress_probe("text_value_bad_utf8", page_gfx_text(gfx, &text));

    sel.rect.x = 136;
    sel.rect.y = 150;
    sel.rect.w = 400u;
    sel.rect.h = 24u;
    sel.style = PAGE_SELECTION_FOCUS;
    sel.state = 1u;
    sel.flags = 0u;
    sel.reserved = 0u;
    progress_probe("selection_first", page_gfx_selection(gfx, &sel));
    progress_probe("selection_second", page_gfx_selection(gfx, &sel));

    row.struct_size = PAGE_ABI_UI_ROW_SIZE_V1_1;
    row.style = PAGE_UI_ROW_STYLE_LIST;
    row.flags = 0u;
    row.slot_index = 0u;
    row.label = "A";
    row.value = (const char *)0;
    row.reserved = 0u;
    progress_probe("submit_list_on_progress",
                   page_ui_submit_row(self->services->ui, self, &row));
    row.style = PAGE_UI_ROW_STYLE_OPTION;
    progress_probe("submit_option_on_progress",
                   page_ui_submit_row(self->services->ui, self, &row));

    progress_clear_panel(&panel, 136, 150, 400, 24, PAGE_PANEL_PROGRESS,
                         1000u);
    progress_probe("panel_progress_ok", page_gfx_panel(gfx, &panel));
    progress_clear_panel(&panel, 136, 88, 238, 22, PAGE_PANEL_TICK_MARK,
                         1u);
    progress_probe("panel_tick_ok", page_gfx_panel(gfx, &panel));
    progress_clear_text(&text, 136, 88, 400, 22, PAGE_TEXT_HINT, 0u,
                        "Updating");
    progress_probe("text_hint_ok", page_gfx_text(gfx, &text));
}

static int32_t progress_render(page_instance_t *self,
                               const page_gfx_service_t *gfx)
{
    page_draw_panel_t panel;
    page_draw_text_t text;
    uint32_t *bar = (uint32_t *)self->state;
    uint32_t value = (bar != (uint32_t *)0) ? *bar : 0u;

    if (g_phase >= 1u) {
        g_rprobe_count = 0u;
        progress_run_probes(self, gfx);
        return PAGE_RC_OK;
    }
    if (value > 1000u) {
        value = 1000u;
    }
    g_bar_mirror = value;
    progress_clear_panel(&panel, 136, 150, 400, 24, PAGE_PANEL_PROGRESS,
                         (uint16_t)value);
    if (page_gfx_panel(gfx, &panel) != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }
    progress_clear_text(&text, 136, 88, 400, 22, PAGE_TEXT_HINT, 0u,
                        "Updating");
    if (page_gfx_text(gfx, &text) != PAGE_RC_OK) {
        return PAGE_RC_ERR_IO;
    }
    return PAGE_RC_OK;
}

const page_ops_t g_page_demo_progress_ops = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_OPS_SIZE_V1_1,
    .init = progress_init,
    .deinit = progress_deinit,
    .enter = progress_enter,
    .exit = progress_exit,
    .suspend = progress_suspend,
    .resume = progress_resume,
    .handle_action = progress_action,
    .render = progress_render,
    .on_host_event = progress_host_event
};

const page_descriptor_t g_page_demo_progress_desc = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_DESCRIPTOR_SIZE_V1_1,
    .page_id = "demo.progress",
    .title = "Progress",
    .parent_id = (const char *)0,
    .sort_order = 80,
    .page_type = PAGE_TYPE_CUSTOM,
    .flags = PAGE_DESCRIPTOR_FLAG_HOST_EVENTS,
    .state_bytes = 4u,
    .allowed_actions = PAGE_ACTION_BIT_CONFIRM,
    .resources = (const page_resource_req_t *)0,
    .resource_count = 0u,
    .reserved0 = 0u,
    .decl = (const page_decl_t *)0,
    .reserved1 = 0u,
    .archetype = PAGE_ARCHETYPE_PROGRESS_RESULT
};
