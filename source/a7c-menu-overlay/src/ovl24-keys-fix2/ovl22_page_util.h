/* ovl22_page_util.h - shared descriptors fill helper for OVL22 page modules. */
#ifndef OVL22_PAGE_UTIL_H
#define OVL22_PAGE_UTIL_H

#include <stdint.h>
#include "page_abi.h"

static __inline void ovl22_set_desc(page_descriptor_t *d,
                                    const char *page_id,
                                    const char *title,
                                    const char *parent_id,
                                    int32_t sort_order,
                                    uint16_t page_type,
                                    uint16_t flags,
                                    uint32_t state_bytes,
                                    uint32_t allowed_actions,
                                    uint32_t archetype)
{
    d->abi_version = PAGE_ABI_VERSION;
    d->struct_size = PAGE_ABI_DESCRIPTOR_SIZE_V1_1;
    d->page_id = page_id;
    d->title = title;
    d->parent_id = parent_id;
    d->sort_order = sort_order;
    d->page_type = page_type;
    d->flags = flags;
    d->state_bytes = state_bytes;
    d->allowed_actions = allowed_actions;
    d->resources = (const page_resource_req_t *)0;
    d->resource_count = 0u;
    d->reserved0 = 0u;
    d->decl = (const page_decl_t *)0;
    d->reserved1 = 0u;
    d->archetype = archetype;
}

static __inline void ovl22_set_ops_header(page_ops_t *o, uint32_t has_events)
{
    o->abi_version = PAGE_ABI_VERSION;
    o->struct_size = PAGE_ABI_OPS_SIZE_V1_1;
    o->init = (page_init_fn)0;
    o->deinit = (page_deinit_fn)0;
    o->enter = (page_enter_fn)0;
    o->exit = (page_exit_fn)0;
    o->suspend = (page_suspend_fn)0;
    o->resume = (page_resume_fn)0;
    o->handle_action = (page_action_fn)0;
    o->render = (page_render_fn)0;
    o->on_host_event = (page_host_event_fn)0;
    (void)has_events;
}

#endif /* OVL22_PAGE_UTIL_H */