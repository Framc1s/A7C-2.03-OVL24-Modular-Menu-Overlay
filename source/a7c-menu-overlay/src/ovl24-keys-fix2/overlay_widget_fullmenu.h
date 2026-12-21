/* overlay_widget_fullmenu.h - OVL15 native A7C II-style menu layout adapter.
 *
 * Minimal layout fork of OVL12.  CATEGORY and SUBTAB show the complete
 * secondary tab names in a full-width one-line list (no third-level pane, no
 * narrow first-char rail); LIST/VALUE restore OVL12's narrow numbered rail and
 * the third-level list / Main>Main grid.
 *
 * OVL15 uses a bounded native widget pool: 496 GEN_Panel + 65 GEN_Label
 * (304 compact 1 px full-48x48 sidebar rects + 46 bottom-bar rects included;
 * one dedicated P_TABFOCUS panel for the SUBTAB full-width row highlight).
 * All widgets live in the fixed SMOD v2 BSS carve-out; the Layer is raised
 * after each complete refresh (re-asserted at low rate, not per tick).
 */
#ifndef OVL15_OVERLAY_WIDGET_FULLMENU_H
#define OVL15_OVERLAY_WIDGET_FULLMENU_H

#include <stdint.h>
#include "menu_types.h"
#include "overlay_widget.h"   /* ovw_api_t */

/* OVL24-fix1: 206 legacy panels + 7 rows * 17 vector-digit rectangles. */
#define OVW_FM_PANEL_COUNT 325
#define OVW_FM_LABEL_COUNT 80

#define OVW_FM_OK             0
#define OVW_FM_ERR_STATE     (-1)
#define OVW_FM_ERR_API       (-2)
#define OVW_FM_ERR_CATEGORY  (-3)
#define OVW_FM_ERR_PAGES     (-4)
#define OVW_FM_ERR_CHILD     (-5)
#define OVW_FM_ERR_SUBTAB    (-6)
#define OVW_FM_ERR_PAGE      (-7)

void ovw_fullmenu_bind_device(void);
void ovw_fullmenu_bind_api(const ovw_api_t *api);
void ovw_fullmenu_reset(void);
int  ovw_fullmenu_show(const menu_state_t *s, int on);
int  ovw_fullmenu_active(void);
int  ovw_fullmenu_refresh(const menu_state_t *s);
/* Re-assert this opaque full-screen layer as the top-most layer so stock UI
 * regenerated elements cannot bleed over the top bar / content.  Called on
 * show/re-entry and after each input-driven refresh plus a low-rate ticker
 * heartbeat (never per animation tick). */
void ovw_fullmenu_raise(void);
int  ovw_fullmenu_raise_count(void);
/* One-shot settle pass: bypass the label text cache so the native TextSprite
 * is re-dirtied and the updated label texture is presented on the next frame
 * (GEN_Label text rasterises one present behind the setText call). */
void ovw_fullmenu_force_text(int on);

/* OVL21: atomically switch the left-rail renderer.  native=1 hides the OVL20
 * rail panels/glyphs so the stock-composite image layer owns the 48x48 cells;
 * native=0 restores the preserved OVL20 clean-rail glyphs (fail-closed fallback). */
void ovw_fullmenu_set_native_rail(int on);
int  ovw_fullmenu_native_rail(void);

/* Bounded UTF-8 copy: never cuts a multi-byte sequence, always NUL-terminates. */
unsigned ovw_fullmenu_copy_utf8(char *dst, unsigned cap, const char *src);

/* Host introspection (counts after the one-time create). */
int ovw_fullmenu_created(void);
int ovw_fullmenu_panel_count(void);
int ovw_fullmenu_label_count(void);

/* Static-icon update accounting (host introspection): rail icons are styled
 * only on init or active-class/focus-ring changes; bottom icons only once. */
int ovw_fullmenu_rail_static_updates(void);
int ovw_fullmenu_bottom_static_inits(void);
unsigned ovw_fullmenu_refresh_count(void);

/* ---- OVL22 modular page bridge helpers (additive, unused by OVL21) ---- */
#define OVW_FM_BRIDGE_PASSTHROUGH (-100)
#define OVW_FM_BRIDGE_FLAG_DISABLED    1u
#define OVW_FM_BRIDGE_FLAG_ALIGN_RIGHT 2u
#define OVW_FM_BRIDGE_FLAG_ALIGN_CENTER 4u
void     ovw_fullmenu_bridge_set_refresh_hook(int (*fn)(void));
float    ovw_fullmenu_bridge_style_scale(uint16_t abi_text_style);
uint32_t ovw_fullmenu_bridge_measure(uint16_t abi_text_style, const char *utf8);
int      ovw_fullmenu_bridge_panel(int slot, int x, int y, int w, int h,
                                   uint32_t fill_rgb, uint32_t edge_rgb, float edge_w);
int      ovw_fullmenu_bridge_hide_panel(int slot);
int      ovw_fullmenu_bridge_label(int slot, int x, int y, int w, int h,
                                   const char *txt, float scale, uint32_t rgb,
                                   uint32_t flags);
int      ovw_fullmenu_bridge_fit_label(int slot, int x, int y, int w, int h,
                                       const char *src, float scale, uint32_t rgb,
                                       uint32_t flags);
/* OVL24 calibrated, non-truncating bridge label.  Scale is NOT shrunk unless
 * the measured advance exceeds width; no ellipsis or glyph dropping is ever
 * applied.  flags: DISABLED, ALIGN_RIGHT (x+w is the target ink right edge),
 * ALIGN_CENTER (centred in x..x+w).  Returns the calibrated advance width or
 * a negative error. */
int      ovw_fullmenu_bridge_label_cal(int slot, int x, int y, int w, int h,
                                       const char *txt, float scale, uint32_t rgb,
                                       uint32_t flags);
uint32_t ovw_fullmenu_bridge_advance(const char *txt, float scale, int large_bucket);
void     ovw_fullmenu_bridge_text_sync(int slot);
int      ovw_fullmenu_bridge_hide_label(int slot);
int      ovw_fullmenu_bridge_park_label(int slot);
void     ovw_fullmenu_bridge_reset_cache(void);
void     ovw_fullmenu_bridge_reset_widgets(void);
/* OVL24 parent-context helpers (MyMenu modular pages only).
 * ovw_fullmenu_bridge_parent_tabs(s, visible): visible=1 restores the stock
 * uncovered parent slice (x48..133 #111 + divider x134..135 + badges + short
 * labels from live menu_state_t) after a covering modal/full-screen page or
 * at ABI open; visible=0 hides it when the active ABI template occludes the
 * whole parent screen.  The OVL21 screen itself remains underneath standard
 * pages (panel slots 0..35 / label slots 2..15 reserved from the ABI
 * backend), so the uncovered portion is the real parent menu, not a redraw
 * of a permanently visible strip.  hide_nonrail() clears the old OVL21 page
 * content once at open while preserving that parent screen and subtab rail. */
void     ovw_fullmenu_bridge_parent_tabs(const menu_state_t *s, int visible);
void     ovw_fullmenu_bridge_hide_nonrail(void);

#endif /* OVL15_OVERLAY_WIDGET_FULLMENU_H */
