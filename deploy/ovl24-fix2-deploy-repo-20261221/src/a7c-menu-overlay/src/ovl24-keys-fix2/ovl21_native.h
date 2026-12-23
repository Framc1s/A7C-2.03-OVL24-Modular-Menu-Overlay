/* ovl21_native.h - OVL21 integration of the verified OVL18 stock-composite image backend.
 *
 * The backend lives in an independent 64 KiB BSS carve-out (OVL21_NATIVE_* in
 * ovl15_bss.h) and renders the eight left-rail tiles from the read-only
 * /tmp/images/a7c2_ui.pack resource through real PAS_FooterGuide/GEN_Icon/
 * ImageData stock objects.  On any resource/I-O/format/size/hash/CRC failure
 * it closes every native object/cache and returns a positive error code; the
 * caller atomically falls back to the preserved OVL20 glyph rail.
 */
#ifndef OVL21_NATIVE_H
#define OVL21_NATIVE_H

#include <stdint.h>

/* Append one structured line to /tmp/jiritsu/ovl21_events.log.  May be called
 * from UI/lifecycle threads (not the EventQueue input hook). */
void ovl21_log(const char *tag,
               const char *k1, uint32_t v1, const char *k2, uint32_t v2,
               const char *k3, uint32_t v3, const char *k4, uint32_t v4);

/* Try to open/validate the pack and create the 8 stock composite hosts plus
 * 16 native ImageData slots on the existing OVL20 menu layer.  Returns 0 on
 * success (including an idempotent duplicate ON), or a positive OVL21 fail
 * code after complete native rollback. */
int  ovl21_native_on(uint32_t menu_layer_id, void *menu_layer);

/* Destroy every native composite/ImageData, close the pack/file and reset the
 * 8-slot cache.  Idempotent; writes OFF_OK/OFF_IDLE evidence. */
void ovl21_native_off(const char *reason);

/* Suspend/resume the native leaf composites through Widget::setMode(3/0).
 * Suspend keeps pack/images resident for a fast MENU-only resume; OFF is the
 * only path that releases native resources. */
void ovl21_native_hide(uint32_t why);
int  ovl21_native_resume(uint32_t why);

/* Select selected/normal native images for the active category 0..7. */
int  ovl21_native_set_category(int category);

/* Keep the transparent native image layer above the full-menu layer after
 * ovw_fullmenu_raise() moves the menu layer last. */
void ovl21_native_raise(void);

int      ovl21_native_is_active(void);
int      ovl21_native_is_visible(void);
uint32_t ovl21_native_last_fail(void);
uint32_t ovl21_native_runtime_size(void);

#endif /* OVL21_NATIVE_H */