/* overlay_widget.h — OVL-4 native-widget floating overlay (A7C FW 2.03).
 *
 * Presentation uses the same mature Sony widget path proven on 2.03 by
 * look203.c / MenuA7C2: WidgetSystem::createLayer + GEN_Panel/GEN_Label.
 * No direct framebuffer exists on this camera (/dev/dmpgles2 compositor).
 */
#ifndef OVERLAY_WIDGET_H
#define OVERLAY_WIDGET_H

#include <stdint.h>
#include "menu_types.h"

/* Overlay geometry in framebuffer pixels (640x480). Touch hit-testing and
 * widget placement share these constants so host tests exercise real bounds. */
#define OVW_CARD_X     80
#define OVW_CARD_Y     28
#define OVW_CARD_W     480
#define OVW_CARD_H     424

#define OVW_TITLE_X    96
#define OVW_TITLE_Y    36
#define OVW_TITLE_W    448
#define OVW_TITLE_H    26

#define OVW_PAGE_X     96
#define OVW_PAGE_Y     64
#define OVW_PAGE_W     448
#define OVW_PAGE_H     24

#define OVW_ROW_X      96
#define OVW_ROW_W      448
#define OVW_ROW_Y0     100
#define OVW_ROW_H      38
#define OVW_ROW_STEP   50
#define OVW_ROWS       5

#define OVW_HL_X       88
#define OVW_HL_W       464
#define OVW_HL_Y0      96
#define OVW_HL_H       44

#define OVW_FOOT_X     96
#define OVW_FOOT_Y     396
#define OVW_FOOT_W     448
#define OVW_FOOT_H     24

/* Footer/close hit band (contains the "MODS OFF = CLOSE" label). */
#define OVW_CLOSE_X    88
#define OVW_CLOSE_Y    388
#define OVW_CLOSE_W    464
#define OVW_CLOSE_H    44

/* ov_widget_touch() result codes. */
#define OVW_TOUCH_NONE   0   /* not ours / invalid -> caller falls back to stock */
#define OVW_TOUCH_ROW    1   /* row selected, state updated and refreshed */
#define OVW_TOUCH_CLOSE  2   /* close hint hit, overlay layer hidden */

/* Sony widget API surface (2.03 softfp ABI; see overlay_api.h for RVAs). */
typedef struct {
    void *(*sys_get_instance)(void);
    void *(*create_layer)(void *, const uint32_t *);
    void (*get_mouse_pos)(const void *, unsigned char, short *, short *);
    void (*layer_set_active)(void *, int);
    void (*layer_set_clear)(void *, int);
    void (*layer_move_last)(void *);
    uint32_t (*id_gen)(const char *);
    void (*panel_ctor)(void *);
    void (*panel_set_size)(void *, float, float);
    void (*panel_set_color)(void *, const void *);
    void (*panel_set_edge_size)(void *, float, float);
    void (*panel_set_edge_color)(void *, const void *);
    void (*label_ctor)(void *);
    void (*label_set_size)(void *, float, float);
    void (*label_set_text)(void *, const char *);
    void (*label_set_font)(void *, uint32_t);
    void (*widget_set_layer)(void *, const uint32_t *);
    void (*widget_set_pos)(void *, const void *);
} ovw_api_t;

/* Bind the relocated 2.03 libObj API table (device build). */
void ov_widget_bind_device(void);

/* Host-test hook: inject mock widget functions. */
void ov_widget_bind_api(const ovw_api_t *api);

/* Clear all overlay state (host tests / first boot; BSS is zero on device). */
void ov_widget_reset(void);

/* ON lifecycle: create layer/widgets once, refresh content, setActive(1).
 * OFF lifecycle: setActive(0) only; widgets stay valid for the next ON.
 * Returns 0 on success, negative fail-closed code. */
int ov_widget_show(const menu_state_t *s, int on);

/* 1 when the overlay layer is created, shown and not hidden by user. */
int ov_widget_active(void);

/* Repaint texts + highlight position from menu state. */
void ov_widget_refresh(const menu_state_t *s);

#ifndef OVL5A_PRESENT_ONLY
/* Route a validated framebuffer coordinate.  Returns OVW_TOUCH_*.
 * ui_mode != 0 (unknown / other batch mode) fails closed to OVW_TOUCH_NONE. */
int ov_widget_touch(int x, int y, menu_state_t *s, int ui_mode);

/* Read the touch coordinate from the stock message (mouse id at +0x14) using
 * WidgetSystem::getMousePosInFramebuffer.  Returns 0 and fills x/y on success;
 * negative on invalid mouse id, primary-system mismatch, 32767 sentinel or
 * out-of-framebuffer coordinates. */
int ov_widget_read_touch(void *system, void *message, int *x, int *y);
#endif /* !OVL5A_PRESENT_ONLY */

#endif /* OVERLAY_WIDGET_H */
