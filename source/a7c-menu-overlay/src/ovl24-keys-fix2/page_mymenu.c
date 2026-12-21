/* page_mymenu.c - declarative root hub mounted at OVL21 "mymenu".
 *
 * The hub's item list is filled at registry-build time from the static
 * registration image (ovl22_pages.c), so adding a feature page only adds a
 * page module + one registration entry.
 */
#include <stdint.h>
#include "page_abi.h"
#include "ovl22_page_util.h"
#include "ovl22_state.h"

void page_mymenu_setup(ovl22_page_slot_t *s)
{
    static const char k_id[] = "mymenu";
    static const char k_title[] = "模块化页面";
    static const uint8_t k_sha[32] = {
        0xf9,0x89,0x30,0xec,0x26,0x21,0xc0,0x1d,0x0f,0xf4,0x4f,0xc6,0x5a,0xaf,0x62,0x12,
        0x55,0xdc,0xee,0xaf,0xc6,0x7c,0xda,0xa7,0xe4,0x67,0x2e,0x03,0x32,0x07,0xb2,0x34
    };
    page_descriptor_t *d = &s->desc;
    unsigned i;

    ovl22_set_desc(d, k_id, k_title, (const char *)0, 0, PAGE_TYPE_DECLARATIVE,
                   PAGE_DESCRIPTOR_FLAG_NONE, 0u, 0u,
                   PAGE_ARCHETYPE_STANDARD_LIST_GRID);
    s->res[0].id = OVL22_RESOURCE_ID;
    s->res[0].size = OVL22_PACK_RECORD_BYTES;
    for (i = 0u; i < 32u; ++i) s->res[0].sha256[i] = k_sha[i];
    s->res[0].flags = 0u;
    s->res[0].reserved[0] = 0u;
    s->res[0].reserved[1] = 0u;
    s->res[0].reserved[2] = 0u;
    d->resources = s->res;
    d->resource_count = 1u;
    /* decl + items are completed by ovl22_pages_build() from the children. */
    ovl22_set_ops_header(&s->ops, 0u);
}