/* ovl15_fullmenu_mod.c - OVL15 SMOD lifecycle / input / CUSTOM latch state machine.
 *
 * Fork of OVL8's OVL7-fork controller.  Keeps the proven OVL5D safety
 * baseline (single EventQueue::push hook, ticker on UI thread, PLAY/S1/MENU
 * pass-through, OVL5B cached Layer) and adds the explicit CUSTOM state machine:
 *
 *   STOCK --(Mods ON)--> CUSTOM_VISIBLE --(MENU/PLAY/S1)--> CUSTOM_SUSPENDED
 *     ^                        ^                                  |
 *     |                        +----------(next MENU)-------------+
 *     +----(explicit 返回原生菜单 ENTER / Mods OFF / fail-closed)---+
 *
 * Every Layer::setActive / widget refresh runs on the UI-thread ticker; the
 * input hook only writes bounded volatile flags and consumes press/release
 * pairs for keys the overlay actually handled.  No I/O in the hook.
 */
#include <stdint.h>
#include <stddef.h>
#include "menu_types.h"
#include "menu_grid.h"
#include "menu_data_fullmenu.h"
#include "overlay_widget_fullmenu.h"
#include "overlay_api.h"
#include "ovl5d_api.h"
#include "ovl5_trace.h"
#include "ovl15_fullmenu.h"
#include "ovl15_bss.h"
#include "ovl21_native.h"
#include "ovl22_bridge.h"

#define OVL15_TICKER_BYTES    512u
#define OVL15_VTABLE_WORDS    42u
#define OVL15_TICKER_ID       "A7CII_OVL15_TICK"
#define OVL15_POLL_MS         20u
#define OVL15_QUEUE_CAP       16u
#define OVL15_SWALLOW_CAP     8u
#define OVL15_RESUME_DELAY_MS 180u

#define OVL15_T_MODE OVL5_T4('M', '0', 'O', 'D')
#define OVL15_T_SUSP OVL5_T4('S', 'U', 'S', 'P')
#define OVL15_T_RESU OVL5_T4('R', 'E', 'S', 'U')
#define OVL15_T_KEYP OVL5_T4('K', 'E', 'Y', 'P')
#define OVL15_T_FAIL OVL5_T4('F', '9', 'F', 'L')
#define OVL15_T_SRET OVL5_T4('S', 'R', 'E', 'T')
#define OVL15_T_M1KP OVL5_T4('M', '1', 'K', 'P')
#define OVL15_T_M1RS OVL5_T4('M', '1', 'R', 'S')
#define OVL15_T_STAT OVL5_T4('S', 'T', 'A', 'T')
#define OVL15_T_STAV OVL5_T4('S', 'T', 'A', 'V')
#define OVL15_T_FOCU OVL5_T4('F', 'O', 'C', 'U')
#define OVL15_T_DPTH OVL5_T4('D', 'P', 'T', 'H')
#define OVL15_T_EXPD OVL5_T4('E', 'X', 'P', 'D')
#define OVL15_T_ZORD OVL5_T4('Z', 'O', 'R', 'D')
#define OVL15_ZORDER_MS 1000u

struct ovl15_runtime {
    unsigned char ticker_buf[OVL15_TICKER_BYTES] __attribute__((aligned(8)));
    uintptr_t vtable[OVL15_VTABLE_WORDS];
    menu_state_t st;
    void *system;
    void *ticker_layer;
    void *infra_keys;
    uint32_t ticker_layer_id;
    uint32_t tid;
    uint32_t last_poll_ms;
    uint32_t arm_logged;
    uint32_t tick_logged;
    uint32_t tid_err_logged;
    uint32_t tick_count;                 /* heartbeat counter (every 4096 ticks traced) */
    uint32_t ticker_ready;
    uint32_t polled_once;
    uint32_t st_inited;
    volatile uint32_t mode;              /* OVL15_MODE_* */
    volatile uint32_t custom_latched;    /* CUSTOM_VISIBLE or CUSTOM_SUSPENDED */
    volatile uint32_t pending_suspend;   /* OVL15_SUSP_* set by hook */
    volatile uint32_t pending_confirm;   /* one stock ENTER accounting */
    volatile uint32_t want_resume;       /* MENU seen while CUSTOM_SUSPENDED */
    volatile uint32_t resume_armed;
    uint32_t resume_at;
    volatile uint32_t reentry_mode;
    uint32_t reentry_grace;
    volatile uint32_t settle_refresh;   /* extra UI-thread refresh ticks for native label textures */
    uint32_t settle_at;
    volatile uint32_t key_obs_pending;
    volatile uint32_t mute_press_id;    /* stock echo suppression until paired release */
    uint32_t resume_stat_last;
    volatile uint32_t key_obs_id;
    volatile uint32_t active;
    volatile uint32_t armed;
    volatile uint32_t ui_mode;
    int installed;
    volatile uint8_t q_head;
    volatile uint8_t q_tail;
    volatile int8_t q_acts[OVL15_QUEUE_CAP];
    volatile uint32_t swallow_ids[OVL15_SWALLOW_CAP];
    uint32_t host_now;
    uint32_t last_raise_ms;
    uint32_t raise_logged;
    uint32_t tr_focus;
    uint32_t tr_depth;
    uint32_t tr_expand;
    /* OVL21 integration / lifecycle observability (no I/O in the hook). */
    volatile uint32_t susp_up_seen;       /* UP press passed through while suspended */
    volatile uint32_t susp_up_rel_seen;   /* paired UP release passed through */
    volatile uint32_t menu_arm_seen;      /* MENU presses that armed want_resume */
    uint32_t susp_up_logged, susp_up_rel_logged, menu_arm_logged;
    uint32_t native_mode;                 /* 1 = native composite rail, 0 = OVL20 glyph fallback */
    uint32_t native_last_rc;
    uint32_t menu_resume_at;              /* bounded MENU->stock-menu settle before re-show */
#ifdef OVL15_DIAG_EVQ
    volatile uint32_t evq_log[48];
    volatile uint32_t evq_n;
    uint32_t evq_drained;
#endif
};
_Static_assert(sizeof(struct ovl15_runtime) <= OVL15_BSS_MOD_SIZE, "ovl15 runtime BSS");

#if defined(OV_MOD_BUILD)
#define OVL15_DATA __attribute__((section(".text.ovdata"), used, aligned(4)))
#else
#define OVL15_DATA
#endif
OVL15_DATA static ovl5d_api_t g_api;

#ifdef OVL5A_PRESENT_ONLY
#define FM_TRACE(t, v) ovl5a_trace((t), (v))
#else
#define FM_TRACE(t, v) ((void)0)
#endif

static struct ovl15_runtime *ovl15_rt(void)
{
    return (struct ovl15_runtime *)(void *)OVL15_BSS_PTR(OVL15_BSS_MOD_OFF);
}

static void ovl15_zero(void *p, unsigned n)
{
    unsigned char *d = (unsigned char *)p;
    while (n--) *d++ = 0;
}

#ifdef OVL15_HOST_TEST
static uint32_t ovl15_now_ms(void) { return ovl15_rt()->host_now; }
static uint32_t ovl15_gettid(void) { return 1u; }
#else
static uint32_t ovl15_now_ms(void)
{
    /* ARM EABI __NR_gettimeofday is 78 (OVL18 verified).  OVL15/20 used the
     * wrong generic value 169, which made the ticker timers read an
     * uninitialised stack timeval.  Zero, check and validate here. */
    struct { int32_t s, us; } tv;
    register long r0 asm("r0");
    register long r1 asm("r1");
    register long r7 asm("r7");
    tv.s = 0; tv.us = 0;
    r0 = (long)&tv; r1 = 0; r7 = 78;
    asm volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r7) : "memory");
    if ((long)r0 != 0 || tv.s < 0 || tv.us < 0 || tv.us >= 1000000) return 0u;
    return (uint32_t)tv.s * 1000u + (uint32_t)(tv.us / 1000u);
}
static uint32_t ovl15_gettid(void)
{
    register long r0 asm("r0") = 0;
    register long r1 asm("r1") = 0;
    register long r2 asm("r2") = 0;
    register long r7 asm("r7") = 224;     /* gettid */
    asm volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
    return (uint32_t)r0;
}
#endif

uint32_t ovl15_clock_ms(void) { return ovl15_now_ms(); }

/* ---------- platform binding (unchanged OVL5D/OVL8 evidence set) ---------- */

#ifndef OVL15_HOST_TEST
static void ovl15_bind_platform(void)
{
    g_api.sys_get_instance =
        (void *(*)(void))(uintptr_t)ov_libobj_api[OV_API_SYS_GET_INSTANCE];
    g_api.create_layer =
        (void *(*)(void *, const uint32_t *))(uintptr_t)ov_libobj_api[OV_API_CREATE_LAYER];
    g_api.layer_set_active =
        (void (*)(void *, int))(uintptr_t)ov_libobj_api[OV_API_LAYER_SET_ACTIVE];
    g_api.layer_set_clear =
        (void (*)(void *, int))(uintptr_t)ov_libobj_api[OV_API_LAYER_SET_CLEAR];
    g_api.id_gen = (uint32_t (*)(const char *))(uintptr_t)ov_libobj_api[OV_API_ID_GEN];
    g_api.widget_set_layer =
        (void (*)(void *, const uint32_t *))(uintptr_t)ov_libobj_api[OV_API_SET_LAYER_ID];
    g_api.get_widget =
        (uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t *))
        (uintptr_t)ovl15_extra_api[OVL5D_X_GET_WIDGET];
    g_api.widget_ctor =
        (void (*)(void *))(uintptr_t)ovl15_extra_api[OVL5D_X_WIDGET_CTOR];
    g_api.widget_set_animate =
        (void (*)(void *, int))(uintptr_t)ovl15_extra_api[OVL5D_X_WIDGET_SET_ANIMATE];
    g_api.on_animate_ref = (uintptr_t)ovl15_extra_api[OVL5D_X_WIDGET_ON_ANIMATE];
    g_api.get_fn_exists =
        (int (*)(void))(uintptr_t)ovl15_extra_api[OVL5D_X_GET_FN_EXISTS];
    g_api.get_menu_exists =
        (int (*)(void))(uintptr_t)ovl15_extra_api[OVL5D_X_GET_MENU_EXISTS];
    g_api.get_inherited_mode =
        (int (*)(uint32_t))(uintptr_t)ovl15_extra_api[OVL5D_X_GET_INHERITED_MODE];
    g_api.menu_vtable = (uintptr_t)ovl15_extra_api[OVL5D_X_MENU_VTABLE];
    g_api.get_pb_exists =
        (int (*)(void))(uintptr_t)ovl15_extra_api[OVL5D_X_GET_PB_EXISTS];
    g_api.get_half_shutter =
        (int (*)(void))(uintptr_t)ovl15_extra_api[OVL5D_X_GET_HALF_SHUTTER];
    g_api.infra_get_instance =
        (void *(*)(void))(uintptr_t)ovl15_extra_api[OVL5D_X_INFRA_GET_INSTANCE];
    g_api.infra_get_event_status =
        (int (*)(void *, int, int, void *))
        (uintptr_t)ovl15_extra_api[OVL5D_X_INFRA_GET_EVENT_STATUS];
}
#else
static void ovl15_bind_platform(void) { }
#endif

static int ovl15_apis_ready(void)
{
    return g_api.sys_get_instance && g_api.create_layer && g_api.layer_set_active &&
           g_api.layer_set_clear && g_api.id_gen && g_api.widget_set_layer &&
           g_api.get_widget && g_api.widget_ctor && g_api.widget_set_animate &&
           g_api.on_animate_ref && g_api.get_fn_exists && g_api.get_menu_exists &&
           g_api.get_inherited_mode && g_api.menu_vtable &&
           g_api.get_pb_exists && g_api.get_half_shutter &&
           g_api.infra_get_instance && g_api.infra_get_event_status;
}

/* Read-only native UI state detection, UI thread only (OVL8 evidence chain). */
static uint32_t ovl15_ui_reason(void)
{
    struct ovl15_runtime *s = ovl15_rt();
    uint32_t err = ~0u;
    uint32_t menu;
    volatile uint8_t *mb;

    /* PLAY/gallery auto-hide applies while the native menu is NOT present.
     * In playback, pressing MENU can reopen the stock menu while
     * getPbExistenceStatus() still reports the playback view underneath; the
     * CUSTOM re-entry must be allowed to sit over that menu.  A genuine PLAY
     * press is also caught immediately by pending_suspend in the hook. */
    {
        int menu_exists = (g_api.get_menu_exists && g_api.get_menu_exists() != 0) ? 1 : 0;
        /* PLAY/gallery and half-shutter/focus only block the overlay while
         * stock is on that full-screen view (no native menu).  Once MENU has
         * brought up the native menu (mx), the user explicitly asked for the
         * menu and the CUSTOM layer may sit over it even if playback status or
         * a stale half-shutter flag is still latched (S1 on a lens-less QEMU
         * body keeps getHalfShutterRelease() set on the warning/menu screen). */
        if (g_api.get_pb_exists && g_api.get_pb_exists() != 0 && !menu_exists)
            return OVL5D_HIDE_PLAY;
        if (g_api.get_half_shutter && g_api.get_half_shutter() != 0 && !menu_exists)
            return OVL5D_HIDE_FOCUS;
        if (s->infra_keys && g_api.infra_get_event_status) {
            if (!menu_exists &&
                g_api.infra_get_event_status(s->infra_keys, 2, OVL5D_KEY_PLAY_POLL, 0) == 1)
                return OVL5D_HIDE_PLAY;
            if (!menu_exists &&
                g_api.infra_get_event_status(s->infra_keys, 2, OVL5D_KEY_S1_POLL, 0) == 1)
                return OVL5D_HIDE_FOCUS;
        }
        if (g_api.get_fn_exists && g_api.get_fn_exists() != 0)
            return OVL5D_HIDE_FN_MENU;
        if (s->custom_latched && s->reentry_mode)
            return 0u;
        if (!menu_exists)
            return OVL5D_HIDE_MENU_LOST;
    }
    if (!g_api.get_widget)
        return OVL5D_HIDE_MENU_LOST;
    menu = g_api.get_widget(0xaadca2c7u, 0xdfdc8dddu, 0xa056f604u, &err);
    if (err || !menu)
        return OVL5D_HIDE_MENU_LOST;
    mb = (volatile uint8_t *)(uintptr_t)menu;
    if (*(const volatile uint32_t *)(uintptr_t)menu != (uint32_t)g_api.menu_vtable)
        return OVL5D_HIDE_MENU_LOST;
    if (*(const volatile uint32_t *)(mb + 0x1cu) != menu)
        return OVL5D_HIDE_MENU_LOST;
    if (*(const volatile uint8_t *)(mb + 0x21u) != 2u)
        return OVL5D_HIDE_MENU_LOST;
    if (g_api.get_inherited_mode && g_api.get_inherited_mode(menu) > 2)
        return OVL5D_HIDE_MENU_LOST;
    if (*(const volatile uint32_t *)(mb + 0x1f0u) != 7u)
        return OVL5D_HIDE_TAB_CHANGED;
    return 0u;
}

static uint32_t ovl15_map_suspend_reason(uint32_t hide_reason)
{
    switch (hide_reason) {
    case OVL5D_HIDE_PLAY:       return OVL15_SUSP_UI_PLAY;
    case OVL5D_HIDE_FOCUS:      return OVL15_SUSP_UI_FOCUS;
    case OVL5D_HIDE_FN_MENU:    return OVL15_SUSP_UI_FN;
    case OVL5D_HIDE_TAB_CHANGED:return OVL15_SUSP_UI_TAB;
    case OVL5D_HIDE_MENU_KEY:   return OVL15_SUSP_MENU;
    case OVL5D_HIDE_CENTER_KEY: return OVL15_SUSP_CENTER;
    default:                    return OVL15_SUSP_UI_MENU_LOST;
    }
}

static void ovl15_tick(void *self);

static int ovl15_arm_ticker(struct ovl15_runtime *s)
{
    uintptr_t *orig;
    uint32_t i;

    if (!ovl15_apis_ready()) return -1;
    if (!s->infra_keys) {
        s->infra_keys = g_api.infra_get_instance();
        if (!s->infra_keys) return -6;
    }
    if (s->ticker_ready) {
        if (s->ticker_layer && g_api.layer_set_active)
            g_api.layer_set_active(s->ticker_layer, 1);
        return 0;
    }
    s->system = g_api.sys_get_instance();
    if (!s->system) return -2;
    ovl15_zero(s->ticker_buf, (unsigned)sizeof s->ticker_buf);
    g_api.widget_ctor(s->ticker_buf);
    orig = *(uintptr_t *const *)(void *)s->ticker_buf;
    if (!orig || orig[32] != g_api.on_animate_ref) return -3;
    for (i = 0; i < OVL15_VTABLE_WORDS; ++i)
        s->vtable[i] = orig[(int)i - 2];
    s->vtable[34] = (uintptr_t)(void *)&ovl15_tick;
    *(uintptr_t **)(void *)s->ticker_buf = s->vtable + 2;
    s->ticker_layer_id = g_api.id_gen(OVL15_TICKER_ID);
    if (!s->ticker_layer_id) return -4;
    s->ticker_layer = g_api.create_layer(s->system, &s->ticker_layer_id);
    if (!s->ticker_layer) return -5;
    g_api.layer_set_clear(s->ticker_layer, 0);
    g_api.widget_set_layer(s->ticker_buf, &s->ticker_layer_id);
    g_api.layer_set_active(s->ticker_layer, 1);
    g_api.widget_set_animate(s->ticker_buf, 1);
    s->ticker_ready = 1u;
    return 0;
}

static void ovl15_ticker_off(struct ovl15_runtime *s)
{
    if (s->ticker_ready && s->ticker_layer && g_api.layer_set_active)
        g_api.layer_set_active(s->ticker_layer, 0);
}

static int ovl15_queue_push(int act)
{
    struct ovl15_runtime *s = ovl15_rt();
    uint8_t next = (uint8_t)((s->q_tail + 1u) & (OVL15_QUEUE_CAP - 1u));
    if (next == s->q_head) return 0;
    s->q_acts[s->q_tail] = (int8_t)act;
    s->q_tail = next;
    return 1;
}

static void ovl15_queue_clear(struct ovl15_runtime *s)
{
    s->q_head = 0u;
    s->q_tail = 0u;
}

static void ovl15_swallow_add(uint32_t id)
{
    struct ovl15_runtime *s = ovl15_rt();
    unsigned i, free_slot = OVL15_SWALLOW_CAP;
    for (i = 0; i < OVL15_SWALLOW_CAP; ++i) {
        if (s->swallow_ids[i] == id) return;
        if (s->swallow_ids[i] == 0u && free_slot == OVL15_SWALLOW_CAP) free_slot = i;
    }
    if (free_slot == OVL15_SWALLOW_CAP) free_slot = 0u;
    s->swallow_ids[free_slot] = id;
}

static int ovl15_swallow_take(uint32_t id)
{
    struct ovl15_runtime *s = ovl15_rt();
    unsigned i;
    for (i = 0; i < OVL15_SWALLOW_CAP; ++i) {
        if (s->swallow_ids[i] == id) {
            s->swallow_ids[i] = 0u;
            return 1;
        }
    }
    return 0;
}

static void ovl15_swallow_clear(struct ovl15_runtime *s)
{
    unsigned i;
    for (i = 0; i < OVL15_SWALLOW_CAP; ++i) s->swallow_ids[i] = 0u;
}

static void ovl15_clear_pending(struct ovl15_runtime *s)
{
    s->pending_suspend = 0u;
    s->pending_confirm = 0u;
}

static void ovl15_set_mode(struct ovl15_runtime *s, uint32_t mode)
{
    if (s->mode != mode) {
        s->mode = mode;
        FM_TRACE(OVL15_T_MODE, mode);
    }
}

/* Explicit STOCK return (user-selected 返回原生菜单 or bottom-bar close):
 * clears the CUSTOM latch; the next MENU belongs to stock. */
static void ovl15_do_stock_return(struct ovl15_runtime *s)
{
    s->custom_latched = 0u;
    s->reentry_mode = 0u;
    s->want_resume = 0u;
    s->resume_armed = 0u;
    s->installed = 0;
    s->active = 0u;
    s->st.visible = 0;
    s->st.stock_return_requested = 0;
    s->st.focus = FOCUS_LIST;
    s->st.expand = EXPAND_LIST;
    s->st.depth = 0;
    s->st.parent_item = NULL;
    s->st.child_page = NULL;
    s->st.value_focus = 0;
    ovl15_queue_clear(s);
    ovl15_clear_pending(s);
    ovl15_swallow_clear(s);
    ovl22_bridge_detach();
    ovl21_native_off("stock_return");
    ovw_fullmenu_set_native_rail(0);
    s->native_mode = 0u;
    (void)ovw_fullmenu_show(&s->st, 0);   /* Layer::setActive(0) */
    ovl15_set_mode(s, OVL15_MODE_STOCK);
    ovl21_log("STOCK_RETURN", "native", 0u, "installed", 0u, "mode", s->mode, "cat", (uint32_t)s->st.category);
    FM_TRACE(OVL15_T_SRET, 1u);
}

/* CUSTOM_VISIBLE -> CUSTOM_SUSPENDED: Layer truly hidden (setActive(0)),
 * latch kept so the next MENU restores the same page/selection. */
static void ovl15_suspend(struct ovl15_runtime *s, uint32_t why)
{
    if (s->mode == OVL15_MODE_STOCK) return;
    s->st.visible = 0;
    if (s->st.expand == EXPAND_VALUE && !s->st.depth) {
        /* OVL10 cleared value_focus on suspend: return to level-3 selection. */
        s->st.value_focus = 0;
        s->st.expand = EXPAND_LIST;
    } else if (s->st.depth) {
        /* Fourth-level concrete settings page stays page-level on resume. */
        s->st.value_focus = 0;
    } else {
        s->st.value_focus = 0;
    }
    s->active = 0u;
    s->installed = 0;
    s->reentry_mode = 0u;
    s->polled_once = 0u;
    s->pending_suspend = 0u;
    s->pending_confirm = 0u;
    s->want_resume = 0u;
    s->resume_armed = 0u;
    ovl15_queue_clear(s);
    ovl15_swallow_clear(s);               /* no consumed-key release may leak across suspend */
    s->resume_stat_last = 0xFFFFFFFFu;
    ovl22_bridge_suspend(why);            /* ABI page-core suspend; keeps stack */
    ovl21_native_hide(why);               /* Widget::setMode(3) on native hosts */
    (void)ovw_fullmenu_show(&s->st, 0);   /* Layer::setActive(0) */
    ovl15_set_mode(s, OVL15_MODE_CUSTOM_SUSPENDED);
    ovl21_log("SUSPEND", "why", why, "mode", s->mode, "native", (uint32_t)(s->native_mode && ovl21_native_is_active()), "cat", (uint32_t)s->st.category);
    FM_TRACE(OVL15_T_SUSP, why);
}

/* Any exceptional / refresh / rebuild failure fails closed to STOCK:
 * latch cleared, layer inactive, ticker disarmed -> no transparent layer. */
static void ovl15_fail_closed(struct ovl15_runtime *s, int rc)
{
    ovl21_log("FULLMENU_FAIL", "rc", (uint32_t)(-rc), "mode", s->mode, "native", (uint32_t)(s->native_mode && ovl21_native_is_active()), "cat", (uint32_t)s->st.category);
    ovl22_bridge_detach();
    ovl21_native_off("fullmenu_fail");
    ovw_fullmenu_set_native_rail(0);
    s->native_mode = 0u;
    s->custom_latched = 0u;
    s->reentry_mode = 0u;
    s->want_resume = 0u;
    s->resume_armed = 0u;
    s->installed = 0;
    s->active = 0u;
    s->armed = 0u;
    s->st.visible = 0;
    s->st.stock_return_requested = 0;
    ovl15_queue_clear(s);
    ovl15_clear_pending(s);
    (void)ovw_fullmenu_show(&s->st, 0);
    if (s->ticker_ready && s->ticker_layer && g_api.layer_set_active)
        g_api.layer_set_active(s->ticker_layer, 0);
    s->mode = OVL15_MODE_STOCK;
    FM_TRACE(OVL15_T_FAIL, (uint32_t)rc);
    FM_TRACE(OVL15_T_MODE, 0u);
}

/* UI-thread unified menu entry. */
static int ovl15_apply_raw(menu_action_t *act, int do_refresh)
{
    struct ovl15_runtime *s = ovl15_rt();
    int rc;
    if (!s->installed || s->mode != OVL15_MODE_CUSTOM_VISIBLE || s->ui_mode != 0u)
        return -1;
    /* OVL22 modular page bridge: while an ABI page is on top, or when the
     * MyMenu gateway row is activated, the bridge consumes the action without
     * touching the OVL21 menu state machine. */
    if (ovl22_bridge_handle_action(act))
        return 0;
    menu_apply(&s->st, act);
    /* UI-thread navigation trace (compact full state vector).  Field layout:
     * cat[0:2] subtab[3:5] focus[6:7] depth[8] value_focus[9]
     * cursor[10:15] viewport_top[16:21] */
    {
        int cur = menu_page_cursor(&s->st);
        int top = menu_page_first_visible(&s->st);
        uint32_t pack;
        if (cur < 0) cur = 0;
        if (top < 0) top = 0;
        pack = ((uint32_t)s->st.category & 7u) |
               (((uint32_t)s->st.subtab & 7u) << 3) |
               (((uint32_t)s->st.focus & 3u) << 6) |
               (((uint32_t)s->st.depth & 1u) << 8) |
               (((uint32_t)s->st.value_focus & 1u) << 9) |
               (((uint32_t)cur & 63u) << 10) |
               (((uint32_t)top & 63u) << 16) |
               (((uint32_t)s->st.expand & 3u) << 22);
        if ((uint32_t)s->st.focus != s->tr_focus) {
            s->tr_focus = (uint32_t)s->st.focus;
            FM_TRACE(OVL15_T_FOCU, s->tr_focus);
        }
        if ((uint32_t)s->st.depth != s->tr_depth) {
            s->tr_depth = (uint32_t)s->st.depth;
            FM_TRACE(OVL15_T_DPTH, s->tr_depth);
        }
        if ((uint32_t)s->st.expand != s->tr_expand) {
            s->tr_expand = (uint32_t)s->st.expand;
            FM_TRACE(OVL15_T_EXPD, s->tr_expand);
        }
        FM_TRACE(OVL15_T_STAV, pack);
    }
    if (s->st.stock_return_requested) {
        ovl15_do_stock_return(s);
        return 0;
    }
    if (do_refresh) {
        rc = ovw_fullmenu_refresh(&s->st);
        if (rc != OVW_FM_OK) {
            ovl15_fail_closed(s, rc);
            return rc;
        }
        if (s->native_mode) {
            int nrc = ovl21_native_set_category(s->st.category);
            if (nrc != 0) {
                ovl21_log("RAIL_FALLBACK", "reason", 1u, "rc", (uint32_t)(-nrc), "cat", (uint32_t)s->st.category, "native", 1u);
                ovl21_native_off("rail_apply_fail");
                ovw_fullmenu_set_native_rail(0);
                s->native_mode = 0u;
                rc = ovw_fullmenu_refresh(&s->st);
                if (rc != OVW_FM_OK) {
                    ovl15_fail_closed(s, rc);
                    return rc;
                }
            }
        }
        /* Re-assert top z-order once per user action (never per tick).  The
         * stock UI may have repainted/reordered its layers behind us. */
        ovw_fullmenu_raise();
        s->last_raise_ms = ovl15_now_ms();
        /* GEN_Label text rasterises one native present behind setText.  Schedule
         * exactly ONE light settle pass (force text cache bypass, no widget
         * rebuild) so the updated glyphs are committed without waiting for a
         * second key press.  The previous multi-pass full-setter loop caused
         * native UI stalls; this is a single bounded pass. */
        s->settle_refresh = 1u;
        s->settle_at = ovl15_now_ms() + 45u;
    }
    return 0;
}

int ovl15_menu_apply(const menu_action_t *act)
{
    struct ovl15_runtime *s = ovl15_rt();
    menu_action_t a;
    if (!act) return -1;
    if (s->pending_suspend || s->pending_confirm) return -1;
    a = *act;
    return ovl15_apply_raw(&a, 1);
}

void ovl15_set_ui_mode(int mode) { ovl15_rt()->ui_mode = (uint32_t)mode; }
const menu_state_t *ovl15_state(void) { return &ovl15_rt()->st; }
int ovl15_overlay_active(void) { return ovl15_rt()->active != 0u; }
int ovl15_overlay_installed(void) { return ovl15_rt()->installed != 0; }
int ovl15_custom_latched(void) { return ovl15_rt()->custom_latched != 0u; }
int ovl15_mode(void) { return (int)ovl15_rt()->mode; }
int ovl15_reentry_mode(void) { return ovl15_rt()->reentry_mode != 0u; }
int ovl15_menu_resume_pending(void) { return ovl15_rt()->want_resume != 0u; }

/* UI-thread ticker. */
static void ovl15_tick(void *self)
{
    struct ovl15_runtime *s = ovl15_rt();
    uint32_t reason;

    if (!self || self != (void *)s->ticker_buf) return;
    if (!s->armed) return;
    if (s->tid && ovl15_gettid() != s->tid) {
        if (!s->tid_err_logged) {
            s->tid_err_logged = 1u;
            FM_TRACE(OVL5_T4('C', '2', 'E', 'R'), ovl15_gettid());
        }
        return;
    }
    if (!s->tick_logged) {
        s->tick_logged = 1u;
        FM_TRACE(OVL5_T4('C', '0', 'T', 'K'), s->tid);
    }
    /* OVL22 bridge: offline host-event pump + deferred ABI render on UI thread. */
    {
        int brc = ovl22_bridge_tick();
        if (brc != 0) { ovl15_fail_closed(s, brc); return; }
    }
    s->tick_count++;
    if ((s->tick_count & 0xFFFu) == 0u)
        FM_TRACE(OVL5_T4('T', 'K', 'C', 'T'), s->tick_count);
    /* Drain no-I/O input-hook observations on the UI thread. */
    if (s->susp_up_seen != s->susp_up_logged) {
        s->susp_up_logged = s->susp_up_seen;
        ovl21_log("UP_PASS", "press", s->susp_up_seen, "mode", s->mode,
                  "want_resume", s->want_resume, "swallow0", s->swallow_ids[0]);
    }
    if (s->susp_up_rel_seen != s->susp_up_rel_logged) {
        s->susp_up_rel_logged = s->susp_up_rel_seen;
        ovl21_log("UP_RELEASE_PASS", "release", s->susp_up_rel_seen, "mode", s->mode,
                  "want_resume", s->want_resume, "armed", s->resume_armed);
    }
    if (s->menu_arm_seen != s->menu_arm_logged) {
        s->menu_arm_logged = s->menu_arm_seen;
        ovl21_log("MENU_ARM", "count", s->menu_arm_seen, "mode", s->mode,
                  "want_resume", s->want_resume, "resume_armed", s->resume_armed);
    }

#ifdef OVL15_DIAG_EVQ
    while (s->evq_drained < s->evq_n) {
        FM_TRACE(OVL5_T4('E', 'V', 'Q', '0'), s->evq_log[s->evq_drained++]);
    }
#endif
    /* Log key ids observed by the input hook (I/O stays on UI thread). */
    if (s->key_obs_pending) {
        uint32_t stt = 0u;
        s->key_obs_pending = 0u;
        FM_TRACE(OVL15_T_KEYP, s->key_obs_id);
        /* Read-only native state sample for the PLAY/S1/MENU evidence matrix:
         * bit0=getPbExistenceStatus, bit1=getHalfShutterRelease,
         * bit2=getMenuExistenceStatus, bit3=getFnMenuExistenceStatus. */
        if (g_api.get_pb_exists && g_api.get_pb_exists()) stt |= 1u;
        if (g_api.get_half_shutter && g_api.get_half_shutter()) stt |= 2u;
        if (g_api.get_menu_exists && g_api.get_menu_exists()) stt |= 4u;
        if (g_api.get_fn_exists && g_api.get_fn_exists()) stt |= 8u;
        FM_TRACE(OVL15_T_STAT, stt);
    }

    /* 1. Hook requested a suspend (MENU/PLAY/S1/CENTER handoff). */
    if (s->mode == OVL15_MODE_CUSTOM_VISIBLE && s->pending_suspend) {
        uint32_t why = s->pending_suspend;
        s->pending_suspend = 0u;
        if (why == OVL15_SUSP_CENTER && s->pending_confirm) {
            menu_action_t a;
            s->pending_confirm = 0u;
            a.type = ACT_ENTER; a.a = a.b = a.c = a.d = 0;
            menu_apply(&s->st, &a);       /* account single stock handoff */
            if (s->st.stock_return_requested) {
                /* Explicit 返回原生菜单: the same ENTER was forwarded to the
                 * stock Mods page (toggling the mod OFF -> ov_mod_life(0));
                 * this is the fail-safe path if stock did not consume it. */
                ovl15_do_stock_return(s);
                return;
            }
        }
        ovl15_suspend(s, why);
        return;
    }

    /* 2. CUSTOM_SUSPENDED: MENU-only resume, gated by stock state. */
    if (s->mode == OVL15_MODE_CUSTOM_SUSPENDED) {
        if (!s->custom_latched) { ovl15_set_mode(s, OVL15_MODE_STOCK); return; }
        if (s->want_resume) {
            int rc;
            uint32_t now = ovl15_now_ms();
            int hs = (g_api.get_half_shutter && g_api.get_half_shutter()) ? 1 : 0;
            int pb = (g_api.get_pb_exists && g_api.get_pb_exists()) ? 1 : 0;
            int mx = (g_api.get_menu_exists && g_api.get_menu_exists()) ? 1 : 0;
            uint32_t stt = (uint32_t)((pb ? 1 : 0) | (hs ? 2 : 0) | (mx ? 4 : 0));
            if (!s->resume_armed) {
                s->resume_armed = 1u;
                s->menu_resume_at = now + OVL15_RESUME_DELAY_MS;
                ovl21_log("MENU_GATE", "want", 1u, "pb", (uint32_t)pb, "hs", (uint32_t)hs, "mx", (uint32_t)mx);
            }
            if (stt != s->resume_stat_last) {
                s->resume_stat_last = stt;
                FM_TRACE(OVL15_T_STAT, stt);
                ovl21_log("RESUME_WAIT", "pb", (uint32_t)pb, "hs", (uint32_t)hs, "mx", (uint32_t)mx, "armed", s->resume_armed);
            }
            if (s->ui_mode != 0u) return;
            /* MENU-only + stock-state gate.  The explicit MENU request may
             * re-show only after the stock firmware has actually produced its
             * native menu (mx != 0); a black playback frame or a transition
             * frame has mx=0 and is never treated as a valid resume state.
             * The 180 ms settle lets the clean stock menu present first. */
            if (!mx) return;
            if ((int32_t)(now - s->menu_resume_at) < 0) return;
            s->want_resume = 0u;
            s->resume_armed = 0u;
            s->st.visible = 1;
            rc = ovw_fullmenu_show(&s->st, 1);
            if (rc == 0) {
                s->installed = 1;
                s->active = 1u;
                s->reentry_mode = 1u;
                s->reentry_grace = ovl15_now_ms() + 400u;
                s->polled_once = 0u;
                s->settle_refresh = 0u;
                s->st.stock_return_requested = 0;
                if (s->st.expand == EXPAND_VALUE && !s->st.depth) {
                    s->st.value_focus = 0;
                    s->st.expand = EXPAND_LIST;
                } else if (s->st.depth) {
                    s->st.value_focus = 0;
                } else {
                    s->st.value_focus = 0;
                }
                s->last_raise_ms = ovl15_now_ms();
                s->settle_refresh = 1u;
                s->settle_at = ovl15_now_ms() + 45u;
                ovl15_queue_clear(s);
                ovl15_clear_pending(s);
                ovl15_set_mode(s, OVL15_MODE_CUSTOM_VISIBLE);
                if (s->native_mode && ovl21_native_is_active()) {
                    int nrc = ovl21_native_resume(5u);
                    int crc = ovl21_native_set_category(s->st.category);
                    if (nrc == 0 && crc == 0) {
                        ovw_fullmenu_raise();
                    } else {
                        ovl21_log("RAIL_FALLBACK", "reason", 2u, "nrc", (uint32_t)(-nrc), "crc", (uint32_t)(-crc), "cat", (uint32_t)s->st.category);
                        ovl21_native_off("resume_fail");
                        ovw_fullmenu_set_native_rail(0);
                        s->native_mode = 0u;
                        (void)ovw_fullmenu_refresh(&s->st);
                        ovw_fullmenu_raise();
                    }
                }
                if (ovl22_bridge_page_active()) {
                    int brc = ovl22_bridge_resume(5u);
                    if (brc != 0) { ovl15_fail_closed(s, brc); return; }
                }
                ovl21_log("RESUME_OK", "pb", (uint32_t)pb, "hs", (uint32_t)hs, "mx", (uint32_t)mx, "cat", (uint32_t)s->st.category);
                ovl21_log("RESUME_OK2", "why", 5u, "native", s->native_mode, "mode", s->mode, "armed", s->armed);
                FM_TRACE(OVL15_T_M1RS, 1u);
                FM_TRACE(OVL15_T_RESU, 1u);
            } else {
                s->st.visible = 0;
                FM_TRACE(OVL15_T_M1RS, (uint32_t)rc);
                FM_TRACE(OVL15_T_RESU, (uint32_t)rc);
                ovl15_fail_closed(s, rc);
            }
        }
        return;
    }

    if (s->mode != OVL15_MODE_CUSTOM_VISIBLE || !s->active) return;

    /* 3. Poll native UI state on the UI thread. */
    {
        uint32_t now = ovl15_now_ms();
        if (!s->polled_once || (uint32_t)(now - s->last_poll_ms) >= OVL15_POLL_MS) {
            int in_grace = (s->reentry_mode && (int32_t)(now - s->reentry_grace) < 0);
            s->polled_once = 1u;
            s->last_poll_ms = now;
            if (!in_grace) {
                reason = ovl15_ui_reason();
                if (reason) {
                    uint32_t stt = 0u;
                    if (g_api.get_pb_exists && g_api.get_pb_exists()) stt |= 1u;
                    if (g_api.get_half_shutter && g_api.get_half_shutter()) stt |= 2u;
                    if (g_api.get_menu_exists && g_api.get_menu_exists()) stt |= 4u;
                    if (g_api.get_fn_exists && g_api.get_fn_exists()) stt |= 8u;
                    FM_TRACE(OVL15_T_STAT, stt);
                    ovl15_suspend(s, ovl15_map_suspend_reason(reason));
                    FM_TRACE(OVL5_T4('H', 'I', 'D', 'E'), reason);
                    return;
                }
            }
        }
    }

    /* 3a. Low-rate z-order heartbeat (1 Hz): keep the opaque overlay layer
     * above stock UI elements regenerated while CUSTOM is visible.  This is
     * deliberately not per animation tick and does not touch widget state. */
    {
        uint32_t now = ovl15_now_ms();
        if ((uint32_t)(now - s->last_raise_ms) >= OVL15_ZORDER_MS) {
            s->last_raise_ms = now;
            ovw_fullmenu_raise();
            s->raise_logged++;
            if ((s->raise_logged & 7u) == 1u)
                FM_TRACE(OVL15_T_ZORD, (uint32_t)ovw_fullmenu_raise_count());
        }
    }

    /* 3b. Settle refresh: re-issue widget setters so the native label
     * textures (which rasterize one frame behind panel updates) are drawn
     * without requiring another key press. */
    if (s->settle_refresh && s->q_head == s->q_tail) {
        uint32_t now = ovl15_now_ms();
        if ((int32_t)(now - s->settle_at) >= 0) {
            int src;
            s->settle_refresh--;
            ovw_fullmenu_force_text(1);
            src = ovw_fullmenu_refresh(&s->st);
            ovw_fullmenu_force_text(0);
            if (src != OVW_FM_OK) {
                ovl15_fail_closed(s, src);
                return;
            }
            if (s->native_mode) {
                int nrc = ovl21_native_set_category(s->st.category);
                if (nrc != 0) {
                    ovl21_log("RAIL_FALLBACK", "reason", 3u, "rc", (uint32_t)(-nrc), "cat", (uint32_t)s->st.category, "native", 1u);
                    ovl21_native_off("settle_rail_fail");
                    ovw_fullmenu_set_native_rail(0);
                    s->native_mode = 0u;
                    (void)ovw_fullmenu_refresh(&s->st);
                }
            }
        }
    }

    /* 4. Drain queued navigation actions. */
    while (s->q_head != s->q_tail) {
        menu_action_t a;
        int code = (int)s->q_acts[s->q_head];
        s->q_head = (uint8_t)((s->q_head + 1u) & (OVL15_QUEUE_CAP - 1u));
        if (s->mode != OVL15_MODE_CUSTOM_VISIBLE || !s->active || !s->installed) {
            ovl15_queue_clear(s);
            break;
        }
        a.type = (act_type_t)code;
        a.a = a.b = a.c = a.d = 0;
        (void)ovl15_apply_raw(&a, 1);
        if (s->mode != OVL15_MODE_CUSTOM_VISIBLE) break;
    }
}

/* True when the cursor is on the synthetic 返回原生菜单 entry (grid row at
 * tile_count, or the list row after item_count).  The ENTER must be handed to
 * stock (like an ITEM_VALUE) so the stock Mods item is toggled OFF and the
 * firmware leaves CUSTOM together with the mod. */
static int ovl15_return_row_active(void)
{
    struct ovl15_runtime *s = ovl15_rt();
    const menu_page_t *pg;
    int cur, real;
    if (!s->installed || s->mode != OVL15_MODE_CUSTOM_VISIBLE ||
        !s->st.visible || s->ui_mode != 0u) return 0;
    /* Only the ROOT synthetic 返回原生菜单 row hands ENTER to stock, and only
     * when level 3 is actually selected/focused.  CATEGORY / SUBTAB browsing
     * uses ENTER to enter a level; child-page 返回上级 is a pure model action. */
    if (s->st.depth) return 0;
    if (s->st.expand != EXPAND_LIST || s->st.focus != FOCUS_LIST) return 0;
    pg = menu_current_page(&s->st);
    if (!pg) return 0;
    if (menu_page_is_grid(pg)) return s->st.grid_cursor == pg->tile_count;
    cur = s->st.cursor;
    real = pg->item_count > 0 ? pg->item_count : 0;
    return cur == real;
}

/* SMOD hook entry: EventQueue::push(queue, ev), Thumb. */
__attribute__((used))
uint32_t ovl15_fullmenu_evq_push_hook(void *queue, void *ev)
{
    struct ovl15_runtime *s = ovl15_rt();
    uint32_t id;
    int act = -1;

    if (!ev) return ovl15_orig_evq_push(queue, ev);
    id = *(const volatile uint32_t *)((const uint8_t *)ev + 4u);
#ifdef OVL15_DIAG_EVQ
    if ((id & 0xFFFF0000u) == 0x15010000u && s->evq_n < 48u) s->evq_log[s->evq_n++] = id;
#endif

    /* Stock processing re-pushes pass-through control keys (MENU/PLAY/S1/
     * ENTER) into the same EventQueue several times.  Suppress those echoes
     * until the injected key's paired release arrives: each physical press
     * must drive exactly one CUSTOM state transition. */
    if (s->mute_press_id) {
        if (id == s->mute_press_id)
            return ovl15_orig_evq_push(queue, ev);
        if (id == s->mute_press_id - 1u)
            s->mute_press_id = 0u;
    }

    /* OVL21 lifecycle fix: in CUSTOM_SUSPENDED a physical UP press/release
     * never triggers overlay resume and is never swallowed.  It is passed
     * through to stock with its native semantics intact.  This special case
     * precedes the visible-mode swallow table by design. */
    if (s->mode == OVL15_MODE_CUSTOM_SUSPENDED) {
        if (id == OVL15_KEY_UP_PRESS) {
            s->susp_up_seen++;
            return ovl15_orig_evq_push(queue, ev);
        }
        if (id == OVL15_KEY_UP_PRESS - 1u) {
            s->susp_up_rel_seen++;
            return ovl15_orig_evq_push(queue, ev);
        }
    }

    /* Paired releases of keys consumed while visible are always swallowed. */
    if (ovl15_swallow_take(id)) return 0u;

    if (!s->armed || s->ui_mode != 0u || !s->custom_latched)
        return ovl15_orig_evq_push(queue, ev);

    if (id == OVL5D_KEY_MENU_PRESS || id == OVL5D_KEY_PLAY_PRESS ||
        id == OVL5D_KEY_S1_PRESS || id == OVL5D_KEY_ENTER_PRESS) {
        s->key_obs_id = id;
        s->key_obs_pending = 1u;
    }

    /* CUSTOM_SUSPENDED: all keys pass through to stock; MENU arms re-entry. */
    if (s->mode == OVL15_MODE_CUSTOM_SUSPENDED) {
        if (id == OVL5D_KEY_MENU_PRESS) {
            s->mute_press_id = id;
            s->menu_arm_seen++;
            if (!s->want_resume) {
                s->want_resume = 1u;
                s->resume_armed = 0u;
                s->resume_stat_last = 0xFFFFFFFFu;
            }
        }
        return ovl15_orig_evq_push(queue, ev);
    }

    if (s->mode != OVL15_MODE_CUSTOM_VISIBLE || !s->active || !s->st.visible)
        return ovl15_orig_evq_push(queue, ev);

    /* ---- CUSTOM_VISIBLE ---- */
    /* MENU leaves the overlay (suspend) and passes through to stock; the next
     * MENU re-enters CUSTOM_VISIBLE.  PLAY/S1 likewise hide the layer without
     * touching the latch. */
    if (id == OVL5D_KEY_PLAY_PRESS) {
        s->mute_press_id = id;
        if (!s->pending_suspend) s->pending_suspend = OVL15_SUSP_PLAY;
        return ovl15_orig_evq_push(queue, ev);
    }
    if (id == OVL5D_KEY_S1_PRESS) {
        s->mute_press_id = id;
        if (!s->pending_suspend) s->pending_suspend = OVL15_SUSP_S1;
        return ovl15_orig_evq_push(queue, ev);
    }
    if (id == OVL5D_KEY_MENU_PRESS) {
        s->mute_press_id = id;
        if (!s->pending_suspend) s->pending_suspend = OVL15_SUSP_MENU;
        return ovl15_orig_evq_push(queue, ev);
    }
    if (s->pending_suspend || s->pending_confirm)
        return ovl15_orig_evq_push(queue, ev);

    switch (id) {
    case OVL15_KEY_UP_PRESS:    act = ACT_UP; break;
    case OVL15_KEY_DOWN_PRESS:  act = ACT_DOWN; break;
    case OVL15_KEY_RIGHT_PRESS: act = ACT_RIGHT; break;
    case OVL15_KEY_LEFT_PRESS:  act = ACT_LEFT; break;
    case OVL15_KEY_WHEEL_CW:    act = ACT_WHEEL_CW; break;
    case OVL15_KEY_WHEEL_CCW:   act = ACT_WHEEL_CCW; break;
    case OVL5D_KEY_ENTER_PRESS:
        if (ovl15_return_row_active()) {
            /* Only the explicit 返回原生菜单 row hands the single physical
             * ENTER to stock: the stock Mods item toggles OFF and the firmware
             * leaves CUSTOM (ov_mod_life(0)).  Ordinary value/arrow rows stay
             * display-only and never write a camera setting. */
            s->mute_press_id = id;
            s->pending_suspend = OVL15_SUSP_CENTER;
            s->pending_confirm = 1u;
            return ovl15_orig_evq_push(queue, ev);
        }
        act = ACT_ENTER;
        break;
    default:
        return ovl15_orig_evq_push(queue, ev);
    }

    if (!ovl15_queue_push(act))
        return ovl15_orig_evq_push(queue, ev);
    ovl15_swallow_add(id - 1u);   /* paired release */
    return 0u;
}

__attribute__((used))
int ov_mod_life(int on)
{
    struct ovl15_runtime *s = ovl15_rt();
    int wrc, arc;
    uint32_t bc;

    if (!on) {
        ovl21_log("MOD_OFF_BEGIN", "mode", s->mode, "native_mode", s->native_mode, "native_active", (uint32_t)ovl21_native_is_active(), "cat", (uint32_t)s->st.category);
        ovl22_bridge_detach();
        ovl21_native_off("mod_off");
        ovw_fullmenu_set_native_rail(0);
        s->native_mode = 0u;
        s->menu_resume_at = 0u;
        s->custom_latched = 0u;
        s->reentry_mode = 0u;
        s->want_resume = 0u;
        s->resume_armed = 0u;
        s->installed = 0;
        s->active = 0u;
        s->armed = 0u;
        s->st.visible = 0;
        s->st.stock_return_requested = 0;
        s->mode = OVL15_MODE_STOCK;
        ovl15_clear_pending(s);
        ovl15_queue_clear(s);
        ovl15_swallow_clear(s);
        ovl15_ticker_off(s);
        FM_TRACE(OVL5_T4('O', 'F', 'F', '0'), 0u);
        (void)ovw_fullmenu_show(s->st_inited ? &s->st : NULL, 0);
        ovl21_log("MOD_OFF_OK", "mode", s->mode, "native_active", (uint32_t)ovl21_native_is_active(), "installed", (uint32_t)s->installed, "armed", s->armed);
        return 0;
    }

    FM_TRACE(OVL5_T4('A', '0', 'E', 'N'), 1u);
    FM_TRACE(OVL5_T4('A', '1', 'L', 'R'), 0u);
    s->mode = OVL15_MODE_STOCK;
    s->custom_latched = 0u;
    s->reentry_mode = 0u;
    s->want_resume = 0u;
    s->resume_armed = 0u;
    s->installed = 0;
    s->active = 0u;
    s->armed = 0u;
    ovl15_clear_pending(s);
    ovl15_queue_clear(s);
    ovl15_swallow_clear(s);

    ovw_fullmenu_bind_device();
    ovl15_bind_platform();
    FM_TRACE(OVL5_T4('A', '2', 'I', 'N'), 0u);

    bc = menu_data_bind_count();
    {
        int brc = menu_data_bind();
        if (brc != 0) {
            FM_TRACE(OVL5_T4('M', 'D', 'E', 'R'), (uint32_t)brc);
            ovl15_fail_closed(s, brc);
            return 0;
        }
        if (menu_data_bind_count() != bc)
            FM_TRACE(OVL5_T4('M', 'D', 'B', 'D'), (uint32_t)menu_data_image_base());
    }

    /* Every full firmware activation (initial ON or a later OFF->ON toggle via
     * the stock Mods item) starts on a clean, safe root page (AF page0 row0).
     * The stock UI can re-push the ON ENTER into the EventQueue after the
     * toggle handler returns; if the remembered state were the synthetic
     * 返回原生菜单 row, the echo would be treated as a stock-return handoff and
     * re-toggle the Mods item recursively.  A clean root page makes any such
     * echo a harmless display-only ENTER.  Suspend/resume (MENU/PLAY/S1) does
     * NOT call ov_mod_life and keeps the in-session page/selection memory. */
    menu_state_init(&s->st);
    s->st_inited = 1u;
    s->st.visible = 1;
    s->st.stock_return_requested = 0;
    s->ui_mode = 0u;
    FM_TRACE(OVL5_T4('A', '3', 'B', 'D'), 0u);

    s->native_mode = 0u;
    s->native_last_rc = 0u;
    ovw_fullmenu_set_native_rail(0);
    wrc = ovw_fullmenu_show(&s->st, 1);
    FM_TRACE(OVL5_T4('A', '9', 'R', 'T'), (uint32_t)wrc);
    if (wrc != 0) {
        ovl15_fail_closed(s, wrc);
        return 0;
    }

    /* OVL21 native stock-composite image / SD backend.  If the external pack
     * is missing/truncated/bad-hash/bad-format/read-error, ovl21_native_on()
     * has already rolled back every native object and returns a positive code;
     * the verified OVL20 glyph rail shown above remains active (fail-closed,
     * no partial native UI and no residue). */
    {
        int nrc = ovl21_native_on(0u, NULL);
        s->native_last_rc = (uint32_t)nrc;
        if (nrc == 0) {
            s->native_mode = 1u;
            ovw_fullmenu_set_native_rail(1);
            wrc = ovw_fullmenu_refresh(&s->st);
            if (wrc != OVW_FM_OK) {
                ovl15_fail_closed(s, wrc);
                return 0;
            }
            if (ovl21_native_is_active()) {
                if (ovl21_native_set_category(s->st.category) != 0) {
                    ovl21_log("RAIL_FALLBACK", "reason", 4u, "rc", 1u, "cat", (uint32_t)s->st.category, "native", 1u);
                    ovl21_native_off("activate_rail_fail");
                    ovw_fullmenu_set_native_rail(0);
                    s->native_mode = 0u;
                    (void)ovw_fullmenu_refresh(&s->st);
                }
            }
            ovw_fullmenu_raise();
        } else {
            s->native_mode = 0u;
            ovw_fullmenu_set_native_rail(0);
            ovl21_log("RAIL_FALLBACK", "reason", 5u, "rc", (uint32_t)nrc, "cat", (uint32_t)s->st.category, "native", 0u);
            (void)ovw_fullmenu_refresh(&s->st); /* redraw glyph rail deterministically */
            ovw_fullmenu_raise();
        }
    }

    s->tid = ovl15_gettid();
    arc = ovl15_arm_ticker(s);
    if (arc != 0) {
        FM_TRACE(OVL5_T4('C', '1', 'E', 'R'), (uint32_t)arc);
        ovl15_fail_closed(s, arc);
        return 0;
    }

    s->installed = 1;
    s->active = 1u;
    s->armed = 1u;
    s->custom_latched = 1u;       /* Mods page ON = CUSTOM mode entry */
    s->reentry_mode = 0u;
    s->polled_once = 0u;
    s->last_raise_ms = ovl15_now_ms();
    s->settle_refresh = 1u;
    s->settle_at = ovl15_now_ms() + 45u;
    s->mode = OVL15_MODE_CUSTOM_VISIBLE;
    FM_TRACE(OVL15_T_MODE, OVL15_MODE_CUSTOM_VISIBLE);
    if (!s->arm_logged) {
        s->arm_logged = 1u;
        FM_TRACE(OVL5_T4('C', '0', 'A', 'R'), 1u);
    }
    ovl22_bridge_attach(&s->st);
    ovl21_log("ON_OK", "mode", s->mode, "native_mode", s->native_mode, "cat", (uint32_t)s->st.category, "native_rc", s->native_last_rc);
    return 0;
}

#ifdef OVL15_HOST_TEST
void ovl15_host_bind_api(const ovl5d_api_t *api) { if (api) g_api = *api; }
void ovl15_host_reset(void)
{
    ovl15_zero(OVL15_BSS_PTR(OVL15_BSS_MOD_OFF), OVL15_BSS_MOD_SIZE);
    ovl15_zero(&g_api, (unsigned)sizeof g_api);
}
void ovl15_host_set_now(uint32_t ms) { ovl15_rt()->host_now = ms; }
void ovl15_host_tick_once(void)
{
    struct ovl15_runtime *s = ovl15_rt();
    void (*fn)(void *) = (void (*)(void *))(uintptr_t)s->vtable[34];
    if (s->ticker_ready && fn) fn((void *)s->ticker_buf);
}
#endif


