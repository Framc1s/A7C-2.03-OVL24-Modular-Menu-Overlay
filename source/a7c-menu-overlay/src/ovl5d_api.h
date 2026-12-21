/* ovl5d_api.h - OVL-5D gallery/playback & half-shutter focus auto-hide
 * API contract (A7C FW 2.03).
 *
 * OVL-5D keeps the full OVL-5C close/input/UI-switch semantics and adds a
 * minimal, bounded auto-hide extension for two real-camera gaps observed in
 * run28:
 *   - PLAY / gallery (HIDE reason 6)
 *   - half-shutter / return-to-focus (HIDE reason 7)
 *
 * New 2.03 evidence paths (no new stock object offsets):
 *   - EventQueue::push hook (same MenuA7C2 target) observes physical PLAY
 *     [0x150100d2]/[0x150100d1] and S1 half-shutter [0x15010022]/[0x15010021]
 *     and always forwards them to the original queue.
 *   - CmnForUseMultipleViewStatus::getPbExistenceStatus() (look203 + 2.03
 *     viewUnified2 dynsym 0x4a47e1; wrapper calls getCurrentViewPbBase()).
 *   - CmnForUseMultipleViewStatus::getHalfShutterRelease() (2.03 viewUnified2
 *     dynsym 0x4a43bd; imported and used by viewUnified7 on 2.03).
 *   - InfraInput::GetInstance() + GetEventStatus(keys,2,id,0) (look203
 *     verified API; same call pattern as look203 MENU poll 0x150100f0).
 *
 * All values below are reference-layout VAs (reference_layout_a7c203.txt:
 * libObj ref base 0x05d00000, viewUnified2 ref base 0x155e6000). core.c RLC1
 * adds the runtime bias.
 * No hard-coded 2.03 runtime absolute addresses are used.
 */
#ifndef OVL5D_API_H
#define OVL5D_API_H

#include <stdint.h>

enum ovl5d_extra_index {
    OVL5D_X_GET_WIDGET = 0,       /* libObj +0x005f05ef WidgetLayouter::getWidget */
    OVL5D_X_WIDGET_CTOR,          /* libObj +0x006138a1 Widget::Widget() */
    OVL5D_X_WIDGET_SET_ANIMATE,   /* libObj +0x0062cc49 WidgetBase::setAnimate(bool) */
    OVL5D_X_WIDGET_ON_ANIMATE,    /* libObj +0x0062c8eb WidgetBase::onAnimate() */
    OVL5D_X_GET_FN_EXISTS,        /* viewUnified2 +0x004a487d getFnMenuExistenceStatus */
    OVL5D_X_GET_MENU_EXISTS,      /* viewUnified2 +0x004a4025 getMenuExistenceStatus */
    OVL5D_X_GET_INHERITED_MODE,   /* libObj +0x0062cb0d WidgetBase inherited display mode */
    OVL5D_X_MENU_VTABLE,          /* viewUnified2 +0x00b72540 PAS_MenuListTab vtable+8 */
    OVL5D_X_GET_PB_EXISTS,        /* viewUnified2 +0x004a47e1 getPbExistenceStatus */
    OVL5D_X_GET_HALF_SHUTTER,     /* viewUnified2 +0x004a43bd getHalfShutterRelease */
    OVL5D_X_INFRA_GET_INSTANCE,   /* libObj +0x008c2361 InfraInput::GetInstance */
    OVL5D_X_INFRA_GET_EVENT_STATUS, /* libObj +0x008c2ac1 InfraInput::GetEventStatus */
    OVL5D_X_COUNT
};

/* Defined in overlay5d_api.S as explicit 32-bit reference-layout words. */
extern const uint32_t ovl5d_extra_api[OVL5D_X_COUNT] __attribute__((visibility("hidden")));

/* Original EventQueue::push prologue replay + resume at reference VA
 * 0x0659ffe1 (libObj RVA 0x89ffe0 | Thumb), identical to OVL-5C. */
extern uint32_t ovl5d_orig_evq_push(void *queue, void *ev)
    __attribute__((visibility("hidden")));

typedef struct {
    void *(*sys_get_instance)(void);
    void *(*create_layer)(void *, const uint32_t *);
    void (*layer_set_active)(void *, int);
    void (*layer_set_clear)(void *, int);
    uint32_t (*id_gen)(const char *);
    void (*widget_set_layer)(void *, const uint32_t *);
    uint32_t (*get_widget)(uint32_t, uint32_t, uint32_t, uint32_t *);
    void (*widget_ctor)(void *);
    void (*widget_set_animate)(void *, int);
    uintptr_t on_animate_ref;
    int (*get_menu_exists)(void);
    int (*get_fn_exists)(void);
    int (*get_inherited_mode)(uint32_t);
    uintptr_t menu_vtable;
    int (*get_pb_exists)(void);
    int (*get_half_shutter)(void);
    void *(*infra_get_instance)(void);
    int (*infra_get_event_status)(void *, int, int, void *);
} ovl5d_api_t;

/* Physical key event ids (ILCE-7C 2.03).
 * Base values come from the 2.03 viewUnified2 hardware-key remap table:
 *   0x000001ac (KEY_TACT_ENTER) -> 0x15010040 -> press 0x42 / rel 0x41
 *   0x000001ab (KEY_TACT_MENU)  -> 0x150100f0 -> press 0xf2 / rel 0xf1
 *   0x000001f7 (KEY_TACT_PLAY)  -> 0x150100d0 -> press 0xd2 / rel 0xd1
 *   0x000001f1 (KEY_TACT_LOCK)  -> 0x15010020 -> press 0x22 / rel 0x21
 * The +2 press / +1 release convention is proven by MenuA7C2/MenuTouchFull
 * ENTER/MENU and by E9204 S2 0x15010031/32. */
#define OVL5D_KEY_ENTER_PRESS  0x15010042u
#define OVL5D_KEY_ENTER_REL    0x15010041u
#define OVL5D_KEY_MENU_PRESS   0x150100f2u
#define OVL5D_KEY_PLAY_PRESS   0x150100d2u
#define OVL5D_KEY_PLAY_REL     0x150100d1u
#define OVL5D_KEY_PLAY_POLL    0x150100d0u
#define OVL5D_KEY_S1_PRESS     0x15010022u
#define OVL5D_KEY_S1_REL       0x15010021u
#define OVL5D_KEY_S1_POLL      0x15010020u

/* HIDE trace reason codes. 1..5 are unchanged from OVL-5C; 6/7 are OVL-5D. */
#define OVL5D_HIDE_CENTER_KEY   1u
#define OVL5D_HIDE_MENU_KEY     2u
#define OVL5D_HIDE_MENU_LOST    3u
#define OVL5D_HIDE_TAB_CHANGED  4u
#define OVL5D_HIDE_FN_MENU      5u
#define OVL5D_HIDE_PLAY         6u
#define OVL5D_HIDE_FOCUS        7u

#ifdef OVL5D_HOST_TEST
void ovl5d_host_bind_api(const ovl5d_api_t *api);
void ovl5d_host_reset(void);
void ovl5d_host_set_now(uint32_t ms);
void ovl5d_host_tick_once(void);
#endif

#endif /* OVL5D_API_H */