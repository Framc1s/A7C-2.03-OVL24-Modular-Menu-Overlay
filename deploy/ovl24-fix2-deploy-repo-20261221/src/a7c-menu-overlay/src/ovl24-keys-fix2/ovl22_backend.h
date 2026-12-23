/* ovl22_backend.h - ABI v1.1 render backend bound to the OVL22 widget pool. */
#ifndef OVL22_BACKEND_H
#define OVL22_BACKEND_H

#include <stdint.h>
#include "ovl22_state.h"

void     ovl22_backend_bind(page_render_backend_t *b);
uint32_t ovl22_backend_measure(uint16_t style, const char *utf8);
void     ovl22_backend_bind_vctx(page_validation_context_t *v);
void     ovl22_backend_abort_all(struct ovl22_bridge_rt *rt);
void     ovl22_backend_hide_all(struct ovl22_bridge_rt *rt);

#endif /* OVL22_BACKEND_H */