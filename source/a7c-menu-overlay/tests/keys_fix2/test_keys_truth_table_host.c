/* OVL24 keys root-cause host truth-table test (offline, no camera, no QEMU).
 *
 * Run from the public release root or anywhere:
 *   bash source/a7c-menu-overlay/tests/keys_fix2/run_host_truth_test.sh
 *
 * This includes the REAL menu_model.c / menu_grid_data.c / menu_data.h from
 * the fix2 fork and the REAL ovl15_fullmenu.h physical key constants.  The
 * only mirrored code is the two-case event->ACT switch of
 * ovl15_fullmenu_evq_push_hook (kept equivalent to the product switch below).
 * Inputs are PHYSICAL PRESS EVENT CODES only:
 *   0x15010072 = physical RIGHT  (KEY_TACT_RIGHT 0x1af -> base ...70 -> +2)
 *   0x15010082 = physical LEFT   (KEY_TACT_LEFT  0x15  -> base ...80 -> +2)
 *   0x15010062 = DOWN, 0x15010042 = ENTER, 0x150100f2 = MENU
 *
 * Counterexample (must fail): revert ONLY the two direction constants in a
 * scratch copy of the fix2 header (the runner does this).  Then 0x72 is
 * labelled ACT_LEFT and the first parent-context assertion fails -- i.e. the
 * test catches the fix1 mapper bug rather than reproducing it.
 */
#include <stdio.h>
#include <string.h>
#include <assert.h>

/* Rename the static menu image so this host test can attach a mutable tree,
 * exactly like tools/ovl13_model_host_test.c. */
#define g_menu g_menu_static
#define g_menu_category_count g_menu_category_count_static
#include "menu_data.h"
#undef g_menu
#undef g_menu_category_count

static menu_category_t g_menu[8];
static const int g_menu_category_count = 8;

#include "menu_model.c"
#include "menu_grid_data.c"
#include "ovl15_fullmenu.h"

#define P_RIGHT 0x15010072u
#define P_LEFT  0x15010082u
#define P_DOWN  0x15010062u
#define P_UP    0x15010052u
#define P_ENTER 0x15010042u
#define P_MENU  0x150100f2u

static int checks = 0;

#define TRUTH(cond) do { checks++; if (!(cond)) { \
    printf("FAIL line %d: %s (state cat=%d sub=%d exp=%d foc=%d cur=%d depth=%d)\n", \
           __LINE__, #cond, s.category, s.subtab, s.expand, s.focus, s.cursor, s.depth); \
    return 1; } } while (0)

/* The two direction case labels of ovl15_fullmenu_evq_push_hook (the rest of
 * the switch: up/down/wheel unchanged, not needed for the direction table). */
static act_type_t act_for_physical_press(uint32_t id)
{
    switch (id) {
    case OVL15_KEY_UP_PRESS:    return ACT_UP;
    case OVL15_KEY_DOWN_PRESS:  return ACT_DOWN;
    case OVL15_KEY_RIGHT_PRESS: return ACT_RIGHT;
    case OVL15_KEY_LEFT_PRESS:  return ACT_LEFT;
    case OVL15_KEY_WHEEL_CW:    return ACT_WHEEL_CW;
    case OVL15_KEY_WHEEL_CCW:   return ACT_WHEEL_CCW;
    case P_ENTER:               return ACT_ENTER;
    case P_MENU:                return ACT_MENU;
    default:                    return ACT_NONE;
    }
}

static void press(menu_state_t *s, uint32_t id)
{
    menu_action_t a;
    memset(&a, 0, sizeof a);
    a.type = act_for_physical_press(id);
    assert(a.type != ACT_NONE);
    menu_apply(s, &a);
    assert(menu_state_is_consistent(s));
}

static void setup_test_menu(void)
{
    int i;
    for (i = 0; i < 8; ++i) g_menu[i] = g_menu_static[i];
}

/* Main assertion run: canonical parent-context behaviour driven ONLY by the
 * physical press codes.  Fails against the reverted (fix1) header. */
static int test_ovl21_parent_context(void)
{
    menu_state_t s;
    setup_test_menu();
    menu_state_init(&s);
    TRUTH(s.category == 4 && s.subtab == 0 && s.focus == FOCUS_LIST && s.expand == EXPAND_LIST);

    /* State after ON: category 4, level-3 list visible.
     * Physical LEFT one level at a time must return/collapse. */
    press(&s, P_LEFT);
    TRUTH(s.expand == EXPAND_SUBTAB && s.focus == FOCUS_SUBTAB);
    press(&s, P_LEFT);
    TRUTH(s.expand == EXPAND_COLLAPSED && s.focus == FOCUS_CATEGORY);

    /* Physical RIGHT must go one level deeper / expand. */
    press(&s, P_RIGHT);
    TRUTH(s.expand == EXPAND_SUBTAB && s.focus == FOCUS_SUBTAB);
    press(&s, P_RIGHT);
    TRUTH(s.expand == EXPAND_LIST && s.focus == FOCUS_LIST);

    /* Same semantics in another stock column (category 4): LEFT collapses
     * the list then the subtab; RIGHT re-expands both. */
    press(&s, P_LEFT);
    TRUTH(s.expand == EXPAND_SUBTAB);
    press(&s, P_LEFT);
    TRUTH(s.expand == EXPAND_COLLAPSED);
    press(&s, P_RIGHT);
    TRUTH(s.expand == EXPAND_SUBTAB);
    press(&s, P_RIGHT);
    TRUTH(s.expand == EXPAND_LIST);

    /* Navigate collapsed categories down to MyMenu (4 -> 5 -> 6 -> 7 -> 0),
     * then expand with physical RIGHT the whole way to the gateway row. */
    press(&s, P_LEFT);
    press(&s, P_LEFT);
    TRUTH(s.expand == EXPAND_COLLAPSED && s.category == 4);
    press(&s, P_DOWN);
    TRUTH(s.category == 5 && s.expand == EXPAND_COLLAPSED);
    press(&s, P_DOWN);
    TRUTH(s.category == 6 && s.expand == EXPAND_COLLAPSED);
    press(&s, P_DOWN);
    TRUTH(s.category == 7 && s.expand == EXPAND_COLLAPSED);
    press(&s, P_DOWN);
    TRUTH(s.category == 0 && s.subtab == 0 && s.expand == EXPAND_COLLAPSED);
    press(&s, P_RIGHT);
    TRUTH(s.expand == EXPAND_SUBTAB && s.subtab == 0);
    press(&s, P_DOWN);
    TRUTH(s.expand == EXPAND_SUBTAB && s.subtab == 1);
    press(&s, P_RIGHT);
    TRUTH(s.expand == EXPAND_LIST && s.focus == FOCUS_LIST);
    press(&s, P_DOWN);
    press(&s, P_DOWN);
    TRUTH(s.cursor == 2);   /* g_menu[0].pages[1] item_count == orig_count == 2 */

    /* From the gateway row, physical LEFT must fold back to the subtab (does
     * NOT open the hub); physical RIGHT must remain the entry direction. */
    press(&s, P_LEFT);
    TRUTH(s.expand == EXPAND_SUBTAB && s.focus == FOCUS_SUBTAB && s.category == 0 && s.subtab == 1);
    press(&s, P_RIGHT);
    TRUTH(s.expand == EXPAND_LIST && s.cursor == 2);
    press(&s, P_UP);
    TRUTH(s.cursor == 1);
    press(&s, P_DOWN);
    TRUTH(s.cursor == 2);
    printf("PASS OVL21 parent context: physical 0x72=RIGHT=expand/deeper, 0x82=LEFT=collapse/back "
           "(%d checks)\n", checks);
    return 0;
}

int main(void)
{
    printf("OVL15_KEY_RIGHT_PRESS=0x%08x OVL15_KEY_LEFT_PRESS=0x%08x\n",
           (unsigned)OVL15_KEY_RIGHT_PRESS, (unsigned)OVL15_KEY_LEFT_PRESS);
    if (OVL15_KEY_RIGHT_PRESS != P_RIGHT || OVL15_KEY_LEFT_PRESS != P_LEFT) {
        printf("FAIL physical constant names are still inverted\n");
        return 1;
    }
    return test_ovl21_parent_context();
}
