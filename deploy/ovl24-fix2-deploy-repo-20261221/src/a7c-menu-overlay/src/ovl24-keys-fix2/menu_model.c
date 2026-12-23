/* menu_model.c - OVL15 A7C II-style menu overlay navigation state machine.
 *
 * Four explicit expansion levels, with focus and expansion kept separate:
 *   focus  CATEGORY / SUBTAB / LIST  = rail that UP/DOWN currently drives.
 *   expand COLLAPSED / SUBTAB / LIST / VALUE = how deep the UI is revealed.
 *
 * Canonical reversible arrow contract:
 *   CATEGORY browsing  --RIGHT--> SUBTAB entered (level-3 visible, unselected)
 *   SUBTAB entered     --RIGHT--> LIST entered  (level-3 selected)
 *   LIST entered       --RIGHT--> VALUE entered (value_focus or child settings)
 *   and LEFT mirrors each transition one step at a time, collapsing on the way
 *   back (VALUE -> LIST -> SUBTAB -> COLLAPSED).  UP/DOWN live in the focused
 *   rail only.
 *
 * Grid is the level-3 content of Main>Main.  It never appears before level-2
 * is explicitly entered.  Inside an entered grid, LEFT/RIGHT first perform
 * 2D tile movement within the row; LEFT with no left neighbour (leftmost edge)
 * is the cross-layer return to SUBTAB.  RIGHT at the right edge clamps.
 *
 * No stock camera setting is written.  Only the explicit root 返回原生菜单
 * synthetic row hands ENTER to the native Mods item (handled by the mod
 * controller); every other ENTER/RIGHT is read-only display.
 */
#include "menu_types.h"
#include "menu_grid.h"

#include <string.h>

static void note(menu_state_t *s, const char *ev)
{
    unsigned i = 0;
    while (ev[i] && i < sizeof s->last_event - 1) { s->last_event[i] = ev[i]; ++i; }
    s->last_event[i] = 0;
}

int menu_page_is_grid(const menu_page_t *pg)
{
    return pg && pg->kind == PAGE_KIND_GRID && pg->grid != NULL &&
           pg->tiles != NULL && pg->tile_count > 0;
}

int menu_grid_total_rows(const menu_page_t *pg)
{
    if (!menu_page_is_grid(pg)) return 0;
    return (int)pg->grid->rows + 1;   /* + synthetic 返回原生菜单 row */
}

int menu_grid_cursor_count(const menu_page_t *pg)
{
    if (!menu_page_is_grid(pg)) return 0;
    return pg->tile_count + 1;        /* + synthetic 返回原生菜单 tile */
}

const menu_tile_desc_t *menu_grid_tile(const menu_page_t *pg, int idx)
{
    if (!menu_page_is_grid(pg) || idx < 0 || idx >= pg->tile_count) return NULL;
    return &pg->tiles[idx];
}

static int grid_tile_row(const menu_page_t *pg, int idx)
{
    if (idx == pg->tile_count) return (int)pg->grid->rows;
    if (idx < 0 || idx >= pg->tile_count) return 0;
    return (int)pg->tiles[idx].row;
}
static int grid_tile_col(const menu_page_t *pg, int idx)
{
    if (idx == pg->tile_count) return 0;
    if (idx < 0 || idx >= pg->tile_count) return 0;
    return (int)pg->tiles[idx].col;
}
static int grid_tile_span(const menu_page_t *pg, int idx)
{
    if (idx == pg->tile_count) return (int)pg->grid->cols;
    if (idx < 0 || idx >= pg->tile_count) return 1;
    return (int)pg->tiles[idx].colspan;
}

int menu_grid_tile_rect(const menu_state_t *s, const menu_page_t *pg, int idx,
                        int *x, int *y, int *w, int *h)
{
    int row, col, span, vr;
    if (!menu_page_is_grid(pg) || idx < 0 || idx > pg->tile_count) return 0;
    row = grid_tile_row(pg, idx);
    col = grid_tile_col(pg, idx);
    span = grid_tile_span(pg, idx);
    vr = row - s->grid_scroll;
    if (vr < 0 || vr >= (int)pg->grid->visible_rows) return 0;
    if (x) *x = OV_GRID_X0 + OV_GRID_COL_PITCH * col;
    if (y) *y = OV_GRID_Y0 + OV_GRID_ROW_PITCH * vr;
    if (w) *w = OV_GRID_COL_W * span;
    if (h) *h = OV_GRID_ROW_H;
    return 1;
}

int menu_page_display_count(const menu_page_t *pg)
{
    if (!pg) return 0;
    if (menu_page_is_grid(pg)) return pg->tile_count + 1;
    return (pg->item_count > 0 ? pg->item_count : 0) + 1;
}

int menu_state_is_consistent(const menu_state_t *s)
{
    if (!s) return 0;
    if (s->category < 0 || s->category >= g_menu_category_count) return 0;
    if (s->subtab < 0) return 0;
    if (s->expand == EXPAND_COLLAPSED) {
        return s->focus == FOCUS_CATEGORY && s->depth == 0 && s->value_focus == 0 &&
               s->parent_item == NULL && s->child_page == NULL;
    }
    if (s->expand == EXPAND_SUBTAB) {
        return s->focus == FOCUS_SUBTAB && s->depth == 0 && s->value_focus == 0 &&
               s->parent_item == NULL && s->child_page == NULL;
    }
    if (s->expand == EXPAND_LIST) {
        return s->focus == FOCUS_LIST && s->depth == 0 && s->value_focus == 0 &&
               s->parent_item == NULL && s->child_page == NULL;
    }
    if (s->expand == EXPAND_VALUE) {
        if (s->focus != FOCUS_LIST) return 0;
        if (s->depth) return s->child_page != NULL && s->parent_item != NULL && s->value_focus == 0;
        return s->value_focus == 1 && s->parent_item == NULL && s->child_page == NULL;
    }
    return 0;
}

static const menu_page_t *page_at(const menu_state_t *s, int category, int subtab)
{
    const menu_category_t *cat;
    (void)s;
    if (category < 0 || category >= g_menu_category_count) return NULL;
    cat = &g_menu[category];
    if (!cat->pages || subtab < 0 || subtab >= cat->page_count) return NULL;
    return &cat->pages[subtab];
}

const menu_page_t *menu_current_page(const menu_state_t *s)
{
    if (s->depth && s->child_page) return s->child_page;
    return page_at(s, s->category, s->subtab);
}

int menu_page_first_visible(const menu_state_t *s)
{
    if (s->depth) return s->child_scroll;
    {
        const menu_page_t *pg = menu_current_page(s);
        if (menu_page_is_grid(pg)) return s->grid_scroll;
    }
    return s->scroll;
}

int menu_page_cursor(const menu_state_t *s)
{
    if (s->depth) return s->child_cursor;
    {
        const menu_page_t *pg = menu_current_page(s);
        if (menu_page_is_grid(pg)) return s->grid_cursor;
    }
    return s->cursor;
}

static void clear_fourth(menu_state_t *s)
{
    s->depth = 0;
    s->parent_item = NULL;
    s->child_page = NULL;
    s->child_cursor = 0;
    s->child_scroll = 0;
    s->value_focus = 0;
}

static void clear_grid_mem(menu_state_t *s)
{
    int i;
    for (i = 0; i < OV_GRID_MEM_CATS; ++i) {
        s->grid_cursor_mem[i] = -1;
        s->grid_scroll_mem[i] = 0;
    }
}

static void grid_clamp_view(menu_state_t *s, const menu_page_t *pg);
static int grid_tile_for_row(const menu_page_t *pg, int row, int anchor_col);

static void reset_page_view(menu_state_t *s, const menu_page_t *pg)
{
    s->cursor = 0;
    s->scroll = 0;
    s->grid_cursor = 0;
    s->grid_scroll = 0;
    if (menu_page_is_grid(pg)) {
        int def = (int)pg->grid->default_tile;
        int vh = (int)pg->grid->visible_rows;
        int row;
        if (def < 0 || def > pg->tile_count) def = 0;
        s->grid_cursor = def;
        row = grid_tile_row(pg, def);
        s->grid_scroll = (row >= vh) ? (row - vh + 1) : 0;
        grid_clamp_view(s, pg);
    }
}

void menu_state_init(menu_state_t *s)
{
    memset(s, 0, sizeof *s);
    s->visible = 1;
    s->category = 4;
    s->subtab = 0;
    s->focus = FOCUS_LIST;          /* initial ON preserves run50 list view */
    s->expand = EXPAND_LIST;
    s->depth = 0;
    s->value_focus = 0;
    clear_grid_mem(s);
    s->branch_epoch = 1u;
    reset_page_view(s, menu_current_page(s));
}

static int page_screens(const menu_page_t *pg)
{
    int n, per;
    if (!pg) return 1;
    if (menu_page_is_grid(pg)) {
        n = menu_grid_total_rows(pg);
        per = (int)pg->grid->visible_rows;
    } else {
        n = menu_page_display_count(pg);
        per = OV_VISIBLE_ROWS;
    }
    n = (n + per - 1) / per;
    return n < 1 ? 1 : n;
}

void menu_page_screen_index(const menu_state_t *s, int *num, int *den)
{
    const menu_category_t *cat;
    int i, before = 0, total = 0;
    if (s->expand == EXPAND_COLLAPSED || s->depth) { *num = 1; *den = 1; return; }
    if (s->category < 0 || s->category >= g_menu_category_count) { *num = 1; *den = 1; return; }
    cat = &g_menu[s->category];
    for (i = 0; i < cat->page_count; ++i) {
        int screens = page_screens(&cat->pages[i]);
        if (i < s->subtab) before += screens;
        total += screens;
    }
    if (menu_page_is_grid(&cat->pages[s->subtab])) {
        int per = (int)cat->pages[s->subtab].grid->visible_rows;
        *num = before + s->grid_scroll / per + 1;
    } else {
        *num = before + s->cursor / OV_VISIBLE_ROWS + 1;
    }
    if (total < 1) total = 1;
    if (*num < 1) *num = 1;
    if (*num > total) *num = total;
    *den = total;
}

static void clamp_view(menu_state_t *s, int *cursor, int *scroll, int count)
{
    (void)s;
    if (count <= 0) { *cursor = 0; *scroll = 0; return; }
    if (*cursor >= count) *cursor = count - 1;
    if (*cursor < 0) *cursor = 0;
    if (*cursor < *scroll) *scroll = *cursor;
    if (*cursor >= *scroll + OV_VISIBLE_ROWS) *scroll = *cursor - OV_VISIBLE_ROWS + 1;
    if (*scroll > count - 1) *scroll = count - 1;
    if (*scroll < 0) *scroll = 0;
}

/* ---------- grid helpers ---------- */

static void grid_clamp_view(menu_state_t *s, const menu_page_t *pg)
{
    int total = menu_grid_total_rows(pg);
    int vh = (int)pg->grid->visible_rows;
    int cr = grid_tile_row(pg, s->grid_cursor);
    if (s->grid_cursor < 0 || s->grid_cursor > pg->tile_count) s->grid_cursor = 0;
    if (cr < s->grid_scroll) s->grid_scroll = cr;
    if (cr >= s->grid_scroll + vh) s->grid_scroll = cr - vh + 1;
    if (s->grid_scroll > total - vh) s->grid_scroll = total - vh;
    if (s->grid_scroll < 0) s->grid_scroll = 0;
}

static int grid_tile_for_row(const menu_page_t *pg, int row, int anchor_col)
{
    int i, best = -1, best_dist = 999;
    if (row == (int)pg->grid->rows) return pg->tile_count;
    for (i = 0; i < pg->tile_count; ++i) {
        const menu_tile_desc_t *t = &pg->tiles[i];
        int dist;
        if ((int)t->row != row) continue;
        if (anchor_col >= (int)t->col && anchor_col < (int)t->col + (int)t->colspan)
            return i;
        dist = anchor_col - (int)t->col;
        if (dist < 0) dist = -dist;
        if (dist < best_dist) { best_dist = dist; best = i; }
    }
    return best;
}

/* 1 when a neighbouring tile exists in the same row in direction dx. */
static int grid_can_move_x(const menu_page_t *pg, int cur, int dx)
{
    int i, r, c, best = -1, best_col = dx > 0 ? 999 : -1;
    if (!menu_page_is_grid(pg)) return 0;
    if (cur < 0 || cur > pg->tile_count) cur = 0;
    if (cur == pg->tile_count) return 0;
    r = grid_tile_row(pg, cur);
    c = grid_tile_col(pg, cur);
    for (i = 0; i < pg->tile_count; ++i) {
        const menu_tile_desc_t *t = &pg->tiles[i];
        if ((int)t->row != r) continue;
        if (dx > 0 && (int)t->col > c && (int)t->col < best_col) { best = i; best_col = t->col; }
        if (dx < 0 && (int)t->col < c && (int)t->col > best_col) { best = i; best_col = t->col; }
    }
    return best >= 0;
}

static void grid_move(menu_state_t *s, int dx, int dy)
{
    const menu_page_t *pg = menu_current_page(s);
    int cur = s->grid_cursor;
    if (!pg || !menu_page_is_grid(pg)) return;
    if (cur < 0 || cur > pg->tile_count) cur = 0;
    if (dx != 0) {
        int r = grid_tile_row(pg, cur);
        int c = grid_tile_col(pg, cur);
        int i, best = -1, best_col = dx > 0 ? 999 : -1;
        for (i = 0; i < pg->tile_count; ++i) {
            const menu_tile_desc_t *t = &pg->tiles[i];
            if ((int)t->row != r) continue;
            if (dx > 0 && (int)t->col > c && (int)t->col < best_col) { best = i; best_col = t->col; }
            if (dx < 0 && (int)t->col < c && (int)t->col > best_col) { best = i; best_col = t->col; }
        }
        if (best < 0) {
            note(s, "grid: horizontal edge clamp (no category jump)");
            return;
        }
        s->grid_cursor = best;
    } else if (dy != 0) {
        int total = menu_grid_total_rows(pg);
        int r = grid_tile_row(pg, cur);
        int c = grid_tile_col(pg, cur);
        int tr = r + dy;
        int best;
        if (tr < 0) { tr = total - 1; s->ev_grid_wrap++; }
        if (tr >= total) { tr = 0; s->ev_grid_wrap++; }
        best = grid_tile_for_row(pg, tr, c);
        if (best < 0) best = cur;
        s->grid_cursor = best;
    }
    grid_clamp_view(s, pg);
    s->ev_grid_move++;
    note(s, dx ? "grid: horizontal tile move" : "grid: vertical row move");
}

static void grid_scroll_by(menu_state_t *s, int delta)
{
    const menu_page_t *pg = menu_current_page(s);
    int total, vh, maxscroll, cr;
    if (!pg || !menu_page_is_grid(pg)) return;
    total = menu_grid_total_rows(pg);
    vh = (int)pg->grid->visible_rows;
    maxscroll = total - vh;
    if (maxscroll < 0) maxscroll = 0;
    s->grid_scroll += delta;
    if (s->grid_scroll > maxscroll) s->grid_scroll = maxscroll;
    if (s->grid_scroll < 0) s->grid_scroll = 0;
    cr = grid_tile_row(pg, s->grid_cursor);
    if (cr < s->grid_scroll) s->grid_cursor = grid_tile_for_row(pg, s->grid_scroll, grid_tile_col(pg, s->grid_cursor));
    if (cr >= s->grid_scroll + vh) s->grid_cursor = grid_tile_for_row(pg, s->grid_scroll + vh - 1, grid_tile_col(pg, s->grid_cursor));
    if (s->grid_cursor < 0) s->grid_cursor = 0;
    s->ev_grid_scroll++;
    s->ev_scroll_steps += (unsigned)(delta < 0 ? -delta : delta);
    note(s, "grid: viewport scroll");
}

static void grid_enter(menu_state_t *s)
{
    const menu_page_t *pg = menu_current_page(s);
    if (!pg) return;
    if (s->grid_cursor == pg->tile_count) {
        s->stock_return_requested = 1;
        s->ev_stock_return++;
        s->visible = 0;
        s->ev_menu_close++;
        note(s, "STOCK_RETURN selected: return to native menu");
        return;
    }
    /* Grid tiles stay display-only: no stock camera write is attempted. */
    s->ev_grid_enter++;
    note(s, "grid tile: safe display-only enter (no stock write)");
}

/* ---------- list helpers ---------- */

static void move_cursor(menu_state_t *s, int delta)
{
    if (s->depth) {
        s->child_cursor += delta;
        clamp_view(s, &s->child_cursor, &s->child_scroll, menu_page_display_count(s->child_page));
    } else {
        const menu_page_t *pg = menu_current_page(s);
        s->cursor += delta;
        clamp_view(s, &s->cursor, &s->scroll, menu_page_display_count(pg));
    }
}

static void scroll_by(menu_state_t *s, int delta)
{
    int *scroll = s->depth ? &s->child_scroll : &s->scroll;
    int *cursor = s->depth ? &s->child_cursor : &s->cursor;
    const menu_page_t *pg = menu_current_page(s);
    int count = menu_page_display_count(pg);
    if (count <= 0) return;
    *scroll += delta;
    if (*scroll > count - OV_VISIBLE_ROWS) *scroll = count - OV_VISIBLE_ROWS;
    if (*scroll < 0) *scroll = 0;
    if (*scroll > count - 1) *scroll = count - 1;
    if (*cursor < *scroll) *cursor = *scroll;
    if (*cursor >= *scroll + OV_VISIBLE_ROWS) *cursor = *scroll + OV_VISIBLE_ROWS - 1;
    if (*cursor >= count) *cursor = count - 1;
    s->ev_scroll_steps += (unsigned)(delta < 0 ? -delta : delta);
}

static void enter_child_page(menu_state_t *s, const menu_item_t *it)
{
    s->depth = 1;
    s->parent_item = it;
    s->child_page = it->child;
    s->child_cursor = 0;
    s->child_scroll = 0;
    s->value_focus = 0;
    s->focus = FOCUS_LIST;
    s->expand = EXPAND_VALUE;
    s->ev_navigate++;
    s->ev_depth_enter++;
    s->ev_enter_dispatched++;
    note(s, "navigate: enter fourth-level concrete settings page");
}

static void enter_value_focus(menu_state_t *s)
{
    s->depth = 0;
    s->parent_item = NULL;
    s->child_page = NULL;
    s->child_cursor = 0;
    s->child_scroll = 0;
    s->value_focus = 1;
    s->focus = FOCUS_LIST;
    s->expand = EXPAND_VALUE;
    s->ev_value_focus++;
    s->ev_enter_dispatched++;
    note(s, "depth right: value cell focus (read-only)");
}

/* RIGHT (or a first ENTER) on the focused level-3 list row.  Never returns to
 * stock: the synthetic root return row has no fourth level. */
static void enter_fourth_from_list(menu_state_t *s)
{
    const menu_page_t *pg;
    const menu_item_t *it;
    int real, cur;
    if (s->expand != EXPAND_LIST) return;
    pg = menu_current_page(s);
    if (!pg || !pg->items) { note(s, "level3 right: no list"); return; }
    real = pg->item_count > 0 ? pg->item_count : 0;
    cur = s->cursor;
    if (cur < 0 || cur >= real) {
        note(s, "level3 right: synthetic/return row has no deeper level");
        return;
    }
    it = &pg->items[cur];
    if (it->kind == ITEM_DISABLED) {
        note(s, "disabled item: enter ignored");
        return;
    }
    if (it->kind == ITEM_ARROW && it->child) {
        enter_child_page(s, it);
        return;
    }
    if (it->kind == ITEM_VALUE) {
        enter_value_focus(s);
        return;
    }
    s->ev_enter_dispatched++;
    note(s, it->kind == ITEM_ARROW ? "arrow w/o child: safe display-only" :
                                     "value item: safe display-only (no stock write)");
}

static void go_back(menu_state_t *s)
{
    if (s->expand == EXPAND_VALUE) {
        if (s->depth) {
            clear_fourth(s);
            s->focus = FOCUS_LIST;
            s->expand = EXPAND_LIST;
            s->ev_depth_leave++;
            s->ev_focus++;
            note(s, "back: fourth settings page -> level3 selected row");
        } else {
            s->value_focus = 0;
            s->focus = FOCUS_LIST;
            s->expand = EXPAND_LIST;
            s->ev_value_focus++;
            s->ev_focus++;
            note(s, "back: value focus -> level3 selected row");
        }
        return;
    }
    if (s->expand == EXPAND_LIST) {
        clear_fourth(s);
        s->focus = FOCUS_SUBTAB;
        s->expand = EXPAND_SUBTAB;
        s->ev_focus++;
        note(s, "back: level3 -> level2 subtab (list visible, unselected)");
        return;
    }
    if (s->expand == EXPAND_SUBTAB) {
        clear_fourth(s);
        s->focus = FOCUS_CATEGORY;
        s->expand = EXPAND_COLLAPSED;
        s->ev_focus++;
        note(s, "back: level2 -> level1 category (level3 collapsed)");
        return;
    }
    s->ev_back++;
    note(s, "back: at root (close via MENU / explicit return row)");
}

static void enter_item(menu_state_t *s)
{
    const menu_page_t *pg;
    int real, cur;
    if (s->expand == EXPAND_VALUE) {
        if (s->depth) {
            const menu_page_t *cpg = s->child_page;
            real = cpg && cpg->item_count > 0 ? cpg->item_count : 0;
            if (s->child_cursor == real) {
                go_back(s);          /* explicit 返回上级 row */
                return;
            }
            if (s->child_cursor < 0 || s->child_cursor >= real || !cpg->items) return;
            if (cpg->items[s->child_cursor].kind == ITEM_DISABLED) {
                note(s, "disabled item: enter ignored");
                return;
            }
        }
        s->ev_enter_dispatched++;
        note(s, "depth value: read-only ack (no stock write)");
        return;
    }
    if (s->expand != EXPAND_LIST) return;
    pg = menu_current_page(s);
    if (!pg) return;
    real = pg->item_count > 0 ? pg->item_count : 0;
    cur = s->cursor;
    if (cur == real) {
        s->stock_return_requested = 1;
        s->ev_stock_return++;
        s->visible = 0;
        s->ev_menu_close++;
        note(s, "STOCK_RETURN selected: return to native menu");
        return;
    }
    enter_fourth_from_list(s);
}

static void select_category(menu_state_t *s, int idx)
{
    if (idx < 0 || idx >= g_menu_category_count) return;
    s->category = idx;
    s->subtab = 0;
    clear_fourth(s);
    clear_grid_mem(s);
    s->focus = FOCUS_CATEGORY;
    s->expand = EXPAND_COLLAPSED;
    reset_page_view(s, menu_current_page(s));
    s->branch_epoch++;
    s->ev_category_switch++;
    note(s, "sidebar: category switched; level3/level4 state cleared");
}

static void category_step(menu_state_t *s, int d)
{
    int n = g_menu_category_count;
    int nxt;
    if (n <= 1) return;
    nxt = (s->category + d + n) % n;
    select_category(s, nxt);
}

static void select_subtab(menu_state_t *s, int idx)
{
    const menu_category_t *cat;
    if (s->depth) return;
    if (s->category < 0 || s->category >= g_menu_category_count) return;
    cat = &g_menu[s->category];
    if (idx < 0 || idx >= cat->page_count) return;
    s->subtab = idx;
    clear_fourth(s);
    reset_page_view(s, menu_current_page(s));
    s->branch_epoch++;
    s->ev_subtab_switch++;
    note(s, "subtab: page switched; level3/level4 state and caches cleared");
}

static void subtab_step(menu_state_t *s, int d)
{
    const menu_category_t *cat;
    int n, nxt;
    if (s->depth) return;
    if (s->category < 0 || s->category >= g_menu_category_count) return;
    cat = &g_menu[s->category];
    n = cat->page_count;
    if (n <= 1) return;
    nxt = (s->subtab + d + n) % n;
    select_subtab(s, nxt);
}

static void select_row(menu_state_t *s, int visible_row)
{
    int *scroll = s->depth ? &s->child_scroll : &s->scroll;
    int *cursor = s->depth ? &s->child_cursor : &s->cursor;
    const menu_page_t *pg = menu_current_page(s);
    int target;
    if (!s->depth && menu_page_is_grid(pg)) {
        int vr;
        if (visible_row < 0 || visible_row >= (int)pg->grid->visible_rows) return;
        vr = s->grid_scroll + visible_row;
        {
            int best = grid_tile_for_row(pg, vr, 0);
            if (best >= 0) s->grid_cursor = best;
        }
        s->ev_row_select++;
        note(s, "grid row: direct select");
        return;
    }
    if (visible_row < 0 || visible_row >= OV_VISIBLE_ROWS) return;
    target = *scroll + visible_row;
    if (target >= menu_page_display_count(pg)) return;
    *cursor = target;
    s->ev_row_select++;
    note(s, "row: whole-row direct select");
}

hit_result_t menu_hit_test(const menu_state_t *s, int x, int y)
{
    hit_result_t r = {ZONE_NONE, -1};
    if (!s) return r;
    if (x < 0 || x >= OV_FB_W || y < 0 || y >= OV_FB_H) return r;
    if (x == 0x7FFF || y == 0x7FFF) return r;
    if (y < OV_TOPBAR_H) { r.zone = ZONE_TOPBAR; return r; }
    if (y >= OV_BOTTOM_Y) {
        if (x >= 260 && x < 380) r.zone = ZONE_BOTTOM_PAGE;
        else if (x >= 380 && x < 520) r.zone = ZONE_BOTTOM_HELP;
        else if (x >= 520) r.zone = ZONE_BOTTOM_CLOSE;
        return r;
    }
    if (y < OV_LIST_TOP) return r;
    if (x < OV_SIDEBAR_W) {
        r.zone = ZONE_SIDEBAR;
        r.index = (y - OV_LIST_TOP) / OV_SIDEBAR_CELL_H;
        if (r.index >= g_menu_category_count) r.index = -1;
        return r;
    }
    if (x < OV_LIST_X) {
        r.zone = ZONE_SUBTAB;
        r.index = (y - OV_LIST_TOP) / OV_ROW_H;
        if (s->category < 0 || s->category >= g_menu_category_count ||
            r.index >= g_menu[s->category].page_count) r.index = -1;
        return r;
    }
    /* Right pane is empty while level 3 is collapsed. */
    if (s->expand == EXPAND_COLLAPSED) return r;
    {
        const menu_page_t *pg = menu_current_page(s);
        if (!pg) { r.zone = ZONE_NONE; return r; }
        if (!s->depth && menu_page_is_grid(pg)) {
            int i;
            for (i = 0; i <= pg->tile_count; ++i) {
                int tx, ty, tw, th;
                if (!menu_grid_tile_rect(s, pg, i, &tx, &ty, &tw, &th)) continue;
                if (x >= tx && x < tx + tw && y >= ty && y < ty + th) {
                    r.zone = ZONE_GRID;
                    r.index = i;
                    return r;
                }
            }
            r.zone = ZONE_GRID;
            r.index = -1;
            return r;
        }
        {
            int row = (y - OV_LIST_TOP) / OV_ROW_H;
            int scroll = s->depth ? s->child_scroll : s->scroll;
            if (row < OV_VISIBLE_ROWS && scroll + row < menu_page_display_count(pg)) {
                r.zone = ZONE_LIST;
                r.index = row;
            }
            return r;
        }
    }
}

void menu_apply(menu_state_t *s, const menu_action_t *act)
{
    const menu_page_t *pg;
    int is_grid;
    if (!s || !act) return;
    if (!s->visible && act->type != ACT_MENU) return;
    if (s->category < 0 || s->category >= g_menu_category_count) s->category = 0;
    if (!menu_state_is_consistent(s)) {
        if (s->depth && !s->child_page) s->depth = 0;
        if (s->expand < EXPAND_COLLAPSED || s->expand > EXPAND_VALUE) s->expand = EXPAND_COLLAPSED;
        if (s->expand == EXPAND_COLLAPSED) {
            s->focus = FOCUS_CATEGORY; clear_fourth(s);
        } else if (s->expand == EXPAND_SUBTAB) {
            s->focus = FOCUS_SUBTAB; clear_fourth(s);
        } else if (s->expand == EXPAND_LIST) {
            s->focus = FOCUS_LIST; clear_fourth(s);
        } else {
            s->focus = FOCUS_LIST;
            if (s->depth) s->value_focus = 0;
            else s->value_focus = 1;
        }
    }
    pg = menu_current_page(s);
    is_grid = (!s->depth && menu_page_is_grid(pg));
    switch (act->type) {
    case ACT_UP:
        if (s->expand == EXPAND_VALUE) {
            if (s->depth) move_cursor(s, -1);
            else note(s, "value focus: up/down read-only no-op");
        } else if (s->expand == EXPAND_COLLAPSED) {
            category_step(s, -1);
        } else if (s->focus == FOCUS_SUBTAB) {
            subtab_step(s, -1);
        } else if (s->focus == FOCUS_LIST) {
            if (is_grid) grid_move(s, 0, -1);
            else move_cursor(s, -1);
        }
        break;
    case ACT_DOWN:
        if (s->expand == EXPAND_VALUE) {
            if (s->depth) move_cursor(s, +1);
            else note(s, "value focus: up/down read-only no-op");
        } else if (s->expand == EXPAND_COLLAPSED) {
            category_step(s, +1);
        } else if (s->focus == FOCUS_SUBTAB) {
            subtab_step(s, +1);
        } else if (s->focus == FOCUS_LIST) {
            if (is_grid) grid_move(s, 0, +1);
            else move_cursor(s, +1);
        }
        break;
    case ACT_WHEEL_CW:
        if (s->expand == EXPAND_VALUE) {
            if (s->depth) move_cursor(s, +1);
            else note(s, "value focus: wheel read-only no-op");
        } else if (s->expand == EXPAND_COLLAPSED) {
            category_step(s, +1);
        } else if (s->focus == FOCUS_SUBTAB) {
            subtab_step(s, +1);
        } else if (s->focus == FOCUS_LIST) {
            if (is_grid) grid_move(s, 0, +1);
            else move_cursor(s, +1);
        }
        break;
    case ACT_WHEEL_CCW:
        if (s->expand == EXPAND_VALUE) {
            if (s->depth) move_cursor(s, -1);
            else note(s, "value focus: wheel read-only no-op");
        } else if (s->expand == EXPAND_COLLAPSED) {
            category_step(s, -1);
        } else if (s->focus == FOCUS_SUBTAB) {
            subtab_step(s, -1);
        } else if (s->focus == FOCUS_LIST) {
            if (is_grid) grid_move(s, 0, -1);
            else move_cursor(s, -1);
        }
        break;
    case ACT_LEFT:
        if (s->expand == EXPAND_VALUE) {
            go_back(s);
        } else if (s->expand == EXPAND_LIST) {
            if (is_grid && grid_can_move_x(pg, s->grid_cursor, -1)) {
                grid_move(s, -1, 0);
            } else {
                clear_fourth(s);
                s->focus = FOCUS_SUBTAB;
                s->expand = EXPAND_SUBTAB;
                s->ev_focus++;
                note(s, is_grid ? "grid left edge: return to subtab (level3 unselected)"
                                : "focus: list -> subtab (level3 stays visible unselected)");
            }
        } else if (s->expand == EXPAND_SUBTAB) {
            go_back(s);
        } else {
            note(s, "focus: category rail left clamp");
        }
        break;
    case ACT_RIGHT:
        if (s->expand == EXPAND_VALUE) {
            note(s, "fourth level right clamp");
        } else if (s->expand == EXPAND_COLLAPSED) {
            s->focus = FOCUS_SUBTAB;
            s->expand = EXPAND_SUBTAB;
            s->ev_focus++;
            note(s, "focus: category -> subtab (level3 expanded, unselected)");
        } else if (s->expand == EXPAND_SUBTAB) {
            s->focus = FOCUS_LIST;
            s->expand = EXPAND_LIST;
            s->ev_focus++;
            note(s, "focus: subtab -> list (level3 selection appears)");
        } else if (s->expand == EXPAND_LIST) {
            if (is_grid) {
                if (grid_can_move_x(pg, s->grid_cursor, +1)) grid_move(s, +1, 0);
                else note(s, "grid: right edge clamp");
            } else {
                enter_fourth_from_list(s);
            }
        }
        break;
    case ACT_ENTER:
        if (s->expand == EXPAND_VALUE) {
            enter_item(s);
        } else if (s->expand == EXPAND_COLLAPSED) {
            s->focus = FOCUS_SUBTAB;
            s->expand = EXPAND_SUBTAB;
            s->ev_focus++;
            note(s, "enter: category -> subtab (level3 expanded, unselected)");
        } else if (s->expand == EXPAND_SUBTAB) {
            s->focus = FOCUS_LIST;
            s->expand = EXPAND_LIST;
            s->ev_focus++;
            note(s, "enter: subtab -> list (level3 selection appears)");
        } else if (is_grid) {
            grid_enter(s);
        } else {
            enter_item(s);
        }
        break;
    case ACT_BACK:
        go_back(s);
        break;
    case ACT_MENU:
        if (!s->visible) {
            s->visible = 1;
            note(s, "menu: re-enter custom A7C2 layer");
        } else {
            note(s, "menu: custom layer holds (latched)");
        }
        break;
    case ACT_SELECT_CATEGORY:
        select_category(s, act->a);
        break;
    case ACT_SELECT_SUBTAB:
        select_subtab(s, act->a);
        s->focus = FOCUS_SUBTAB;
        s->expand = EXPAND_SUBTAB;
        clear_fourth(s);
        break;
    case ACT_SELECT_ROW:
        if (s->expand >= EXPAND_SUBTAB) {
            select_row(s, act->a);
            if (s->expand != EXPAND_VALUE) {
                s->focus = FOCUS_LIST;
                s->expand = EXPAND_LIST;
                clear_fourth(s);
            }
        }
        break;
    case ACT_PAGE_TURN:
        if (s->expand == EXPAND_SUBTAB || s->expand == EXPAND_LIST) {
            if (is_grid) { grid_scroll_by(s, (int)pg->grid->visible_rows); note(s, "bottom bar: grid page turn"); }
            else { scroll_by(s, OV_VISIBLE_ROWS); note(s, "bottom bar: page turn"); }
        } else {
            note(s, "bottom bar: page turn ignored while level3 collapsed");
        }
        break;
    case ACT_TAP: {
        hit_result_t h = menu_hit_test(s, act->a, act->b);
        switch (h.zone) {
        case ZONE_SIDEBAR:
            select_category(s, h.index);
            break;
        case ZONE_SUBTAB:
            if (h.index >= 0) {
                select_subtab(s, h.index);
                s->focus = FOCUS_SUBTAB;
                s->expand = EXPAND_SUBTAB;
                clear_fourth(s);
            }
            break;
        case ZONE_GRID:
            if (h.index >= 0 && s->expand >= EXPAND_SUBTAB) {
                int was_list = (s->expand == EXPAND_LIST);
                s->grid_cursor = h.index;
                grid_clamp_view(s, pg);
                s->ev_grid_move++;
                s->focus = FOCUS_LIST;
                if (!was_list) {
                    s->expand = EXPAND_LIST;
                    note(s, "grid tile: select (level3 entered)");
                } else {
                    grid_enter(s);
                }
            }
            break;
        case ZONE_LIST:
            if (h.index >= 0 && s->expand >= EXPAND_SUBTAB) {
                int was_list = (s->expand == EXPAND_LIST);
                int target_scroll = s->depth ? s->child_scroll : s->scroll;
                int target_abs = target_scroll + h.index;
                int was_same;
                if (s->depth) was_same = (target_abs == s->child_cursor);
                else was_same = (target_abs == s->cursor);
                s->focus = FOCUS_LIST;
                if (s->depth) {
                    s->child_cursor = target_abs;
                    clamp_view(s, &s->child_cursor, &s->child_scroll, menu_page_display_count(pg));
                } else {
                    s->cursor = target_abs;
                    clamp_view(s, &s->cursor, &s->scroll, menu_page_display_count(pg));
                }
                if (!s->depth && s->expand == EXPAND_VALUE) {
                    s->value_focus = 1;
                    note(s, "row: value focus moved (read-only)");
                } else {
                    s->value_focus = 0;
                    if (!s->depth && s->expand < EXPAND_LIST) {
                        s->expand = EXPAND_LIST;
                        note(s, "row: select (level3 entered)");
                    } else if (was_list && was_same) {
                        enter_item(s);
                    }
                }
            }
            break;
        case ZONE_BOTTOM_PAGE:
            if (s->expand == EXPAND_SUBTAB || s->expand == EXPAND_LIST) {
                if (is_grid) { s->ev_row_select++; grid_scroll_by(s, (int)pg->grid->visible_rows); note(s, "tap: bottom page button (grid)"); }
                else { s->ev_row_select++; scroll_by(s, OV_VISIBLE_ROWS); note(s, "tap: bottom page button"); }
            }
            break;
        case ZONE_BOTTOM_HELP:
            note(s, "tap: help button (hint only)");
            break;
        case ZONE_BOTTOM_CLOSE:
            s->stock_return_requested = 1;
            s->ev_stock_return++;
            s->visible = 0;
            s->ev_menu_close++;
            note(s, "tap: STOCK_RETURN (return to native menu)");
            break;
        default: break;
        }
        break;
    }
    case ACT_SWIPE: {
        int dy = act->d - act->b;
        int dx = act->c - act->a;
        hit_result_t h0 = menu_hit_test(s, act->a, act->b);
        if (s->expand == EXPAND_COLLAPSED) {
            note(s, "swipe: level3 collapsed, ignored");
            break;
        }
        if (h0.zone != ZONE_LIST && h0.zone != ZONE_GRID && h0.zone != ZONE_SUBTAB && h0.zone != ZONE_NONE) {
            note(s, "swipe: outside list band, ignored");
            break;
        }
        if ((dy < 0 ? -dy : dy) < 56 || (dy < 0 ? -dy : dy) < (dx < 0 ? -dx : dx)) {
            note(s, "swipe: below 56px threshold or not vertical, ignored");
            break;
        }
        if (is_grid) {
            int rows = -(dy / OV_GRID_ROW_PITCH);
            if (rows == 0) rows = dy < 0 ? 1 : -1;
            grid_scroll_by(s, rows);
        } else {
            int rows = -(dy / OV_ROW_H);
            if (rows == 0) rows = dy < 0 ? 1 : -1;
            scroll_by(s, rows);
        }
        break;
    }
    default: break;
    }
}
