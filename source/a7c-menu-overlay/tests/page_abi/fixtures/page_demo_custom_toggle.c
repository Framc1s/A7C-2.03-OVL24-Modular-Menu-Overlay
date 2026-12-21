/* page_demo_custom_toggle.c - host-only command-style page demo.
 *
 * One page module + one registry entry. No camera access, no malloc, no
 * renderer globals, no ticker. The page owns only its fixed arena state and
 * talks to the host exclusively through page_services_t. Its rendering uses
 * semantic panel/selection/text commands, so replacing mock backend A with
 * mock backend B leaves this source unchanged.
 */
#include "page_abi.h"
#include "page_demo_fixtures.h"

#define DEMO_TOGGLE_MAGIC 0x544F474Cu /* "TOGL" */

typedef struct demo_toggle_state {
    uint32_t magic;
    uint32_t toggle_on;
    uint32_t changes;
    uint32_t resume_count;
    uint32_t suspended;
    uint32_t last_action;
    uint32_t reserved[2];
} demo_toggle_state_t;

static const page_resource_req_t g_toggle_default_resource = {
    .id = "demo.toggle.default",
    .size = 1u,
    .sha256 = {
        0x5Fu, 0xECu, 0xEBu, 0x66u, 0xFFu, 0xC8u, 0x6Fu, 0x38u,
        0xD9u, 0x52u, 0x78u, 0x6Cu, 0x6Du, 0x69u, 0x6Cu, 0x79u,
        0xC2u, 0xDBu, 0xC2u, 0x39u, 0xDDu, 0x4Eu, 0x91u, 0xB4u,
        0x67u, 0x29u, 0xD7u, 0x3Au, 0x27u, 0xFBu, 0x57u, 0xE9u
    },
    .flags = 0u,
    .reserved = { 0u, 0u, 0u }
};

static demo_toggle_state_t *demo_state(page_instance_t *self)
{
    if (self == (page_instance_t *)0 ||
        self->state == (void *)0 ||
        self->state_bytes < (uint32_t)sizeof(demo_toggle_state_t) ||
        self->services == (const page_services_t *)0) {
        return (demo_toggle_state_t *)0;
    }
    if (((demo_toggle_state_t *)self->state)->magic != DEMO_TOGGLE_MAGIC) {
        return (demo_toggle_state_t *)0;
    }
    return (demo_toggle_state_t *)self->state;
}

static int32_t demo_draw_text(const page_gfx_service_t *gfx, int16_t x,
                              int16_t y, uint16_t w, uint16_t h,
                              uint16_t style, const char *utf8)
{
    page_draw_text_t cmd;
    cmd.rect.x = x;
    cmd.rect.y = y;
    cmd.rect.w = w;
    cmd.rect.h = h;
    cmd.style = style;
    cmd.flags = 0u;
    cmd.reserved = 0u;
    cmd.utf8 = utf8;
    return page_gfx_text(gfx, &cmd);
}

static int32_t demo_init(page_instance_t *self)
{
    demo_toggle_state_t *st = (demo_toggle_state_t *)self->state;
    uint8_t default_byte = 0u;
    uint32_t read_size = 0u;
    int32_t stored = 0;
    int32_t rc;

    if (self == (page_instance_t *)0 || st == (demo_toggle_state_t *)0 ||
        self->state_bytes < (uint32_t)sizeof(*st) ||
        self->services == (const page_services_t *)0) {
        return PAGE_RC_ERR_STATE;
    }
    st->magic = DEMO_TOGGLE_MAGIC;
    st->toggle_on = 0u;
    st->changes = 0u;
    st->resume_count = 0u;
    st->suspended = 0u;
    st->last_action = PAGE_ACTION_NONE;

    rc = page_resource_read(self->services, "demo.toggle.default",
                            &default_byte, 1u, &read_size);
    if (rc != PAGE_RC_OK || read_size != 1u) {
        return PAGE_RC_ERR_IO;
    }
    rc = page_storage_get_i32(self->services, "on", &stored);
    if (rc == PAGE_RC_OK) {
        st->toggle_on = (stored != 0) ? 1u : 0u;
    } else if (rc == PAGE_RC_ERR_NOT_FOUND) {
        st->toggle_on = (default_byte == (uint8_t)'1') ? 1u : 0u;
        rc = page_storage_set_i32(self->services, "on",
                                  (int32_t)st->toggle_on);
        if (rc != PAGE_RC_OK) {
            return rc;
        }
    } else {
        return rc;
    }
    page_log_write(self->services, PAGE_LOG_INFO, "init");
    return PAGE_RC_OK;
}

static void demo_deinit(page_instance_t *self)
{
    demo_toggle_state_t *st = demo_state(self);
    if (st != (demo_toggle_state_t *)0) {
        st->magic = 0u;
        page_log_write(self->services, PAGE_LOG_INFO, "destroy");
    }
}

static int32_t demo_enter(page_instance_t *self)
{
    if (demo_state(self) == (demo_toggle_state_t *)0) {
        return PAGE_RC_ERR_STATE;
    }
    page_log_write(self->services, PAGE_LOG_INFO, "enter");
    return PAGE_RC_OK;
}

static void demo_exit(page_instance_t *self, uint32_t reason)
{
    (void)reason;
    if (demo_state(self) != (demo_toggle_state_t *)0) {
        page_log_write(self->services, PAGE_LOG_INFO, "exit");
    }
}

static int32_t demo_suspend(page_instance_t *self, uint32_t reason)
{
    demo_toggle_state_t *st = demo_state(self);
    (void)reason;
    if (st == (demo_toggle_state_t *)0) {
        return PAGE_RC_ERR_STATE;
    }
    st->suspended = 1u;
    page_log_write(self->services, PAGE_LOG_INFO, "suspend");
    return PAGE_RC_OK;
}

static int32_t demo_resume(page_instance_t *self)
{
    demo_toggle_state_t *st = demo_state(self);
    if (st == (demo_toggle_state_t *)0) {
        return PAGE_RC_ERR_STATE;
    }
    st->suspended = 0u;
    st->resume_count++;
    page_log_write(self->services, PAGE_LOG_INFO, "resume");
    return PAGE_RC_OK;
}

static int32_t demo_handle_action(page_instance_t *self,
                                  const page_action_t *action)
{
    demo_toggle_state_t *st = demo_state(self);
    page_input_snapshot_t snapshot;
    int32_t rc;

    if (st == (demo_toggle_state_t *)0 ||
        action == (const page_action_t *)0) {
        return PAGE_RC_ERR_ARG;
    }
    rc = page_input_read_snapshot(self->services, &snapshot);
    if (rc != PAGE_RC_OK ||
        snapshot.abi_version != PAGE_ABI_VERSION ||
        snapshot.struct_size < PAGE_ABI_INPUT_SNAPSHOT_SIZE_V1 ||
        snapshot.last_action != action->code ||
        (snapshot.flags & PAGE_INPUT_FLAG_PAGE_FOCUSED) == 0u) {
        return PAGE_RC_ERR_STATE;
    }
    st->last_action = action->code;

    switch (action->code) {
    case PAGE_ACTION_CODE_LEFT:
        st->toggle_on = 0u;
        page_log_write(self->services, PAGE_LOG_INFO, "action:left");
        break;
    case PAGE_ACTION_CODE_RIGHT:
        st->toggle_on = 1u;
        page_log_write(self->services, PAGE_LOG_INFO, "action:right");
        break;
    case PAGE_ACTION_CODE_CONFIRM:
        st->toggle_on = (st->toggle_on != 0u) ? 0u : 1u;
        page_log_write(self->services, PAGE_LOG_INFO, "action:confirm");
        break;
    default:
        return PAGE_RC_NOT_HANDLED;
    }

    st->changes++;
    rc = page_storage_set_i32(self->services, "on", (int32_t)st->toggle_on);
    if (rc != PAGE_RC_OK) {
        return rc;
    }
    return PAGE_RC_REDRAW;
}

static int32_t demo_render(page_instance_t *self,
                           const page_gfx_service_t *gfx)
{
    demo_toggle_state_t *st = demo_state(self);
    page_draw_panel_t panel;
    page_draw_selection_t selection;
    char value[8];
    char changes[24];
    const char *value_src;
    int32_t rc;

    if (st == (demo_toggle_state_t *)0 || gfx == (const page_gfx_service_t *)0) {
        return PAGE_RC_ERR_STATE;
    }

    panel.rect.x = 24;
    panel.rect.y = 24;
    panel.rect.w = 592u;
    panel.rect.h = 340u;
    panel.style = PAGE_PANEL_BODY;
    panel.state = 0u;
    panel.flags = 0u;
    panel.reserved = 0u;
    rc = page_gfx_panel(gfx, &panel);
    if (rc != PAGE_RC_OK) {
        return rc;
    }

    panel.rect.x = 40;
    panel.rect.y = 76;
    panel.rect.w = 560u;
    panel.rect.h = 48u;
    panel.style = PAGE_PANEL_ROW;
    rc = page_gfx_panel(gfx, &panel);
    if (rc != PAGE_RC_OK) {
        return rc;
    }

    panel.rect.x = 472;
    panel.rect.y = 86;
    panel.rect.w = 104u;
    panel.rect.h = 28u;
    panel.style = PAGE_PANEL_TOGGLE_TRACK;
    panel.state = (uint16_t)st->toggle_on;
    rc = page_gfx_panel(gfx, &panel);
    if (rc != PAGE_RC_OK) {
        return rc;
    }

    selection.rect.x = 40;
    selection.rect.y = 76;
    selection.rect.w = 560u;
    selection.rect.h = 48u;
    selection.style = PAGE_SELECTION_FOCUS;
    selection.state = 1u;
    selection.flags = 0u;
    selection.reserved = 0u;
    rc = page_gfx_selection(gfx, &selection);
    if (rc != PAGE_RC_OK) {
        return rc;
    }

    rc = demo_draw_text(gfx, 40, 30, 560u, 24u, PAGE_TEXT_TITLE,
                        self->descriptor->title);
    if (rc != PAGE_RC_OK) {
        return rc;
    }
    rc = demo_draw_text(gfx, 64, 88, 320u, 24u, PAGE_TEXT_LABEL, "Toggle");
    if (rc != PAGE_RC_OK) {
        return rc;
    }

    value_src = (st->toggle_on != 0u) ? "ON" : "OFF";
    rc = page_text_copy_utf8(self->services, value, (uint32_t)sizeof(value),
                             value_src);
    if (rc < 0) {
        return rc;
    }
    rc = demo_draw_text(gfx, 480, 88, 88u, 24u, PAGE_TEXT_VALUE, value);
    if (rc != PAGE_RC_OK) {
        return rc;
    }
    rc = demo_draw_text(gfx, 40, 140, 560u, 24u, PAGE_TEXT_HINT,
                        "LEFT/RIGHT adjust, CONFIRM toggles");
    if (rc != PAGE_RC_OK) {
        return rc;
    }

    rc = page_text_format_i32(self->services, changes,
                              (uint32_t)sizeof(changes),
                              (int32_t)st->changes);
    if (rc < 0) {
        return rc;
    }
    rc = demo_draw_text(gfx, 40, 316, 560u, 24u, PAGE_TEXT_HINT, changes);
    return rc;
}

const page_ops_t g_page_demo_custom_toggle_ops = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_OPS_SIZE_V1,
    .init = demo_init,
    .deinit = demo_deinit,
    .enter = demo_enter,
    .exit = demo_exit,
    .suspend = demo_suspend,
    .resume = demo_resume,
    .handle_action = demo_handle_action,
    .render = demo_render
};

const page_descriptor_t g_page_demo_custom_toggle_desc = {
    .abi_version = PAGE_ABI_VERSION,
    .struct_size = PAGE_ABI_DESCRIPTOR_SIZE_V1,
    .page_id = "demo.toggle",
    .title = "Custom Toggle",
    .parent_id = "demo.standard",
    .sort_order = 0,
    .page_type = PAGE_TYPE_CUSTOM,
    .flags = PAGE_DESCRIPTOR_FLAG_NONE,
    .state_bytes = (uint32_t)sizeof(demo_toggle_state_t),
    .allowed_actions = PAGE_ACTION_BIT_LEFT | PAGE_ACTION_BIT_RIGHT |
                       PAGE_ACTION_BIT_CONFIRM,
    .resources = &g_toggle_default_resource,
    .resource_count = 1u,
    .reserved0 = 0u,
    .decl = (const page_decl_t *)0,
    .reserved1 = 0u
};