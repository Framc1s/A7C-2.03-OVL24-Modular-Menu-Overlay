/* page_legacy_v1_0.h - host-internal frozen v1.0 path interface. */
#ifndef PAGE_LEGACY_V1_0_H
#define PAGE_LEGACY_V1_0_H

#include <stdint.h>
#include "page_abi.h"

struct page_descriptor;
struct page_ops;

/* Frozen v1.0 structural validation (registry calls for common minor == 0). */
uint32_t page_legacy_v1_0_validate(const page_descriptor_t *desc,
                                   const page_ops_t *ops);

/* Frozen v1.0 drawing primitives used only by legacy (minor == 0) pages. */
int32_t page_legacy_gfx_panel(void *handle, const page_draw_panel_t *cmd);
int32_t page_legacy_gfx_selection(void *handle,
                                  const page_draw_selection_t *cmd);
int32_t page_legacy_gfx_text(void *handle, const page_draw_text_t *cmd);

#endif /* PAGE_LEGACY_V1_0_H */
