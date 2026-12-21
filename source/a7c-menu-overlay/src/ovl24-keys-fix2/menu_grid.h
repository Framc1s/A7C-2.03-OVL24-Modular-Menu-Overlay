/* menu_grid.h - OVL15 Main>Main grid descriptor accessors (data layer). */
#ifndef OVL15_MENU_GRID_H
#define OVL15_MENU_GRID_H

#include <stdint.h>
#include "menu_types.h"

/* Native 640x480 grid geometry, measured from
 * a7c2-menu-reference/pages/01-主-格式化.png (MENU-W000 same state):
 *   content origin (137,43); 4 columns, 124 px tile width, 125 px pitch
 *   (1 px #404040 vertical divider); 5 visible rows, 76 px tile height,
 *   77 px pitch (1 px #404040 horizontal divider); selected tile panel is
 *   124x76 with 1 px #DD5500 border and 122x74 #AA3300 fill. */
#define OV_GRID_X0          137
#define OV_GRID_Y0          43
#define OV_GRID_COL_PITCH   125
#define OV_GRID_COL_W       124
#define OV_GRID_ROW_PITCH   77
#define OV_GRID_ROW_H       76
#define OV_GRID_VISIBLE_ROWS 5
#define OV_GRID_COLS        4

extern const menu_tile_desc_t g_ovl15_grid_tiles[] __attribute__((visibility("hidden")));
extern const int g_ovl15_grid_tile_count __attribute__((visibility("hidden")));
extern const menu_grid_desc_t g_ovl15_grid_descs[] __attribute__((visibility("hidden")));
extern const int g_ovl15_grid_desc_count __attribute__((visibility("hidden")));

const char *ovl15_grid_string(uint16_t off) __attribute__((visibility("hidden")));
const menu_grid_desc_t *ovl15_grid_find(int category, int subtab) __attribute__((visibility("hidden")));

/* Visible pixel rect of a logical grid tile at current scroll (0 if offscreen). */
int menu_grid_tile_rect(const menu_state_t *s, const menu_page_t *pg, int idx,
                        int *x, int *y, int *w, int *h);

#endif /* OVL15_MENU_GRID_H */


