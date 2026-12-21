/* ovl22_backend.c - OVL24 ABI v1.1 render backend on the OVL21 native pool.
 *
 * OVL24 visual/lifecycle fix.  Keeps the accepted host core and widget pool;
 * replaces placeholder geometry with the measured official/template rules:
 *   - per-archetype shell (standard list/grid, modal dialog, adjust, progress)
 *   - simplified-Chinese bottom operation bar (traced page icon + MENU keycap)
 *   - Q12 circular radio: solid #BBBBBB disc unless non-focused CHECKED
 *     (ring #BBBBBB + #BB3300 inner dot); focused row carries the #AA3300 bar
 *   - calibrated GEN_Label advances: no silent truncation/ellipsis; right
 *     aligned values land at ink x<=630 inside the content safe area
 *   - adjust: no draw at x<48 (left rail), real triangle strips, tick list
 *   - progress: host-painted 4 px #444 track + #DD5500 fill
 *   - Q11 scroll chevrons derived from official #264, drawn independently
 *   - per-frame layout/text-ownership audit logged to ovl24_events.log
 *
 * OVL24 parent-context fix (scope: MyMenu > 模块化页面 and descendants only):
 * the OVL21 menu screen stays underneath as the real parent context.  The
 * backend reserves panel slots 0..35 (OVL21 background/top/bottom/main-box
 * and parent subtab widgets) and label slots 2..15, and emits ABI panels only
 * from slot 36 upward.  Standard pages therefore leave the stock uncovered
 * parent slice x48..135 visible (box x136..639 occludes the rest); modal /
 * full-screen adjust / progress paint their official scrim above the parent
 * and hide the parent strip.  No other OVL21 category reaches this backend.
 */
#include <stdint.h>
#include <stddef.h>
#include "ovl22_backend.h"
#include "ovl22_bridge.h"
#include "overlay_widget_fullmenu.h"

#define BE_PANEL_COUNT 206u
#define BE_PANEL_BASE  36u   /* OVL21 host panels 0..35 stay underneath the ABI layer */
#define BE_LABEL_COUNT 80u
#define BE_TEXT_LABELS 51u
#define BE_AUDIT_MAX   96u

/* ---- official palette (v0.5 / style guide) ------------------------------- */
#define PAL_BG          0x111111u
#define PAL_BLACK       0x000000u
#define PAL_PANEL       0x222222u
#define PAL_DIALOG      0x333333u
#define PAL_EDGE        0x444444u
#define PAL_FOCUS_FILL  0xAA3300u
#define PAL_FOCUS_EDGE  0xDD5500u
#define PAL_ACCENT      0xDD5500u
#define PAL_VALUE       0xDD6600u
#define PAL_TEXT        0xDDDDDDu
#define PAL_DIM         0x777777u
#define PAL_RADIO       0xBBBBBBu
#define PAL_RADIO_DOT   0xBB3300u

/* Native GEN_Label buckets: label box h>=36 selects the large bucket. */
#define SC_TITLE        1.32f
#define SC_ROW          1.14f
#define SC_VALUE        1.06f
#define SC_HINT         1.10f
#define SC_DIALOG_TITLE 1.45f
#define SC_DIALOG_OPT   1.35f
#define SC_TICK         1.00f
#define SC_ADJ_VALUE    1.00f
#define SC_ARROW        1.75f
#define SC_BOTTOM       1.30f
#define SC_MENU         0.70f
#define SC_OKCAP        0.95f

/* Traced official #566 bottom-bar page icon, group 0 at origin (278,444).
 * Source: ovl15_icon_masks.h g_ovl15_bot_rects[0..15] (OVL21 accepted). */
static const int16_t k_page_icon[16][4] = {
    {0,3,31,2},{1,1,29,2},{2,0,27,1},{2,5,27,1},{2,7,27,4},{3,6,25,1},
    {4,11,23,1},{5,12,21,4},{9,16,9,3},{10,19,1,1},{14,19,3,1},{15,20,1,1},
    {18,16,4,2},{19,18,3,1},{20,19,1,1},{30,2,1,1}
};

/* Official #264 double-chevron cluster, 6 rows inside the ABI reserved band
 * (y421..426 down; mirrored at y43..48 up).  Q11 stays OPEN: the two bands
 * are evaluated independently, never constrained to be mutually exclusive. */
static const int16_t k_chev_down[6][6] = {
    { 1, 0, 379, 3, 392, 3 },
    { 1, 0, 380, 3, 391, 3 },
    { 1, 0, 381, 2, 391, 2 },
    { 1, 0, 382, 2, 390, 2 },
    { 1, 0, 382, 3, 389, 3 },
    { 1, 0, 383, 3, 388, 3 }
};

/* ---- widget pool allocator ----------------------------------------------- */
static int be_test(const uint32_t *bits, uint32_t idx)
{
    return (bits[idx >> 5] & (1u << (idx & 31u))) != 0u;
}

static void be_set_bit(uint32_t *bits, uint32_t idx)
{
    bits[idx >> 5] |= (1u << (idx & 31u));
}

static void be_clear_bits(uint32_t *bits, uint32_t words)
{
    uint32_t i;
    for (i = 0u; i < words; ++i) bits[i] = 0u;
}

/* OVL24 parent-context contract (MyMenu modular pages only).
 *
 * The OVL21 stock menu screen owns the complete menu chrome: P_BG(0),
 * P_TOP(1), P_LISTBG(2), P_SUBBG(3), P_DIVIDER(4), P_TABFOCUS(5), P_BOTTOM(6)
 * and the parent subtab widgets P_TAB0..6(15..21) / P_TABEDGE0..13(22..35),
 * labels L_TABNUM0..6(2..8) and L_TABTXT0..6(9..15).  ABI pages are floating
 * layers above that screen: their panels start at pool slot 36 and their
 * labels map to physical slots 0,1,16..64.  Therefore the host parent menu is
 * never overwritten; a standard ABI page (box x136..639) leaves the stock
 * uncovered parent slice x48..135 visible, while modal/full-screen ABI pages
 * paint their full-screen scrim in slots >=36 (above the parent) and the
 * bridge hides the parent labels, matching the official occlusion rules.
 */
static int be_panel_reserved(uint32_t i)
{
    return (i < BE_PANEL_BASE) ? 1 : 0; /* entire OVL21 host screen region */
}

static int be_alloc_panel(struct ovl22_bridge_rt *rt)
{
    while (rt->be_panel_next < BE_PANEL_COUNT) {
        uint32_t i = rt->be_panel_next++;
        if (be_panel_reserved(i)) continue;
        if (!be_test(rt->be_used_panels, i)) {
            be_set_bit(rt->be_used_panels, i);
            return (int)i;
        }
    }
    rt->be_widget_fail++;
    return -1;
}

static int be_phys_label(uint32_t n)
{
    if (n < 2u) return (int)n;
    return (int)(n + 14u); /* 2..50 -> 16..64; 2..15 reserved for parent rail */
}

static uint32_t be_phys_to_logical(int i)
{
    if (i < 2) return (uint32_t)i;
    return (uint32_t)(i - 14);
}

static int be_alloc_label(struct ovl22_bridge_rt *rt)
{
    while (rt->be_label_next < rt->be_label_limit &&
           rt->be_label_next < BE_TEXT_LABELS) {
        uint32_t n = rt->be_label_next++;
        int i = be_phys_label(n);
        if (!be_test(rt->be_used_labels, (uint32_t)i)) {
            be_set_bit(rt->be_used_labels, (uint32_t)i);
            return i;
        }
    }
    rt->be_widget_fail++;
    return -1;
}

/* ---- audit --------------------------------------------------------------- */
static void be_audit_add(struct ovl22_bridge_rt *rt, int x, int y, int w, int h,
                         uint8_t kind, int slot)
{
    struct be_audit_rect *r;
    if (kind == 0u) return;
    if (rt->be_audit_rects >= BE_AUDIT_MAX) {
        rt->be_audit_drop++;
        return;
    }
    r = &rt->be_audit[rt->be_audit_rects++];
    r->x = (int16_t)x; r->y = (int16_t)y;
    r->w = (int16_t)w; r->h = (int16_t)h;
    r->kind = kind;
    r->slot = (uint8_t)(slot & 0xFF);
    r->aux = 0u;
}

static uint32_t be_hash16(const char *s)
{
    uint32_t h = 2166136261u;
    if (!s) return 0u;
    while (*s) { h ^= (uint8_t)*s++; h *= 16777619u; }
    return h & 0xFFFFu;
}

static int be_rect_hits(int ax, int ay, int aw, int ah,
                        int bx, int by, int bw, int bh)
{
    if (aw <= 0 || ah <= 0 || bw <= 0 || bh <= 0) return 0;
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

/* ---- panel/text primitives ----------------------------------------------- */
static int be_panel_raw(struct ovl22_bridge_rt *rt, int x, int y, int w, int h,
                        uint32_t fill, uint32_t edge, float ew)
{
    int slot;
    if (rt->be_stage_only) return PAGE_RC_OK;
    slot = be_alloc_panel(rt);
    if (slot < 0) return PAGE_RC_ERR_BUDGET;
    if (ovw_fullmenu_bridge_panel(slot, x, y, w, h, fill, edge, ew) != 0) {
        rt->be_widget_fail++;
        return PAGE_RC_ERR_IO;
    }
    return PAGE_RC_OK;
}

static int be_panel_a(struct ovl22_bridge_rt *rt, int x, int y, int w, int h,
                      uint32_t fill, uint32_t edge, float ew)
{
    int rc;
    if (rt->be_stage_only) return PAGE_RC_OK;
    rc = be_panel_raw(rt, x, y, w, h, fill, edge, ew);
    if (rc == PAGE_RC_OK) {
        int slot = (int)rt->be_panel_next - 1;
        be_audit_add(rt, x, y, w, h, 1u, slot);
    }
    return rc;
}

/* UTF-8-safe persistent copy into the bridge BSS text slot. */
static void be_copy_utf8(char *dst, unsigned cap, const char *src)
{
    unsigned out = 0u;
    const unsigned char *p = (const unsigned char *)src;
    if (!dst || cap == 0u) return;
    dst[0] = 0;
    if (!p) return;
    while (*p) {
        unsigned n = 1u;
        if ((*p & 0xE0u) == 0xC0u && p[1]) n = 2u;
        else if ((*p & 0xF0u) == 0xE0u && p[1] && p[2]) n = 3u;
        else if ((*p & 0xF8u) == 0xF0u && p[1] && p[2] && p[3]) n = 4u;
        if (out + n + 1u > cap) break;
        {
            unsigned k;
            for (k = 0u; k < n; ++k) dst[out++] = (char)p[k];
        }
        p += n;
    }
    dst[out] = 0;
}

static int be_text(struct ovl22_bridge_rt *rt, int x, int y, int w, int h,
                   const char *txt, float scale, uint32_t rgb, uint32_t flags,
                   uint8_t audit_kind, int *out_slot, int *out_adv)
{
    int slot, ret, dx;
    uint32_t logical;
    char *buf;
    int large, adv, ink_x, ink_y, ink_w, ink_h;
    if (out_slot) *out_slot = -1;
    if (out_adv) *out_adv = 0;
    if (!txt || !txt[0]) return PAGE_RC_OK;
    slot = be_alloc_label(rt);
    if (slot < 0) return PAGE_RC_ERR_BUDGET;
    dx = x + rt->be_x_off;
    logical = be_phys_to_logical(slot);
    buf = rt->be_text[logical];
    be_copy_utf8(buf, 96u, txt);
    large = (h >= 36) ? 1 : 0;
    adv = (int)ovw_fullmenu_bridge_advance(txt, scale, large);
    if (w > 0 && adv > w) rt->be_shrink_count++;
    ret = ovw_fullmenu_bridge_label_cal(slot, dx, y, w, h, buf, scale, rgb, flags);
    if (ret < 0) { rt->be_widget_fail++; return PAGE_RC_ERR_IO; }
    if (w > 0 && ret >= w && adv > w) {
        rt->be_overflow_count++;
        ovl22_log("TEXT_OVERFLOW", "page", be_hash16(rt->page_id_top ? rt->page_id_top : "?"),
                  "wret", ((uint32_t)(w & 0xFFFF) << 16) | ((uint32_t)ret & 0xFFFFu),
                  "advh", ((uint32_t)(adv & 0xFFFF) << 16) | ((uint32_t)h & 0xFFFFu),
                  "crc", be_hash16(txt));
    }
    if (out_slot) *out_slot = slot;
    if (out_adv) *out_adv = ret;
    if (audit_kind != 0u && !rt->be_stage_only && dx >= 0) {
        if ((flags & OVW_FM_BRIDGE_FLAG_ALIGN_RIGHT) != 0u && w > 0) {
            ink_x = dx + w - ret + 3;
            if (ink_x < dx) ink_x = dx;
            ink_w = (ret > 3) ? (ret - 3) : ret;
        } else if ((flags & OVW_FM_BRIDGE_FLAG_ALIGN_CENTER) != 0u && w > 0) {
            ink_x = dx + (w - ret) / 2;
            if (ink_x < dx) ink_x = dx;
            ink_w = ret;
        } else {
            ink_x = dx + 1;
            ink_w = (ret > 2) ? (ret - 2) : ret;
        }
        ink_y = y + 1;
        ink_h = (int)((float)(large ? 33 : 26) * scale + 0.5f);
        if (ink_h > h) ink_h = h;
        if (ink_y + ink_h > y + h) ink_h = y + h - ink_y;
        if (ink_h < 1) ink_h = 1;
        be_audit_add(rt, ink_x, ink_y, ink_w, ink_h, audit_kind, slot);
    }
    return PAGE_RC_OK;
}

static int be_seq(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *b) { if (*a != *b) return 0; ++a; ++b; }
    return (*a == 0 && *b == 0) ? 1 : 0;
}

static int be_parse_i32(const char *s)
{
    int neg = 0, v = 0;
    if (!s || !*s) return -999;
    if (*s == '-') { neg = 1; ++s; }
    if (!*s) return -999;
    while (*s) { if (*s < '0' || *s > '9') return -999; v = v * 10 + (*s - '0'); ++s; }
    return neg ? -v : v;
}

/* Draw one variant of a pre-staged dynamic value.  Inactive variants are
 * positioned off-screen every frame so their glyph textures stay resident;
 * switching state only moves widgets and never changes visible text. */
static int be_text_variant(struct ovl22_bridge_rt *rt, int active,
                           int x, int y, int w, int h, const char *txt,
                           float scale, uint32_t rgb, uint32_t flags,
                           uint8_t audit_kind, int *out_slot, int *out_adv)
{
    int32_t save = rt->be_x_off;
    int rc;
    if (!active && !rt->be_stage_only && save > -1000) rt->be_x_off = -1200;
    rc = be_text(rt, x, y, w, h, txt, scale, rgb, flags, audit_kind, out_slot, out_adv);
    rt->be_x_off = save;
    return rc;
}

static void be_hide_slot_panel(int slot) { (void)ovw_fullmenu_bridge_hide_panel(slot); }
static void be_hide_slot_label(int slot) { (void)ovw_fullmenu_bridge_park_label(slot); }

static int be_label_reserved(uint32_t i)
{
    return (i >= 2u && i <= 15u) ? 1 : 0; /* L_TABNUM0..6 + L_TABTXT0..6 */
}

void ovl22_backend_hide_all(struct ovl22_bridge_rt *rt)
{
    uint32_t w, b;
    if (!rt) return;
    /* OVL24: never hide the reserved host parent-rail widgets through the
     * ABI used/prev masks (bridge_prev_all seeds 0xFFFFFFFF on reveal). */
    for (w = 0u; w < 7u; ++w) {
        uint32_t v = (rt->be_used_panels[w] | rt->be_prev_panels[w]);
        for (b = 0u; b < 32u; ++b) {
            uint32_t idx = w * 32u + b;
            if ((v & (1u << b)) && !be_panel_reserved(idx))
                be_hide_slot_panel((int)idx);
        }
    }
    for (w = 0u; w < 3u; ++w) {
        uint32_t v = (rt->be_used_labels[w] | rt->be_prev_labels[w]);
        for (b = 0u; b < 32u; ++b) {
            uint32_t idx = w * 32u + b;
            if (idx >= BE_LABEL_COUNT) continue;
            if ((v & (1u << b)) && !be_label_reserved(idx))
                be_hide_slot_label((int)idx);
        }
    }
    be_clear_bits(rt->be_used_panels, 7u);
    be_clear_bits(rt->be_prev_panels, 7u);
    be_clear_bits(rt->be_used_labels, 3u);
    be_clear_bits(rt->be_prev_labels, 3u);
}

static void be_abort_frame(struct ovl22_bridge_rt *rt)
{
    ovl22_backend_hide_all(rt);
    rt->be_abort_count++;
    rt->be_panel_next = BE_PANEL_BASE;
    rt->be_label_next = 0u;
    rt->be_frame_active = 0u;
    ovw_fullmenu_bridge_reset_widgets();
    ovw_fullmenu_bridge_reset_cache();
}

/* ---- circular radio (Q12) ------------------------------------------------ */
static const uint32_t k_disc_outer[24] = {
    2,8,12,14,16,18,20,20,22,22,22,22,22,22,22,22,20,20,18,16,14,12,8,2
};
static const uint32_t k_disc_inner[24] = {
    0,0,0,0,2,6,10,12,12,14,14,14,14,14,14,12,12,10,6,2,0,0,0,0
};
static const uint32_t k_disc_dot[24] = {
    0,0,0,0,0,0,4,6,8,10,10,10,10,10,10,8,6,4,0,0,0,0,0,0
};

static int be_disc_rows(struct ovl22_bridge_rt *rt, int bx, int by,
                        const uint32_t *wtab, uint32_t color)
{
    int i;
    for (i = 0; i < 24; ++i) {
        int w = (int)wtab[i];
        int rc;
        if (w <= 0) continue;
        rc = be_panel_raw(rt, bx + (24 - w) / 2, by + i, w, 1, color, 0u, 0.0f);
        if (rc != PAGE_RC_OK) return rc;
    }
    return PAGE_RC_OK;
}

/* ---- bottom operation bar ------------------------------------------------ */
static int be_keycap_menu(struct ovl22_bridge_rt *rt)
{
    int rc = be_panel_raw(rt, 526, 443, 32, 26, PAL_TEXT, 0u, 0.0f);
    if (rc != PAGE_RC_OK) return rc;
    return be_text(rt, 526, 446, 32, 26, "MENU", SC_MENU, 0x000000u,
                   OVW_FM_BRIDGE_FLAG_ALIGN_CENTER, 0u, 0, 0);
}

static int be_keycap_ok(struct ovl22_bridge_rt *rt, int x)
{
    int rc = be_panel_raw(rt, x, 443, 52, 26, PAL_BLACK, 0x555555u, 2.0f);
    if (rc != PAGE_RC_OK) return rc;
    return be_text(rt, x, 446, 52, 26, "OK", SC_OKCAP, PAL_TEXT,
                   OVW_FM_BRIDGE_FLAG_ALIGN_CENTER, 0u, 0, 0);
}

static int be_footer_page(struct ovl22_bridge_rt *rt)
{
    int i, rc;
    for (i = 0; i < 16; ++i) {
        rc = be_panel_raw(rt, 278 + (int)k_page_icon[i][0], 444 + (int)k_page_icon[i][1],
                          (int)k_page_icon[i][2], (int)k_page_icon[i][3],
                          PAL_TEXT, 0u, 0.0f);
        if (rc != PAGE_RC_OK) return rc;
    }
    return be_text(rt, 310, 438, 64, 28, "页面", SC_BOTTOM, PAL_TEXT, 0u, 0u, 0, 0);
}

static int be_footer_menu(struct ovl22_bridge_rt *rt, const char *action)
{
    int rc = be_keycap_menu(rt);
    if (rc != PAGE_RC_OK) return rc;
    return be_text(rt, 561, 438, 72, 28, action, SC_BOTTOM, PAL_TEXT, 0u, 0u, 0, 0);
}

static int be_draw_footer(struct ovl22_bridge_rt *rt)
{
    uint32_t arch = rt->archetype_top;
    switch (arch) {
    case PAGE_ARCHETYPE_MODAL_DIALOG:
        return be_footer_menu(rt, "返回");
    case PAGE_ARCHETYPE_ADJUST_FULLSCREEN: {
        int rc = be_keycap_ok(rt, 448);
        if (rc != PAGE_RC_OK) return rc;
        return be_footer_menu(rt, "取消");
    }
    case PAGE_ARCHETYPE_PROGRESS_RESULT: {
        int done = (rt->be_progress_seen && rt->be_progress_val >= 1000u) ? 1 : 0;
        int rc;
        /* Keep one stable label allocation order for both footer states and
         * pre-stage the alternate action so DONE never changes visible text. */
        if (done) {
            rc = be_panel_raw(rt, 448, 443, 52, 26, PAL_BLACK, 0x555555u, 2.0f);
        } else {
            rc = be_panel_raw(rt, 526, 443, 32, 26, PAL_TEXT, 0u, 0.0f);
        }
        if (rc != PAGE_RC_OK) return rc;
        rc = be_text_variant(rt, !done, 526, 446, 32, 26, "MENU", SC_MENU, 0x000000u,
                             OVW_FM_BRIDGE_FLAG_ALIGN_CENTER, 0u, 0, 0);
        if (rc != PAGE_RC_OK) return rc;
        rc = be_text_variant(rt, done, 448, 446, 52, 26, "OK", SC_OKCAP, PAL_TEXT,
                             OVW_FM_BRIDGE_FLAG_ALIGN_CENTER, 0u, 0, 0);
        if (rc != PAGE_RC_OK) return rc;
        rc = be_text_variant(rt, done, 510, 438, 72, 28, "完成", SC_BOTTOM, PAL_TEXT, 0u, 0u, 0, 0);
        if (rc != PAGE_RC_OK) return rc;
        rc = be_text_variant(rt, !done, 561, 438, 72, 28, "取消", SC_BOTTOM, PAL_TEXT, 0u, 0u, 0, 0);
        return rc;
    }
    case PAGE_ARCHETYPE_STANDARD_LIST_GRID:
    default: {
        int rc = be_footer_page(rt);
        if (rc != PAGE_RC_OK) return rc;
        return be_footer_menu(rt, "关闭");
    }
    }
}

/* ---- template shell ------------------------------------------------------ */
static int be_draw_shell(struct ovl22_bridge_rt *rt,
                         const page_backend_frame_t *frame)
{
    uint32_t arch = rt->archetype_top;
    int rc = PAGE_RC_OK;

    /* STANDARD_LIST_GRID borrows the live OVL21 menu screen as its outer
     * chrome: P_BG #111, P_TOP/P_BOTTOM black bars, P_LISTBG #222 at
     * x136..639, P_SUBBG #111 at x48..133, P_DIVIDER #333 at x134..135 and the
     * parent subtab widgets.  No full-screen ABI background panel is emitted,
     * so the uncovered portion of the second-level parent menu is the real
     * OVL21 menu, not an ABI facsimile.  The ABI page only paints its own
     * content rows/selection/text into panel slots >=36.
     *
     * Deeper templates that the official camera draws as a modal/full-screen
     * scrim (MODAL_DIALOG / ADJUST_FULLSCREEN / PROGRESS_RESULT) paint a black
     * full-screen panel in slot >=36, i.e. above the parent screen, and the
     * parent rail is hidden for those archetypes.  Returning to a standard
     * page removes the stale scrim and the original parent strip reappears. */
    if (arch != PAGE_ARCHETYPE_STANDARD_LIST_GRID) {
        rc = be_panel_raw(rt, 0, 0, 640, 480, PAL_BLACK, 0u, 0.0f);
        if (rc != PAGE_RC_OK) return rc;
        if (arch == PAGE_ARCHETYPE_MODAL_DIALOG) {
            rc = be_panel_raw(rt, 65, 73, 512, 331, PAL_DIALOG, 0u, 0.0f);
            if (rc != PAGE_RC_OK) return rc;
        }
    }

    if (arch == PAGE_ARCHETYPE_STANDARD_LIST_GRID ||
        arch == PAGE_ARCHETYPE_PROGRESS_RESULT) {
        char crumb[112];
        const char *title = (frame && frame->title) ? frame->title : "";
        unsigned n = 0u;
        const char *pre = "我的菜单 > ";
        while (*pre && n + 1u < sizeof crumb) crumb[n++] = *pre++;
        while (*title && n + 1u < sizeof crumb) crumb[n++] = *title++;
        crumb[n] = 0;
        rc = be_text(rt, 4, 2, 470, 30, crumb, SC_TITLE, PAL_TEXT, 0u, 0u, 0, 0);
        if (rc != PAGE_RC_OK) return rc;
    }

    /* Occlusion state + audit event.  For STANDARD pages only the stock
     * uncovered slice x48..135 (badges + first-character stock labels) is
     * kept; the ABI box x136..639 covers the rest of the parent menu.  For
     * modal/adjust/progress the parent widgets are hidden because the
     * official templates occlude the whole parent screen.  This hook only
     * ever executes while an ABI page (MyMenu modular pages) is active and
     * only on the visible reveal pass: staging must leave the old page's
     * parent geometry untouched while incoming labels are still alpha 0. */
    if (!rt->be_stage_only) {
        int want_parent = (arch == PAGE_ARCHETYPE_STANDARD_LIST_GRID) ? 1 : 0;
        uint32_t cat = rt->st ? (uint32_t)(int32_t)rt->st->category : 0xFFFFFFFFu;
        uint32_t tab = rt->st ? (uint32_t)(int32_t)rt->st->subtab : 0xFFFFFFFFu;
        if (cat != 0u) want_parent = 0; /* hard scope: MyMenu only */
        ovw_fullmenu_bridge_parent_tabs(rt->st, want_parent);
        if (rt->parent_rail_log_vis != (uint32_t)want_parent ||
            rt->parent_rail_log_cat != cat ||
            rt->parent_rail_log_tab != tab) {
            rt->parent_rail_log_vis = (uint32_t)want_parent;
            rt->parent_rail_log_cat = cat;
            rt->parent_rail_log_tab = tab;
            ovl22_log("PARENT_CONTEXT", "vis", (uint32_t)want_parent,
                      "cat", cat, "tab", tab, "arch", arch);
        }
    }
    return PAGE_RC_OK;
}

/* ---- vtable: begin_frame ------------------------------------------------- */
static int32_t backend_begin_frame(void *ctx, const page_backend_frame_t *frame)
{
    struct ovl22_bridge_rt *rt = (struct ovl22_bridge_rt *)ctx;
    int rc;
    if (!rt) return PAGE_RC_ERR_ARG;
    rt->be_panel_next = BE_PANEL_BASE;
    rt->be_label_next = rt->be_label_base;
    if (rt->be_stage_only) {
        uint32_t w;
        for (w = 0u; w < 7u; ++w) rt->be_used_panels[w] = rt->be_keep_panels[w];
        for (w = 0u; w < 3u; ++w) rt->be_used_labels[w] = rt->be_keep_labels[w];
    } else {
        be_clear_bits(rt->be_used_panels, 7u);
        be_clear_bits(rt->be_used_labels, 3u);
    }
    rt->be_frame_active = 1u;
    rt->be_has_focus = 0u;
    rt->be_row_has = 0u;
    rt->be_row_kind = 0u;
    rt->be_row_state = 0u;
    rt->be_row_flags = 0u;
    rt->be_shrink_count = 0u;
    rt->be_overflow_count = 0u;
    rt->be_audit_rects = 0u;
    rt->be_audit_drop = 0u;
    rt->be_progress_seen = 0u;
    rt->be_progress_val = 0u;
    rt->frame_index = frame ? frame->frame_index : (rt->frame_index + 1u);
    /* OVL24: clear old OVL21 page-specific widgets once, on the first visible
     * ABI frame (not during the invisible staging pass).  hide_nonrail keeps
     * the structural OVL21 screen 0..6 and parent subtab widgets 15..35 plus
     * their labels 2..15, so the parent context stays the real menu. */
    if (!rt->be_stage_only && !rt->parent_ctx_cleared) {
        ovw_fullmenu_bridge_hide_nonrail();
        rt->parent_ctx_cleared = 1u;
    }
    rc = be_draw_shell(rt, frame);
    if (rc != PAGE_RC_OK) {
        rt->backend_err_count++;
        return PAGE_RC_ERR_IO;
    }
    return PAGE_RC_OK;
}

/* ---- vtable: draw_panel -------------------------------------------------- */
static int32_t backend_draw_panel(void *ctx, const page_draw_panel_t *cmd)
{
    struct ovl22_bridge_rt *rt = (struct ovl22_bridge_rt *)ctx;
    const page_rect_t *r;
    int x, y, w, h, rc;
    if (!rt || !cmd) return PAGE_RC_ERR_ARG;
    if (!rt->be_frame_active) return PAGE_RC_ERR_STATE;
    r = &cmd->rect;
    x = (int)r->x; y = (int)r->y; w = (int)r->w; h = (int)r->h;
    if (w <= 0 || h <= 0) return PAGE_RC_ERR_DRAW_REGION;

    switch (cmd->style) {
    case PAGE_PANEL_BODY:
        rc = be_panel_a(rt, x, y, w, h, PAL_PANEL, 0u, 0.0f);
        break;
    case PAGE_PANEL_ROW: {
        int focused = (cmd->state & 1u) != 0u;
        int disabled = (cmd->state & 2u) != 0u;
        if ((cmd->flags & PAGE_PANEL_FLAG_HOST_ROW) == 0u)
            return PAGE_RC_ERR_USE_SUBMIT_ROW;
        rt->be_row_x = x; rt->be_row_y = y; rt->be_row_w = w; rt->be_row_h = h;
        rt->be_row_state = cmd->state; rt->be_row_flags = cmd->flags;
        rt->be_row_kind = 1u; rt->be_row_has = 1u;
        if (focused) {
            rt->be_has_focus = 1u;
            rt->be_focus_x = x; rt->be_focus_y = y; rt->be_focus_w = w; rt->be_focus_h = h;
            rc = be_panel_a(rt, 138, y, 498, 53, PAL_FOCUS_FILL, PAL_FOCUS_EDGE, 1.0f);
        } else {
            rc = be_panel_a(rt, x, y, w, 52,
                            disabled ? PAL_PANEL : PAL_PANEL, 0u, 0.0f);
            if (rc == PAGE_RC_OK)
                rc = be_panel_a(rt, 142, y + 52, 490, 1, PAL_EDGE, 0u, 0.0f);
        }
        if (rc == PAGE_RC_OK && (cmd->flags & PAGE_PANEL_FLAG_ROW_ARROW) != 0u) {
            rc = be_text(rt, 608, y + 2, 26, 30, ">", SC_ARROW,
                         disabled ? PAL_DIM : (focused ? PAL_TEXT : PAL_VALUE),
                         0u, 4u, 0, 0);
        }
        break;
    }
    case PAGE_PANEL_OPTION_ROW: {
        int focused = (cmd->state & 1u) != 0u;
        rt->be_row_x = x; rt->be_row_y = y; rt->be_row_w = w; rt->be_row_h = h;
        rt->be_row_state = cmd->state; rt->be_row_flags = cmd->flags;
        rt->be_row_kind = 2u; rt->be_row_has = 1u;
        if (focused) {
            rt->be_has_focus = 1u;
            rt->be_focus_x = x; rt->be_focus_y = y; rt->be_focus_w = w; rt->be_focus_h = h;
            rc = be_panel_a(rt, x, y, w, h, PAL_FOCUS_FILL, PAL_FOCUS_EDGE, 1.0f);
        } else {
            rc = be_panel_a(rt, x, y, w, h, PAL_DIALOG, 0u, 0.0f);
        }
        break;
    }
    case PAGE_PANEL_RADIO: {
        int focused = rt->be_row_has && (rt->be_row_kind == 2u) && ((rt->be_row_state & 1u) != 0u);
        int checked = (cmd->state & 1u) != 0u;
        if (focused || !checked) {
            /* Q12: focused (any) or non-focused unchecked = solid #BBBBBB disc.
             * The focused row's #AA3300 bar, not the disc, carries focus. */
            rc = be_disc_rows(rt, x, y, k_disc_outer, PAL_RADIO);
        } else {
            /* Q12: non-focused CHECKED = #BBBBBB ring + #BB3300 inner dot. */
            rc = be_disc_rows(rt, x, y, k_disc_outer, PAL_RADIO);
            if (rc == PAGE_RC_OK) rc = be_disc_rows(rt, x, y, k_disc_inner, PAL_DIALOG);
            if (rc == PAGE_RC_OK) rc = be_disc_rows(rt, x, y, k_disc_dot, PAL_RADIO_DOT);
        }
        if (rc == PAGE_RC_OK) be_audit_add(rt, x, y, 24, 24, 1u, (int)rt->be_panel_next - 1);
        break;
    }
    case PAGE_PANEL_OPTION_BOX:
        rc = be_panel_a(rt, x, y, w, h,
                        (cmd->state & 1u) ? PAL_FOCUS_FILL : PAL_BLACK,
                        (cmd->state & 1u) ? PAL_FOCUS_EDGE : 0x555555u,
                        (cmd->state & 1u) ? 1.0f : 2.0f);
        break;
    case PAGE_PANEL_PROGRESS: {
        uint32_t val = cmd->state > 1000u ? 1000u : cmd->state;
        int fw = (int)(((uint32_t)w * val) / 1000u);
        rt->be_progress_seen = 1u;
        rt->be_progress_val = val;
        rc = be_panel_a(rt, x, y, w, h, PAL_EDGE, 0u, 0.0f);
        if (rc == PAGE_RC_OK && fw > 0)
            rc = be_panel_a(rt, x, y, fw, h, PAL_ACCENT, 0u, 0.0f);
        break;
    }
    case PAGE_PANEL_BUTTON:
        rc = be_panel_a(rt, x, y, w, h,
                        (cmd->state & 1u) ? PAL_FOCUS_FILL : PAL_BLACK,
                        (cmd->state & 1u) ? PAL_FOCUS_EDGE : 0x555555u,
                        (cmd->state & 1u) ? 1.0f : 2.0f);
        break;
    case PAGE_PANEL_TRIANGLE: {
        int down = (cmd->state & 1u) != 0u;
        int rows = h / 2;
        int i;
        rc = PAGE_RC_OK;
        if (rows < 2) rows = 2;
        for (i = 0; i < rows && rc == PAGE_RC_OK; ++i) {
            int sw, sx;
            /* up: narrow apex at top; down: wide base at top */
            sw = down ? (w - (w - 4) * i / (rows - 1))
                      : (4 + (w - 4) * i / (rows - 1));
            if (sw < 2) sw = 2;
            if (sw > w) sw = w;
            sx = x + (w - sw) / 2;
            rc = be_panel_a(rt, sx, y + i * 2, sw, 2, PAL_ACCENT, 0u, 0.0f);
        }
        break;
    }
    case PAGE_PANEL_TICK_MARK:
        rc = be_panel_a(rt, x, y, w, h,
                        (cmd->state & 1u) ? PAL_ACCENT : 0x555555u, 0u, 0.0f);
        break;
    default:
        rc = PAGE_RC_ERR_UNSUPPORTED;
        break;
    }
    if (rc != PAGE_RC_OK) rt->backend_err_count++;
    return rc;
}

static int32_t backend_draw_selection(void *ctx, const page_draw_selection_t *cmd)
{
    struct ovl22_bridge_rt *rt = (struct ovl22_bridge_rt *)ctx;
    if (!rt || !cmd) return PAGE_RC_ERR_ARG;
    if (!rt->be_frame_active) return PAGE_RC_ERR_STATE;
    return be_panel_a(rt, (int)cmd->rect.x, (int)cmd->rect.y,
                      (int)cmd->rect.w, (int)cmd->rect.h,
                      PAL_FOCUS_FILL, PAL_FOCUS_EDGE, 1.0f);
}

/* ---- vtable: draw_text --------------------------------------------------- */
/* Switch-returned literals avoid ABS32 pointer tables (zero-reloc SMOD). */
static const char *be_progress_value_str(int v)
{
    if (v == 0) return "0/1000";
    if (v == 1) return "250/1000";
    if (v == 2) return "620/1000";
    if (v == 3) return "900/1000";
    if (v == 4) return "1000/1000";
    if (v == 5) return "完成 1000";
    if (v == 6) return "失败 42";
    if (v == 7) return "已取消";
    return (const char *)0;
}

static const char *be_progress_hint_str(int v)
{
    if (v == 0) return "离线模拟进度";
    if (v == 1) return "已完成";
    if (v == 2) return "已失败，可按确认重试";
    if (v == 3) return "已取消";
    return (const char *)0;
}

static int32_t backend_draw_text(void *ctx, const page_draw_text_t *cmd)
{
    struct ovl22_bridge_rt *rt = (struct ovl22_bridge_rt *)ctx;
    int x, y, w, h, rc, slot = -1, adv = 0;
    int in_row, focused, disabled, row_slot;
    uint32_t flags = 0u, rgb;
    float scale;
    if (!rt || !cmd || !cmd->utf8) return PAGE_RC_ERR_ARG;
    if (!rt->be_frame_active) return PAGE_RC_ERR_STATE;
    x = (int)cmd->rect.x; y = (int)cmd->rect.y;
    w = (int)cmd->rect.w; h = (int)cmd->rect.h;
    if ((cmd->flags & PAGE_TEXT_FLAG_DISABLED) != 0u)
        flags |= OVW_FM_BRIDGE_FLAG_DISABLED;
    if ((cmd->flags & PAGE_TEXT_FLAG_ALIGN_RIGHT) != 0u)
        flags |= OVW_FM_BRIDGE_FLAG_ALIGN_RIGHT;

    in_row = rt->be_row_has &&
             y >= rt->be_row_y && y < rt->be_row_y + rt->be_row_h;
    focused = in_row && ((rt->be_row_state & 1u) != 0u);
    disabled = in_row && ((rt->be_row_state & 2u) != 0u);

    if (in_row && rt->be_row_kind == 1u) {
        /* Strict/custom LIST row: map core's calibration rects onto the shared
         * official row visual slots.  No truncation, values right-align to
         * ink x<=630 (or <=596 when a > arrow occupies x608..625). */
        int has_arrow = (rt->be_row_flags & PAGE_PANEL_FLAG_ROW_ARROW) != 0u;
        row_slot = (rt->be_row_y - 43) / 53;
        if (cmd->style == PAGE_TEXT_LABEL) {
            rgb = disabled ? PAL_DIM : PAL_TEXT;
            scale = SC_ROW;
            x = 143; y = rt->be_row_y + 5; w = has_arrow ? 330 : 350; h = 36;
            rc = be_text(rt, x, y, w, h, cmd->utf8, scale, rgb, flags, 2u, &slot, 0);
            if (!rt->be_stage_only) ovl22_log("ROW_LABEL", "page", be_hash16(rt->page_id_top ? rt->page_id_top : "?"),
                      "rs", ((uint32_t)row_slot << 16) | (uint32_t)(slot < 0 ? 0 : slot),
                      "crc", be_hash16(cmd->utf8), "right", has_arrow ? 596u : 630u);
            if (rc != PAGE_RC_OK) rt->backend_err_count++;
            return rc;
        }
        if (cmd->style == PAGE_TEXT_VALUE) {
            int target = has_arrow ? 596 : 630;
            rgb = disabled ? PAL_DIM : (focused ? PAL_TEXT : PAL_VALUE);
            scale = SC_VALUE;
            x = 136; y = rt->be_row_y + 10; w = target - 136; h = 30;
            flags |= OVW_FM_BRIDGE_FLAG_ALIGN_RIGHT;
            if (rt->page_id_top && be_seq(rt->page_id_top, "mymenu.demo.custom") && row_slot == 0) {
                int on = be_seq(cmd->utf8, "开");
                int s_off = -1, s_on = -1;
                /* Row 0 toggle is pre-staged in both states (关 / 开);
                 * state changes only move the two labels. */
                rc = be_text_variant(rt, !on, x, y, w, h, "关", scale, rgb, flags, 3u, &s_off, &adv);
                if (rc != PAGE_RC_OK) { rt->backend_err_count++; return rc; }
                rc = be_text_variant(rt, on, x, y, w, h, "开", scale, rgb, flags, 3u, &s_on, &adv);
                if (rc != PAGE_RC_OK) { rt->backend_err_count++; return rc; }
                slot = on ? s_on : s_off;
                if (!rt->be_stage_only) ovl22_log("ROW_VALUE", "page", be_hash16(rt->page_id_top ? rt->page_id_top : "?"),
                          "rs", ((uint32_t)row_slot << 16) | (uint32_t)(slot < 0 ? 0 : slot),
                          "crc", be_hash16(cmd->utf8), "right", (uint32_t)target);
                return PAGE_RC_OK;
            }
            rc = be_text(rt, x, y, w, h, cmd->utf8, scale, rgb, flags, 3u, &slot, &adv);
            if (!rt->be_stage_only) ovl22_log("ROW_VALUE", "page", be_hash16(rt->page_id_top ? rt->page_id_top : "?"),
                      "rs", ((uint32_t)row_slot << 16) | (uint32_t)(slot < 0 ? 0 : slot),
                      "crc", be_hash16(cmd->utf8), "right", (uint32_t)target);
            if (rc != PAGE_RC_OK) rt->backend_err_count++;
            return rc;
        }
    } else if (in_row && rt->be_row_kind == 2u) {
        row_slot = (rt->be_row_y - 95) / 50;
        if (cmd->style == PAGE_TEXT_LABEL) {
            rgb = disabled ? PAL_DIM : PAL_TEXT;
            scale = SC_DIALOG_OPT;
            x = 126; y = rt->be_row_y + 5; w = 421; h = 34;
            rc = be_text(rt, x, y, w, h, cmd->utf8, scale, rgb, flags, 2u, &slot, 0);
            if (!rt->be_stage_only) ovl22_log("OPT_LABEL", "page", be_hash16(rt->page_id_top ? rt->page_id_top : "?"),
                      "rs", ((uint32_t)row_slot << 16) | (uint32_t)(slot < 0 ? 0 : slot),
                      "crc", be_hash16(cmd->utf8), "state", rt->be_row_state);
            if (rc != PAGE_RC_OK) rt->backend_err_count++;
            return rc;
        }
        if (cmd->style == PAGE_TEXT_VALUE) {
            rgb = disabled ? PAL_DIM : (focused ? PAL_TEXT : PAL_VALUE);
            scale = SC_VALUE;
            x = 126; y = rt->be_row_y + 9; w = 421; h = 30;
            flags |= OVW_FM_BRIDGE_FLAG_ALIGN_RIGHT;
            rc = be_text(rt, x, y, w, h, cmd->utf8, scale, rgb, flags, 3u, &slot, &adv);
            if (!rt->be_stage_only) ovl22_log("OPT_VALUE", "page", be_hash16(rt->page_id_top ? rt->page_id_top : "?"),
                      "rs", ((uint32_t)row_slot << 16) | (uint32_t)(slot < 0 ? 0 : slot),
                      "crc", be_hash16(cmd->utf8), "right", 547u);
            if (rc != PAGE_RC_OK) rt->backend_err_count++;
            return rc;
        }
    }

    /* Non-row semantic text. */
    switch (cmd->style) {
    case PAGE_TEXT_TITLE:
        rgb = PAL_TEXT;
        scale = SC_TITLE;
        if (h >= 36) h = 30;
        break;
    case PAGE_TEXT_DIALOG_TITLE:
        rgb = PAL_TEXT;
        scale = SC_DIALOG_TITLE;
        h = 34; /* force small bucket -> ~38 px ink at 1.45 */
        break;
    case PAGE_TEXT_LABEL:
        rgb = PAL_DIM;
        if (h <= 26) scale = SC_TICK;
        else if (h >= 36) scale = SC_ROW;
        else scale = SC_HINT;
        if (!disabled) rgb = PAL_TEXT;
        break;
    case PAGE_TEXT_VALUE:
        if (rt->page_id_top && be_seq(rt->page_id_top, "mymenu.demo.adjust") &&
            x == 220 && y == 60 && w == 132) {
            int active = be_parse_i32(cmd->utf8);
            if (active >= 0 && active <= 10) {
                int v;
                char num[4];
                /* Pre-stage 0..10 so RIGHT/LEFT/CONFIRM only move labels. */
                for (v = 0; v <= 10; ++v) {
                    if (v < 10) { num[0] = (char)('0' + v); num[1] = 0; }
                    else { num[0] = '1'; num[1] = '0'; num[2] = 0; }
                    rc = be_text_variant(rt, v == active, x, y, w, h, num,
                                         SC_ADJ_VALUE, PAL_VALUE, flags, 2u, &slot, &adv);
                    if (rc != PAGE_RC_OK) { rt->backend_err_count++; return rc; }
                }
                return PAGE_RC_OK;
            }
        }
        if (rt->page_id_top && be_seq(rt->page_id_top, "mymenu.demo.progress") && y == 88) {
            int active = -1, v;
            for (v = 0; v < 8; ++v) {
                const char *vs = be_progress_value_str(v);
                if (vs && be_seq(cmd->utf8, vs)) active = v;
            }
            if (active >= 0) {
                for (v = 0; v < 8; ++v) {
                    const char *vs = be_progress_value_str(v);
                    rc = be_text_variant(rt, v == active, x, y, w, h, vs,
                                         SC_VALUE, PAL_VALUE, flags, 2u, &slot, &adv);
                    if (rc != PAGE_RC_OK) { rt->backend_err_count++; return rc; }
                }
                return PAGE_RC_OK;
            }
        }
        rgb = disabled ? PAL_DIM : PAL_VALUE;
        if (h >= 36) scale = SC_ADJ_VALUE;
        else if (h <= 26) scale = SC_TICK;
        else scale = SC_VALUE;
        break;
    case PAGE_TEXT_HINT:
        if (rt->page_id_top && be_seq(rt->page_id_top, "mymenu.demo.progress") && y == 220) {
            int active = -1, v;
            for (v = 0; v < 4; ++v) {
                const char *hs = be_progress_hint_str(v);
                if (hs && be_seq(cmd->utf8, hs)) active = v;
            }
            if (active >= 0) {
                for (v = 0; v < 4; ++v) {
                    const char *hs = be_progress_hint_str(v);
                    rc = be_text_variant(rt, v == active, x, y, w, h, hs,
                                         SC_HINT, PAL_DIM, flags, 2u, &slot, &adv);
                    if (rc != PAGE_RC_OK) { rt->backend_err_count++; return rc; }
                }
                return PAGE_RC_OK;
            }
        }
        rgb = PAL_DIM;
        scale = SC_HINT;
        h = 28;
        break;
    default:
        rgb = PAL_DIM;
        scale = SC_HINT;
        h = 28;
        break;
    }
    rc = be_text(rt, x, y, w, h, cmd->utf8, scale, rgb, flags, 2u, &slot, &adv);
    if (rc != PAGE_RC_OK) rt->backend_err_count++;
    return rc;
}

/* ---- per-frame safe-area / overlap audit --------------------------------- */
static void be_audit_and_log(struct ovl22_bridge_rt *rt)
{
    uint32_t i, j, arch = rt->archetype_top;
    if (rt->be_stage_only) return;
    uint32_t rail = 0u, top = 0u, bottom = 0u, bounds = 0u, overlap = 0u;
    int min_top = 43;
    if (arch == PAGE_ARCHETYPE_MODAL_DIALOG) min_top = 24;
    for (i = 0u; i < rt->be_audit_rects; ++i) {
        const struct be_audit_rect *a = &rt->be_audit[i];
        int ax = a->x, ay = a->y, aw = a->w, ah = a->h;
        int off = 0;
        if (ax < 0 || ay < 0 || ax + aw > 640 || ay + ah > 480) { bounds++; off = 1; }
        if (ax < 48) { rail++; off = 1; }
        if (arch != PAGE_ARCHETYPE_MODAL_DIALOG || a->kind != 0u) {
            if (arch == PAGE_ARCHETYPE_STANDARD_LIST_GRID ||
                arch == PAGE_ARCHETYPE_PROGRESS_RESULT) {
                if (ay < 43) { top++; off = 1; }
            } else if (arch == PAGE_ARCHETYPE_MODAL_DIALOG) {
                if (ay < 24) { top++; off = 1; }
            }
        }
        if (ay + ah > 427) { bottom++; off = 1; }
        if (off) ovl22_log("LAYOUT_OFF", "frame", rt->render_count,
                           "archkind", ((uint32_t)arch << 16) | (uint32_t)a->kind,
                           "xy", ((uint32_t)(ax & 0xFFFF) << 16) | ((uint32_t)ay & 0xFFFFu),
                           "wh", ((uint32_t)(aw & 0xFFFF) << 16) | ((uint32_t)ah & 0xFFFFu));
    }
    for (i = 0u; i < rt->be_audit_rects; ++i) {
        const struct be_audit_rect *a = &rt->be_audit[i];
        if (a->kind < 2u) continue;
        for (j = i + 1u; j < rt->be_audit_rects; ++j) {
            const struct be_audit_rect *b = &rt->be_audit[j];
            int ix, iy;
            if (b->kind < 2u) continue;
            ix = (a->x < b->x ? b->x : a->x);
            iy = (a->y < b->y ? b->y : a->y);
            {
                int ax2 = a->x + a->w, ay2 = a->y + a->h;
                int bx2 = b->x + b->w, by2 = b->y + b->h;
                int ix2 = (ax2 < bx2 ? ax2 : bx2), iy2 = (ay2 < by2 ? ay2 : by2);
                if (ix2 - ix > 2 && iy2 - iy > 2) overlap++;
            }
        }
    }
    ovl22_log("LAYOUT_SAFE", "frame", rt->render_count, "arch", arch,
              "rail", rail, "top", top);
    ovl22_log("LAYOUT_AUDIT", "rects", rt->be_audit_rects, "bounds", bounds,
              "bottom", bottom, "overlap", overlap);
    {
        uint32_t used_panels = 0u;
        for (i = 0u; i < 7u; ++i) {
            uint32_t v = rt->be_used_panels[i];
            while (v) { used_panels += (v & 1u); v >>= 1; }
        }
        ovl22_log("LAYOUT_TEXT", "page", be_hash16(rt->page_id_top ? rt->page_id_top : "?"),
                  "shrink", rt->be_shrink_count, "overflow", rt->be_overflow_count,
                  "lp", (((uint32_t)(rt->be_label_next - rt->be_label_base)) << 16) | (used_panels & 0xFFFFu));
    }
    if (rt->be_audit_drop)
        ovl22_log("LAYOUT_DROP", "page", be_hash16(rt->page_id_top ? rt->page_id_top : "?"),
                  "drop", rt->be_audit_drop, "n", 0u, "m", 0u);
}

/* ---- vtable: end_frame --------------------------------------------------- */
static int32_t backend_end_frame(void *ctx, int32_t result)
{
    struct ovl22_bridge_rt *rt = (struct ovl22_bridge_rt *)ctx;
    uint32_t w, b;
    int rc;
    if (!rt) return PAGE_RC_ERR_ARG;
    if (!rt->be_frame_active) return PAGE_RC_ERR_STATE;
    if (result != PAGE_CORE_RC_OK) {
        be_abort_frame(rt);
        return PAGE_RC_OK;
    }
    rc = be_draw_footer(rt);
    if (rc != PAGE_RC_OK) {
        rt->backend_err_count++;
        be_abort_frame(rt);
        return PAGE_RC_ERR_IO;
    }
    be_audit_and_log(rt);
    rt->be_row_has = 0u;
    for (w = 0u; w < 7u; ++w) {
        uint32_t stale = rt->be_prev_panels[w] & ~rt->be_used_panels[w];
        if (!stale) continue;
        for (b = 0u; b < 32u; ++b) {
            uint32_t idx = w * 32u + b;
            if ((stale & (1u << b)) && !be_panel_reserved(idx))
                be_hide_slot_panel((int)idx);
        }
    }
    for (w = 0u; w < 3u; ++w) {
        uint32_t stale = rt->be_prev_labels[w] & ~rt->be_used_labels[w];
        if (!stale) continue;
        for (b = 0u; b < 32u; ++b) {
            uint32_t idx = w * 32u + b;
            if (idx >= BE_LABEL_COUNT) continue;
            if ((stale & (1u << b)) && !be_label_reserved(idx))
                be_hide_slot_label((int)idx);
        }
    }
    for (w = 0u; w < 7u; ++w) rt->be_prev_panels[w] = rt->be_used_panels[w];
    for (w = 0u; w < 3u; ++w) rt->be_prev_labels[w] = rt->be_used_labels[w];
    rt->be_frame_active = 0u;
    return PAGE_RC_OK;
}

/* ---- scroll chevrons (Q11 open, independent bands) ----------------------- */
static void be_scroll_chevrons(struct ovl22_bridge_rt *rt, int up, int down)
{
    int i;
    if (up) {
        for (i = 0; i < 6; ++i) {
            int src = 5 - i; /* vertical mirror of official down cluster */
            (void)be_panel_a(rt, (int)k_chev_down[src][2], 43 + i,
                             (int)k_chev_down[src][3], 1, PAL_TEXT, 0u, 0.0f);
            (void)be_panel_a(rt, (int)k_chev_down[src][4], 43 + i,
                             (int)k_chev_down[src][5], 1, PAL_TEXT, 0u, 0.0f);
        }
    }
    if (down) {
        for (i = 0; i < 6; ++i) {
            (void)be_panel_a(rt, (int)k_chev_down[i][2], 421 + i,
                             (int)k_chev_down[i][3], 1, PAL_TEXT, 0u, 0.0f);
            (void)be_panel_a(rt, (int)k_chev_down[i][4], 421 + i,
                             (int)k_chev_down[i][5], 1, PAL_TEXT, 0u, 0.0f);
        }
    }
}

/* ---- declarative list / grid renderer ------------------------------------ */
static int present_decl_list(struct ovl22_bridge_rt *rt, const page_decl_view_t *view)
{
    const page_decl_t *decl = view->decl;
    const page_decl_item_t *items = decl->items;
    uint32_t count = decl->item_count;
    uint32_t vis = decl->visible_rows ? decl->visible_rows : count;
    uint32_t top = view->scroll;
    uint32_t i;
    int rc;
    if (vis > PAGE_ABI_LIST_VISIBLE_ROWS) vis = PAGE_ABI_LIST_VISIBLE_ROWS;
    if (top >= count) top = 0u;
    /* OVL24: render ALL items every frame.  Rows outside the visible window
     * are drawn off-screen so their texts are rasterised before the first
     * scroll that reveals them; scrolling then only moves labels. */
    for (i = 0u; i < count; ++i) {
        uint32_t idx = i;
        const page_decl_item_t *it = &items[idx];
        int in_view = (idx >= top && idx < top + vis);
        int ry, sel, disabled, arrow, has_value, draw_y;
        int lslot = -1, vslot = -1, aslot = -1, vadv = 0, target_right = 630;
        uint32_t lcrc, vcrc = 0xFFFFu, slots;
        int32_t save_off;
        ry = in_view ? (int)(PAGE_ABI_CONTENT_Y + (idx - top) * PAGE_ABI_LIST_ROW_H)
                     : (int)PAGE_ABI_CONTENT_Y;
        sel = in_view && (idx == view->cursor);
        disabled = (it->flags & PAGE_DECL_ITEM_FLAG_DISABLED) != 0u;
        arrow = (it->kind == PAGE_DECL_ITEM_ARROW);
        has_value = (it->value && it->value[0]);
        if (in_view) {
            if (sel) {
                rc = be_panel_a(rt, 138, ry, 498, 53, PAL_FOCUS_FILL, PAL_FOCUS_EDGE, 1.0f);
            } else {
                rc = be_panel_a(rt, 136, ry, 504, 52, PAL_PANEL, 0u, 0.0f);
                if (rc == PAGE_RC_OK)
                    rc = be_panel_a(rt, 142, ry + 52, 490, 1, PAL_EDGE, 0u, 0.0f);
            }
            if (rc != PAGE_RC_OK) return rc;
        }
        save_off = rt->be_x_off;
        if (!in_view && save_off > -1000) rt->be_x_off = -1200;
        draw_y = ry;
        rc = be_text(rt, 143, draw_y + 5, 350, 36, it->label, SC_ROW,
                     disabled ? PAL_DIM : PAL_TEXT,
                     disabled ? OVW_FM_BRIDGE_FLAG_DISABLED : 0u,
                     2u, &lslot, 0);
        if (rc != PAGE_RC_OK) { rt->be_x_off = save_off; return rc; }
        lcrc = be_hash16(it->label);
        if (has_value) {
            uint32_t vflags = OVW_FM_BRIDGE_FLAG_ALIGN_RIGHT |
                              (disabled ? OVW_FM_BRIDGE_FLAG_DISABLED : 0u);
            target_right = arrow ? 596 : 630;
            rc = be_text(rt, 136, draw_y + 10, target_right - 136, 30, it->value, SC_VALUE,
                         disabled ? PAL_DIM : (sel ? PAL_TEXT : PAL_VALUE),
                         vflags, 3u, &vslot, &vadv);
            if (rc != PAGE_RC_OK) { rt->be_x_off = save_off; return rc; }
            vcrc = be_hash16(it->value);
        }
        if (arrow) {
            rc = be_text(rt, 608, draw_y + 2, 26, 30, ">", SC_ARROW,
                         disabled ? PAL_DIM : (sel ? PAL_TEXT : PAL_VALUE),
                         0u, 4u, &aslot, 0);
            if (rc != PAGE_RC_OK) { rt->be_x_off = save_off; return rc; }
        }
        rt->be_x_off = save_off;
        if (in_view) {
            slots = (be_hash16(rt->page_id_top ? rt->page_id_top : "?") << 16) |
                    ((uint32_t)(lslot < 0 ? 0xFF : lslot) << 8) |
                    (uint32_t)(vslot < 0 ? 0xFF : vslot);
            if (!rt->be_stage_only)
                ovl22_log("ROW_AUDIT", "row", idx, "meta", slots,
                          "lv", (lcrc << 16) | vcrc,
                          "right", has_value ? (uint32_t)target_right : 0u);
        }
    }
    be_scroll_chevrons(rt, top > 0u, top + vis < count);
    return PAGE_RC_OK;
}
static int present_decl_grid(struct ovl22_bridge_rt *rt, const page_decl_view_t *view)
{
    const page_decl_t *decl = view->decl;
    const page_decl_item_t *items = decl->items;
    uint32_t count = decl->item_count;
    uint32_t cols = decl->grid_cols;
    uint32_t vrows = decl->visible_rows;
    uint32_t toprow = view->scroll;
    uint32_t cell_w, i;
    int cell_h = 77;
    int rc;
    if (cols == 0u || vrows == 0u) return PAGE_RC_OK;
    cell_w = PAGE_ABI_CONTENT_W / cols;
    for (i = 1u; i < cols; ++i)
        (void)be_panel_a(rt, (int)(PAGE_ABI_CONTENT_X + i * cell_w - 1u),
                         43, 1, 384, PAL_EDGE, 0u, 0.0f);
    for (i = 1u; i < vrows; ++i)
        (void)be_panel_a(rt, (int)PAGE_ABI_CONTENT_X,
                         43 + (int)i * cell_h - 1, (int)PAGE_ABI_CONTENT_W, 1,
                         PAL_EDGE, 0u, 0.0f);
    for (i = 0u; i < count; ++i) {
        const page_decl_item_t *it = &items[i];
        uint32_t span = it->colspan ? it->colspan : 1u;
        int cx, cy, cw, disabled, sel;
        if (it->row < toprow || it->row >= toprow + vrows) continue;
        if (it->col >= cols) continue;
        if (it->col + span > cols) span = cols - it->col;
        cx = (int)(PAGE_ABI_CONTENT_X + it->col * cell_w);
        cy = 43 + (int)(it->row - toprow) * cell_h;
        cw = (int)(span * cell_w);
        disabled = (it->flags & PAGE_DECL_ITEM_FLAG_DISABLED) != 0u;
        sel = (i == view->cursor);
        if (sel) {
            rc = be_panel_a(rt, cx, cy, cw, cell_h, PAL_FOCUS_FILL, PAL_FOCUS_EDGE, 1.0f);
            if (rc != PAGE_RC_OK) return rc;
        }
        rc = be_text(rt, cx + 4, cy + 12, cw - 8, 30, it->label, 0.98f,
                     disabled ? PAL_DIM : PAL_TEXT,
                     OVW_FM_BRIDGE_FLAG_ALIGN_CENTER |
                     (disabled ? OVW_FM_BRIDGE_FLAG_DISABLED : 0u),
                     2u, 0, 0);
        if (rc != PAGE_RC_OK) return rc;
        if (it->value && it->value[0]) {
            rc = be_text(rt, cx + 4, cy + 42, cw - 8, 30, it->value, 1.02f,
                         disabled ? PAL_DIM : PAL_TEXT,
                         OVW_FM_BRIDGE_FLAG_ALIGN_CENTER |
                         (disabled ? OVW_FM_BRIDGE_FLAG_DISABLED : 0u),
                         3u, 0, 0);
            if (rc != PAGE_RC_OK) return rc;
        }
        if (it->kind == PAGE_DECL_ITEM_ARROW) {
            rc = be_text(rt, cx + cw - 24, cy + 52, 20, 24, ">", 1.2f,
                         sel ? PAL_TEXT : PAL_VALUE, 0u, 4u, 0, 0);
            if (rc != PAGE_RC_OK) return rc;
        }
    }
    be_scroll_chevrons(rt, toprow > 0u, toprow + vrows < decl->grid_rows);
    return PAGE_RC_OK;
}

static int32_t backend_present_declarative(void *ctx, const page_decl_view_t *view)
{
    struct ovl22_bridge_rt *rt = (struct ovl22_bridge_rt *)ctx;
    int rc;
    if (!rt || !view || !view->decl) return PAGE_RC_ERR_ARG;
    if (!rt->be_frame_active) return PAGE_RC_ERR_STATE;
    if (view->decl->layout == PAGE_LAYOUT_GRID)
        rc = present_decl_grid(rt, view);
    else
        rc = present_decl_list(rt, view);
    if (rc != PAGE_RC_OK) rt->backend_err_count++;
    return rc;
}

static void backend_set_visible(void *ctx, uint32_t visible)
{
    (void)ctx; (void)visible;
}

static void backend_reset(void *ctx)
{
    struct ovl22_bridge_rt *rt = (struct ovl22_bridge_rt *)ctx;
    if (!rt) return;
    ovl22_backend_hide_all(rt);
    rt->be_panel_next = BE_PANEL_BASE;
    rt->be_label_next = 0u;
    rt->be_frame_active = 0u;
}

static uint32_t backend_measure_text(void *ctx, uint16_t style, const char *utf8)
{
    (void)ctx;
    return ovl22_backend_measure(style, utf8);
}

uint32_t ovl22_backend_measure(uint16_t style, const char *utf8)
{
    return ovw_fullmenu_bridge_measure(style, utf8);
}

static int32_t backend_final_check(void *ctx, const page_rect_t *rect, uint32_t kind)
{
    struct ovl22_bridge_rt *rt = (struct ovl22_bridge_rt *)ctx;
    if (!rt || !rect) return PAGE_RC_ERR_ARG;
    if (rect->w == 0u || rect->h == 0u) return PAGE_RC_ERR_DRAW_REGION;
    if ((int)rect->x < 0 || (int)rect->y < 0 ||
        (int)rect->x + (int)rect->w > (int)PAGE_ABI_FRAME_WIDTH ||
        (int)rect->y + (int)rect->h > (int)PAGE_ABI_FRAME_HEIGHT) {
        rt->backend_err_count++;
        return PAGE_RC_ERR_DRAW_REGION;
    }
    if (rt->archetype_top == PAGE_ARCHETYPE_STANDARD_LIST_GRID) {
        if (be_rect_hits((int16_t)rect->x, (int16_t)rect->y, rect->w, rect->h,
                         (int)PAGE_ABI_SCROLL_TOP_X - 1, (int)PAGE_ABI_SCROLL_TOP_Y - 1,
                         (int)PAGE_ABI_SCROLL_CHEVRON_W + 2, (int)PAGE_ABI_SCROLL_CHEVRON_H + 2) ||
            be_rect_hits((int16_t)rect->x, (int16_t)rect->y, rect->w, rect->h,
                         (int)PAGE_ABI_SCROLL_BOTTOM_X - 1, (int)PAGE_ABI_SCROLL_BOTTOM_Y - 1,
                         (int)PAGE_ABI_SCROLL_CHEVRON_W + 2, (int)PAGE_ABI_SCROLL_CHEVRON_H + 2)) {
            return PAGE_RC_ERR_DRAW_REGION;
        }
    }
    if (rt->archetype_top == PAGE_ARCHETYPE_ADJUST_FULLSCREEN) {
        if ((int)rect->x + (int)rect->w > (int)PAGE_ABI_ADJUST_W ||
            (int)rect->y + (int)rect->h > (int)PAGE_ABI_ADJUST_H)
            return PAGE_RC_ERR_DRAW_REGION;
    }
    (void)kind;
    return PAGE_RC_OK;
}

void ovl22_backend_bind_vctx(page_validation_context_t *v)
{
    if (!v) return;
    v->measure_text = backend_measure_text;
}

void ovl22_backend_bind(page_render_backend_t *b)
{
    if (!b) return;
    b->name = "ovl24-widget-pool";
    b->ctx = ovl22_rt();
    b->begin_frame = backend_begin_frame;
    b->draw_panel = backend_draw_panel;
    b->draw_selection = backend_draw_selection;
    b->draw_text = backend_draw_text;
    b->end_frame = backend_end_frame;
    b->present_declarative = backend_present_declarative;
    b->set_visible = backend_set_visible;
    b->reset = backend_reset;
    b->measure_text = backend_measure_text;
    b->final_check = backend_final_check;
}
