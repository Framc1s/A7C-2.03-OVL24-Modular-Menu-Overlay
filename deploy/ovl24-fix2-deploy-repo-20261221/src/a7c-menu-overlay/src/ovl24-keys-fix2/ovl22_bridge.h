/* ovl22_bridge.h - OVL22 modular page bridge integration surface. */
#ifndef OVL22_BRIDGE_H
#define OVL22_BRIDGE_H

#include <stdint.h>
#include "menu_types.h"
#include "ovl22_state.h"

/* Structured logger: /tmp/jiritsu/ovl22_events.log, tag "OVL22 ". */
void ovl22_log(const char *tag,
               const char *k1, uint32_t v1,
               const char *k2, uint32_t v2,
               const char *k3, uint32_t v3,
               const char *k4, uint32_t v4);
void ovl22_logs(const char *tag, const char *key, const char *text);

/* Lifecycle hooks called from the OVL22 copy of ovl15_fullmenu_mod.c. */
void ovl22_bridge_attach(const menu_state_t *st);
void ovl22_bridge_detach(void);
void ovl22_bridge_suspend(uint32_t why);
int  ovl22_bridge_resume(uint32_t why);
int  ovl22_bridge_page_active(void);
int  ovl22_bridge_handle_action(const menu_action_t *act);
int  ovl22_bridge_tick(void);
int  ovl22_bridge_staging(void);

/* Backend refresh interception (registered into overlay_widget_fullmenu.c). */
int  ovl22_bridge_refresh_hook(void);

/* Internal: fail-closed rollback to the OVL21 menu. */
void ovl22_bridge_fail_closed(const char *where, int32_t rc);

#endif /* OVL22_BRIDGE_H */