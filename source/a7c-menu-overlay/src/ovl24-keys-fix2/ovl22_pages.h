/* ovl22_pages.h - static page registration image builder (ABI v1.1). */
#ifndef OVL22_PAGES_H
#define OVL22_PAGES_H

#include <stdint.h>
#include "ovl22_state.h"

/* Builds descriptors/ops/decl items into rt->pages and fills rt->reg_image.
 * Returns the number of registered page slots (>= 1). */
uint32_t ovl22_pages_build(struct ovl22_bridge_rt *rt);

/* Per-page setup functions (one module each; add a page = add module + call). */
void page_mymenu_setup(ovl22_page_slot_t *s);
void page_demo_list_setup(ovl22_page_slot_t *s);
void page_demo_grid_setup(ovl22_page_slot_t *s);
void page_demo_custom_list_setup(ovl22_page_slot_t *s);
void page_demo_dialog_setup(ovl22_page_slot_t *s);
void page_demo_adjust_setup(ovl22_page_slot_t *s);
void page_demo_progress_setup(ovl22_page_slot_t *s);

#endif /* OVL22_PAGES_H */