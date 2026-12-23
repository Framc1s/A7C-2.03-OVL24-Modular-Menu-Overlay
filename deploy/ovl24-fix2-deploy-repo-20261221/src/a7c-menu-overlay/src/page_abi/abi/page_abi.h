/* page_abi.h - umbrella for the stable page-facing ABI (PAGE_ABI_VERSION 1.1).
 *
 * A page module only includes this header. Host-only types such as
 * page_core_t, page_registry_t, page_render_backend_t, menu_state_t, widget
 * pools, font ids and SD asset layouts are intentionally absent.
 */
#ifndef PAGE_ABI_H
#define PAGE_ABI_H

#include <stdint.h>
#include <stddef.h>
#include "page_abi_version.h"
#include "page_abi_limits.h"
#include "page_abi_status.h"
#include "page_abi_services.h"
#include "page_abi_page.h"
#include "page_abi_layout.h"

/* C99 compile-time checks. A failure here means the target build disagrees
 * with fixed-width ABI assumptions before any page is registered. */
#define PAGE_ABI_STATIC_ASSERT(cond, name) \
    typedef char page_abi_static_assert_##name[(cond) ? 1 : -1]
PAGE_ABI_STATIC_ASSERT(sizeof(uint32_t) == 4u, uint32_is_4);
PAGE_ABI_STATIC_ASSERT(sizeof(int32_t) == 4u, int32_is_4);
PAGE_ABI_STATIC_ASSERT(sizeof(uint16_t) == 2u, uint16_is_2);
PAGE_ABI_STATIC_ASSERT(sizeof(int16_t) == 2u, int16_is_2);
PAGE_ABI_STATIC_ASSERT(sizeof(uint8_t) == 1u, uint8_is_1);
PAGE_ABI_STATIC_ASSERT(sizeof(void *) >= 4u, pointer_at_least_4);

/* Versioned-struct v1 minimum sizes. Host validator requires each page's
 * struct_size to cover the corresponding v1 prefix. Future minor revisions
 * may append fields and increase these sizes; they never shrink or reorder. */
#define PAGE_ABI_RESOURCE_REQ_SIZE_V1 ((uint32_t)sizeof(page_resource_req_t))
#define PAGE_ABI_DECL_ITEM_SIZE_V1 ((uint32_t)sizeof(page_decl_item_t))
#define PAGE_ABI_DECL_SIZE_V1 ((uint32_t)sizeof(page_decl_t))
#define PAGE_ABI_ACTION_SIZE_V1 ((uint32_t)sizeof(page_action_t))
#define PAGE_ABI_INSTANCE_SIZE_V1 ((uint32_t)sizeof(page_instance_t))
#define PAGE_ABI_GFX_SERVICE_SIZE_V1 ((uint32_t)sizeof(page_gfx_service_t))
#define PAGE_ABI_TEXT_SERVICE_SIZE_V1 ((uint32_t)sizeof(page_text_service_t))
#define PAGE_ABI_INPUT_SNAPSHOT_SIZE_V1 ((uint32_t)sizeof(page_input_snapshot_t))
#define PAGE_ABI_INPUT_SERVICE_SIZE_V1 ((uint32_t)sizeof(page_input_service_t))
#define PAGE_ABI_STORAGE_SERVICE_SIZE_V1 ((uint32_t)sizeof(page_storage_service_t))
#define PAGE_ABI_RESOURCE_SERVICE_SIZE_V1 ((uint32_t)sizeof(page_resource_service_t))
#define PAGE_ABI_LOG_SERVICE_SIZE_V1 ((uint32_t)sizeof(page_log_service_t))
#define PAGE_ABI_SERVICES_SIZE_V1 ((uint32_t)sizeof(page_services_t))

/* Versioned v1.0 prefix sizes (frozen legacy objects carry these values). */
#define PAGE_ABI_OPS_SIZE_V1_0 ((uint32_t)offsetof(page_ops_t, on_host_event))
#define PAGE_ABI_DESCRIPTOR_SIZE_V1_0 \
    ((uint32_t)offsetof(page_descriptor_t, archetype))
/* v1.1 complete sizes (descriptor/ops accept V1_0 prefix or >= V1_1). */
#define PAGE_ABI_OPS_SIZE_V1_1 ((uint32_t)sizeof(page_ops_t))
#define PAGE_ABI_DESCRIPTOR_SIZE_V1_1 ((uint32_t)sizeof(page_descriptor_t))
/* Runtime structs below require EXACT equality with their V1_1 size. */
#define PAGE_ABI_HOST_EVENT_SIZE_V1_1 ((uint32_t)sizeof(page_host_event_t))
#define PAGE_ABI_UI_ROW_SIZE_V1_1 ((uint32_t)sizeof(page_ui_row_t))
#define PAGE_ABI_UI_SERVICE_SIZE_V1_1 ((uint32_t)sizeof(page_ui_service_t))

/* Strict-path semantic row submission wrapper. The host rejects calls made
 * outside page_ops.render() with PAGE_RC_ERR_OUT_OF_FRAME. */
static inline int32_t page_ui_submit_row(const page_ui_service_t *ui,
                                         page_instance_t *self,
                                         const page_ui_row_t *row)
{
    if (ui == (const page_ui_service_t *)0 || ui->submit_row == 0) {
        return PAGE_RC_ERR_UNSUPPORTED;
    }
    if (ui->struct_size != PAGE_ABI_UI_SERVICE_SIZE_V1_1) {
        return PAGE_RC_ERR_ABI_SIZE;
    }
    return ui->submit_row(self, row);
}

/* Small bounded convenience wrappers. They only forward to host-provided
 * service function pointers after pointer checks; no allocation, no hidden
 * state and no access to renderer internals. */
static inline int32_t page_gfx_panel(const page_gfx_service_t *gfx,
                                     const page_draw_panel_t *cmd)
{
    if (gfx == NULL || gfx->panel == NULL || cmd == NULL) {
        return PAGE_RC_ERR_ARG;
    }
    return gfx->panel(gfx->handle, cmd);
}

static inline int32_t page_gfx_selection(const page_gfx_service_t *gfx,
                                         const page_draw_selection_t *cmd)
{
    if (gfx == NULL || gfx->selection == NULL || cmd == NULL) {
        return PAGE_RC_ERR_ARG;
    }
    return gfx->selection(gfx->handle, cmd);
}

static inline int32_t page_gfx_text(const page_gfx_service_t *gfx,
                                    const page_draw_text_t *cmd)
{
    if (gfx == NULL || gfx->text == NULL || cmd == NULL) {
        return PAGE_RC_ERR_ARG;
    }
    return gfx->text(gfx->handle, cmd);
}

static inline int32_t page_text_copy_utf8(const page_services_t *svc,
                                          char *dst, uint32_t dst_cap,
                                          const char *src)
{
    if (svc == NULL || svc->text == NULL || svc->text->copy_utf8 == NULL) {
        return PAGE_RC_ERR_ARG;
    }
    return svc->text->copy_utf8(svc->text->handle, dst, dst_cap, src);
}

static inline int32_t page_text_format_i32(const page_services_t *svc,
                                           char *dst, uint32_t dst_cap,
                                           int32_t value)
{
    if (svc == NULL || svc->text == NULL || svc->text->format_i32 == NULL) {
        return PAGE_RC_ERR_ARG;
    }
    return svc->text->format_i32(svc->text->handle, dst, dst_cap, value);
}

static inline int32_t page_input_read_snapshot(const page_services_t *svc,
                                               page_input_snapshot_t *out)
{
    if (svc == NULL || svc->input == NULL ||
        svc->input->read_snapshot == NULL) {
        return PAGE_RC_ERR_ARG;
    }
    return svc->input->read_snapshot(svc->input->handle, out);
}

static inline int32_t page_storage_get_i32(const page_services_t *svc,
                                           const char *key, int32_t *out)
{
    if (svc == NULL || svc->storage == NULL ||
        svc->storage->get_i32 == NULL) {
        return PAGE_RC_ERR_ARG;
    }
    return svc->storage->get_i32(svc->storage->handle, key, out);
}

static inline int32_t page_storage_set_i32(const page_services_t *svc,
                                           const char *key, int32_t value)
{
    if (svc == NULL || svc->storage == NULL ||
        svc->storage->set_i32 == NULL) {
        return PAGE_RC_ERR_ARG;
    }
    return svc->storage->set_i32(svc->storage->handle, key, value);
}

static inline int32_t page_resource_read(const page_services_t *svc,
                                         const char *resource_id,
                                         void *dst, uint32_t dst_cap,
                                         uint32_t *out_size)
{
    if (svc == NULL || svc->resources == NULL ||
        svc->resources->read == NULL) {
        return PAGE_RC_ERR_ARG;
    }
    return svc->resources->read(svc->resources->handle, resource_id, dst,
                                dst_cap, out_size);
}

static inline void page_log_write(const page_services_t *svc, uint32_t level,
                                  const char *message)
{
    if (svc != NULL && svc->log != NULL && svc->log->write != NULL) {
        svc->log->write(svc->log->handle, level, message);
    }
}

#endif /* PAGE_ABI_H */