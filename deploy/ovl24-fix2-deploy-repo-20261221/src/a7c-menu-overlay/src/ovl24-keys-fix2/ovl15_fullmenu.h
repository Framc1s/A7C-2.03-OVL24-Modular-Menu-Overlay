/* ovl15_fullmenu.h - OVL15 CUSTOM mode constants and host hooks. */
#ifndef OVL15_FULLMENU_MOD_H
#define OVL15_FULLMENU_MOD_H

#include <stdint.h>
#include "menu_types.h"
#include "ovl5d_api.h"

/* Physical key press event ids (2.03 EventQueue::push, ev+4).  Release is
 * press-1 and is swallowed only for keys this overlay consumed.
 *
 * OVL24-fix2: the two direction constants were swapped in OVL24-fix1 (and all
 * earlier inheritors).  2.03 firmware proves libObj KEY_TACT_RIGHT=0x1af
 * remaps (viewUnified2 hardware table) to base 0x15010070 -> press
 * 0x15010072, and KEY_TACT_LEFT=0x15 to base 0x15010080 -> press 0x15010082.
 * Restore the physical names at this single source.  Both menu_apply() (the
 * OVL21 parent context and the other stock-content columns) and the OVL22
 * bridge consume the resulting canonical ACT values. */
#define OVL15_KEY_UP_PRESS       0x15010052u
#define OVL15_KEY_DOWN_PRESS     0x15010062u
#define OVL15_KEY_LEFT_PRESS     0x15010082u
#define OVL15_KEY_RIGHT_PRESS    0x15010072u
#define OVL15_KEY_WHEEL_CW       0x15010092u
#define OVL15_KEY_WHEEL_CCW      0x150100a2u

/* CUSTOM latch state machine (P0).  STOCK: overlay disarmed, latch clear.
 * CUSTOM_VISIBLE: layer active + opaque, nav keys consumed.  After MENU /
 * PLAY / S1 the layer is truly hidden (setActive(0)) -> CUSTOM_SUSPENDED;
 * the next MENU re-shows CUSTOM_VISIBLE with the same page/selection.
 * Explicit 返回原生菜单 or Mods OFF clears the latch -> STOCK. */
enum {
    OVL15_MODE_STOCK = 0u,
    OVL15_MODE_CUSTOM_VISIBLE = 1u,
    OVL15_MODE_CUSTOM_SUSPENDED = 2u
};

/* CUSTOM_SUSPENDED reason codes (trace SUSP). */
enum {
    OVL15_SUSP_NONE = 0u,
    OVL15_SUSP_MENU = 1u,
    OVL15_SUSP_PLAY = 2u,
    OVL15_SUSP_S1 = 3u,
    OVL15_SUSP_CENTER = 4u,
    OVL15_SUSP_UI_MENU_LOST = 5u,
    OVL15_SUSP_UI_TAB = 6u,
    OVL15_SUSP_UI_FN = 7u,
    OVL15_SUSP_UI_PLAY = 8u,
    OVL15_SUSP_UI_FOCUS = 9u
};

/* OVL15 keeps OVL5D's HIDE reasons 1..7 (see ovl5d_api.h). */
#define OVL15_HIDE_CENTER_KEY  OVL5D_HIDE_CENTER_KEY
#define OVL15_HIDE_MENU_KEY    OVL5D_HIDE_MENU_KEY
#define OVL15_HIDE_MENU_LOST   OVL5D_HIDE_MENU_LOST
#define OVL15_HIDE_TAB_CHANGED OVL5D_HIDE_TAB_CHANGED
#define OVL15_HIDE_FN_MENU     OVL5D_HIDE_FN_MENU
#define OVL15_HIDE_PLAY        OVL5D_HIDE_PLAY
#define OVL15_HIDE_FOCUS       OVL5D_HIDE_FOCUS

extern const uint32_t ovl15_extra_api[OVL5D_X_COUNT] __attribute__((visibility("hidden")));
extern uint32_t ovl15_orig_evq_push(void *queue, void *ev)
    __attribute__((visibility("hidden")));

int  ovl15_menu_apply(const menu_action_t *act);
void ovl15_set_ui_mode(int mode);
const menu_state_t *ovl15_state(void);
int  ovl15_overlay_active(void);
int  ovl15_overlay_installed(void);
int  ovl15_custom_latched(void);
int  ovl15_mode(void);
int  ovl15_reentry_mode(void);
int  ovl15_menu_resume_pending(void);
/* Monotonic host-clock milliseconds (gettimeofday syscall, same as OVL21 settle). */
uint32_t ovl15_clock_ms(void);

#endif /* OVL15_FULLMENU_MOD_H */
