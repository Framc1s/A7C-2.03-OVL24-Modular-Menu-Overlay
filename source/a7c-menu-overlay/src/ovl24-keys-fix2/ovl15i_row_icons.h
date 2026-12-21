/* ovl15i_row_icons.h - generated per-item official row icon codepoints (v3). */
#ifndef OVL15I_ROW_ICONS_H
#define OVL15I_ROW_ICONS_H
#include <stdint.h>

#define OVL15I_ROW_ICON_COUNT 170u

/* 0 = official none / unresolved (never a generic substitute).
 * Non-zero = official Sony_DI_Icons.ttf PUA codepoint for that menu node. */
extern const uint16_t g_ovl15i_row_icon_cp[OVL15I_ROW_ICON_COUNT] __attribute__((visibility("hidden")));

/* Per-item text label x for rows with an official PUA icon; 0 when none. */
extern const uint16_t g_ovl15i_row_icon_text_x[OVL15I_ROW_ICON_COUNT] __attribute__((visibility("hidden")));

#endif /* OVL15I_ROW_ICONS_H */
