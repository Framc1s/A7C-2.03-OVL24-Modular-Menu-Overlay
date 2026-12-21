/* overlay_widget_fullmenu.c - OVL15 native A7C II-style menu overlay.
 *
 * Real 2.03 libObj Layer/Panel/Label/TextSprite path (no host glyphs).
 * OVL15 is a minimal layout fork of OVL12.  Preserved from OVL12:
 *   - 8 sidebar pictograms traced at full 48x48 / 1 px resolution from
 *     reference 566 (304 compact GEN_Panel rectangles total), bars-only M2
 *     bottom glyph, OVL12 fonts/top bar/bottom bar, and the LIST/VALUE layout.
 * OVL15 layout correction (state-dependent, not cosmetic):
 *   - CATEGORY and SUBTAB are a single "secondary tab overview" presentation:
 *     the complete level-2 tab names are shown in a full-width one-line list
 *     (number badge + UTF-8-safe full name, same font bucket/scale as list
 *     names).  No narrow first-character rail is drawn.  P_LISTBG, every
 *     third-level row/icon/separator/value/arrow/scroll/Grid widget and
 *     P_DIVIDER are actually hidden (zero size) and do not reserve space.
 *   - LIST/VALUE restore OVL12's narrow numbered middle rail plus the
 *     right-hand third-level list or Main>Main grid.  The one-character
 *     short-label rule is confined to that narrow LIST rail only.
 */
#include "overlay_widget_fullmenu.h"
#include "overlay_api.h"
#include "menu_data_fullmenu.h"
#include "ovl15_bss.h"
#include "ovl15_icon_masks.h"
#include "ovl15b_badge_style.h"
#include "ovl24_badge_digit_rects.h"
#include "ovl18_file.h"
#include "menu_grid.h"
#include "ovl15i_row_icons.h"
#include "ovl5_trace.h"
#include "ovl21_native.h"
#ifdef OVL15_FONT_SWEEP
#include "font_sweep_data.h"
#endif

#include <stddef.h>
#include <stdint.h>

#define FM_PANEL_BYTES 0x200u
#define FM_LABEL_BYTES 0x400u
#define FM_LABEL_ATTR_OFF 0x2b4u
#define FM_LABEL_FONT_PTR_OFF 0x1f4u
#define FM_FONT_CJK 0x02076000u
#define FM_ALIGN_LEFT 0x02066025u

#define FM_T_F1RC OVL5_T4('F', '1', 'R', 'C')
#define FM_T_M1LB OVL5_T4('M', '1', 'L', 'B')
#define FM_T_M1LA OVL5_T4('M', '1', 'L', 'A')
#define FM_T_A1SB OVL5_T4('A', '1', 'S', 'B')
#define FM_T_A1SA OVL5_T4('A', '1', 'S', 'A')
#define FM_T_F1RT OVL5_T4('F', '1', 'R', 'T')

/* Geometry (640x480 reference 566/300/01). */
#define FM_TOP_H        43
#define FM_BOTTOM_Y     427
#define FM_BOTTOM_H     53
#define FM_SIDE_W       48
#define FM_SIDE_Y0      43
#define FM_SIDE_CELL_H  48
#define FM_SUB_X        48      /* narrow LIST rail x48..133 */
#define FM_SUB_W        86
#define FM_DIV_X        134
#define FM_DIV_W        2
#define FM_LIST_X       136
#define FM_LIST_W       504

/* OVL15 secondary-tab overview geometry (CATEGORY & SUBTAB only).
 * The full-width tab panel reuses P_SUBBG from x48..639; P_TABFOCUS is a
 * dedicated full-width row highlight for SUBTAB focus.  Full names start at
 * x116 (left of original FM_LIST_X=136) so even a one-codepoint tab has ink
 * spanning the old right-content boundary, and the name box extends to x630. */
#define FM_TAB_X        FM_SUB_X
#define FM_TAB_W        592
/* OVL15B official numeric badge geometry lives in ovl15b_badge_style.h
 * (x=63, y=ry+16, 27x27, 1 px vertical side edge, row pitch 53). */
#define FM_TAB_NAME_X   116
#define FM_TAB_NAME_W   514
#define FM_TAB_FOCUS_X  50
#define FM_TAB_FOCUS_W  584
#define FM_TAB_NAME_MAX_PX (FM_TAB_NAME_W - 12)
#define FM_LIST_Y0      43
#define FM_ROW_H        53
#define FM_ROW_BODY_H   52
#define FM_ROW_X        139
#define FM_ROW_W        496
#define FM_SEP_X        142
#define FM_SEP_W        490
#define FM_VISIBLE_ROWS 7

/* Safe top-bar margins and text width caps. */
#define FM_SAFE_L       10
#define FM_SAFE_R       630
#define FM_CRUMB_GAP    14
#define FM_VAL_MAX_PX   216
#define FM_VAL_RIGHT    628

/* Native font scales.  Large bucket = GEN_Label height >= 36 (33 px ink at
 * scale 1.0, 26.5 px CJK advance).  Small bucket = height 24. */
#define FM_SC_TITLE      1.32f
#define FM_SC_PAGE       1.28f
#define FM_SC_LIST       1.14f   /* enlarged row names (was 1.00) */
#define FM_SC_VALUE      1.06f   /* enlarged row values  */
/* OVL15E secondary numeric badge digits (clarity refinement over OVL15B).
 *
 * Source: official decoded 27x27 numeric_badge raw (image_01 purple group,
 * slots 683/693/696..703) -> coverage-aware subpixel iso-0.5 contours
 * (marching squares) -> real closed TrueType glyf outlines U+E020..U+E029 in
 * A7C2RailIconsDigits.ttf (tools/ovl15e/build_ovl15e_badge_font.py).
 *
 * Native GEN_Label base raster at local_scale=(1,1) is 0.50 px/em in X and
 * 2/3 px/em in Y (4/3 anisotropy).  The digit outlines are authored at design
 * X=2.0, Y=1.5 em-px per official badge pixel so the native rasterizer lands
 * directly on the 1 screen-px grid without OVL15B's 2.5x oversample plus
 * fractional (0.8, 0.6) Label rescaling.  Contours are extracted from the
 * official anti-aliased coverage instead of a binary >=0.5 mask, which
 * recovers the official stroke weight and subpixel edge positions.
 * LX=-2/LY=-3 are integer Label-origin calibrations measured in native QEMU
 * (half-pixel Label shifts were shown to stall native UI publication). */
#ifndef FM_TABNUM_SX
#define FM_TABNUM_SX     1.0000f
#endif
#ifndef FM_TABNUM_SY
#define FM_TABNUM_SY     1.0000f
#endif
#ifndef FM_TABNUM_LX
#define FM_TABNUM_LX     (-2)
#endif
#ifndef FM_TABNUM_LY
#define FM_TABNUM_LY     (-3)
#endif
#define FM_TABNUM_LW     54
#define FM_TABNUM_LH     54
#define FM_SC_TABNUM     (FM_TABNUM_SX)
#define FM_SC_TAB        FM_SC_LIST  /* SAME size as third-level list names */
#define FM_SC_BOTTOM     1.30f
#define FM_SC_MENU       0.72f       /* full 4-letter MENU fits inside 32x26 button */
#define FM_SC_ARROW      1.75f
#define FM_SC_GRID_VAL   0.88f   /* large bucket -> ~29 px ink (was 18 px) */
#define FM_SC_GRID_LBL   0.82f   /* large bucket -> ~27 px ink */
#define FM_SC_GRID_RET   0.90f
#define FM_SC_GRID_SEL   0.88f
/* OVL20 rail geometry (OVL19 accepted baseline, clean-rail font): TTF outlines are vector-scaled
 * per glyph so the native font engine rasterizes them at final 1:1 pixel
 * resolution; Label local scale stays exactly 1.0 (no bilinear upscale of a
 * coarse glyph atlas). Per-codepoint integer label origins are from native
 * QEMU calibration: index 0..7 = E000..E007 (normal), 8..15 = E010..E017
 * (selected). */
#define FM_RAIL_SCALE     1.0f
#define FM_RAIL_SCALE_Y   1.0f
#define FM_RAIL_FONT      0x02066005u
#define FM_RAIL_PUA       0xE000u
#define FM_RAIL_FONT_SIZE  0x0207a00fu
#define FM_RAIL_FONT_STYLE 0x0207a000u
/* OVL15I official row icon geometry (calibrated from native QEMU frames;
 * official A7CII 566: icon ink 26x32 px at x146..171, y=ry+9..ry+40; text
 * starts at x177 when an icon is present and at x143 when official has none). */
#define FM_ROWICON_FONT     FM_RAIL_FONT
#define FM_ROWICON_SIZE     54.0f
#define FM_ROWICON_SX       1.080f
#define FM_ROWICON_SY       1.060f
#define FM_ROWICON_X        142
#define FM_ROWICON_Y_OFF    -2
#define FM_ROW_TEXT_ICON_X  177
#define FM_ROW_TEXT_NOICON_X 143
static const float G_RAIL_DX[16] = {-3.0f,-4.0f,-4.0f,-3.0f,-3.0f,-3.0f,-4.0f,-3.0f, -3.0f,-3.0f,-4.0f,-4.0f,-3.0f,-3.0f,-3.0f,-4.0f};
static const float G_RAIL_DY[16] = {6.0f,4.0f,7.0f,2.0f,4.0f,8.0f,5.0f,6.0f, 5.0f,4.0f,7.0f,2.0f,4.0f,7.0f,5.0f,5.0f};

/* Panel pool: 192 native GEN_Panel objects, including 46 bottom bars.
 * OVL15 replaces all 304 rail Panels with 8 native GEN_Label glyphs.
 * Creation order matters: P_TABFOCUS is created after P_SUBBG and before the
 * P_TAB0 badges, so the SUBTAB full-width row highlight sits behind the badge
 * while remaining above the secondary-list backdrop. */
enum {
    P_BG = 0, P_TOP, P_LISTBG, P_SUBBG, P_DIVIDER, P_TABFOCUS, P_BOTTOM,
    P_SIDE0 = P_BOTTOM + 1,                 /* 8 category tile backgrounds */
    P_TAB0 = P_SIDE0 + 8,                   /* 7 numeric badge fill panels */
    P_TABEDGE0 = P_TAB0 + 7,                /* 14 badge 1px vertical edges (2 per badge) */
    P_ROW0 = P_TABEDGE0 + 14,               /* 7 third-level row backgrounds */
    P_SEP0 = P_ROW0 + 7,                    /* 6 third-level separators */
    P_ROWICON0 = P_SEP0 + 6,                /* 7 * 4 row function prims */
    P_BOTICON0 = P_ROWICON0 + 28,           /* OVL15_BOT_TRACE_COUNT bars/delete */
    P_BOT_MENU = P_BOTICON0 + OVL15_BOT_TRACE_COUNT, /* 1 MENU button bg */
    P_SCROLL0 = P_BOT_MENU + 1,             /* 2 scroll chevrons */
    P_GRID_SEL = P_SCROLL0 + 2,             /* grid selection / value focus box */
    P_GRID_HLINE0 = P_GRID_SEL + 1,         /* 4 horizontal #444444 rules */
    P_GRID_VLINE0 = P_GRID_HLINE0 + 4,      /* 15 vertical rules */
    P_GRID_ICON0 = P_GRID_VLINE0 + 15,      /* 20 * 3 grid icon prims */
    P_LEGACY_COUNT = P_GRID_ICON0 + 20 * 3, /* 206: backend's fixed ceiling */
    /* OVL24-fix1: font-free numeric badges.  Seven dedicated rows of
     * maximal horizontal rectangles reproduce the official 27x27 badge
     * digit cores (1..7) through the existing native GEN_Panel vector path.
     * These slots live above the legacy 206-panel pool, so OVL22's backend
     * allocator (BE_PANEL_COUNT=206) can never overwrite them. */
    P_BADGE_DIGIT0 = P_LEGACY_COUNT,
    P_COUNT = P_BADGE_DIGIT0 + OVL24_BADGE_DIGIT_MAX * OVL24_BADGE_DIGIT_SLOTS
};
_Static_assert(P_LEGACY_COUNT == 206, "legacy panel pool count");
_Static_assert(P_COUNT == 325 && P_COUNT == OVW_FM_PANEL_COUNT, "panel pool count");
#define FM_SIDE_X       3          /* (8x48 cell - 54px glyph) / 2 */
#define FM_SIDE_PRIMS 1
#define FM_GRID_PRIMS 3

/* Label pool: 80 native GEN_Label objects (65 existing + 8 rail icons + 7 row icons). */
enum {
    L_CRUMB = 0, L_PAGE,
    L_TABNUM0 = 2,        /* 7 numeric badge labels (PUA on custom font only) */
    L_TABTXT0 = 9,        /* 7 full tab names (LIST: 1-cp rail)-> 16 */
    L_ROW0 = 16,          /* 7 row names                        -> 23 */
    L_VAL0 = 23,          /* 7 row values                       -> 30 */
    L_ARROW0 = 30,        /* 7 ">" arrows                       -> 37 */
    L_BTN0 = 37,          /* 3 bottom labels: 页面, 关闭, MENU  -> 40 */
    L_GRID0 = 40,         /* 20 visible tile labels             -> 60 */
    L_GRID_AUX0 = 60,     /* 4 secondary values for dual tiles  -> 64 */
    L_GRID_SEL = 64,      /* reserved (unused)                  -> 65 */
    L_RAIL0 = 65,         /* 8 icon-font glyphs                 -> 73 */
    L_ROWICON0 = 73,      /* 7 row icon glyphs (OVL15I)         -> 80 */
    L_COUNT = 80
};

enum {
    RI_SLIDER = 0, RI_FOCUS, RI_CAMERA, RI_PLUS, RI_TRASH, RI_CARD,
    RI_GLOBE, RI_SUN, RI_PLAY, RI_DISPLAY, RI_SPEAKER, RI_FOLDER,
    RI_ENTER, RI_GEAR, RI_COUNT
};

/* Vector primitive: x,y,w,h in a local box, mode 0=outline (bg fill + fg
 * edge), 1=solid foreground, 2=background cutout. */
struct fm_prim { signed char x, y, w, h, mode; };

/* Row function icons, 22x22 local box, 4 primitives each. */
static const struct fm_prim g_row_prims[RI_COUNT][4] = {
    { {2, 5, 18, 2, 1}, {7, 3, 4, 6, 1}, {2, 11, 18, 2, 1}, {13, 9, 4, 6, 1} },      /* SLIDER */
    { {1, 1, 20, 20, 0}, {4, 4, 14, 14, 2}, {0, 10, 22, 2, 1}, {10, 0, 2, 22, 1} },   /* FOCUS */
    { {1, 6, 20, 13, 0}, {7, 9, 8, 8, 1}, {9, 11, 4, 4, 2}, {7, 2, 8, 4, 0} },        /* CAMERA */
    { {4, 10, 14, 3, 1}, {10, 4, 3, 14, 1}, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0} },       /* PLUS */
    { {4, 4, 14, 3, 1}, {5, 8, 12, 12, 0}, {8, 11, 2, 6, 1}, {12, 11, 2, 6, 1} },     /* TRASH */
    { {2, 4, 18, 14, 0}, {5, 8, 12, 2, 1}, {5, 13, 8, 2, 1}, {0, 0, 0, 0, 0} },       /* CARD */
    { {1, 1, 20, 20, 0}, {9, 3, 4, 16, 1}, {3, 9, 16, 2, 1}, {0, 0, 0, 0, 0} },       /* GLOBE */
    { {7, 7, 8, 8, 1}, {9, 1, 4, 3, 1}, {1, 9, 3, 4, 1}, {18, 9, 3, 4, 1} },          /* SUN */
    { {6, 4, 3, 14, 1}, {9, 7, 3, 8, 1}, {12, 10, 3, 2, 1}, {0, 0, 0, 0, 0} },        /* PLAY */
    { {2, 3, 18, 13, 0}, {9, 16, 4, 3, 1}, {5, 19, 12, 2, 1}, {0, 0, 0, 0, 0} },      /* DISPLAY */
    { {3, 7, 6, 8, 1}, {10, 6, 3, 10, 1}, {14, 3, 3, 16, 1}, {0, 0, 0, 0, 0} },       /* SPEAKER */
    { {2, 5, 8, 3, 1}, {2, 7, 18, 11, 0}, {4, 11, 14, 2, 1}, {0, 0, 0, 0, 0} },       /* FOLDER */
    { {1, 1, 20, 20, 0}, {6, 10, 10, 3, 1}, {12, 7, 3, 10, 1}, {0, 0, 0, 0, 0} },     /* ENTER */
    { {6, 6, 10, 10, 1}, {9, 9, 4, 4, 2}, {9, 2, 4, 4, 1}, {2, 9, 4, 4, 1} }          /* GEAR */
};

/* Grid pictograms: 3 rect primitives each (decorative, no raster assets). */
static const signed char g_grid_icon_wh[TILE_ICON_COUNT][2] = {
    {0, 0}, {32, 22}, {38, 24}, {44, 24}, {42, 25},
    {46, 36}, {22, 36}, {44, 26}, {48, 28}, {24, 24}
};
static const struct fm_prim g_grid_icons[TILE_ICON_COUNT][FM_GRID_PRIMS] = {
    { /* NONE */
        {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0} },
    { /* FORMAT: memory card + contact block + line */
        {0, 0, 32, 22, 0}, {4, 4, 7, 14, 1}, {15, 7, 11, 4, 1} },
    { /* EXPOSURE: meter box + plus bars */
        {0, 0, 38, 24, 0}, {5, 5, 7, 14, 1}, {15, 9, 18, 6, 1} },
    { /* ISO: frame + two verticals */
        {7, 1, 28, 22, 0}, {11, 7, 6, 10, 1}, {23, 7, 6, 10, 1} },
    { /* CARD: solid media block with two cutouts */
        {0, 0, 42, 25, 1}, {5, 5, 12, 15, 2}, {22, 5, 15, 15, 2} },
    { /* ASPECT: hollow frame */
        {0, 0, 46, 36, 1}, {4, 4, 38, 28, 2}, {0, 0, 0, 0, 0} },
    { /* STYLE: vertical sparkle */
        {10, 0, 4, 36, 1}, {3, 12, 18, 4, 1}, {6, 24, 10, 10, 1} },
    { /* METER: box + solid bar + scale bar */
        {0, 0, 44, 26, 0}, {4, 4, 14, 18, 1}, {22, 7, 16, 4, 1} },
    { /* STEADY: camera + lens + motion column */
        {0, 4, 24, 20, 0}, {7, 9, 10, 10, 1}, {29, 2, 5, 22, 1} },
    { /* ENTER: box + arrow */
        {0, 0, 24, 24, 0}, {5, 10, 11, 4, 1}, {12, 5, 4, 14, 1} }
};

/* OVL15C rail colour/layer calibration.
 *
 * Two native layers per cell, kept separate and verified independently:
 *   Layer B (GEN_Panel fill): the official 48x48 tile background, calibrated
 *     from the 16 official RGBA4444 raw cells and official reference pages
 *     485/566.  Glyph holes intentionally reveal this layer (the internal
 *     inverse/background region; Home is the white/gray-background case).
 *   Layer F (GEN_Label glyph + multiplicative filter tint): the monochrome
 *     foreground.  Raw-pixel audit shows every foreground pixel lies on the
 *     bg->fg axis within 1.62 RGBA4444 steps, so no third independent colour
 *     layer exists; native TrueType antialiasing supplies the grayscale ramp.
 *
 * Normal and selected backgrounds are official visible RGB (not a flat tint).
 * Note the normal My Menu tile is #222222 (old OVL15R wrongly reused the
 * selected #777777 background and made the normal star look selected). */
static const uint32_t G_RAIL_IDLE[8] = {
    0x222222u, 0x555555u, 0x441111u, 0x441133u,
    0x331144u, 0x002244u, 0x113311u, 0x332200u
};
static const uint32_t G_RAIL_ACCENT[8] = {
    0x777777u, 0xDDDDDDu, 0xCC2233u, 0xDD4499u,
    0x9933DDu, 0x0066DDu, 0x118833u, 0x997700u
};

/* Label filter tints (multiplicative over native #DDDDDD).
 * Values below are chosen at the centre of each output-nibble interval:
 * engine output nibble = round(tint8 * 221 / 255 / 17).
 * Target rendered glyph core colours:
 *   normal   : #777777 #000000 #AA9999 #AA99AA #AA99AA #8899AA #99AA99 #AA9988
 *   selected : #DDDDDD #000000 #DDDDDD #DDDDDD #DDDDDD #DDDDDD #DDDDDD #DDDDDD */
static const unsigned char G_RAIL_TINT_IDLE[8][4] = {
    {137, 137, 137, 255}, /* -> #777777: My Menu star, official normal gray */
    {  0,   0,   0, 255}, /* -> #000000: Home, black glyph on #555555 */
    {196, 176, 176, 255}, /* -> #AA9999: Shooting normal pastel */
    {196, 176, 196, 255}, /* -> #AA99AA: Exposure/Color normal pastel */
    {196, 176, 196, 255}, /* -> #AA99AA: Focus normal pastel */
    {157, 176, 196, 255}, /* -> #8899AA: Playback normal pastel */
    {176, 196, 176, 255}, /* -> #99AA99: Network normal pastel */
    {196, 176, 157, 255}  /* -> #AA9988: Setup normal pastel */
};
static const unsigned char G_RAIL_TINT_ACCENT[8][4] = {
    {255, 255, 255, 255}, /* -> #DDDDDD: selected My Menu */
    {  0,   0,   0, 255}, /* -> #000000: selected Home: white tile, black glyph */
    {255, 255, 255, 255}, /* -> #DDDDDD: selected Shooting */
    {255, 255, 255, 255}, /* -> #DDDDDD: selected Exposure/Color */
    {255, 255, 255, 255}, /* -> #DDDDDD: selected Focus */
    {255, 255, 255, 255}, /* -> #DDDDDD: selected Playback */
    {255, 255, 255, 255}, /* -> #DDDDDD: selected Network */
    {255, 255, 255, 255}  /* -> #DDDDDD: selected Setup */
};

/* Label filter tints (multiplicative over native #DDDDDD). */
static const unsigned char F_WHITE[4]  = {255, 255, 255, 255};
static const unsigned char F_ORANGE[4] = {255, 119, 0, 255};
static const unsigned char F_GRAY[4]   = {136, 136, 136, 255};
static const unsigned char F_BLACK[4]  = {0, 0, 0, 255};
static const unsigned char F_SOFT[4]   = {176, 176, 176, 255};

struct fm_panel_cache {
    int16_t x, y, w, h;
    uint32_t fill;
    uint32_t edge;
    float edge_w;
    unsigned char geom_set, fill_set, edge_set, pad;
};
struct fm_label_cache {
    int16_t x, y, w, h;
    float scale, scale_y;
    uint32_t tint;
    unsigned char geom_set, scale_set, tint_set, pad;
};

struct fm_widget_state {
    unsigned char panels[P_COUNT][FM_PANEL_BYTES] __attribute__((aligned(8)));
    unsigned char labels[L_COUNT][FM_LABEL_BYTES] __attribute__((aligned(8)));
    void *p[P_COUNT];
    void *l[L_COUNT];
    void *system;
    void *layer;
    uint32_t layer_id;
    int created;
    int failed;
    int shown;
    int hidden;
    int moved_last;
    int panel_count;
    int label_count;
    uint32_t raise_count;
    char t_crumb[160];
    char t_page[24];
    char t_tabnum[7][4];
    char t_tabtxt[7][64];
    char t_row[7][96];
    char t_val[7][64];
    char t_grid[20][48];
    char t_grid2[4][48];
    char t_grid_sel[64];
    char t_last[L_COUNT][64];
    uint32_t grid_icon_used;
    uint32_t grid_label_used;
    uint32_t grid_aux_used;
    int grid_vline_count;
    int grid_scroll_shown;
    int force_text;
    int bridge_sync;          /* OVL24: commit TextSprite synchronously for bridge labels */
    unsigned branch_epoch_last;
    uint16_t row_icon_last[FM_VISIBLE_ROWS];
    unsigned char row_icon_dim_last[FM_VISIBLE_ROWS];
    int rail_class_last;       /* -1 init; else category | focus-ring bit */
    int native_rail;           /* OVL21: native composite images own rail cells */
    int badge_glyph_mode;      /* fix1: 0 unknown, 1 custom PUA, 2 vector fallback */
    int rail_static_updates;   /* init + class-switch updates (never per frame) */
    int bottom_static_inits;   /* bottom-bar static glyphs styled once */
    uint32_t refresh_count;
    struct fm_panel_cache pcache[P_COUNT];
    struct fm_label_cache lcache[L_COUNT];
};

_Static_assert(sizeof(struct fm_widget_state) <= OVL15_BSS_WIDGET_SIZE,
               "fullmenu widget BSS");

#if defined(OV_MOD_BUILD)
#define FM_DATA __attribute__((section(".text.ovdata"), used, aligned(4)))
#else
#define FM_DATA
#endif
FM_DATA static ovw_api_t g_wapi;

struct ov10_wapi {
    void (*set_filter_color)(void *, const void *);
    void (*set_local_scale)(void *, const float *);
    void (*label_set_font_size)(void *, uint32_t);
    void (*label_set_font_style)(void *, uint32_t);
    void (*label_set_halign)(void *, uint32_t);
    void (*label_set_valign)(void *, uint32_t);
    void (*set_filter_alpha)(void *, unsigned);
};
extern const uint32_t ovl15_widget_api[7] __attribute__((visibility("hidden")));
FM_DATA static struct ov10_wapi g_w8;
/* OVL22 bridge: refresh interception hook (additive; NULL in OVL21 paths). */
FM_DATA static int (*g_bridge_refresh_hook)(void);

static struct fm_widget_state *fm_state(void)
{
    return (struct fm_widget_state *)(void *)OVL15_BSS_PTR(OVL15_BSS_WIDGET_OFF);
}

static void fm_zero(void *p, unsigned n)
{
    unsigned char *d = (unsigned char *)p;
    while (n--) *d++ = 0;
}

unsigned ovw_fullmenu_copy_utf8(char *dst, unsigned cap, const char *src)
{
    unsigned n = 0, cut, i;
    if (!dst || cap == 0u) return 0u;
    if (!src) { dst[0] = 0; return 0u; }
    while (src[n] && n + 1u < cap) n++;
    cut = n;
    if (src[n]) {
        while (cut > 0u && (((unsigned char)src[cut]) & 0xC0u) == 0x80u) cut--;
    }
    for (i = 0; i < cut; ++i) dst[i] = src[i];
    dst[cut] = 0;
    return cut;
}

static void fm_append(char *dst, unsigned cap, const char *src)
{
    unsigned n = 0;
    if (!dst || cap == 0u) return;
    while (dst[n] && n + 1u < cap) n++;
    while (src && *src && n + 1u < cap) dst[n++] = *src++;
    dst[n] = 0;
}

static unsigned fm_putc(char *d, unsigned n, unsigned cap, char c)
{
    if (n + 1u < cap) { d[n++] = c; d[n] = 0; }
    return n;
}

static unsigned fm_putu(char *d, unsigned n, unsigned cap, unsigned v)
{
    char tmp[12];
    int k = 0;
    if (!v) return fm_putc(d, n, cap, '0');
    while (v && k < 12) { tmp[k++] = (char)('0' + (v % 10u)); v /= 10u; }
    while (k > 0) n = fm_putc(d, n, cap, tmp[--k]);
    return n;
}

static int fm_contains(const char *hay, const char *needle)
{
    const char *h, *n;
    if (!hay || !needle || !*needle) return 0;
    for (; *hay; ++hay) {
        h = hay; n = needle;
        while (*h && *n && *h == *n) { h++; n++; }
        if (!*n) return 1;
    }
    return 0;
}

static int fm_streq(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *b) { if (*a != *b) return 0; a++; b++; }
    return *a == *b;
}

static void fm_put_rgba(unsigned char out[4], uint32_t rgb)
{
    out[0] = (unsigned char)((rgb >> 16) & 0xffu);
    out[1] = (unsigned char)((rgb >> 8) & 0xffu);
    out[2] = (unsigned char)(rgb & 0xffu);
    out[3] = 255u;
}

static uint32_t fm_darken(uint32_t rgb, unsigned num, unsigned den)
{
    uint32_t r = ((rgb >> 16) & 0xffu) * num / den;
    uint32_t g = ((rgb >> 8) & 0xffu) * num / den;
    uint32_t b = (rgb & 0xffu) * num / den;
    return (r << 16) | (g << 8) | b;
}

static unsigned fm_utf8_next(const char *s, uint32_t *cp)
{
    const unsigned char *u = (const unsigned char *)s;
    if (u[0] < 0x80u) { *cp = u[0]; return u[0] ? 1u : 0u; }
    if ((u[0] & 0xE0u) == 0xC0u && u[1]) {
        *cp = ((uint32_t)(u[0] & 0x1Fu) << 6) | (uint32_t)(u[1] & 0x3Fu); return 2u;
    }
    if ((u[0] & 0xF0u) == 0xE0u && u[1] && u[2]) {
        *cp = ((uint32_t)(u[0] & 0x0Fu) << 12) | ((uint32_t)(u[1] & 0x3Fu) << 6) |
              (uint32_t)(u[2] & 0x3Fu); return 3u;
    }
    if ((u[0] & 0xF8u) == 0xF0u && u[1] && u[2] && u[3]) {
        *cp = ((uint32_t)(u[0] & 0x07u) << 18) | ((uint32_t)(u[1] & 0x3Fu) << 12) |
              ((uint32_t)(u[2] & 0x3Fu) << 6) | (uint32_t)(u[3] & 0x3Fu); return 4u;
    }
    *cp = '?'; return 1u;
}

/* Conservative base advance widths (pixels at scale 1.0). */
static unsigned fm_cp_width(uint32_t cp, int large)
{
    if (cp == ' ') return large ? 8u : 6u;
    if (cp < 0x80u) {
        if (cp >= '0' && cp <= '9') return large ? 14u : 11u;
        if ((cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z')) return large ? 15u : 12u;
        if (cp == '/' || cp == '.' || cp == ':' || cp == ',' || cp == '-' ||
            cp == '>' || cp == '<' || cp == '?' || cp == '+' || cp == '(' || cp == ')')
            return large ? 10u : 8u;
        return large ? 12u : 10u;
    }
    if (cp == 0x00B1u) return large ? 22u : 15u;   /* +/- (native large advance ~24 px @1.06) */
    if (cp == 0x00B7u) return large ? 10u : 8u;    /* middle dot */
    if (cp == 0x2026u) return large ? 27u : 20u;   /* ellipsis */
    if (cp >= 0x2E80u || cp == 0x2605u) return large ? 27u : 20u;
    return large ? 15u : 12u;
}

static int fm_measure_px(const char *s, float scale, int large)
{
    unsigned sum = 0u;
    uint32_t cp;
    if (!s) return 0;
    while (*s) {
        unsigned n = fm_utf8_next(s, &cp);
        if (!n) break;
        sum += fm_cp_width(cp, large);
        s += n;
    }
    return (int)((float)sum * scale * 1.05f + 0.5f);
}

/* Pixel-safe UTF-8 truncation with U+2026.  out_w receives a conservative
 * rendered width estimate.  Never splits a UTF-8 sequence. */
static int fm_fit_text(char *dst, unsigned cap, const char *src, float scale,
                       int large, int max_px, int *out_w)
{
    unsigned out = 0u, i = 0u, sum = 0u;
    int ell_w = (int)fm_cp_width(0x2026u, large);
    int budget;
    int truncated = 0;
    uint32_t cp;
    if (out_w) *out_w = 0;
    if (!dst || cap == 0u) return 0;
    dst[0] = 0;
    if (!src) return 0;
    if (max_px < 8) max_px = 8;
    budget = (int)((float)max_px / (scale * 1.05f));
    while (src[i]) {
        unsigned n = fm_utf8_next(src + i, &cp);
        unsigned cw;
        if (!n) break;
        cw = fm_cp_width(cp, large);
        if ((int)(sum + cw) > budget) break;
        if (out + n + 1u >= cap) break;
        {
            unsigned k;
            for (k = 0; k < n; ++k) dst[out++] = src[i + k];
        }
        i += n;
        sum += cw;
    }
    if (src[i]) {
        truncated = 1;
        /* Make room for the ellipsis by dropping whole codepoints. */
        while (out > 0u && (int)(sum + (unsigned)ell_w) > budget) {
            unsigned back = 1u;
            while (back < out && (((unsigned char)dst[out - back]) & 0xC0u) == 0x80u) back++;
            out -= back;
            sum = 0u;
            {
                const char *p = dst;
                while (p < dst + out) {
                    unsigned n = fm_utf8_next(p, &cp);
                    if (!n) break;
                    sum += fm_cp_width(cp, large);
                    p += n;
                }
            }
        }
        if ((int)(sum + (unsigned)ell_w) <= budget && out + 4u < cap) {
            dst[out++] = (char)0xE2; dst[out++] = (char)0x80; dst[out++] = (char)0xA6;
            sum += (unsigned)ell_w;
        }
    }
    dst[out] = 0;
    if (out_w) *out_w = (int)((float)sum * scale * 1.05f + 0.5f);
    return truncated;
}

static void fm_copy_ncp(char *dst, unsigned cap, const char *src, unsigned ncp)
{
    unsigned in = 0u, out = 0u, cp;
    if (!dst || cap == 0u) return;
    dst[0] = 0;
    if (!src) return;
    while (src[in] && out + 1u < cap && ncp > 0u) {
        unsigned n = fm_utf8_next(src + in, &cp);
        unsigned k;
        if (!n) break;
        if (out + n + 1u > cap) break;
        for (k = 0; k < n; ++k) dst[out++] = src[in + k];
        in += n; ncp--;
    }
    dst[out] = 0;
}

/* LIST-only narrow-rail label helper: copy exactly one UTF-8 codepoint.
 * Reference 566 (LIST state) has an 86 px middle rail and shows one full-size
 * character (e.g. 对 from 对焦区域).  The glyph keeps the list-name font
 * bucket/scale and is never shrunk.  OVL15 deliberately does NOT call this in
 * CATEGORY/SUBTAB, where the complete secondary name is rendered instead. */
static void fm_copy_list_rail_short(char *dst, unsigned cap, const char *src)
{
    unsigned n = 1u, i;
    unsigned char c;
    if (!dst || cap == 0u) return;
    dst[0] = 0;
    if (!src || !*src) return;
    c = (unsigned char)src[0];
    if (c >= 0xF0u && src[1] && src[2] && src[3]) n = 4u;
    else if (c >= 0xE0u && src[1] && src[2]) n = 3u;
    else if (c >= 0xC0u && src[1]) n = 2u;
    if (n + 1u > cap) n = (cap > 0u) ? cap - 1u : 0u;
    for (i = 0; i < n; ++i) dst[i] = src[i];
    dst[n] = 0;
}

/* CATEGORY/SUBTAB full secondary-name fitting: UTF-8 safe, same font bucket
 * and scale as third-level list names, never shrinks the font, and only falls
 * back to a UTF-8 ellipsis if a hypothetical title exceeds the full-width
 * content area.  All shipped page names fit without truncation. */
static int fm_fit_tab_full_name(char *dst, unsigned cap, const char *src, int *out_w)
{
    return fm_fit_text(dst, cap, src ? src : "", FM_SC_TAB, 1,
                       FM_TAB_NAME_MAX_PX, out_w);
}

static int fm_row_icon_kind(const menu_item_t *it)
{
    const char *n;
    if (!it) return RI_SLIDER;
    n = it->name;
    if (!n) return RI_SLIDER;
    if (fm_contains(n, "添加")) return RI_PLUS;
    if (fm_contains(n, "删除") || fm_contains(n, "格式化") || fm_contains(n, "清除")) return RI_TRASH;
    if (fm_contains(n, "对焦") || fm_contains(n, "AF")) return RI_FOCUS;
    if (fm_contains(n, "网络") || fm_contains(n, "Wi-Fi") || fm_contains(n, "蓝牙") ||
        fm_contains(n, "飞行") || fm_contains(n, "连接") || fm_contains(n, "传输")) return RI_GLOBE;
    if (fm_contains(n, "曝光") || fm_contains(n, "ISO") || fm_contains(n, "白平衡") ||
        fm_contains(n, "测光") || fm_contains(n, "亮度") || fm_contains(n, "色温")) return RI_SUN;
    if (fm_contains(n, "播放") || fm_contains(n, "录音") || fm_contains(n, "音量") ||
        fm_contains(n, "音频") || fm_contains(n, "风声")) return RI_PLAY;
    if (fm_contains(n, "显示") || fm_contains(n, "取景器") || fm_contains(n, "网格") ||
        fm_contains(n, "直方图")) return RI_DISPLAY;
    if (fm_contains(n, "文件") || fm_contains(n, "卡") || fm_contains(n, "媒体") ||
        fm_contains(n, "文件夹") || fm_contains(n, "影像质量") || fm_contains(n, "RAW")) return RI_CARD;
    if (fm_contains(n, "声音") || fm_contains(n, "静音") || fm_contains(n, "快门") ||
        fm_contains(n, "自拍")) return RI_SPEAKER;
    if (fm_contains(n, "设置") || fm_contains(n, "自定义") || fm_contains(n, "注册")) return RI_GEAR;
    if (it->kind == ITEM_ARROW) return RI_ENTER;
    return RI_SLIDER;
}

static int fm_row_dim(const menu_state_t *s, const menu_page_t *pg, const menu_item_t *it, int idx)
{
    if (!it) return 0;
    if (it->kind == ITEM_DISABLED) return 1;
    if (s->depth) return 0;
    if (s->category == 4 && s->subtab == 0 && idx == 0) return 1;
    if (s->category == 0 && s->subtab == 0 && idx >= 1 && idx <= 4) return 1;
    (void)pg;
    return 0;
}

/* ---------- native API binding ---------- */

void ovw_fullmenu_bind_device(void)
{
#ifndef OVL15_HOST_TEST
    g_wapi.sys_get_instance =
        (void *(*)(void))(uintptr_t)ov_libobj_api[OV_API_SYS_GET_INSTANCE];
    g_wapi.create_layer =
        (void *(*)(void *, const uint32_t *))(uintptr_t)ov_libobj_api[OV_API_CREATE_LAYER];
    g_wapi.get_mouse_pos = NULL;
    g_wapi.layer_set_active =
        (void (*)(void *, int))(uintptr_t)ov_libobj_api[OV_API_LAYER_SET_ACTIVE];
    g_wapi.layer_set_clear =
        (void (*)(void *, int))(uintptr_t)ov_libobj_api[OV_API_LAYER_SET_CLEAR];
    g_wapi.layer_move_last =
        (void (*)(void *))(uintptr_t)ov_libobj_api[OV_API_LAYER_MOVE_LAST];
    g_wapi.id_gen = (uint32_t (*)(const char *))(uintptr_t)ov_libobj_api[OV_API_ID_GEN];
    g_wapi.panel_ctor = (void (*)(void *))(uintptr_t)ov_libobj_api[OV_API_PANEL_CTOR];
    g_wapi.panel_set_size =
        (void (*)(void *, float, float))(uintptr_t)ov_libobj_api[OV_API_PANEL_SET_SIZE];
    g_wapi.panel_set_color =
        (void (*)(void *, const void *))(uintptr_t)ov_libobj_api[OV_API_PANEL_SET_COLOR];
    g_wapi.panel_set_edge_size =
        (void (*)(void *, float, float))(uintptr_t)ov_libobj_api[OV_API_PANEL_SET_EDGE_SIZE];
    g_wapi.panel_set_edge_color =
        (void (*)(void *, const void *))(uintptr_t)ov_libobj_api[OV_API_PANEL_SET_EDGE_COLOR];
    g_wapi.label_ctor = (void (*)(void *))(uintptr_t)ov_libobj_api[OV_API_LABEL_CTOR];
    g_wapi.label_set_size =
        (void (*)(void *, float, float))(uintptr_t)ov_libobj_api[OV_API_LABEL_SET_SIZE];
    g_wapi.label_set_text =
        (void (*)(void *, const char *))(uintptr_t)ov_libobj_api[OV_API_LABEL_SET_TEXT];
    g_wapi.label_set_font =
        (void (*)(void *, uint32_t))(uintptr_t)ov_libobj_api[OV_API_LABEL_SET_FONT];
    g_wapi.widget_set_layer =
        (void (*)(void *, const uint32_t *))(uintptr_t)ov_libobj_api[OV_API_SET_LAYER_ID];
    g_wapi.widget_set_pos =
        (void (*)(void *, const void *))(uintptr_t)ov_libobj_api[OV_API_SET_LOCAL_POS];
    g_w8.set_filter_color =
        (void (*)(void *, const void *))(uintptr_t)ovl15_widget_api[0];
    g_w8.set_local_scale =
        (void (*)(void *, const float *))(uintptr_t)ovl15_widget_api[1];
    g_w8.label_set_font_size =
        (void (*)(void *, uint32_t))(uintptr_t)ovl15_widget_api[2];
    g_w8.label_set_font_style =
        (void (*)(void *, uint32_t))(uintptr_t)ovl15_widget_api[3];
    g_w8.label_set_halign =
        (void (*)(void *, uint32_t))(uintptr_t)ovl15_widget_api[4];
    g_w8.label_set_valign =
        (void (*)(void *, uint32_t))(uintptr_t)ovl15_widget_api[5];
    g_w8.set_filter_alpha =
        (void (*)(void *, unsigned))(uintptr_t)ovl15_widget_api[6];
#endif
}

void ovw_fullmenu_bind_api(const ovw_api_t *api)
{
    if (api) g_wapi = *api;
}

void ovw_fullmenu_reset(void)
{
    fm_zero(fm_state(), (unsigned)sizeof(struct fm_widget_state));
    fm_zero(&g_wapi, (unsigned)sizeof g_wapi);
    fm_zero(&g_w8, (unsigned)sizeof g_w8);
}

static int fm_have_api(void)
{
    return g_wapi.sys_get_instance && g_wapi.create_layer &&
           g_wapi.layer_set_active && g_wapi.layer_set_clear &&
           g_wapi.layer_move_last && g_wapi.id_gen &&
           g_wapi.panel_ctor && g_wapi.panel_set_size && g_wapi.panel_set_color &&
           g_wapi.panel_set_edge_size && g_wapi.panel_set_edge_color &&
           g_wapi.label_ctor && g_wapi.label_set_size && g_wapi.label_set_text &&
           g_wapi.label_set_font && g_wapi.widget_set_layer && g_wapi.widget_set_pos;
}

/* ---------- widget primitives ---------- */

static uint32_t fm_pack_rgba(const unsigned char rgba[4])
{
    return (uint32_t)rgba[0] | ((uint32_t)rgba[1] << 8) |
           ((uint32_t)rgba[2] << 16) | ((uint32_t)rgba[3] << 24);
}

static void fm_place_panel(int idx, int x, int y, int w, int h)
{
    float pos[2];
    struct fm_widget_state *m = fm_state();
    struct fm_panel_cache *c;
    if (idx < 0 || idx >= P_COUNT || !m->p[idx]) return;
    c = &m->pcache[idx];
    if (c->geom_set && c->x == (int16_t)x && c->y == (int16_t)y &&
        c->w == (int16_t)w && c->h == (int16_t)h) return;
    pos[0] = (float)x; pos[1] = (float)y;
    g_wapi.widget_set_pos(m->p[idx], pos);
    g_wapi.panel_set_size(m->p[idx], (float)w, (float)h);
    c->x = (int16_t)x; c->y = (int16_t)y; c->w = (int16_t)w; c->h = (int16_t)h;
    c->geom_set = 1u;
}

static void fm_fill_panel(int idx, const unsigned char rgba[4])
{
    struct fm_widget_state *m = fm_state();
    struct fm_panel_cache *c;
    uint32_t packed;
    if (idx < 0 || idx >= P_COUNT || !m->p[idx] || !g_wapi.panel_set_color) return;
    c = &m->pcache[idx];
    packed = fm_pack_rgba(rgba);
    if (c->fill_set && c->fill == packed) return;
    g_wapi.panel_set_color(m->p[idx], rgba);
    c->fill = packed;
    c->fill_set = 1u;
}

static void fm_fill_rgb_panel(int idx, uint32_t rgb)
{
    unsigned char c[4];
    fm_put_rgba(c, rgb);
    fm_fill_panel(idx, c);
}

static void fm_edge_panel(int idx, const unsigned char rgba[4], float w)
{
    struct fm_widget_state *m = fm_state();
    struct fm_panel_cache *c;
    uint32_t packed;
    if (idx < 0 || idx >= P_COUNT || !m->p[idx]) return;
    c = &m->pcache[idx];
    packed = fm_pack_rgba(rgba);
    if (c->edge_set && c->edge == packed && c->edge_w == w) return;
    if (g_wapi.panel_set_edge_size) g_wapi.panel_set_edge_size(m->p[idx], w, w);
    if (g_wapi.panel_set_edge_color) g_wapi.panel_set_edge_color(m->p[idx], rgba);
    c->edge = packed;
    c->edge_w = w;
    c->edge_set = 1u;
}

static void fm_style_panel(int idx, int x, int y, int w, int h,
                           uint32_t fill_rgb, uint32_t edge_rgb, float edge_w)
{
    unsigned char f[4], e[4];
    fm_place_panel(idx, x, y, w, h);
    fm_put_rgba(f, fill_rgb);
    fm_fill_panel(idx, f);
    if (edge_w > 0.0f) {
        fm_put_rgba(e, edge_rgb);
        fm_edge_panel(idx, e, edge_w);
    } else {
        fm_edge_panel(idx, f, 0.0f);
    }
}

static void fm_hide_panel(int idx)
{
    struct fm_widget_state *m = fm_state();
    if (idx < 0 || idx >= P_COUNT || !m->p[idx]) return;
    fm_place_panel(idx, 0, 0, 0, 0);
    fm_edge_panel(idx, F_BLACK, 0.0f);
}

static void fm_place_label(int idx, int x, int y, int w, int h)
{
    float pos[2];
    struct fm_widget_state *m = fm_state();
    struct fm_label_cache *c;
    if (idx < 0 || idx >= L_COUNT || !m->l[idx]) return;
    c = &m->lcache[idx];
    if (c->geom_set && c->x == (int16_t)x && c->y == (int16_t)y &&
        c->w == (int16_t)w && c->h == (int16_t)h) return;
    pos[0] = (float)x; pos[1] = (float)y;
    g_wapi.widget_set_pos(m->l[idx], pos);
    g_wapi.label_set_size(m->l[idx], (float)w, (float)h);
    c->x = (int16_t)x; c->y = (int16_t)y; c->w = (int16_t)w; c->h = (int16_t)h;
    c->geom_set = 1u;
}

/* OVL24: libObj TextSprite rasterisation entry points (Thumb VA, resolved
 * through the SMOD RLC1 table).  GEN_Label::setTextDirect only dirties a
 * non-empty text; the stock widget draw pass rasterises it one native present
 * later.  Committing drawText()+freezeDrawText() right after setText on the
 * UI thread removes that one-present lag at its source. */
extern const uint32_t ovl24_text_api[3] __attribute__((visibility("hidden")));
static void fm_text_sync(int idx)
{
    struct fm_widget_state *m = fm_state();
    unsigned char *sprite;
    typedef int (*draw_fn)(void *);
    typedef void (*freeze_fn)(void *);
    if (idx < 0 || idx >= L_COUNT || !m->l[idx]) return;
    sprite = (unsigned char *)m->l[idx] + 0x16c; /* GEN_Label::m_TextSprite */
    if (ovl24_text_api[0]) ((draw_fn)(uintptr_t)ovl24_text_api[0])(sprite);
    /* 0x6263b4: materialise the staged +0x98 string into a fresh glyph image
     * at +0xa4 (the stock 0x62694e path calls this same helper). */
    if (ovl24_text_api[2]) ((draw_fn)(uintptr_t)ovl24_text_api[2])(sprite);
    if (ovl24_text_api[1]) ((freeze_fn)(uintptr_t)ovl24_text_api[1])(sprite);
}
static void fm_set_label_text(int idx, const char *txt)
{
    struct fm_widget_state *m = fm_state();
    const char *want = txt ? txt : "";
    unsigned i = 0u;
    if (idx < 0 || idx >= L_COUNT || !m->l[idx] || !g_wapi.label_set_text) return;
    if (!m->force_text && fm_streq(m->t_last[idx], want)) return;
    g_wapi.label_set_text(m->l[idx], want);
    if (m->bridge_sync) fm_text_sync(idx);
    while (want[i] && i + 1u < (unsigned)sizeof m->t_last[idx]) {
        m->t_last[idx][i] = want[i];
        ++i;
    }
    m->t_last[idx][i] = 0;
}

static void fm_scale_label_xy(int idx, float sx, float sy)
{
    struct fm_widget_state *m = fm_state();
    struct fm_label_cache *c;
    float sc[2];
    if (idx < 0 || idx >= L_COUNT || !m->l[idx] || !g_w8.set_local_scale) return;
    c = &m->lcache[idx];
    if (c->scale_set && c->scale == sx && c->scale_y == sy) return;
    sc[0] = sx; sc[1] = sy;
    g_w8.set_local_scale(m->l[idx], sc);
    c->scale = sx;
    c->scale_y = sy;
    c->scale_set = 1u;
}

static void fm_scale_label(int idx, float s)
{
    fm_scale_label_xy(idx, s, s);
}

static void fm_tint_label(int idx, const unsigned char rgba[4])
{
    struct fm_widget_state *m = fm_state();
    struct fm_label_cache *c;
    uint32_t packed;
    if (idx < 0 || idx >= L_COUNT || !m->l[idx] || !g_w8.set_filter_color) return;
    c = &m->lcache[idx];
    packed = fm_pack_rgba(rgba);
    if (c->tint_set && c->tint == packed) return;
    g_w8.set_filter_color(m->l[idx], rgba);
    c->tint = packed;
    c->tint_set = 1u;
}

static void fm_label(int idx, int x, int y, int w, int h, const char *txt,
                     float scale, const unsigned char tint[4])
{
    fm_place_label(idx, x, y, w, h);
    fm_set_label_text(idx, txt);
    fm_scale_label(idx, scale);
    fm_tint_label(idx, tint);
}

static void fm_hide_label(int idx)
{
    fm_place_label(idx, 0, 0, 0, 0);
    fm_set_label_text(idx, "");
}

/* Original OVL15B PUA encoder, retained for the custom-font path only. */
static void fm_enc_pua(char *u, uint32_t cp)
{
    u[0] = (char)(0xE0u | ((cp >> 12) & 0x0Fu));
    u[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
    u[2] = (char)(0x80u | (cp & 0x3Fu));
    u[3] = 0;
}

/* OVL15B: one official 27x27 secondary numeric badge.
 * Fill = official accent (active) or official idle colour; when the measured
 * official side edge differs from the fill (pink/purple/blue active and red
 * inactive), two 1x27 panels reproduce the official left/right 1px columns
 * without adding a non-official top/bottom border.  The old 2px white focus
 * edge on the badge is gone; SUBTAB focus stays on P_TABFOCUS. */
static void fm_style_tab_badge(int i, int ry, int active, int cat)
{
    const struct ovl15b_badge_style *st =
        &G_OVL15B_BADGE_STYLE[(cat >= 0 && cat < 8) ? cat : 0];
    uint32_t fill = active ? st->active_fill : st->idle_fill;
    uint32_t edge = active ? st->active_edge : st->idle_edge;
    int x = OVL15B_BADGE_X;
    int y = ry + OVL15B_BADGE_YOFF;
    fm_style_panel(P_TAB0 + i, x, y, OVL15B_BADGE_W, OVL15B_BADGE_H,
                   fill, 0u, 0.0f);
    if (edge != fill) {
        fm_style_panel(P_TABEDGE0 + 2 * i, x, y,
                       OVL15B_BADGE_EDGE_W, OVL15B_BADGE_H, edge, 0u, 0.0f);
        fm_style_panel(P_TABEDGE0 + 2 * i + 1,
                       x + OVL15B_BADGE_W - OVL15B_BADGE_EDGE_W, y,
                       OVL15B_BADGE_EDGE_W, OVL15B_BADGE_H, edge, 0u, 0.0f);
    } else {
        fm_hide_panel(P_TABEDGE0 + 2 * i);
        fm_hide_panel(P_TABEDGE0 + 2 * i + 1);
    }
}

static void fm_hide_tab_badge(int i)
{
    fm_hide_panel(P_TAB0 + i);
    fm_hide_panel(P_TABEDGE0 + 2 * i);
    fm_hide_panel(P_TABEDGE0 + 2 * i + 1);
    if (i >= 0 && i < OVL24_BADGE_DIGIT_MAX) {
        unsigned k;
        for (k = 0u; k < OVL24_BADGE_DIGIT_SLOTS; ++k)
            fm_hide_panel(P_BADGE_DIGIT0 + i * OVL24_BADGE_DIGIT_SLOTS + (int)k);
    }
}

/* OVL24-fix1: same badge geometry/label path, two glyph sources.
 * The original PUA digit path stays in effect whenever the exact custom icon
 * font (A7C2MenuIcons.ttf merged digits, 20048 B, sha256 0dac3e41...dd1173)
 * is present in a FONT_ICONS slot.  On real hardware the official
 * Sony_DI_Icons.ttf (619664 B, sha256 97281a24...ac096) has no PUA digit
 * glyphs; only then are the same 27x27 numeric glyph cores drawn through the
 * existing native GEN_Panel vector path.  No font registration/modification,
 * relayout, scaling, or non-digit asset change is involved.  The read-only
 * custom-font probe runs once and only hashes a file whose size equals the
 * known custom font; any other/missing font uses the vector fallback. */
static int fm_badge_custom_font_probe(void)
{
    static const unsigned char k_custom_sha[32] = {
        0x0d,0xac,0x3e,0x41,0x94,0xe2,0x23,0x60,
        0x40,0x4d,0xe4,0x69,0x26,0x53,0x39,0x40,
        0x62,0x91,0xbd,0x54,0x21,0x7b,0x28,0x54,
        0x3b,0xa9,0x68,0x7c,0x12,0xdd,0x11,0x73
    };
    ovl18_file f;
    unsigned char sha[32];
    unsigned i;
    int match;
    if (ovl18_file_open(&f, "/usr/share/app/Sony_DI_Icons.ttf") != 0) {
        if (ovl18_file_open(&f, "/tmp/images/Sony_DI_Icons.ttf") != 0) return 0;
    }
    match = 0;
    if (f.size == 20048u && ovl18_sha256_pack(&f, sha) == 0) {
        match = 1;
        for (i = 0u; i < 32u; ++i) {
            if (sha[i] != k_custom_sha[i]) { match = 0; break; }
        }
    }
    ovl18_file_close(&f);
    return match;
}

static int fm_badge_glyph_mode(void)
{
    struct fm_widget_state *m = fm_state();
    if (m->badge_glyph_mode == 0) {
        m->badge_glyph_mode = fm_badge_custom_font_probe() ? 1 : 2;
        ovl21_log("OVL24F1_GLYPH", "mode", (uint32_t)m->badge_glyph_mode,
                  "custom_pua", (uint32_t)(m->badge_glyph_mode == 1),
                  "vector", (uint32_t)(m->badge_glyph_mode == 2),
                  "probe", 1u);
    }
    return m->badge_glyph_mode;
}

static void fm_hide_badge_vector(int i)
{
    unsigned k;
    if (i < 0 || i >= OVL24_BADGE_DIGIT_MAX) return;
    for (k = 0u; k < OVL24_BADGE_DIGIT_SLOTS; ++k)
        fm_hide_panel(P_BADGE_DIGIT0 + i * OVL24_BADGE_DIGIT_SLOTS + (int)k);
}

/* OVL15B original PUA path, used unchanged when the custom font is detected. */
static void fm_draw_tab_badge_digit_pua(int i, int ry, int active, int cat,
                                        unsigned v)
{
    struct fm_widget_state *m = fm_state();
    const struct ovl15b_badge_style *st =
        &G_OVL15B_BADGE_STYLE[(cat >= 0 && cat < 8) ? cat : 0];
    char u[4];
    unsigned char tint[4];
    unsigned t;
    fm_hide_badge_vector(i);
    fm_enc_pua(u, OVL15B_BADGE_PUA_BASE + (v <= 9u ? v : 0u));
    fm_place_label(L_TABNUM0 + i,
                   OVL15B_BADGE_X + FM_TABNUM_LX,
                   ry + OVL15B_BADGE_YOFF + FM_TABNUM_LY,
                   FM_TABNUM_LW, FM_TABNUM_LH);
    fm_set_label_text(L_TABNUM0 + i, u);
    fm_scale_label_xy(L_TABNUM0 + i, FM_TABNUM_SX, FM_TABNUM_SY);
    t = active ? (st->fg_active_black ? OVL15B_TINT_ACTIVE_BLACK
                                      : OVL15B_TINT_ACTIVE_WHITE)
               : st->fg_idle_tint;
    tint[0] = tint[1] = tint[2] = (unsigned char)t;
    tint[3] = 255u;
    fm_tint_label(L_TABNUM0 + i, tint);
}

/* OVL24-fix1 fallback only (official font / no custom PUA): numeric glyph
 * drawn from native vector rectangles at the frozen official badge origin,
 * official coverage>=0.5 shape and official foreground colours. */
static void fm_draw_tab_badge_digit_vector(int i, int ry, int active, int cat,
                                           unsigned v)
{
    const struct ovl15b_badge_style *st =
        &G_OVL15B_BADGE_STYLE[(cat >= 0 && cat < 8) ? cat : 0];
    uint32_t fg;
    unsigned k;
    int base;
    fm_hide_label(L_TABNUM0 + i);
    base = P_BADGE_DIGIT0 + i * OVL24_BADGE_DIGIT_SLOTS;
    /* Direct RGB equivalent of the measured official text colours:
     * active #DDDDDD (black on Main's white badge); idle #444444, with
     * #888888 on Main because its idle badge fill is also #444444. */
    fg = active ? (st->fg_active_black ? 0x000000u : 0xDDDDDDu)
                : ((st->fg_idle_tint == OVL15B_TINT_IDLE_MAIN) ? 0x888888u
                                                                 : 0x444444u);
    for (k = 0u; k < OVL24_BADGE_DIGIT_SLOTS; ++k) {
        const struct ovl24_badge_rect *r =
            (v >= 1u && v <= OVL24_BADGE_DIGIT_MAX)
                ? &G_OVL24_BADGE_DIGIT_RECTS[v - 1u][k]
                : (const struct ovl24_badge_rect *)0;
        int pidx = base + (int)k;
        if (!r || r->w == 0u || r->h == 0u) {
            fm_hide_panel(pidx);
            continue;
        }
        fm_style_panel(pidx,
                       OVL15B_BADGE_X + (int)r->x,
                       ry + OVL15B_BADGE_YOFF + (int)r->y,
                       (int)r->w, (int)r->h, fg, 0u, 0.0f);
    }
}

static void fm_draw_tab_badge_digit(int i, int ry, int active, int cat, unsigned v)
{
    if (i < 0 || i >= OVL24_BADGE_DIGIT_MAX) return;
    if (fm_badge_glyph_mode() == 1)
        fm_draw_tab_badge_digit_pua(i, ry, active, cat, v);
    else
        fm_draw_tab_badge_digit_vector(i, ry, active, cat, v);
}

static int fm_make_panel(int idx)
{
    struct fm_widget_state *m = fm_state();
    unsigned char *buf;
    if (m->panel_count >= P_COUNT) return -1;
    buf = m->panels[m->panel_count];
    g_wapi.panel_ctor(buf);
    g_wapi.widget_set_layer(buf, &m->layer_id);
    m->p[m->panel_count] = buf;
    m->panel_count++;
    (void)idx;
    return 0;
}

static int fm_make_label(int idx)
{
    static const uint32_t attrs[6] = {
        FM_FONT_CJK, 0x0207a00fu, 0x0207a000u,
        FM_ALIGN_LEFT, 0x02076002u, 0xffffffffu
    };
    struct fm_widget_state *m = fm_state();
    unsigned char *buf;
    unsigned i;
    uint32_t want;
    if (m->label_count >= L_COUNT) return -1;
    buf = m->labels[m->label_count];
    want = ((idx >= L_RAIL0 && idx < L_RAIL0 + 8) ||
            (idx >= L_TABNUM0 && idx < L_TABNUM0 + 7) ||
            (idx >= L_ROWICON0 && idx < L_ROWICON0 + FM_VISIBLE_ROWS))
           ? FM_RAIL_FONT : attrs[0];
    g_wapi.label_ctor(buf);
    for (i = 0; i < 6u; ++i) {
        unsigned char *o = buf + FM_LABEL_ATTR_OFF + i * 4u;
        uint32_t attr = (i == 0u) ? want : attrs[i];
        o[0] = (unsigned char)(attr & 0xffu);
        o[1] = (unsigned char)((attr >> 8) & 0xffu);
        o[2] = (unsigned char)((attr >> 16) & 0xffu);
        o[3] = (unsigned char)((attr >> 24) & 0xffu);
    }
    g_wapi.label_set_font(buf, want);
    if ((idx >= L_RAIL0 && idx < L_RAIL0 + 8) ||
        (idx >= L_TABNUM0 && idx < L_TABNUM0 + 7) ||
        (idx >= L_ROWICON0 && idx < L_ROWICON0 + FM_VISIBLE_ROWS)) {
        uint32_t id2 = *(const volatile uint32_t *)(const void *)(buf + FM_LABEL_ATTR_OFF);
        uint32_t fp = *(const volatile uint32_t *)(const void *)(buf + FM_LABEL_FONT_PTR_OFF);
        if (!id2 || !fp) return -1;
        if (id2 != FM_RAIL_FONT) return -1;
    }
    if (*(const uint32_t *)(const void *)(buf + FM_LABEL_FONT_PTR_OFF) == 0u) return -1;
    g_wapi.widget_set_layer(buf, &m->layer_id);
    m->l[m->label_count] = buf;
    m->label_count++;
    (void)idx;
    return 0;
}

static int fm_create_layer_and_widgets(void)
{
    struct fm_widget_state *m = fm_state();
    void *sys;
    int i;
    if (m->created) return 0;
    if (m->failed) return -1;
    if (!fm_have_api()) { m->failed = 1; return -1; }
    sys = g_wapi.sys_get_instance();
    if (!sys) { m->failed = 1; return -2; }
    m->system = sys;
    m->layer_id = g_wapi.id_gen("A7CII_OVL15_MENU");
    if (!m->layer_id) { m->failed = 1; return -3; }
    m->layer = g_wapi.create_layer(sys, &m->layer_id);
    if (!m->layer) { m->failed = 1; return -4; }
    g_wapi.layer_set_active(m->layer, 0);
    g_wapi.layer_set_clear(m->layer, 1);
    for (i = 0; i < P_COUNT; ++i)
        if (fm_make_panel(i) != 0) { m->failed = 1; return -5; }
    for (i = 0; i < L_COUNT; ++i)
        if (fm_make_label(i) != 0) { m->failed = 1; return -6; }
    for (i = L_RAIL0; i < L_RAIL0 + 8; ++i) {
        int ri = (int)i - L_RAIL0;
        fm_place_label((int)i,
                       (int)(FM_SIDE_X + G_RAIL_DX[ri]),
                       FM_SIDE_Y0 + ri * FM_SIDE_CELL_H + (int)G_RAIL_DY[ri],
                       54, 54);
    }
    /* All eight rail glyphs start as ordinary white 54x54 labels. */
    for (i = L_RAIL0; i < L_RAIL0 + 8; ++i) {
        float sc0[2] = {FM_RAIL_SCALE, FM_RAIL_SCALE_Y};
        fm_set_label_text((int)i, "\xEE\x80\x80");
        /* Pin native font attributes to the known-good defaults; without
         * these calls the engine applies a different vertical layout. */
        if (g_w8.label_set_font_size)
            g_w8.label_set_font_size(m->l[i], FM_RAIL_FONT_SIZE);
        if (g_w8.label_set_font_style)
            g_w8.label_set_font_style(m->l[i], FM_RAIL_FONT_STYLE);
        g_w8.set_local_scale(m->l[i], sc0);
        fm_tint_label((int)i, G_RAIL_TINT_IDLE[(int)i - L_RAIL0]);
    }
    for (i = L_ROWICON0; i < L_ROWICON0 + FM_VISIBLE_ROWS; ++i) {
        float sc0[2] = {FM_ROWICON_SX, FM_ROWICON_SY};
        g_wapi.widget_set_pos(m->l[i], (const float[2]){-200.0f, -200.0f});
        g_wapi.label_set_size(m->l[i], FM_ROWICON_SIZE, FM_ROWICON_SIZE);
        g_w8.set_local_scale(m->l[i], sc0);
        fm_tint_label((int)i, F_WHITE);
    }
    fm_zero(m->pcache, (unsigned)sizeof m->pcache);
    fm_zero(m->lcache, (unsigned)sizeof m->lcache);
    for (i = 0; i < FM_VISIBLE_ROWS; ++i) { m->row_icon_last[i] = 0u; m->row_icon_dim_last[i] = 0u; }
    m->rail_class_last = -1;
    m->rail_static_updates = 0;
    m->bottom_static_inits = 0;
    m->refresh_count = 0u;
    m->created = 1;
    m->shown = 0;
    m->hidden = 0;
    return 0;
}

static void fm_draw_prim(int pidx, int x0, int y0, const struct fm_prim *pr,
                         uint32_t bg_rgb, uint32_t fg_rgb)
{
    if (!pr || pr->w <= 0 || pr->h <= 0) { fm_hide_panel(pidx); return; }
    if (pr->mode == 0) {
        fm_style_panel(pidx, x0 + pr->x, y0 + pr->y, pr->w, pr->h,
                       bg_rgb, fg_rgb, 2.0f);
    } else if (pr->mode == 1) {
        fm_style_panel(pidx, x0 + pr->x, y0 + pr->y, pr->w, pr->h,
                       fg_rgb, 0u, 0.0f);
    } else {
        fm_style_panel(pidx, x0 + pr->x, y0 + pr->y, pr->w, pr->h,
                       bg_rgb, 0u, 0.0f);
    }
}

/* ---------- list / grid hide helpers ---------- */

static void fm_hide_list_widgets(void)
{
    int i, k;
    struct fm_widget_state *m = fm_state();
    for (i = 0; i < FM_VISIBLE_ROWS; ++i) {
        fm_hide_panel(P_ROW0 + i);
        if (i < 6) fm_hide_panel(P_SEP0 + i);
        for (k = 0; k < 4; ++k) fm_hide_panel(P_ROWICON0 + i * 4 + k);
        fm_hide_label(L_ROWICON0 + i);
        m->row_icon_last[i] = 0u;
        m->row_icon_dim_last[i] = 0u;
        fm_hide_label(L_ROW0 + i);
        fm_hide_label(L_VAL0 + i);
        fm_hide_label(L_ARROW0 + i);
    }
}

static void fm_hide_grid_widgets(void)
{
    int i;
    struct fm_widget_state *m = fm_state();
    m->grid_icon_used = 0u;
    m->grid_label_used = 0u;
    m->grid_aux_used = 0u;
    m->grid_vline_count = 0;
    m->grid_scroll_shown = 0;
    fm_hide_panel(P_GRID_SEL);
    for (i = 0; i < 4; ++i) fm_hide_panel(P_GRID_HLINE0 + i);
    for (i = 0; i < 15; ++i) fm_hide_panel(P_GRID_VLINE0 + i);
    for (i = 0; i < 20 * FM_GRID_PRIMS; ++i) fm_hide_panel(P_GRID_ICON0 + i);
    for (i = 0; i < 20; ++i) fm_hide_label(L_GRID0 + i);
    for (i = 0; i < 4; ++i) fm_hide_label(L_GRID_AUX0 + i);
    fm_hide_label(L_GRID_SEL);
}

static void fm_grid_hide_slot_icons(int slot)
{
    int k, base = P_GRID_ICON0 + slot * FM_GRID_PRIMS;
    for (k = 0; k < FM_GRID_PRIMS; ++k) fm_hide_panel(base + k);
}

static void fm_draw_grid_icon(int tile_slot, int icon, int cx, int cy,
                              uint32_t bg_rgb, uint32_t fg_rgb)
{
    int base = P_GRID_ICON0 + tile_slot * FM_GRID_PRIMS;
    int k, ix, iy;
    if (icon <= TILE_ICON_NONE || icon >= TILE_ICON_COUNT) {
        for (k = 0; k < FM_GRID_PRIMS; ++k) fm_hide_panel(base + k);
        return;
    }
    ix = cx - (int)g_grid_icon_wh[icon][0] / 2;
    iy = cy - (int)g_grid_icon_wh[icon][1] / 2;
    for (k = 0; k < FM_GRID_PRIMS; ++k)
        fm_draw_prim(base + k, ix, iy, &g_grid_icons[icon][k], bg_rgb, fg_rgb);
}

static void fm_center_fit_label(int lidx, int x0, int cw, int y,
                                char *dst, unsigned cap,
                                const char *txt, float scale, int large,
                                const unsigned char *tint)
{
    int w = 0, x, lw;
    int max_px = cw - 12;
    if (max_px < 12) max_px = 12;
    (void)fm_fit_text(dst, cap, txt ? txt : "", scale, large, max_px, &w);
    x = x0 + (cw - w) / 2;
    if (x < x0 + 4) x = x0 + 4;
    lw = w + 16;
    if (x + lw > x0 + cw + 2) lw = x0 + cw + 2 - x;
    if (lw < 8) lw = 8;
    fm_label(lidx, x, y, lw, 36, dst, scale, tint);
}

/* Left-aligned fitted label inside a grid tile (ICON_LABEL tiles). */
static void fm_left_fit_label(int lidx, int x, int y, int max_px,
                              char *dst, unsigned cap,
                              const char *txt, float scale, const unsigned char *tint)
{
    int w = 0;
    if (max_px < 12) max_px = 12;
    (void)fm_fit_text(dst, cap, txt ? txt : "", scale, 1, max_px, &w);
    fm_label(lidx, x, y, max_px + 12, 36, dst, scale, tint);
}

/* ---------- grid refresh ---------- */

static void fm_refresh_grid(struct fm_widget_state *m, const menu_state_t *s,
                            const menu_page_t *pg, int cur)
{
    const menu_grid_desc_t *gd = pg->grid;
    int i, k, idx;
    int vh = (int)gd->visible_rows;
    int scroll = s->grid_scroll;
    const unsigned char *tint = F_WHITE;
    uint32_t new_icons = 0u, new_labels = 0u, new_aux = 0u;
    int list_selected = (s->expand >= EXPAND_LIST);

    for (i = 1; i < vh; ++i)
        fm_style_panel(P_GRID_HLINE0 + (i - 1),
                       OV_GRID_X0 + 2, OV_GRID_Y0 + i * OV_GRID_ROW_PITCH - 1,
                       496, 1, 0x404040u, 0u, 0.0f);

    {
        int seg = 0;
        for (i = 0; i < vh; ++i) {
            int lr = scroll + i;
            int b;
            if (lr >= (int)gd->rows) continue;
            for (b = 0; b < (int)gd->cols - 1; ++b) {
                int spanned = 0;
                for (k = 0; k < pg->tile_count; ++k) {
                    const menu_tile_desc_t *t = &pg->tiles[k];
                    if ((int)t->row != lr) continue;
                    if ((int)t->col <= b && (int)t->col + (int)t->colspan > b + 1) {
                        spanned = 1;
                        break;
                    }
                }
                if (!spanned && seg < 15) {
                    fm_style_panel(P_GRID_VLINE0 + seg,
                                   OV_GRID_X0 + b * OV_GRID_COL_PITCH + OV_GRID_COL_W,
                                   OV_GRID_Y0 + i * OV_GRID_ROW_PITCH,
                                   1, OV_GRID_ROW_H, 0x404040u, 0u, 0.0f);
                    seg++;
                }
            }
        }
        for (i = seg; i < m->grid_vline_count && i < 15; ++i)
            fm_hide_panel(P_GRID_VLINE0 + i);
        m->grid_vline_count = seg;
    }

    {
        int sx, sy, sw, sh;
        if (list_selected && menu_grid_tile_rect(s, pg, cur, &sx, &sy, &sw, &sh))
            fm_style_panel(P_GRID_SEL, sx, sy, sw, sh, 0xAA3300u, 0xDD5500u, 1.0f);
        else
            fm_hide_panel(P_GRID_SEL);
    }

    for (idx = 0; idx <= pg->tile_count; ++idx) {
        int row, col, span, disp, icon, tx, ty, tw, th, vr, slot;
        const char *name = NULL, *val = NULL, *val2 = NULL;
        uint32_t bg, bit;
        int sel = (idx == cur);

        if (idx == pg->tile_count) {
            row = (int)gd->rows; col = 0; span = (int)gd->cols;
            disp = TILE_DISP_ICON_LABEL; icon = TILE_ICON_ENTER;
            name = OVL15_STOCK_RETURN_TEXT;
        } else {
            const menu_tile_desc_t *t = &pg->tiles[idx];
            row = (int)t->row; col = (int)t->col; span = (int)t->colspan;
            disp = (int)t->display; icon = (int)t->icon;
            name = ovl15_grid_string(t->name_off);
            val = ovl15_grid_string(t->value_off);
            val2 = ovl15_grid_string(t->value2_off);
        }
        vr = row - scroll;
        if (vr < 0 || vr >= vh) continue;
        if (!menu_grid_tile_rect(s, pg, idx, &tx, &ty, &tw, &th)) continue;
        bg = (sel && list_selected) ? 0xAA3300u : 0x222222u;
        slot = vr * 4 + col;
        if (slot < 0) slot = 0;
        if (slot > 19) slot = 19;
        bit = 1u << slot;

        if (disp == TILE_DISP_EMPTY) continue;

        if (disp == TILE_DISP_DUAL_VALUE) {
            if (val && val[0]) {
                fm_center_fit_label(L_GRID0 + slot, tx, OV_GRID_COL_W, ty + 22,
                                    m->t_grid[slot], (unsigned)sizeof m->t_grid[slot],
                                    val, FM_SC_GRID_VAL, 1, tint);
                new_labels |= bit;
            }
            if (val2 && val2[0]) {
                int a = (slot < 4) ? slot : 0;
                fm_center_fit_label(L_GRID_AUX0 + a, tx + OV_GRID_COL_PITCH, OV_GRID_COL_W,
                                    ty + 22, m->t_grid2[a], (unsigned)sizeof m->t_grid2[a],
                                    val2, FM_SC_GRID_VAL, 1, tint);
                new_aux |= 1u << a;
            }
            continue;
        }
        if (disp == TILE_DISP_ICON_LABEL) {
            const char *txt = name ? name : "";
            if (idx == pg->tile_count) {
                if (icon > TILE_ICON_NONE && icon < TILE_ICON_COUNT) {
                    fm_draw_grid_icon(slot, icon, tx + 28, ty + 38, bg, 0xDDDDDDu);
                    new_icons |= bit;
                }
                fm_left_fit_label(L_GRID0 + slot, tx + 48, ty + 22, tw - 56,
                                  m->t_grid[slot], (unsigned)sizeof m->t_grid[slot],
                                  txt, FM_SC_GRID_RET, tint);
                new_labels |= bit;
            } else {
                if (icon > TILE_ICON_NONE && icon < TILE_ICON_COUNT) {
                    int ix = tx + 9 + (int)g_grid_icon_wh[icon][0] / 2;
                    int iy = ty + 38;
                    fm_draw_grid_icon(slot, icon, ix, iy, bg, 0xDDDDDDu);
                    new_icons |= bit;
                }
                fm_left_fit_label(L_GRID0 + slot, tx + 46, ty + 22, tw - 52,
                                  m->t_grid[slot], (unsigned)sizeof m->t_grid[slot],
                                  txt, FM_SC_GRID_LBL, tint);
                new_labels |= bit;
            }
            continue;
        }
        if (disp == TILE_DISP_ICON_VALUE) {
            const char *txt = val ? val : "";
            if (icon > TILE_ICON_NONE && icon < TILE_ICON_COUNT)
                fm_draw_grid_icon(slot, icon, tx + tw / 2, ty + 20, bg, 0xDDDDDDu);
            else
                fm_draw_grid_icon(slot, TILE_ICON_NONE, tx + tw / 2, ty + 20, bg, 0xDDDDDDu);
            new_icons |= bit;
            if (txt[0]) {
                fm_center_fit_label(L_GRID0 + slot, tx, tw, ty + 39,
                                    m->t_grid[slot], (unsigned)sizeof m->t_grid[slot],
                                    txt, FM_SC_GRID_VAL, 1, tint);
                new_labels |= bit;
            }
            continue;
        }
        if (disp == TILE_DISP_ICON_ONLY) {
            if (icon > TILE_ICON_NONE && icon < TILE_ICON_COUNT)
                fm_draw_grid_icon(slot, icon, tx + tw / 2, ty + 38, bg, 0xDDDDDDu);
            else
                fm_draw_grid_icon(slot, TILE_ICON_NONE, tx + tw / 2, ty + 38, bg, 0xDDDDDDu);
            new_icons |= bit;
            continue;
        }
        /* TILE_DISP_VALUE */
        if (val && val[0]) {
            fm_center_fit_label(L_GRID0 + slot, tx, tw, ty + 23,
                                m->t_grid[slot], (unsigned)sizeof m->t_grid[slot],
                                val, FM_SC_GRID_VAL, 1, tint);
            new_labels |= bit;
        }
    }

    for (i = 0; i < 20; ++i) {
        uint32_t bit = 1u << i;
        if ((m->grid_icon_used & bit) && !(new_icons & bit)) fm_grid_hide_slot_icons(i);
        if ((m->grid_label_used & bit) && !(new_labels & bit)) fm_hide_label(L_GRID0 + i);
    }
    for (i = 0; i < 4; ++i) {
        uint32_t bit = 1u << i;
        if ((m->grid_aux_used & bit) && !(new_aux & bit)) fm_hide_label(L_GRID_AUX0 + i);
    }
    m->grid_icon_used = new_icons;
    m->grid_label_used = new_labels;
    m->grid_aux_used = new_aux;

    if (scroll + vh < menu_grid_total_rows(pg)) {
        fm_style_panel(P_SCROLL0, 378, 416, 20, 3, 0xDDDDDDu, 0u, 0.0f);
        fm_style_panel(P_SCROLL0 + 1, 383, 421, 10, 3, 0xDDDDDDu, 0u, 0.0f);
        m->grid_scroll_shown = 1;
    } else if (m->grid_scroll_shown) {
        fm_hide_panel(P_SCROLL0);
        fm_hide_panel(P_SCROLL0 + 1);
        m->grid_scroll_shown = 0;
    }
    fm_hide_label(L_GRID_SEL);
}

/* ---------- top bar breadcrumb ---------- */

static const char *fm_parent_page_name(const menu_category_t *cat, const menu_item_t *parent)
{
    int p, i;
    if (!cat || !parent || !cat->pages) return NULL;
    for (p = 0; p < cat->page_count; ++p) {
        const menu_page_t *pg = &cat->pages[p];
        if (!pg->items || pg->item_count <= 0) continue;
        for (i = 0; i < pg->item_count; ++i)
            if (&pg->items[i] == parent) return pg->name;
    }
    return NULL;
}

static void fm_build_crumb(const menu_state_t *s, const menu_category_t *cat,
                           const menu_page_t *pg, char *dst, unsigned cap)
{
    dst[0] = 0;
    fm_append(dst, cap, cat && cat->crumb_name ? cat->crumb_name : "");
    /* CATEGORY browsing: no page / tile / child content leaks into the crumb. */
    if (s->expand == EXPAND_COLLAPSED) return;
    if (s->depth) {
        const char *pp = fm_parent_page_name(cat, s->parent_item);
        const char *pn = s->parent_item && s->parent_item->name ? s->parent_item->name :
                         (pg && pg->name ? pg->name : "");
        if (pp && pp[0] && !(pn && fm_streq(pp, pn))) {
            fm_append(dst, cap, " > ");
            fm_append(dst, cap, pp);
        }
        if (pn && pn[0]) {
            fm_append(dst, cap, " > ");
            fm_append(dst, cap, pn);
        }
        return;
    }
    if (pg && pg->name && pg->name[0]) {
        fm_append(dst, cap, " > ");
        fm_append(dst, cap, pg->name);
    }
    if (s->expand >= EXPAND_LIST && menu_page_is_grid(pg)) {
        const char *tn = NULL;
        if (s->grid_cursor == pg->tile_count) tn = OVL15_STOCK_RETURN_TEXT;
        else if (s->grid_cursor >= 0 && s->grid_cursor < pg->tile_count)
            tn = ovl15_grid_string(pg->tiles[s->grid_cursor].name_off);
        if (tn && tn[0]) {
            fm_append(dst, cap, " > ");
            fm_append(dst, cap, tn);
        }
    }
}

/* ---------- full refresh ---------- */


/* OVL15I: official PUA icon codepoint for a live menu item (0 = official none /
 * unresolved; never a generic substitute). */
static uint16_t fm_row_icon_cp(const menu_item_t *it)
{
    ptrdiff_t d;
    if (!it) return 0u;
    d = (const menu_item_t *)it - g_live_items;
    if (d < 0 || d >= (ptrdiff_t)OVL15I_ROW_ICON_COUNT) return 0u;
    return g_ovl15i_row_icon_cp[d];
}

/* OVL15I: per-item text label x derived from the official glyph advance width
 * (calibrated on official A7CII screenshots; e.g. E662 -> 176, E381 -> 175,
 *  EB0F/E545 -> 166, E08C -> 179).  0 means no icon row. */
static uint16_t fm_row_icon_text_x(const menu_item_t *it)
{
    ptrdiff_t d;
    if (!it) return FM_ROW_TEXT_ICON_X;
    d = (const menu_item_t *)it - g_live_items;
    if (d < 0 || d >= (ptrdiff_t)OVL15I_ROW_ICON_COUNT) return FM_ROW_TEXT_ICON_X;
    return g_ovl15i_row_icon_text_x[d];
}
static int fm_row_icon_draw(int slot, int ry, uint16_t cp, int dim)
{
    struct fm_widget_state *m = fm_state();
    int j = L_ROWICON0 + slot;
    unsigned char *buf;
    char u[4];
    float sc[2] = {FM_ROWICON_SX, FM_ROWICON_SY};
    const unsigned char *tint = dim ? F_GRAY : F_WHITE;
    if (!cp) {
        if (m->row_icon_last[slot] != 0u) {
            fm_hide_label(j);
            m->row_icon_last[slot] = 0u;
        }
        return 0;
    }
    if (m->row_icon_last[slot] == cp && m->row_icon_dim_last[slot] == (unsigned char)dim)
        return 1;
    buf = m->l[j];
    if (!buf || !g_wapi.label_set_text || !g_w8.set_filter_color || !g_w8.set_local_scale)
        return 0;
    u[0] = (char)(0xE0u | ((cp >> 12) & 0x0Fu));
    u[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
    u[2] = (char)(0x80u | (cp & 0x3Fu));
    u[3] = 0;
    /* Geometry/size must be valid before the icon text is issued: a GEN_Label
     * that was hidden at 0x0 must never be asked to lay out a glyph. */
    g_wapi.widget_set_pos(buf, (const float[2]){(float)FM_ROWICON_X, (float)(ry + FM_ROWICON_Y_OFF)});
    g_wapi.label_set_size(buf, FM_ROWICON_SIZE, FM_ROWICON_SIZE);
    g_w8.set_local_scale(buf, sc);
    g_w8.set_filter_color(buf, tint);
    g_wapi.label_set_text(buf, u);
    for (unsigned k = 0; k < 3u; ++k) m->t_last[j][k] = u[k];
    m->t_last[j][3] = 0;
    m->lcache[j].geom_set = 0u;
    m->lcache[j].scale_set = 0u;
    m->lcache[j].tint_set = 0u;
    m->row_icon_last[slot] = cp;
    m->row_icon_dim_last[slot] = (unsigned char)dim;
    return 1;
}

int ovw_fullmenu_refresh(const menu_state_t *s)
{
    struct fm_widget_state *m = fm_state();
    /* OVL22 modular bridge: while an ABI page is visible this renderer is
     * delegated to the bridge hook; otherwise OVL21 rendering is unchanged. */
    if (g_bridge_refresh_hook) {
        int brc = g_bridge_refresh_hook();
        if (brc != OVW_FM_BRIDGE_PASSTHROUGH) return brc;
    }
    const menu_category_t *cat;
    const menu_page_t *pg;
    const menu_item_t *items;
    int real, total, cur, top, num = 1, den = 1, i;
    int page_x, page_w;
    int collapsed, tab_overview, list_selected, list_focused;
    int old_force, branch_changed;

    if (!m->created || !s) return OVW_FM_ERR_STATE;
    if (!g_wapi.label_set_text || !g_wapi.panel_set_color) return OVW_FM_ERR_API;
    if (s->category < 0 || s->category >= g_menu_category_count) return OVW_FM_ERR_CATEGORY;
    cat = &g_menu[s->category];
    if (!cat->pages || cat->page_count <= 0) return OVW_FM_ERR_PAGES;
    if (s->depth) {
        if (!s->child_page) return OVW_FM_ERR_CHILD;
    } else if (s->subtab < 0 || s->subtab >= cat->page_count) {
        return OVW_FM_ERR_SUBTAB;
    }
    pg = menu_current_page(s);
    if (!pg) return OVW_FM_ERR_PAGE;
    m->refresh_count++;

    items = pg->items;
    real = pg->item_count;
    if (real < 0) real = 0;
    total = menu_page_display_count(pg);
    cur = menu_page_cursor(s);
    top = menu_page_first_visible(s);
    collapsed = (s->expand == EXPAND_COLLAPSED);
    /* OVL15 CATEGORY/SUBTAB presentation: full secondary names, no level-3. */
    tab_overview = (s->expand == EXPAND_COLLAPSED || s->expand == EXPAND_SUBTAB);
    list_selected = (s->expand >= EXPAND_LIST);
    list_focused = list_selected;

    old_force = m->force_text;
    branch_changed = (m->branch_epoch_last != s->branch_epoch);
    if (branch_changed) {
        /* Category/subtab switch: clear every old level-3/4 widget and force
         * cached label strings to be re-issued for the new branch. */
        m->branch_epoch_last = s->branch_epoch;
        fm_hide_list_widgets();
        fm_hide_grid_widgets();
        m->force_text = 1;
    }

    /* Opaque full-screen background + top bar (top-left geometry unchanged). */
    fm_style_panel(P_BG, 0, 0, OV_FB_W, OV_FB_H, 0x111111u, 0u, 0.0f);
    fm_style_panel(P_TOP, 0, 0, OV_FB_W, FM_TOP_H, 0x000000u, 0u, 0.0f);

    /* Page counter is third-level chrome: hidden in CATEGORY and SUBTAB;
     * restored for LIST/VALUE exactly as OVL12. */
    if (tab_overview) {
        m->t_page[0] = 0;
        fm_hide_label(L_PAGE);
        page_x = FM_SAFE_R + 4;
        page_w = 0;
    } else {
        menu_page_screen_index(s, &num, &den);
        m->t_page[0] = 0;
        {
            unsigned n = fm_putu(m->t_page, 0u, (unsigned)sizeof m->t_page, (unsigned)num);
            n = fm_putc(m->t_page, n, (unsigned)sizeof m->t_page, '/');
            (void)fm_putu(m->t_page, n, (unsigned)sizeof m->t_page, (unsigned)den);
        }
        page_w = fm_measure_px(m->t_page, FM_SC_PAGE, 0);
        page_x = FM_SAFE_R - page_w;
        if (page_x < 470) page_x = 470;
        fm_label(L_PAGE, page_x - 4, 5, page_w + 8, 26, m->t_page, FM_SC_PAGE, F_WHITE);
    }

    /* Breadcrumb inside the safe area, truncated before the page counter. */
    {
        char full[160];
        int max_crumb = page_x - FM_CRUMB_GAP - FM_SAFE_L;
        int cw = 0;
        if (max_crumb < 120) max_crumb = 120;
        fm_build_crumb(s, cat, pg, full, (unsigned)sizeof full);
        (void)fm_fit_text(m->t_crumb, (unsigned)sizeof m->t_crumb, full,
                          FM_SC_TITLE, 0, max_crumb, &cw);
        fm_label(L_CRUMB, FM_SAFE_L, 2, max_crumb, 30, m->t_crumb, FM_SC_TITLE, F_WHITE);
    }

    /* Left rail: eight native GEN_Label glyphs; the eight color Panels remain.
     * Follow OVL14 create_all/glyphs_set: fontID at +0x2b4, font pointer at
     * +0x1f4, UTF-8 PUA text and white tint. Only the 8 glyphs change when the
     * active category / focus-ring class changes; no per-frame rebuild. */
    {
        int rail_class = s->category |
                         ((collapsed && s->focus == FOCUS_CATEGORY) ? 8 : 0);
        if (m->rail_class_last != rail_class && s->category >= 0 && s->category < 8) {
            float sc[2] = {FM_RAIL_SCALE, FM_RAIL_SCALE_Y};
            if (m->native_rail) {
                /* OVL21 native rail owns the eight 48x48 cells.  Hide both
                 * OVL20 layers (fill panels + glyph labels) so no glyph or
                 * opaque panel bleeds through the stock RGBA4444 composite. */
                for (i = 0; i < 8; ++i) {
                    fm_hide_panel(P_SIDE0 + i);
                    fm_hide_label(L_RAIL0 + i);
                }
                m->rail_class_last = rail_class;
            } else {
            for (i = 0; i < 8; ++i) {
                int j = L_RAIL0 + i;
                int active = (i == s->category);
                int ci = active ? (8 + i) : i;
                int cy = FM_SIDE_Y0 + i * FM_SIDE_CELL_H;
                float px = (float)FM_SIDE_X + G_RAIL_DX[ci];
                float py = (float)cy + G_RAIL_DY[ci];
                unsigned char *buf = m->l[j];
                volatile uint32_t *attr = (volatile uint32_t *)(void *)(buf + FM_LABEL_ATTR_OFF);
                volatile uint32_t *fp = (volatile uint32_t *)(void *)(buf + FM_LABEL_FONT_PTR_OFF);
                uint32_t cp = (active ? 0xE010u : FM_RAIL_PUA) + (uint32_t)i;
                const unsigned char *tint = active ?
                    G_RAIL_TINT_ACCENT[i] : G_RAIL_TINT_IDLE[i];
                char u[4];
                if (!buf || !g_wapi.label_set_text || !g_w8.set_filter_color ||
                    !g_w8.set_local_scale) return OVW_FM_ERR_API;
                if (*(const volatile uint32_t *)(const void *)attr != FM_RAIL_FONT || !*fp)
                    return OVW_FM_ERR_API;
                /* Layer B only.  Official raw cells and 161 stable official
                 * reference pages contain zero bright border pixels: there is
                 * no white 2px focus frame around the rail tile.  The old
                 * OVL15R #FFFFFF edge was not an official colour layer. */
                fm_style_panel(P_SIDE0 + i, 0, cy, FM_SIDE_W, FM_SIDE_CELL_H,
                               active ? G_RAIL_ACCENT[i] : G_RAIL_IDLE[i], 0u, 0.0f);
                /* OVL14 encode_pua: U+E000+i normal, U+E010+i selected. */
                u[0] = (char)(0xE0u | ((cp >> 12) & 0x0Fu));
                u[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
                u[2] = (char)(0x80u | (cp & 0x3Fu));
                u[3] = 0;
                g_wapi.label_set_text(buf, u);
                /* These are icon slots, not ordinary text: update the desired
                 * glyph even when a later regular-label pass restores its cache. */
                for (unsigned k = 0; k < 3u; ++k) m->t_last[j][k] = u[k];
                m->t_last[j][3] = 0;
                g_wapi.widget_set_pos(buf, (const float[2]){px, py});
                g_wapi.label_set_size(buf, 54.0f, 54.0f);
                if (g_w8.label_set_font_size)
                    g_w8.label_set_font_size(buf, FM_RAIL_FONT_SIZE);
                if (g_w8.label_set_font_style)
                    g_w8.label_set_font_style(buf, FM_RAIL_FONT_STYLE);
                g_w8.set_local_scale(buf, sc);
                /* Layer F: per-state official foreground tint.  Normal Home
                 * and selected Home both use black; selected Home's white
                 * background is Layer B showing around and through the glyph. */
                g_w8.set_filter_color(buf, tint);
                m->lcache[j].geom_set = 0u;
                m->lcache[j].scale_set = 0u;
                m->lcache[j].tint_set = 0u;
                if (*(const volatile uint32_t *)(const void *)attr != FM_RAIL_FONT || !*fp)
                    return OVW_FM_ERR_API;
            }
            }
            m->rail_class_last = rail_class;
            if (!m->native_rail) m->rail_static_updates++;
        }
    }

    /* Secondary tabs.
     *   CATEGORY / SUBTAB: full-width complete-name overview.  P_SUBBG spans
     *     x48..639, P_DIVIDER is hidden, P_TABFOCUS highlights only the focused
     *     SUBTAB row, and each 27x27 number badge is followed by the complete
     *     UTF-8 secondary tab name (same font bucket/scale as list names).
     *   LIST / VALUE: OVL12's confirmed narrow x48..134 numbered rail; the
     *     first-character short-label rule is confined to this branch. */
    if (tab_overview) {
        fm_hide_panel(P_DIVIDER);
        fm_style_panel(P_SUBBG, FM_TAB_X, FM_LIST_Y0, FM_TAB_W, 384,
                       0x222222u, 0u, 0.0f);
        if (s->expand == EXPAND_SUBTAB && s->focus == FOCUS_SUBTAB &&
            s->subtab >= 0 && s->subtab < cat->page_count && s->subtab < 7) {
            fm_style_panel(P_TABFOCUS, FM_TAB_FOCUS_X,
                           FM_LIST_Y0 + s->subtab * FM_ROW_H,
                           FM_TAB_FOCUS_W, FM_ROW_BODY_H,
                           0xAA3300u, 0xDD5500u, 1.0f);
        } else {
            fm_hide_panel(P_TABFOCUS);
        }
        for (i = 0; i < 7; ++i) {
            int ry = FM_LIST_Y0 + i * FM_ROW_H;
            if (i < cat->page_count && i < 7) {
                int active = (i == s->subtab);
                const unsigned char *txt_tint = active ? F_WHITE : F_SOFT;
                const char *pname = (cat->pages[i].name && cat->pages[i].name[0]) ?
                                    cat->pages[i].name : "";
                int nw = 0;
                (void)fm_fit_tab_full_name(m->t_tabtxt[i],
                                           (unsigned)sizeof m->t_tabtxt[i],
                                           pname, &nw);
                (void)nw;
                fm_style_tab_badge(i, ry, active, (int)s->category);
                fm_draw_tab_badge_digit(i, ry, active, (int)s->category,
                                        (unsigned)(i + 1));
                /* Full name label box spans x116..629, crossing FM_LIST_X and
                 * extending into the original right-content region. */
                fm_label(L_TABTXT0 + i, FM_TAB_NAME_X, ry + 5, FM_TAB_NAME_W,
                         36, m->t_tabtxt[i], FM_SC_TAB, txt_tint);
            } else {
                fm_hide_tab_badge(i);
                fm_hide_label(L_TABNUM0 + i);
                fm_hide_label(L_TABTXT0 + i);
            }
        }
    } else {
        fm_hide_panel(P_TABFOCUS);
        fm_style_panel(P_SUBBG, FM_SUB_X, FM_LIST_Y0, FM_SUB_W, 384,
                       0x111111u, 0u, 0.0f);
        fm_style_panel(P_DIVIDER, FM_DIV_X, FM_LIST_Y0, FM_DIV_W, 384,
                       0x333333u, 0u, 0.0f);
        for (i = 0; i < 7; ++i) {
            int ry = FM_LIST_Y0 + i * FM_ROW_H;
            if (i < cat->page_count && i < 7) {
                int active = (s->expand >= EXPAND_SUBTAB && i == s->subtab);
                const unsigned char *txt_tint = active ? F_WHITE : F_GRAY;
                char rawtab[40];
                fm_style_tab_badge(i, ry, active, (int)s->category);
                fm_draw_tab_badge_digit(i, ry, active, (int)s->category,
                                        (unsigned)(i + 1));
                fm_copy_list_rail_short(rawtab, (unsigned)sizeof rawtab,
                                        (cat->pages[i].name && cat->pages[i].name[0]) ?
                                        cat->pages[i].name : "");
                fm_label(L_TABTXT0 + i, 100, ry + 5, 34, 36, rawtab, FM_SC_TAB, txt_tint);
            } else {
                fm_hide_tab_badge(i);
                fm_hide_label(L_TABNUM0 + i);
                fm_hide_label(L_TABTXT0 + i);
            }
        }
    }

    /* Right pane: expansion depth controls exactly what is drawn. */
    fm_hide_panel(P_SCROLL0);
    fm_hide_panel(P_SCROLL0 + 1);
    if (tab_overview) {
        /* CATEGORY and SUBTAB: hide every third-level object with zero size,
         * including P_LISTBG; no blank third-level backdrop may reserve the
         * right pane.  The full-width secondary tab list above owns the area. */
        fm_hide_list_widgets();
        fm_hide_grid_widgets();
        fm_hide_panel(P_LISTBG);
    } else if (!s->depth && menu_page_is_grid(pg)) {
        fm_hide_list_widgets();
        fm_style_panel(P_LISTBG, FM_LIST_X, FM_LIST_Y0, FM_LIST_W, 384, 0x222222u, 0u, 0.0f);
        fm_refresh_grid(m, s, pg, cur);
    } else {
        int value_focus_panel = 0;
        int vf_x = 0, vf_y = 0, vf_w = 0;
        fm_hide_grid_widgets();
        fm_style_panel(P_LISTBG, FM_LIST_X, FM_LIST_Y0, FM_LIST_W, 384, 0x222222u, 0u, 0.0f);
        for (i = 0; i < FM_VISIBLE_ROWS; ++i) {
            int idx = top + i;
            int ry = FM_LIST_Y0 + i * FM_ROW_H;
            int sel = list_selected && (idx == cur);
            int has = 0, synth = 0;
            const menu_item_t *it = NULL;
            const char *name = NULL;
            int dim = 0;
            uint16_t row_icon_cp = 0u;

            if (idx >= 0 && idx < real && items) {
                it = &items[idx];
                name = it->name;
                has = 1;
                dim = fm_row_dim(s, pg, it, idx);
                row_icon_cp = fm_row_icon_cp(it);
            } else if (idx == real && idx < total) {
                name = s->depth ? OVL15_DEPTH_RETURN_TEXT : OVL15_STOCK_RETURN_TEXT;
                has = 1;
                synth = 1;
                dim = 0;
                row_icon_cp = 0u;
            }

            if (has) {
                uint32_t row_bg = sel ? 0xAA3300u : 0x222222u;
                (void)row_bg;
                const unsigned char *name_tint = dim ? F_GRAY : F_WHITE;
                const unsigned char *val_tint = sel ? F_WHITE : (dim ? F_GRAY : F_ORANGE);
                const unsigned char *arrow_tint = sel ? F_WHITE : (dim ? F_GRAY : F_ORANGE);
                int show_value = (!synth && it && it->kind != ITEM_ARROW && it->value && it->value[0]);
                int show_arrow = (!it && synth) || (it && it->kind == ITEM_ARROW);
                int val_w = 0, val_x = 0, name_w = 0, name_max;
                int k;

                if (sel)
                    fm_style_panel(P_ROW0 + i, FM_ROW_X - 1, ry, FM_ROW_W + 2, 53,
                                   0xAA3300u, 0xDD5500u, 1.0f);
                else
                    fm_style_panel(P_ROW0 + i, FM_ROW_X, ry, FM_ROW_W, FM_ROW_BODY_H,
                                   0x222222u, 0u, 0.0f);
                if (i < 6) {
                    if (!sel)
                        fm_style_panel(P_SEP0 + i, FM_SEP_X, ry + FM_ROW_BODY_H,
                                       FM_SEP_W, 1, 0x444444u, 0u, 0.0f);
                    else
                        fm_hide_panel(P_SEP0 + i);
                }
                for (k = 0; k < 4; ++k) fm_hide_panel(P_ROWICON0 + i * 4 + k);
                (void)fm_row_icon_draw(i, ry, row_icon_cp, dim);

                if (show_value) {
                    (void)fm_fit_text(m->t_val[i], (unsigned)sizeof m->t_val[i], it->value,
                                      FM_SC_VALUE, 1, FM_VAL_MAX_PX, &val_w);
                    val_x = FM_VAL_RIGHT - val_w;
                    if (val_x < 360) val_x = 360;
                }
                {
                    int text_x = FM_ROW_TEXT_NOICON_X;
                    if (row_icon_cp) {
                        int tx = (int)fm_row_icon_text_x(it);
                        text_x = (tx > 0) ? tx : FM_ROW_TEXT_ICON_X;
                    }
                    if (show_value) name_max = val_x - 14 - text_x;
                    else if (show_arrow) name_max = 600 - 14 - text_x;
                    else name_max = 632 - 12 - text_x;
                    if (name_max < 80) name_max = 80;
                    (void)fm_fit_text(m->t_row[i], (unsigned)sizeof m->t_row[i], name ? name : "",
                                      FM_SC_LIST, 1, name_max, &name_w);
                    fm_label(L_ROW0 + i, text_x, ry + 5, name_max + 14, 36, m->t_row[i],
                             FM_SC_LIST, name_tint);
                }
                if (show_value) {
                    int vlw = val_w + 16;
                    if (val_x - 4 + vlw > 638) vlw = 638 - (val_x - 4);
                    if (vlw < 8) vlw = 8;
                    fm_label(L_VAL0 + i, val_x - 4, ry + 5, vlw, 36,
                             m->t_val[i], FM_SC_VALUE, val_tint);
                    if (sel && s->expand == EXPAND_VALUE) {
                        value_focus_panel = 1;
                        vf_x = val_x - 8;
                        vf_y = ry + 4;
                        vf_w = val_w + 16;
                    }
                } else {
                    fm_hide_label(L_VAL0 + i);
                }
                if (show_arrow) {
                    fm_label(L_ARROW0 + i, 608, ry + 2, 26, 30, ">",
                             FM_SC_ARROW, arrow_tint);
                } else {
                    fm_hide_label(L_ARROW0 + i);
                }
            } else {
                fm_hide_panel(P_ROW0 + i);
                if (i < 6) fm_hide_panel(P_SEP0 + i);
                {
                    int k;
                    for (k = 0; k < 4; ++k) fm_hide_panel(P_ROWICON0 + i * 4 + k);
                }
                if (m->row_icon_last[i] != 0u) { fm_hide_label(L_ROWICON0 + i); m->row_icon_last[i] = 0u; }
                fm_hide_label(L_ROW0 + i);
                fm_hide_label(L_VAL0 + i);
                fm_hide_label(L_ARROW0 + i);
            }
        }
        /* Fourth-level value focus: white 2 px box on a deep fill.  Applies to
         * a top-level level-3 value item and to the concrete child settings page. */
        if (value_focus_panel)
            fm_style_panel(P_GRID_SEL, vf_x, vf_y, vf_w, 44, 0x111111u, 0xFFFFFFu, 2.0f);
        else
            fm_hide_panel(P_GRID_SEL);
        if (top + FM_VISIBLE_ROWS < total) {
            fm_style_panel(P_SCROLL0, 378, 416, 20, 3, 0xDDDDDDu, 0u, 0.0f);
            fm_style_panel(P_SCROLL0 + 1, 383, 421, 10, 3, 0xDDDDDDu, 0u, 0.0f);
        }
    }

    /* Bottom bar copied from reference 566, with the adjacent reference
     * question-mark component deliberately excluded:
     *   [traced wheel/page icon] 页面   [traced delete][three bars]   [MENU] 关闭
     * Background, traced icons and MENU button are static Panels: style them
     * once at first presentation, never rebuild them on every refresh. */
    if (!m->bottom_static_inits) {
        int g, k;
        fm_style_panel(P_BOTTOM, 0, FM_BOTTOM_Y, OV_FB_W, FM_BOTTOM_H,
                       0x000000u, 0u, 0.0f);
        for (g = 0; g < 3; ++g) {
            int st = (int)g_ovl15_bot_rect_start[g];
            int n = (int)g_ovl15_bot_rect_count[g];
            int ox = (int)g_ovl15_bot_origin_x[g];
            int oy = (int)g_ovl15_bot_origin_y[g];
            for (k = 0; k < n; ++k) {
                const ovl15_mask_rect_t *r = &g_ovl15_bot_rects[st + k];
                fm_style_panel(P_BOTICON0 + st + k, ox + (int)r->x, oy + (int)r->y,
                               (int)r->w, (int)r->h, 0xDDDDDDu, 0u, 0.0f);
            }
        }
        fm_style_panel(P_BOT_MENU, 526, 443, 32, 26, 0xDDDDDDu, 0u, 0.0f);
        m->bottom_static_inits = 1;
    }
    fm_label(L_BTN0, 310, 438, 64, 28, "页面", FM_SC_BOTTOM, F_WHITE);
    fm_label(L_BTN0 + 1, 561, 438, 64, 28, "关闭", FM_SC_BOTTOM, F_WHITE);
    fm_label(L_BTN0 + 2, 527, 446, 44, 26, "MENU", FM_SC_MENU, F_BLACK);

#ifdef OVL15_FONT_SWEEP
    {
        const char *sp = g_ovl15_sweep;
        int k;
        for (k = 0; k < P_COUNT; ++k) fm_hide_panel(k);
        fm_style_panel(P_TOP, 0, 0, 640, 480, 0x000000u, 0u, 0.0f);
        for (k = 0; k < L_COUNT; ++k) fm_hide_label(k);
        m->force_text = 1;
        for (k = 0; k < L_COUNT && *sp; ++k) {
            char *buf = m->t_last[k];
            unsigned out = 0u, cp;
            int cnt = 0;
            while (*sp && cnt < 10) {
                unsigned n = fm_utf8_next(sp, &cp);
                unsigned j;
                if (!n) break;
                if (out + n + 1u >= 64u) break;
                for (j = 0; j < n; ++j) buf[out++] = *sp++;
                cnt++;
            }
            buf[out] = 0;
            {
                int col = k % 4;
                int row = k / 4;
                fm_label(k, 6 + col * 160, 8 + row * 46, 154, 24, buf, 0.68f, F_WHITE);
            }
        }
        m->force_text = 0;
    }
#endif

    m->force_text = old_force;
    return OVW_FM_OK;
}

void ovw_fullmenu_set_native_rail(int on)
{
    struct fm_widget_state *m = fm_state();
    int v = on ? 1 : 0;
    if (m->native_rail != v) {
        m->native_rail = v;
        m->rail_class_last = -1; /* force rail panels/glyphs hide or restore on next refresh */
    }
}

int ovw_fullmenu_native_rail(void) { return fm_state()->native_rail; }

void ovw_fullmenu_raise(void)
{
    struct fm_widget_state *m = fm_state();
    if (m->created && m->layer && g_wapi.layer_move_last) {
        g_wapi.layer_move_last(m->layer);
        m->raise_count++;
        m->moved_last = 1;
        ovl21_native_raise(); /* transparent native rail layer above the menu layer */
    }
}
int ovw_fullmenu_raise_count(void) { return (int)fm_state()->raise_count; }

void ovw_fullmenu_force_text(int on) { fm_state()->force_text = on ? 1 : 0; }

int ovw_fullmenu_show(const menu_state_t *s, int on)
{
    struct fm_widget_state *m = fm_state();
    int rc;
    if (!on) {
        if (m->created && m->layer && g_wapi.layer_set_active)
            g_wapi.layer_set_active(m->layer, 0);
        m->shown = 0;
        m->hidden = 0;
        return 0;
    }
    if (!s) {
        ovl5a_trace(FM_T_F1RT, (uint32_t)(int32_t)-1);
        return -1;
    }
    if (!m->created) {
        rc = fm_create_layer_and_widgets();
        if (rc != 0) {
            ovl5a_trace(FM_T_F1RT, (uint32_t)rc);
            return rc;
        }
    }
    rc = ovw_fullmenu_refresh(s);
    if (rc != OVW_FM_OK) {
        m->shown = 0;
        ovl5a_trace(FM_T_F1RT, (uint32_t)rc);
        return rc;
    }
    if (!m->moved_last) {
        ovl5a_trace(FM_T_F1RC, 0u);
        ovl5a_trace(FM_T_M1LB, (uint32_t)(uintptr_t)m->layer);
        m->moved_last = 1;
    }
    /* Always re-assert top z-order on show/re-entry: the stock UI may have
     * created new layers while we were suspended. */
    ovw_fullmenu_raise();
    ovl5a_trace(FM_T_M1LA, (uint32_t)(uintptr_t)m->layer);
    ovl5a_trace(FM_T_A1SB, (uint32_t)(uintptr_t)m->layer);
    g_wapi.layer_set_active(m->layer, 1);
    ovl5a_trace(FM_T_A1SA, (uint32_t)(uintptr_t)m->layer);
    m->shown = 1;
    m->hidden = 0;
    ovl5a_trace(FM_T_F1RT, 0u);
    return 0;
}

int ovw_fullmenu_active(void)
{
    struct fm_widget_state *m = fm_state();
    return m->created && m->shown && !m->hidden && m->layer != NULL;
}

int ovw_fullmenu_created(void) { return fm_state()->created; }
int ovw_fullmenu_panel_count(void) { return fm_state()->panel_count; }
int ovw_fullmenu_label_count(void) { return fm_state()->label_count; }
int ovw_fullmenu_rail_static_updates(void) { return fm_state()->rail_static_updates; }
int ovw_fullmenu_bottom_static_inits(void) { return fm_state()->bottom_static_inits; }
unsigned ovw_fullmenu_refresh_count(void) { return fm_state()->refresh_count; }

/* ========================================================================
 * OVL22 modular page bridge helpers (additive; compiled into the OVL22 copy
 * only).  These let the ABI v1.1 backend reuse the OVL21 native GEN_Panel /
 * GEN_Label pool and its calibrated font metrics without touching the OVL21
 * menu state machine.  When the bridge is inactive none of these functions
 * are called and OVL21 rendering is byte-for-byte unchanged.
 * ===================================================================== */

void ovw_fullmenu_bridge_set_refresh_hook(int (*fn)(void))
{
    g_bridge_refresh_hook = fn;
}

float ovw_fullmenu_bridge_style_scale(uint16_t abi_text_style)
{
    /* ABI page text styles -> OVL21 native font buckets/scales. */
    switch (abi_text_style) {
    case 1u: return FM_SC_TITLE;   /* PAGE_TEXT_TITLE        */
    case 2u: return FM_SC_LIST;    /* PAGE_TEXT_LABEL        */
    case 3u: return FM_SC_VALUE;   /* PAGE_TEXT_VALUE        */
    case 4u: return FM_SC_LIST;    /* PAGE_TEXT_HINT         */
    case 5u: return FM_SC_TITLE;   /* PAGE_TEXT_DIALOG_TITLE */
    default: return FM_SC_LIST;
    }
}

uint32_t ovw_fullmenu_bridge_measure(uint16_t abi_text_style, const char *utf8)
{
    int w;
    if (!utf8 || !utf8[0]) return 0u;
    w = fm_measure_px(utf8, ovw_fullmenu_bridge_style_scale(abi_text_style), 1);
    return (w > 0) ? (uint32_t)w : 0u;
}

static void fm_bridge_tint(uint32_t rgb, unsigned char out[4])
{
    uint32_t r = (rgb >> 16) & 0xFFu;
    uint32_t g = (rgb >> 8) & 0xFFu;
    uint32_t b = rgb & 0xFFu;
    /* Native label colour is tint * 221 / 255; pre-compensate to land on the
     * requested opaque RGB while keeping the stock multiplicative filter. */
    r = (r * 255u + 110u) / 221u; if (r > 255u) r = 255u;
    g = (g * 255u + 110u) / 221u; if (g > 255u) g = 255u;
    b = (b * 255u + 110u) / 221u; if (b > 255u) b = 255u;
    out[0] = (unsigned char)r;
    out[1] = (unsigned char)g;
    out[2] = (unsigned char)b;
    out[3] = 255u;
}

int ovw_fullmenu_bridge_panel(int slot, int x, int y, int w, int h,
                              uint32_t fill_rgb, uint32_t edge_rgb, float edge_w)
{
    struct fm_widget_state *m = fm_state();
    if (slot < 0 || slot >= P_COUNT || !m->p[slot]) return -1;
    if (w <= 0 || h <= 0) { fm_hide_panel(slot); return 0; }
    fm_style_panel(slot, x, y, w, h,
                   fill_rgb & 0xFFFFFFu, edge_rgb & 0xFFFFFFu, edge_w);
    return 0;
}

int ovw_fullmenu_bridge_hide_panel(int slot)
{
    struct fm_widget_state *m = fm_state();
    if (slot < 0 || slot >= P_COUNT || !m->p[slot]) return -1;
    fm_hide_panel(slot);
    return 0;
}

/* OVL24 calibrated native advance.  Values are measured from fresh QEMU
 * frames of the stock GEN_Label font buckets:
 *   large bucket (label box h>=36): CJK 27.2 px/scale, digit 13.2, letter 14.4
 *   small bucket (label box h<36): CJK 20.8 px/scale, digit 10.4, letter 11.2
 * The measured advance is used for right/centre alignment and overflow
 * checks; the old conservative x1.05 large-bucket estimate is retained only
 * by the legacy ovw_fullmenu_bridge_measure()/fit_label() path. */
uint32_t ovw_fullmenu_bridge_advance(const char *txt, float scale, int large_bucket)
{
    float sum = 0.0f;
    uint32_t cp;
    if (!txt || !txt[0]) return 0u;
    while (*txt) {
        unsigned n = fm_utf8_next(txt, &cp);
        float w;
        if (!n) break;
        if (cp == ' ') w = large_bucket ? 8.0f : 5.5f;
        else if (cp < 0x80u) {
            if (cp >= '0' && cp <= '9') w = large_bucket ? 13.2f : 10.4f;
            else if ((cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z')) w = large_bucket ? 14.4f : 11.2f;
            else if (cp == '>' || cp == '<' || cp == '/' || cp == '.' || cp == ':' || cp == ',' || cp == '-' || cp == '+' || cp == '(' || cp == ')') w = large_bucket ? 10.4f : 10.2f;
            else w = large_bucket ? 12.0f : 10.0f;
        } else if (cp == 0x00B1u) w = large_bucket ? 22.0f : 15.0f;
        else if (cp == 0x00B7u) w = large_bucket ? 10.0f : 8.0f;
        else if (cp == 0x2026u) w = large_bucket ? 27.0f : 20.8f;
        else if (cp >= 0x2E80u || cp == 0x2605u) w = large_bucket ? 27.2f : 20.8f;
        else w = large_bucket ? 14.0f : 11.0f;
        sum += w;
        txt += n;
    }
    return (uint32_t)(sum * scale + 0.5f);
}

void ovw_fullmenu_bridge_text_sync(int slot)
{
    fm_text_sync(slot);
}

extern int ovl22_bridge_staging(void);
static int fm_bridge_emit_label(int slot, int lx, int y, int box_w, int h,
                                const char *txt, float scale, uint32_t rgb,
                                uint32_t flags)
{
    struct fm_widget_state *m = fm_state();
    unsigned char tint[4];
    int old_sync;
    if (slot < 0 || slot >= L_COUNT || !m->l[slot]) return -1;
    if (!txt || !txt[0]) { fm_hide_label(slot); return 0; }
    fm_bridge_tint(rgb, tint);
    if ((flags & OVW_FM_BRIDGE_FLAG_DISABLED) != 0u) fm_bridge_tint(0x777777u, tint);
    /* OVL24 staging renders new-page labels invisibly while the previous page
     * stays intact; the reveal frame flips them to full alpha. */
    if (ovl22_bridge_staging()) tint[3] = 0u;
    old_sync = m->bridge_sync;
    m->bridge_sync = 1;
    fm_label(slot, lx, y, box_w, h, txt, scale, tint);
    m->bridge_sync = old_sync;
    return 0;
}

int ovw_fullmenu_bridge_label(int slot, int x, int y, int w, int h,
                              const char *txt, float scale, uint32_t rgb,
                              uint32_t flags)
{
    if (slot < 0 || slot >= L_COUNT) return -1;
    return fm_bridge_emit_label(slot, x, y, w, h, txt, scale, rgb, flags);
}

int ovw_fullmenu_bridge_label_cal(int slot, int x, int y, int w, int h,
                                  const char *txt, float scale, uint32_t rgb,
                                  uint32_t flags)
{
    int large = (h >= 36) ? 1 : 0;
    uint32_t adv_u;
    int adv, lx, box_w;
    if (slot < 0 || slot >= L_COUNT) return -1;
    if (!txt || !txt[0]) { fm_hide_label(slot); return 0; }
    adv_u = ovw_fullmenu_bridge_advance(txt, scale, large);
    adv = (int)adv_u;
    if (w > 0 && adv > w) {
        float shrunk = scale * ((float)w / (float)adv);
        if (shrunk < 0.45f) shrunk = 0.45f;
        scale = shrunk;
        adv_u = ovw_fullmenu_bridge_advance(txt, scale, large);
        adv = (int)adv_u;
        if (adv > w) adv = w;
    }
    box_w = adv + 16;
    if ((flags & OVW_FM_BRIDGE_FLAG_ALIGN_RIGHT) != 0u) {
        /* Observed native ink right edge is ~3 px before the advance end. */
        lx = x + w - adv + 3;
        if (lx < x) lx = x;
    } else if ((flags & OVW_FM_BRIDGE_FLAG_ALIGN_CENTER) != 0u) {
        lx = x + (w - adv) / 2;
        if (lx < x) lx = x;
    } else {
        lx = x;
    }
    if (fm_bridge_emit_label(slot, lx, y, box_w, h, txt, scale, rgb, flags) != 0) return -1;
    return adv;
}

int ovw_fullmenu_bridge_fit_label(int slot, int x, int y, int w, int h,
                                  const char *src, float scale, uint32_t rgb,
                                  uint32_t flags)
{
    /* Legacy conservative path (unused by the OVL24 backend). */
    char buf[160];
    int px = 0;
    int lx = x;
    if (slot < 0 || slot >= L_COUNT) return -1;
    if (!src || !src[0]) { fm_hide_label(slot); return 0; }
    (void)fm_fit_text(buf, (unsigned)sizeof buf, src, scale, 1, w, &px);
    if ((flags & OVW_FM_BRIDGE_FLAG_ALIGN_RIGHT) != 0u && px > 0 && px < w) lx = x + (w - px);
    return fm_bridge_emit_label(slot, lx, y, w, h, buf, scale, rgb, flags);
}
int ovw_fullmenu_bridge_hide_label(int slot)
{
    struct fm_widget_state *m = fm_state();
    if (slot < 0 || slot >= L_COUNT || !m->l[slot]) return -1;
    fm_hide_label(slot);
    return 0;
}

/* OVL24: park a label off-screen WITHOUT clearing its text.  The native
 * glyph texture stays cached, so re-showing the same page/bank on a later
 * frame needs no setTextDirect and has no one-present rasterisation lag. */
int ovw_fullmenu_bridge_park_label(int slot)
{
    struct fm_widget_state *m = fm_state();
    int w, h;
    if (slot < 0 || slot >= L_COUNT || !m->l[slot]) return -1;
    w = (int)m->lcache[slot].w;
    h = (int)m->lcache[slot].h;
    if (w <= 0) w = 16;
    if (h <= 0) h = 16;
    fm_place_label(slot, -1200, -1200, w, h);
    return 0;
}

/* Invalidate every geometry/text/colour cache so a later OVL21 refresh
 * re-issues all native setters after the bridge has repurposed the pool. */
void ovw_fullmenu_bridge_reset_cache(void)
{
    struct fm_widget_state *m = fm_state();
    int i;
    for (i = 0; i < P_COUNT; ++i) {
        m->pcache[i].geom_set = 0u;
        m->pcache[i].fill_set = 0u;
        m->pcache[i].edge_set = 0u;
    }
    for (i = 0; i < L_COUNT; ++i) {
        m->lcache[i].geom_set = 0u;
        m->lcache[i].scale_set = 0u;
        m->lcache[i].tint_set = 0u;
        m->t_last[i][0] = 0;
    }
    m->rail_class_last = -1;
    m->branch_epoch_last = 0xFFFFFFFFu;
    m->bottom_static_inits = 0;
    m->force_text = 0;
    m->bridge_sync = 0;
}

/* Hide the whole pool (enter/leave page mode or fail-closed rollback). */
void ovw_fullmenu_bridge_reset_widgets(void)
{
    struct fm_widget_state *m = fm_state();
    int i;
    if (!m->created) return;
    for (i = 0; i < P_COUNT; ++i) fm_hide_panel(i);
    for (i = 0; i < L_COUNT; ++i) fm_hide_label(i);
    m->rail_class_last = -1;
    m->branch_epoch_last = 0xFFFFFFFFu;
    m->bottom_static_inits = 0;
}

/* ========================================================================
 * OVL24 parent-context helpers (scope: MyMenu > 模块化页面 and subpages).
 *
 * Official same-structure evidence: #17/#244/#352/#566 (item-page box
 * x136..639 over the second-level menu; uncovered slice x48..135 shows the
 * 86 px #111 subtab strip + 2 px #333 divider x134..135, 27x27 numeric badges
 * at x63..89, pitch 53, and the one-codepoint stock short labels at x~103).
 * Official deeper templates (#18/#19/#245/#353/#416): modal/full-screen or
 * wider partial-dialog boxes occlude the parent strip entirely.
 *
 * The OVL21 screen stays underneath as the real parent menu.  Standard ABI
 * pages do not repaint it; modal/adjust/progress hide these reserved widgets
 * because their official scrim covers the whole parent screen.  Returning to
 * a standard page restores the same stock strip from live menu_state_t.
 *
 * Reserved widget slots (the ABI backend allocator never emits them):
 *   panels 0..6 (P_BG/P_TOP/P_LISTBG/P_SUBBG/P_DIVIDER/P_TABFOCUS/P_BOTTOM),
 *           P_TAB0..6(15..21) and P_TABEDGE0..13(22..35)
 *   labels 2..15 (L_TABNUM0..6 reserved empty, L_TABTXT0..6 CJK short labels)
 * ===================================================================== */

void ovw_fullmenu_bridge_parent_tabs(const menu_state_t *s, int visible)
{
    struct fm_widget_state *m = fm_state();
    const menu_category_t *cat;
    int i, old_sync;
    if (!m->created) return;
    cat = (s && s->category >= 0 && s->category < g_menu_category_count)
              ? &g_menu[s->category] : (const menu_category_t *)0;
    if (!visible || !cat || !cat->pages || cat->page_count <= 0) {
        fm_hide_panel(P_SUBBG);
        fm_hide_panel(P_DIVIDER);
        for (i = 0; i < 7; ++i) {
            fm_hide_tab_badge(i);
            fm_hide_label(L_TABNUM0 + i);
            fm_hide_label(L_TABTXT0 + i);
        }
        return;
    }
    fm_style_panel(P_SUBBG, FM_SUB_X, FM_LIST_Y0, FM_SUB_W, 384,
                   0x111111u, 0u, 0.0f);
    fm_style_panel(P_DIVIDER, FM_DIV_X, FM_LIST_Y0, FM_DIV_W, 384,
                   0x333333u, 0u, 0.0f);
    old_sync = m->bridge_sync;
    m->bridge_sync = 1;
    for (i = 0; i < 7; ++i) {
        int ry = FM_LIST_Y0 + i * FM_ROW_H;
        if (i < cat->page_count) {
            int active = (s->expand >= EXPAND_SUBTAB && i == s->subtab);
            const unsigned char *txt_tint = active ? F_WHITE : F_GRAY;
            char rawtab[40];
            fm_style_tab_badge(i, ry, active, (int)s->category);
            fm_draw_tab_badge_digit(i, ry, active, (int)s->category,
                                    (unsigned)(i + 1));
            fm_copy_list_rail_short(rawtab, (unsigned)sizeof rawtab,
                                    (cat->pages[i].name && cat->pages[i].name[0])
                                        ? cat->pages[i].name : "");
            fm_label(L_TABTXT0 + i, 100, ry + 5, 34, 36, rawtab,
                     FM_SC_TAB, txt_tint);
        } else {
            fm_hide_tab_badge(i);
            fm_hide_label(L_TABNUM0 + i);
            fm_hide_label(L_TABTXT0 + i);
        }
    }
    m->bridge_sync = old_sync;
}

void ovw_fullmenu_bridge_hide_nonrail(void)
{
    struct fm_widget_state *m = fm_state();
    int i;
    if (!m->created) return;
    /* Keep the OVL21 structural screen (P_BG/P_TOP/P_LISTBG/P_SUBBG/
     * P_DIVIDER/P_TABFOCUS/P_BOTTOM = 0..6) and the parent subtab widgets
     * (P_TAB0..6/P_TABEDGE0..13 = 15..35).  Hide only old page-specific
     * panels (fallback glyph rail 7..14 and every ABI-reusable slot >=36). */
    for (i = 0; i < P_COUNT; ++i) {
        if (i <= P_BOTTOM) continue;
        if (i >= P_TAB0 && i < P_TABEDGE0 + 14) continue;
        if (i >= P_BADGE_DIGIT0 && i < P_COUNT) continue;
        fm_hide_panel(i);
    }
    for (i = 0; i < L_COUNT; ++i) {
        if (i >= L_TABNUM0 && i < L_TABNUM0 + 7) continue;
        if (i >= L_TABTXT0 && i < L_TABTXT0 + 7) continue;
        fm_hide_label(i);
    }
}
