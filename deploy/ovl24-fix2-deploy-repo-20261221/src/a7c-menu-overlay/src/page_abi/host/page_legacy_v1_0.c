/* page_legacy_v1_0.c - FROZEN v1.0 validation and presentation module.
 *
 * Every page whose descriptor/ops abi_version has common minor == 0 is
 * routed here by the registry and core. This file preserves the v1.0 rules
 * verbatim: no archetype domains, no submit_row checks, no text pixel
 * budgets, no template-slot checks, no host-event channel. TOGGLE_TRACK and
 * free-form rectangles remain legal only on this legacy path.
 *
 * NEW v1.1 FEATURES MUST NOT CHANGE THIS MODULE. Legacy output traces must
 * stay byte-identical to the v1.0 baseline.
 */
#include "page_core.h"
#include "page_legacy_v1_0.h"

static uint32_t leg_strlen_bounded(const char *s, uint32_t cap)
{
    uint32_t i = 0u;
    if (s == (const char *)0) {
        return 0u;
    }
    while (i < cap && s[i] != '\0') {
        ++i;
    }
    return i;
}

static int leg_page_id_valid(const char *id)
{
    uint32_t i;
    uint32_t len;
    if (id == (const char *)0) {
        return 0;
    }
    len = leg_strlen_bounded(id, PAGE_ABI_MAX_PAGE_ID_LEN + 1u);
    if (len == 0u || len > PAGE_ABI_MAX_PAGE_ID_LEN) {
        return 0;
    }
    for (i = 0u; i < len; ++i) {
        unsigned char c = (unsigned char)id[i];
        int alnum = (c >= (unsigned char)'a' && c <= (unsigned char)'z') ||
                    (c >= (unsigned char)'0' && c <= (unsigned char)'9');
        int allowed = alnum || c == (unsigned char)'.' ||
                      c == (unsigned char)'_' || c == (unsigned char)'-';
        if (!allowed) {
            return 0;
        }
        if (i == 0u && !alnum) {
            return 0;
        }
    }
    return 1;
}

static int leg_optional_id_valid(const char *id)
{
    if (id == (const char *)0 || id[0] == '\0') {
        return 1;
    }
    return leg_page_id_valid(id);
}

static int leg_decl_item_ok(const page_decl_t *decl, uint16_t i)
{
    const page_decl_item_t *it = &decl->items[i];
    if (it->label == (const char *)0 || it->label[0] == '\0' ||
        leg_strlen_bounded(it->label, 257u) > 256u) {
        return 0;
    }
    if (it->kind != PAGE_DECL_ITEM_VALUE && it->kind != PAGE_DECL_ITEM_ARROW) {
        return 0;
    }
    if ((it->flags & ~((uint32_t)PAGE_DECL_ITEM_FLAG_DISABLED)) != 0u) {
        return 0;
    }
    if (it->kind == PAGE_DECL_ITEM_ARROW) {
        if (it->target_page_id == (const char *)0 ||
            it->target_page_id[0] == '\0' ||
            !leg_page_id_valid(it->target_page_id)) {
            return 0;
        }
    } else if (it->target_page_id != (const char *)0 &&
               it->target_page_id[0] != '\0') {
        return 0;
    }
    if (decl->layout == PAGE_LAYOUT_GRID) {
        uint32_t span = (it->colspan == 0u) ? 0u : (uint32_t)it->colspan;
        if (span == 0u || it->row >= decl->grid_rows ||
            it->col >= decl->grid_cols ||
            span > (uint32_t)(decl->grid_cols - it->col)) {
            return 0;
        }
    }
    return 1;
}

/* Frozen v1.0 structural validation. Version compatibility and descriptor/ops
 * version consistency were already checked by the registry. Returns
 * PAGE_VALIDATE_OK or the first v1.0 diagnostic code. */
uint32_t page_legacy_v1_0_validate(const page_descriptor_t *desc,
                                   const page_ops_t *ops)
{
    const uint32_t legacy_version = PAGE_ABI_VERSION_MAKE(PAGE_ABI_MAJOR, 0u);
    uint32_t title_len;

    if (desc == (const page_descriptor_t *)0) {
        return PAGE_VALIDATE_ERR_NULL_DESCRIPTOR;
    }
    if (desc->struct_size < PAGE_ABI_DESCRIPTOR_SIZE_V1_0 ||
        desc->struct_size > PAGE_ABI_MAX_STRUCT_SIZE) {
        return PAGE_VALIDATE_ERR_DESCRIPTOR_SIZE;
    }
    if (desc->page_id == (const char *)0 || desc->page_id[0] == '\0') {
        return PAGE_VALIDATE_ERR_PAGE_ID_MISSING;
    }
    if (!leg_page_id_valid(desc->page_id)) {
        return PAGE_VALIDATE_ERR_PAGE_ID_INVALID;
    }
    if (desc->title == (const char *)0 || desc->title[0] == '\0') {
        return PAGE_VALIDATE_ERR_TITLE_MISSING;
    }
    title_len = leg_strlen_bounded(desc->title, PAGE_ABI_MAX_TITLE_LEN + 1u);
    if (title_len == 0u || title_len > PAGE_ABI_MAX_TITLE_LEN) {
        return PAGE_VALIDATE_ERR_TITLE_INVALID;
    }
    if (desc->page_type != PAGE_TYPE_DECLARATIVE &&
        desc->page_type != PAGE_TYPE_CUSTOM) {
        return PAGE_VALIDATE_ERR_TYPE_INVALID;
    }
    if (desc->flags != 0u || desc->reserved0 != 0u ||
        desc->reserved1 != 0u) {
        return PAGE_VALIDATE_ERR_FLAGS_INVALID;
    }
    if (!leg_optional_id_valid(desc->parent_id)) {
        return PAGE_VALIDATE_ERR_PARENT_ID_INVALID;
    }

    if (desc->page_type == PAGE_TYPE_DECLARATIVE) {
        const page_decl_t *decl = desc->decl;
        uint32_t i;

        if (desc->state_bytes != 0u) {
            return PAGE_VALIDATE_ERR_STATE_INVALID;
        }
        if (desc->allowed_actions != 0u) {
            return PAGE_VALIDATE_ERR_ACTION_MASK_INVALID;
        }
        if (ops != (const page_ops_t *)0) {
            return PAGE_VALIDATE_ERR_OPS_UNEXPECTED;
        }
        if (decl == (const page_decl_t *)0) {
            return PAGE_VALIDATE_ERR_DECL_MISSING;
        }
        if (!page_abi_version_compatible(decl->abi_version, legacy_version)) {
            return PAGE_VALIDATE_ERR_DECL_ABI_INCOMPATIBLE;
        }
        if (decl->struct_size < PAGE_ABI_DECL_SIZE_V1 ||
            decl->struct_size > PAGE_ABI_MAX_STRUCT_SIZE) {
            return PAGE_VALIDATE_ERR_DECL_SIZE;
        }
        if (decl->reserved[0] != 0u || decl->reserved[1] != 0u) {
            return PAGE_VALIDATE_ERR_FLAGS_INVALID;
        }
        if (decl->layout != PAGE_LAYOUT_LIST &&
            decl->layout != PAGE_LAYOUT_GRID) {
            return PAGE_VALIDATE_ERR_DECL_LAYOUT_INVALID;
        }
        if (decl->item_count == 0u ||
            decl->item_count > PAGE_ABI_MAX_DECL_ITEMS) {
            return PAGE_VALIDATE_ERR_DECL_ITEM_COUNT_INVALID;
        }
        if (decl->items == (const page_decl_item_t *)0) {
            return PAGE_VALIDATE_ERR_DECL_ITEMS_MISSING;
        }
        if (decl->default_cursor >= decl->item_count) {
            return PAGE_VALIDATE_ERR_DECL_ITEM_INVALID;
        }
        if (decl->layout == PAGE_LAYOUT_GRID) {
            if (decl->grid_rows == 0u ||
                decl->grid_rows > PAGE_ABI_MAX_DECL_GRID_ROWS ||
                decl->grid_cols == 0u ||
                decl->grid_cols > PAGE_ABI_MAX_DECL_GRID_COLS ||
                decl->visible_rows == 0u ||
                decl->visible_rows > decl->grid_rows) {
                return PAGE_VALIDATE_ERR_DECL_GRID_INVALID;
            }
        }
        for (i = 0u; i < decl->item_count; ++i) {
            if (!leg_decl_item_ok(decl, (uint16_t)i)) {
                return PAGE_VALIDATE_ERR_DECL_ITEM_INVALID;
            }
        }
    } else {
        if (desc->decl != (const page_decl_t *)0) {
            return PAGE_VALIDATE_ERR_DECL_UNEXPECTED;
        }
        if (desc->state_bytes > PAGE_ABI_STATE_ARENA_BYTES) {
            return PAGE_VALIDATE_ERR_STATE_QUOTA;
        }
        if ((desc->allowed_actions & ~PAGE_ACTION_MASK_VALID) != 0u) {
            return PAGE_VALIDATE_ERR_ACTION_MASK_INVALID;
        }
        if (ops == (const page_ops_t *)0) {
            return PAGE_VALIDATE_ERR_OPS_MISSING;
        }
        if (!page_abi_version_compatible(ops->abi_version, legacy_version)) {
            return PAGE_VALIDATE_ERR_OPS_ABI_INCOMPATIBLE;
        }
        if (ops->struct_size < PAGE_ABI_OPS_SIZE_V1_0 ||
            ops->struct_size > PAGE_ABI_MAX_STRUCT_SIZE) {
            return PAGE_VALIDATE_ERR_OPS_SIZE;
        }
        if (ops->render == 0) {
            return PAGE_VALIDATE_ERR_RENDER_MISSING;
        }
        if (desc->allowed_actions != 0u && ops->handle_action == 0) {
            return PAGE_VALIDATE_ERR_ACTION_HANDLER_MISSING;
        }
    }
    return PAGE_VALIDATE_OK;
}

/* ---- frozen v1.0 drawing callbacks (legacy pages only) ------------------ */

int32_t page_legacy_gfx_panel(void *handle, const page_draw_panel_t *cmd)
{
    page_core_t *core = (page_core_t *)handle;
    int32_t rc;
    if (core == (page_core_t *)0 || cmd == (const page_draw_panel_t *)0) {
        return PAGE_RC_ERR_ARG;
    }
    if (core->in_custom_render == 0u) {
        return PAGE_RC_ERR_STATE;
    }
    if (core->frame_draw_ops >= PAGE_ABI_DRAW_BUDGET_OPS) {
        core->frame_budget_exceeded = 1u;
        return PAGE_RC_ERR_BUDGET;
    }
    if (core->backend == (const page_render_backend_t *)0 ||
        core->backend->draw_panel == 0) {
        core->backend_error = 1u;
        return PAGE_RC_ERR_UNSUPPORTED;
    }
    core->frame_draw_ops++;
    rc = core->backend->draw_panel(core->backend->ctx, cmd);
    if (rc != PAGE_RC_OK) {
        core->backend_error = 1u;
        return PAGE_RC_ERR_IO;
    }
    return PAGE_RC_OK;
}

int32_t page_legacy_gfx_selection(void *handle,
                                  const page_draw_selection_t *cmd)
{
    page_core_t *core = (page_core_t *)handle;
    int32_t rc;
    if (core == (page_core_t *)0 ||
        cmd == (const page_draw_selection_t *)0) {
        return PAGE_RC_ERR_ARG;
    }
    if (core->in_custom_render == 0u) {
        return PAGE_RC_ERR_STATE;
    }
    if (core->frame_draw_ops >= PAGE_ABI_DRAW_BUDGET_OPS) {
        core->frame_budget_exceeded = 1u;
        return PAGE_RC_ERR_BUDGET;
    }
    if (core->backend == (const page_render_backend_t *)0 ||
        core->backend->draw_selection == 0) {
        core->backend_error = 1u;
        return PAGE_RC_ERR_UNSUPPORTED;
    }
    core->frame_draw_ops++;
    rc = core->backend->draw_selection(core->backend->ctx, cmd);
    if (rc != PAGE_RC_OK) {
        core->backend_error = 1u;
        return PAGE_RC_ERR_IO;
    }
    return PAGE_RC_OK;
}

int32_t page_legacy_gfx_text(void *handle, const page_draw_text_t *cmd)
{
    page_core_t *core = (page_core_t *)handle;
    uint32_t remaining;
    uint32_t len;
    int32_t rc;
    if (core == (page_core_t *)0 || cmd == (const page_draw_text_t *)0 ||
        cmd->utf8 == (const char *)0) {
        return PAGE_RC_ERR_ARG;
    }
    if (core->in_custom_render == 0u) {
        return PAGE_RC_ERR_STATE;
    }
    if (core->frame_draw_ops >= PAGE_ABI_DRAW_BUDGET_OPS) {
        core->frame_budget_exceeded = 1u;
        return PAGE_RC_ERR_BUDGET;
    }
    if (core->frame_text_bytes > PAGE_ABI_DRAW_BUDGET_TEXT_BYTES) {
        core->frame_budget_exceeded = 1u;
        return PAGE_RC_ERR_BUDGET;
    }
    remaining = PAGE_ABI_DRAW_BUDGET_TEXT_BYTES - core->frame_text_bytes;
    len = leg_strlen_bounded(cmd->utf8, remaining + 1u);
    if (len > remaining) {
        core->frame_budget_exceeded = 1u;
        return PAGE_RC_ERR_BUDGET;
    }
    if (core->backend == (const page_render_backend_t *)0 ||
        core->backend->draw_text == 0) {
        core->backend_error = 1u;
        return PAGE_RC_ERR_UNSUPPORTED;
    }
    core->frame_draw_ops++;
    core->frame_text_bytes += len;
    rc = core->backend->draw_text(core->backend->ctx, cmd);
    if (rc != PAGE_RC_OK) {
        core->backend_error = 1u;
        return PAGE_RC_ERR_IO;
    }
    return PAGE_RC_OK;
}
