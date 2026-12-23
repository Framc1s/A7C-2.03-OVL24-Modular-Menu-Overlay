/* menu_types.h — OVL15 A7C II 式菜单叠层：数据类型（fork of OVL8 / R1 骨架）
 * 工程: a7c-menu-overlay (A7C 一代 2.03, mlv2 .mod 叠层)
 * OVL15 adds explicit page kind (list/grid) + fixed-width grid tile descriptors.
 * Grid geometry is measured from the native 640x480 A7C II reference
 * (a7c2-menu-reference/pages/01-主-格式化.png == MENU-W000); renderer owns the
 * pixel layout, data carries logical row/col/span/display/icon only.
 */
#ifndef OVL15_MENU_TYPES_H
#define OVL15_MENU_TYPES_H

#include <stdint.h>
#include <stddef.h>

#define OV_FB_W 640
#define OV_FB_H 480

/* ---- 布局常量（640x480，口径见 docs/几何对照说明.md） ---- */
#define OV_TOPBAR_H 43
#define OV_LIST_TOP 43
#define OV_ROW_H 53
#define OV_ROW_BODY_H 52
#define OV_VISIBLE_ROWS 7
#define OV_BOTTOM_Y 427
#define OV_SIDEBAR_X 0
#define OV_SIDEBAR_W 48
#define OV_SIDEBAR_CELL_H 48
#define OV_SUBTAB_X 48
#define OV_SUBTAB_W 88          /* 48..136, divider at 134..135 */
#define OV_LIST_X 136
#define OV_CHEVRON_Y 0
#define OV_STOCK_RETURN_ROW 1

/* ---- 条目类型 ---- */
enum {
    ITEM_VALUE = 0,
    ITEM_ARROW = 1,
    ITEM_DISABLED = 2
};

/* ---- OVL15 page kind ---- */
enum {
    PAGE_KIND_LIST = 0,
    PAGE_KIND_GRID = 1
};

/* ---- OVL15 grid tile display mode (logical, no pixel coordinates) ---- */
enum {
    TILE_DISP_VALUE = 0,       /* centered primary value                        */
    TILE_DISP_ICON_LABEL = 1,  /* left pictogram + label text                   */
    TILE_DISP_ICON_VALUE = 2,  /* centered pictogram above centered value       */
    TILE_DISP_ICON_ONLY = 3,   /* centered pictogram only                       */
    TILE_DISP_DUAL_VALUE = 4,  /* wide tile: value in col, value2 in col+1      */
    TILE_DISP_EMPTY = 5        /* reserves span for grid line layout, no ink    */
};

/* ---- OVL15 grid tile icon ids ---- */
enum {
    TILE_ICON_NONE = 0,
    TILE_ICON_FORMAT = 1,
    TILE_ICON_EXPOSURE = 2,
    TILE_ICON_ISO = 3,
    TILE_ICON_CARD = 4,
    TILE_ICON_ASPECT = 5,
    TILE_ICON_STYLE = 6,
    TILE_ICON_METER = 7,
    TILE_ICON_STEADY = 8,
    TILE_ICON_ENTER = 9,
    TILE_ICON_COUNT = 10
};

/* Fixed-width tile descriptor: string pool offsets (0xFFFF = none), never
 * pointers, so the static table carries zero ABS32 relocations. */
typedef struct menu_tile_desc {
    uint16_t name_off;
    uint16_t value_off;
    uint16_t value2_off;
    uint8_t  row;           /* logical row in the grid (0-based)      */
    uint8_t  col;           /* logical column in the grid (0-based)   */
    uint8_t  colspan;       /* 1 or 2 (or 4 for the synthetic return) */
    uint8_t  display;       /* TILE_DISP_*                            */
    uint8_t  icon;          /* TILE_ICON_*                            */
    uint8_t  flags;         /* reserved / bit0 disabled               */
} menu_tile_desc_t;

typedef struct menu_grid_desc {
    uint8_t  category;
    uint8_t  subtab;
    uint8_t  rows;          /* data rows                              */
    uint8_t  cols;          /* columns                                */
    uint8_t  visible_rows;  /* viewport rows (5 on 640x480)           */
    uint8_t  default_tile;  /* tile index selected on first open      */
    uint16_t tile_base;     /* base index in g_ovl15_grid_tiles        */
    uint16_t tile_count;
    uint16_t reserved;
} menu_grid_desc_t;

typedef struct menu_item {
    const char *name;
    const char *value;
    uint8_t kind;
    uint8_t has_icon;
    const struct menu_page *child;
} menu_item_t;

typedef struct menu_page {
    const char *name;
    const menu_item_t *items;
    int item_count;
    /* OVL15 explicit page kind + grid tile description (NULL/0 for lists). */
    uint8_t kind;
    const menu_tile_desc_t *tiles;
    int tile_count;
    const menu_grid_desc_t *grid;
} menu_page_t;

typedef struct {
    const char *sidebar_label;
    const char *crumb_name;
    uint32_t accent;
    const menu_page_t *pages;
    int page_count;
} menu_category_t;

/* ---- 菜单全景数据（menu_data.h 提供） ---- */
#if defined(OVL15_FULLMENU) || defined(OV_MOD_BUILD)
extern menu_category_t g_menu[] __attribute__((visibility("hidden")));
#else
__attribute__((visibility("hidden")))
extern const menu_category_t g_menu[];
#endif
__attribute__((visibility("hidden")))
extern const int g_menu_category_count;

#define OV_GRID_MEM_CATS 8

/* OVL15 explicit four-level navigation model.
 *
 * focus and expand are SEPARATE state:
 *   focus  = which rail currently receives UP/DOWN (CATEGORY/SUBTAB/LIST);
 *   expand = deepest level currently revealed/focused:
 *       EXPAND_COLLAPSED  category browsing only: sidebar + neutral mid rail,
 *                         right pane blank (no third-level content at all);
 *       EXPAND_SUBTAB     explicit level-2 entry: that page's level-3 list or
 *                         grid is visible, but has NO selection/focus state;
 *       EXPAND_LIST       explicit level-3 entry: list/grid selection shown;
 *       EXPAND_VALUE      explicit level-4 entry (RIGHT from a level-3 value
 *                         item -> read-only value_focus, or from a child page
 *                         arrow -> concrete settings page).
 * Key contract: RIGHT enters one level, LEFT retreats/collapses one level,
 * UP/DOWN move inside the focused rail.  Grid adds 2D horizontal movement
 * inside EXPAND_LIST; LEFT at the leftmost tile edge crosses back to SUBTAB.
 */
enum {
    FOCUS_CATEGORY = 0,   /* level 1: category sidebar */
    FOCUS_SUBTAB   = 1,   /* level 2: current category page-tab rail */
    FOCUS_LIST     = 2    /* level 3: items / grid tiles of the current page */
};

enum {
    EXPAND_COLLAPSED = 0, /* level 1 browse: no third-level content shown */
    EXPAND_SUBTAB    = 1, /* level 2 entered: level-3 content visible, unselected */
    EXPAND_LIST      = 2, /* level 3 entered: level-3 selection visible */
    EXPAND_VALUE     = 3  /* level 4 entered: value_focus / concrete settings page */
};

/* ---- 叠层状态机 ---- */
typedef struct {
    int visible;
    int category;
    int subtab;
    int cursor;
    int scroll;
    int depth;              /* expand==EXPAND_VALUE: 1=child settings page       */
    int focus;              /* FOCUS_CATEGORY / FOCUS_SUBTAB / FOCUS_LIST        */
    int expand;             /* EXPAND_COLLAPSED / SUBTAB / LIST / VALUE          */
    int value_focus;        /* expand==VALUE && !depth: level-3 value cell focus */
    const menu_item_t *parent_item;
    const menu_page_t *child_page;
    int child_cursor;
    int child_scroll;
    /* Grid cursor: tile index (== tile_count means synthetic return),
     * grid_scroll is the first visible grid row.  Memory is cleared on every
     * category/subtab branch change so no stale tile state crosses branches. */
    int grid_cursor;
    int grid_scroll;
    int grid_cursor_mem[OV_GRID_MEM_CATS];
    int grid_scroll_mem[OV_GRID_MEM_CATS];
    /* Branch epoch increments on category/subtab switch; the renderer forces
     * a full hide/repaint when it changes (no stale cached labels). */
    unsigned branch_epoch;
    /* 事件回执 */
    unsigned ev_enter_dispatched;
    unsigned ev_navigate;
    unsigned ev_category_switch;
    unsigned ev_subtab_switch;
    unsigned ev_row_select;
    unsigned ev_scroll_steps;
    unsigned ev_menu_close;
    unsigned ev_back;
    unsigned ev_stock_return;
    unsigned ev_grid_move;
    unsigned ev_grid_enter;
    unsigned ev_grid_scroll;
    unsigned ev_grid_wrap;
    unsigned ev_focus;
    unsigned ev_value_focus;
    unsigned ev_depth_enter;
    unsigned ev_depth_leave;
    int stock_return_requested;
    char last_event[64];
} menu_state_t;

typedef enum {
    ACT_NONE = 0,
    ACT_UP, ACT_DOWN, ACT_LEFT, ACT_RIGHT,
    ACT_ENTER, ACT_BACK, ACT_MENU,
    ACT_WHEEL_CW, ACT_WHEEL_CCW,
    ACT_SELECT_CATEGORY,
    ACT_SELECT_SUBTAB,
    ACT_SELECT_ROW,
    ACT_TAP,
    ACT_SWIPE,
    ACT_PAGE_TURN
} act_type_t;

typedef struct { act_type_t type; int a, b, c, d; } menu_action_t;

typedef enum {
    ZONE_NONE = 0, ZONE_SIDEBAR, ZONE_SUBTAB, ZONE_LIST,
    ZONE_TOPBAR, ZONE_BOTTOM_PAGE, ZONE_BOTTOM_HELP, ZONE_BOTTOM_CLOSE,
    ZONE_GRID
} hit_zone_t;

typedef struct { hit_zone_t zone; int index; } hit_result_t;

void menu_state_init(menu_state_t *s);
void menu_apply(menu_state_t *s, const menu_action_t *act);
hit_result_t menu_hit_test(const menu_state_t *s, int x, int y);
const menu_page_t *menu_current_page(const menu_state_t *s);
int menu_page_first_visible(const menu_state_t *s);
int menu_page_cursor(const menu_state_t *s);
void menu_page_screen_index(const menu_state_t *s, int *num, int *den);
int  menu_page_display_count(const menu_page_t *pg);
int  menu_state_is_consistent(const menu_state_t *s);
int  menu_page_is_grid(const menu_page_t *pg);
int  menu_grid_total_rows(const menu_page_t *pg); /* data rows + synthetic return row */
int  menu_grid_cursor_count(const menu_page_t *pg); /* tiles + synthetic return */
const menu_tile_desc_t *menu_grid_tile(const menu_page_t *pg, int idx);
#define OVL15_STOCK_RETURN_TEXT "返回原生菜单"
#define OVL15_DEPTH_RETURN_TEXT "返回上级"
/* Backward-compatible alias used by older helpers. */

#endif /* OVL15_MENU_TYPES_H */
