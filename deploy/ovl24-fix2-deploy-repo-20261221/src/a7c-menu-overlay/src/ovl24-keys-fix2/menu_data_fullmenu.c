/* menu_data_fullmenu.c - OVL15 fullmenu route-B offset-image binding + grid attach.
 *
 * The read-only image is generated from the preserved menu_data.h tree by
 * tools/gen_menu_image.c.  The live table below contains pointers only after
 * menu_data_bind() runs; the static image is all fixed-width integers, so
 * menu_data.o and the final .mod carry zero menu ABS32 self-pointers.
 */
#include "menu_data_fullmenu.h"
#include "ovl15_bss.h"
#include "menu_grid.h"

#include <stddef.h>

#if defined(OV_MOD_BUILD)
#define OVL15_LIVE __attribute__((section(".text.ovdata"), used, aligned(8)))
#define OVL15_HIDDEN __attribute__((visibility("hidden")))
#else
#define OVL15_LIVE __attribute__((aligned(8)))
#define OVL15_HIDDEN
#endif

OVL15_LIVE OVL15_HIDDEN menu_category_t g_menu[MENU_DATA_MAX_CATS];
OVL15_LIVE OVL15_HIDDEN menu_page_t g_live_pages[MENU_DATA_MAX_PAGES];
OVL15_LIVE OVL15_HIDDEN menu_item_t g_live_items[MENU_DATA_MAX_ITEMS];
OVL15_HIDDEN const int g_menu_category_count = (int)MENU_DATA_MAX_CATS;

/* Binding control lives at the start of the planned BSS carve-out.  The core
 * zeroes this on a real load/reload and preserves it on an OFF->ON cache hit. */
struct menu_bind_state {
    uint32_t ready;
    uint32_t bound_base_lo;
    uint32_t bound_base_hi;
    uint32_t bound_magic;
    uint32_t bound_version;
    uint32_t bound_blob_size;
    uint32_t bind_count;
    uint32_t call_count;
    int32_t  last_error;
};
_Static_assert(sizeof(struct menu_bind_state) <= OVL15_BSS_MENU_SIZE, "menu bind BSS");

static struct menu_bind_state *bind_state(void)
{
    return (struct menu_bind_state *)(void *)OVL15_BSS_PTR(OVL15_BSS_MENU_OFF);
}

#ifdef OVL15_HOST_TEST
static int g_host_force_post_fail;
static int g_host_force_bind_error;
#endif

static void zero_live(void)
{
    unsigned i;
    unsigned char *m = (unsigned char *)g_menu;
    for (i = 0; i < (unsigned)sizeof g_menu; ++i) m[i] = 0;
    m = (unsigned char *)g_live_pages;
    for (i = 0; i < (unsigned)sizeof g_live_pages; ++i) m[i] = 0;
    m = (unsigned char *)g_live_items;
    for (i = 0; i < (unsigned)sizeof g_live_items; ++i) m[i] = 0;
}

static int fail_bind(struct menu_bind_state *st, int err)
{
    zero_live();
    st->ready = 0u;
    st->bound_base_lo = 0u;
    st->bound_base_hi = 0u;
    st->bound_magic = 0u;
    st->bound_version = 0u;
    st->bound_blob_size = 0u;
    st->last_error = err;
    return err;
}

/* Address arithmetic helper: 32-bit mode checks base+off against 2^32-1,
 * 64-bit host mode against UINTPTR_MAX.  No arithmetic wrap is accepted. */
static int make_ptr(uintptr_t base, uint32_t base32, int force_u32,
                    uint32_t off, uintptr_t *out)
{
    if (force_u32) {
        if (off > 0xFFFFFFFFu - base32) return 0;
        *out = (uintptr_t)(uint32_t)(base32 + off);
        return 1;
    } else {
        if ((uintptr_t)off > (uintptr_t)-1 - base) return 0;
        *out = base + (uintptr_t)off;
        return 1;
    }
}

static int range_ok(uint32_t off, uint32_t base, uint32_t len)
{
    if (off < base) return 0;
    return (off - base) < len;
}

static int string_offset_ok(const menu_image_t *img, uint32_t off)
{
    uint32_t rel, k;
    if (!range_ok(off, img->header.strings_off, img->header.strings_size))
        return 0;
    rel = off - img->header.strings_off;
    /* Deduplicated pool starts every string at its first byte: either the
     * pool start or immediately after the previous NUL terminator. */
    if (rel != 0u && img->strings[rel - 1u] != 0u) return 0;
    for (k = rel; k < img->header.strings_size; ++k)
        if (img->strings[k] == 0u) return 1;
    return 0;
}

static int validate_header(const menu_image_t *img, uintptr_t base,
                           uint32_t base32, int force_u32)
{
    const menu_image_header_t *h = &img->header;
    uint32_t blob_last;
    uintptr_t tmp;

    if ((force_u32 && base > 0xFFFFFFFFu) || (base32 != (uint32_t)base && force_u32))
        return MENU_BIND_ERR_WRAP;
    /* Check that at least the fixed header can be addressed without wrap
     * before reading its blob_size. */
    if (!make_ptr(base, base32, force_u32,
                  (uint32_t)(sizeof(menu_image_header_t) - 1u), &tmp))
        return MENU_BIND_ERR_WRAP;

    if (h->magic != MENU_IMAGE_MAGIC) return MENU_BIND_ERR_MAGIC;
    if (h->version != MENU_IMAGE_VERSION) return MENU_BIND_ERR_VERSION;
    if (h->blob_size != (uint32_t)sizeof(menu_image_t)) return MENU_BIND_ERR_SIZE;
    if (h->strings_off != (uint32_t)offsetof(menu_image_t, strings)) return MENU_BIND_ERR_SIZE;
    if (h->strings_off > h->blob_size) return MENU_BIND_ERR_SIZE;
    if (h->strings_size > h->blob_size - h->strings_off) return MENU_BIND_ERR_SIZE;
    if (h->strings_size < 2u || h->strings_size > (uint32_t)sizeof img->strings)
        return MENU_BIND_ERR_SIZE;
    if (h->blob_size == 0u) return MENU_BIND_ERR_SIZE;
    blob_last = h->blob_size - 1u;
    if (!make_ptr(base, base32, force_u32, blob_last, &tmp))
        return MENU_BIND_ERR_WRAP;

    if (h->category_count != MENU_DATA_MAX_CATS ||
        h->page_count != MENU_DATA_MAX_PAGES ||
        h->item_count != MENU_DATA_MAX_ITEMS)
        return MENU_BIND_ERR_COUNT;
    return MENU_BIND_OK;
}

static int validate_descriptors(const menu_image_t *img)
{
    const menu_image_header_t *h = &img->header;
    uint32_t c, p, i, j;

    for (c = 0; c < h->category_count; ++c) {
        const menu_image_category_t *cat = &img->categories[c];
        if (cat->reserved != 0u) return MENU_BIND_ERR_KIND;
        if (cat->page_count == 0u) return MENU_BIND_ERR_RANGE;
        if ((uint32_t)cat->page_base + (uint32_t)cat->page_count > h->page_count)
            return MENU_BIND_ERR_RANGE;
        if (!string_offset_ok(img, cat->sidebar_off) ||
            !string_offset_ok(img, cat->crumb_off))
            return MENU_BIND_ERR_STRING;
    }

    for (p = 0; p < h->page_count; ++p) {
        const menu_image_page_t *pg = &img->pages[p];
        if (!string_offset_ok(img, pg->name_off)) return MENU_BIND_ERR_STRING;
        if (pg->item_base > h->item_count) return MENU_BIND_ERR_RANGE;
        if ((uint32_t)pg->item_count > h->item_count - (uint32_t)pg->item_base)
            return MENU_BIND_ERR_RANGE;
    }

    for (i = 0; i < h->item_count; ++i) {
        const menu_image_item_t *it = &img->items[i];
        if (!string_offset_ok(img, it->name_off)) return MENU_BIND_ERR_STRING;
        if (it->value_off != MENU_IMAGE_NO_OFF &&
            !string_offset_ok(img, it->value_off))
            return MENU_BIND_ERR_STRING;
        if (it->kind > (uint8_t)ITEM_DISABLED) return MENU_BIND_ERR_KIND;
        if (it->has_icon > 1u) return MENU_BIND_ERR_KIND;
        if (it->child_page == MENU_IMAGE_NO_CHILD) continue;
        if (it->kind != (uint8_t)ITEM_ARROW) return MENU_BIND_ERR_CHILD;
        if ((uint32_t)it->child_page >= h->page_count) return MENU_BIND_ERR_CHILD;
        {
            const menu_image_page_t *cp = &img->pages[it->child_page];
            for (j = 0; j < cp->item_count; ++j) {
                const menu_image_item_t *ci = &img->items[(uint32_t)cp->item_base + j];
                if (ci->child_page != MENU_IMAGE_NO_CHILD) return MENU_BIND_ERR_DEPTH;
            }
        }
    }
    return MENU_BIND_OK;
}

static int fill_live(const menu_image_t *img, uintptr_t base,
                     uint32_t base32, int force_u32)
{
    uint32_t c, p, i, j;
    uintptr_t ptr;

    zero_live();
    for (c = 0; c < MENU_DATA_MAX_CATS; ++c) {
        const menu_image_category_t *cat = &img->categories[c];
        if (!make_ptr(base, base32, force_u32, cat->sidebar_off, &ptr)) return MENU_BIND_ERR_WRAP;
        g_menu[c].sidebar_label = (const char *)ptr;
        if (!make_ptr(base, base32, force_u32, cat->crumb_off, &ptr)) return MENU_BIND_ERR_WRAP;
        g_menu[c].crumb_name = (const char *)ptr;
        g_menu[c].accent = cat->accent;
        g_menu[c].pages = &g_live_pages[cat->page_base];
        g_menu[c].page_count = (int)cat->page_count;
    }
    for (p = 0; p < MENU_DATA_MAX_PAGES; ++p) {
        const menu_image_page_t *pg = &img->pages[p];
        if (!make_ptr(base, base32, force_u32, pg->name_off, &ptr)) return MENU_BIND_ERR_WRAP;
        g_live_pages[p].name = (const char *)ptr;
        g_live_pages[p].items = &g_live_items[pg->item_base];
        g_live_pages[p].item_count = (int)pg->item_count;
        g_live_pages[p].kind = PAGE_KIND_LIST;
        g_live_pages[p].tiles = (const menu_tile_desc_t *)0;
        g_live_pages[p].tile_count = 0;
        g_live_pages[p].grid = (const menu_grid_desc_t *)0;
    }
    for (i = 0; i < MENU_DATA_MAX_ITEMS; ++i) {
        const menu_image_item_t *it = &img->items[i];
        if (!make_ptr(base, base32, force_u32, it->name_off, &ptr)) return MENU_BIND_ERR_WRAP;
        g_live_items[i].name = (const char *)ptr;
        if (it->value_off == MENU_IMAGE_NO_OFF) {
            g_live_items[i].value = NULL;
        } else {
            if (!make_ptr(base, base32, force_u32, it->value_off, &ptr))
                return MENU_BIND_ERR_WRAP;
            g_live_items[i].value = (const char *)ptr;
        }
        g_live_items[i].kind = it->kind;
        g_live_items[i].has_icon = it->has_icon;
        g_live_items[i].child = (it->child_page == MENU_IMAGE_NO_CHILD)
            ? NULL : &g_live_pages[it->child_page];
    }
    /* Touch all page/item edges once so a later compiler cannot elide the fill. */
    for (c = 0; c < MENU_DATA_MAX_CATS; ++c) {
        for (p = 0; p < (uint32_t)g_menu[c].page_count; ++p) {
            const menu_page_t *pg = &g_menu[c].pages[p];
            for (j = 0; j < (uint32_t)pg->item_count; ++j) {
                const menu_item_t *it = &pg->items[j];
                if (it->child) (void)it->child->name;
            }
        }
    }
    return MENU_BIND_OK;
}

static int postcheck_live(const menu_image_t *img, uintptr_t base,
                          uint32_t base32, int force_u32)
{
    uintptr_t s_lo, s_hi, p_lo, p_hi, i_lo, i_hi, ptr;
    uint32_t c, p, i, j;

    if (!make_ptr(base, base32, force_u32, img->header.strings_off, &s_lo))
        return MENU_BIND_ERR_POST;
    if (!make_ptr(base, base32, force_u32,
                  img->header.strings_off + img->header.strings_size, &s_hi))
        return MENU_BIND_ERR_POST;
    p_lo = (uintptr_t)&g_live_pages[0];
    p_hi = (uintptr_t)&g_live_pages[MENU_DATA_MAX_PAGES];
    i_lo = (uintptr_t)&g_live_items[0];
    i_hi = (uintptr_t)&g_live_items[MENU_DATA_MAX_ITEMS];

    for (c = 0; c < MENU_DATA_MAX_CATS; ++c) {
        ptr = (uintptr_t)g_menu[c].sidebar_label;
        if (ptr < s_lo || ptr >= s_hi) return MENU_BIND_ERR_POST;
        ptr = (uintptr_t)g_menu[c].crumb_name;
        if (ptr < s_lo || ptr >= s_hi) return MENU_BIND_ERR_POST;
        ptr = (uintptr_t)g_menu[c].pages;
        if (ptr < p_lo || ptr >= p_hi) return MENU_BIND_ERR_POST;
    }
    for (p = 0; p < MENU_DATA_MAX_PAGES; ++p) {
        ptr = (uintptr_t)g_live_pages[p].name;
        if (ptr < s_lo || ptr >= s_hi) return MENU_BIND_ERR_POST;
        ptr = (uintptr_t)g_live_pages[p].items;
        if (ptr < i_lo || ptr > i_hi) return MENU_BIND_ERR_POST;
        if (g_live_pages[p].item_count > 0 && ptr >= i_hi) return MENU_BIND_ERR_POST;
        if (g_live_pages[p].item_count == 0 && ptr != i_hi) return MENU_BIND_ERR_POST;
    }
    for (i = 0; i < MENU_DATA_MAX_ITEMS; ++i) {
        ptr = (uintptr_t)g_live_items[i].name;
        if (ptr < s_lo || ptr >= s_hi) return MENU_BIND_ERR_POST;
        if (g_live_items[i].value) {
            ptr = (uintptr_t)g_live_items[i].value;
            if (ptr < s_lo || ptr >= s_hi) return MENU_BIND_ERR_POST;
        }
        if (g_live_items[i].child) {
            ptr = (uintptr_t)g_live_items[i].child;
            if (ptr < p_lo || ptr >= p_hi) return MENU_BIND_ERR_POST;
        }
    }
    (void)j;
    return MENU_BIND_OK;
}

static int bind_impl(const menu_image_t *img, uintptr_t base, int force_u32)
{
    struct menu_bind_state *st = bind_state();
    uint32_t base32 = force_u32 ? (uint32_t)base : 0u;
    uint32_t base_hi = force_u32 ? 0u : (uint32_t)((uint64_t)base >> 32);
    int rc;

    st->call_count++;
    if (!img) return fail_bind(st, MENU_BIND_ERR_RANGE);
    if (force_u32 && base > 0xFFFFFFFFu) return fail_bind(st, MENU_BIND_ERR_WRAP);

    /* Idempotent cache hit: same live base + matching header identity.  Does
     * not rewrite any live pointer or increment bind_count. */
    if (st->ready != 0u &&
        st->bound_base_lo == (uint32_t)base &&
        st->bound_base_hi == base_hi &&
        st->bound_magic == img->header.magic &&
        st->bound_version == img->header.version &&
        st->bound_blob_size == img->header.blob_size &&
        img->header.category_count == MENU_DATA_MAX_CATS &&
        img->header.page_count == MENU_DATA_MAX_PAGES &&
        img->header.item_count == MENU_DATA_MAX_ITEMS) {
        st->last_error = MENU_BIND_OK;
        return MENU_BIND_OK;
    }

    st->ready = 0u;
    rc = validate_header(img, base, base32, force_u32);
    if (rc != MENU_BIND_OK) return fail_bind(st, rc);
    rc = validate_descriptors(img);
    if (rc != MENU_BIND_OK) return fail_bind(st, rc);
    rc = fill_live(img, base, base32, force_u32);
    if (rc != MENU_BIND_OK) return fail_bind(st, rc);
    rc = postcheck_live(img, base, base32, force_u32);
#ifdef OVL15_HOST_TEST
    if (g_host_force_post_fail) rc = MENU_BIND_ERR_POST;
#endif
    if (rc != MENU_BIND_OK) return fail_bind(st, rc);

    st->bound_base_lo = (uint32_t)base;
    st->bound_base_hi = base_hi;
    st->bound_magic = img->header.magic;
    st->bound_version = img->header.version;
    st->bound_blob_size = img->header.blob_size;
    st->bind_count++;
    st->last_error = MENU_BIND_OK;
    st->ready = 1u;
    return MENU_BIND_OK;
}

/* OVL15: attach explicit page kind / tile descriptors to the live pages.
 * Exactly the pages listed in g_ovl15_grid_descs (Main>Main) become GRID;
 * every other page stays PAGE_KIND_LIST with NULL tile/grid pointers.
 * Validation is fail-closed: a malformed grid descriptor fails the bind. */
static int grid_attach_live(void)
{
    int c, p, i;
    for (c = 0; c < MENU_DATA_MAX_CATS; ++c) {
        for (p = 0; p < (int)g_menu[c].page_count; ++p) {
            menu_page_t *lp = (menu_page_t *)(uintptr_t)&g_menu[c].pages[p];
            const menu_grid_desc_t *gd = ovl15_grid_find(c, p);
            if (!gd) {
                lp->kind = PAGE_KIND_LIST;
                lp->tiles = (const menu_tile_desc_t *)0;
                lp->tile_count = 0;
                lp->grid = (const menu_grid_desc_t *)0;
                continue;
            }
            if (gd->cols < 1u || gd->cols > 4u || gd->rows < 1u ||
                gd->visible_rows < 1u || gd->visible_rows > gd->rows ||
                (uint32_t)gd->tile_base + (uint32_t)gd->tile_count >
                    (uint32_t)g_ovl15_grid_tile_count)
                return -1;
            for (i = 0; i < (int)gd->tile_count; ++i) {
                const menu_tile_desc_t *td = &g_ovl15_grid_tiles[gd->tile_base + i];
                if (td->row >= gd->rows || td->col >= gd->cols) return -1;
                if (td->colspan < 1u || (unsigned)td->col + td->colspan > gd->cols) return -1;
                if (td->display > TILE_DISP_EMPTY || td->icon >= TILE_ICON_COUNT) return -1;
                if (td->name_off != 0xFFFFu && !ovl15_grid_string(td->name_off)) return -1;
                if (td->value_off != 0xFFFFu && !ovl15_grid_string(td->value_off)) return -1;
                if (td->value2_off != 0xFFFFu && !ovl15_grid_string(td->value2_off)) return -1;
            }
            if (gd->default_tile >= gd->tile_count) return -1;
            lp->kind = PAGE_KIND_GRID;
            lp->tiles = &g_ovl15_grid_tiles[gd->tile_base];
            lp->tile_count = (int)gd->tile_count;
            lp->grid = gd;
        }
    }
    return 0;
}

int menu_data_bind(void)
{
#ifdef OVL15_HOST_TEST
    if (g_host_force_bind_error != 0) {
        struct menu_bind_state *st = bind_state();
        st->call_count++;
        return fail_bind(st, g_host_force_bind_error);
    }
#endif
    int rc = bind_impl(&g_menu_image, (uintptr_t)(const void *)&g_menu_image,
#if defined(__SIZEOF_POINTER__) && (__SIZEOF_POINTER__ == 4)
                     1
#else
                     0
#endif
    );
    if (rc == MENU_BIND_OK) {
        if (grid_attach_live() != 0) {
            struct menu_bind_state *st = bind_state();
            return fail_bind(st, MENU_BIND_ERR_KIND);
        }
    }
    return rc;
}

uintptr_t menu_data_image_base(void)
{
    return (uintptr_t)(const void *)&g_menu_image;
}
int menu_data_is_ready(void) { return bind_state()->ready != 0u; }
int menu_data_last_error(void) { return (int)bind_state()->last_error; }
uint32_t menu_data_bind_count(void) { return bind_state()->bind_count; }
uint32_t menu_data_bind_calls(void) { return bind_state()->call_count; }

#ifdef OVL15_HOST_TEST
int menu_data_bind_image(const menu_image_t *img, uintptr_t image_base, int force_u32)
{
    return bind_impl(img, image_base, force_u32);
}

void menu_data_host_reset(void)
{
    struct menu_bind_state *st = bind_state();
    unsigned i;
    unsigned char *p = (unsigned char *)st;
    for (i = 0; i < (unsigned)sizeof *st; ++i) p[i] = 0;
    zero_live();
    g_host_force_post_fail = 0;
    g_host_force_bind_error = 0;
}

int menu_data_host_validate_live(uintptr_t image_base, uint32_t blob_size)
{
    const menu_image_t *img = (const menu_image_t *)(uintptr_t)image_base;
    uintptr_t s_lo, s_hi, p_lo, p_hi, i_lo, i_hi, ptr;
    uint32_t c, p, i;

    if (!image_base || blob_size != (uint32_t)sizeof(menu_image_t)) return -1;
    if (image_base > (uintptr_t)-1 - (blob_size - 1u)) return -2;
    if (img->header.magic != MENU_IMAGE_MAGIC) return -3;
    s_lo = image_base + img->header.strings_off;
    s_hi = s_lo + img->header.strings_size;
    p_lo = (uintptr_t)&g_live_pages[0];
    p_hi = (uintptr_t)&g_live_pages[MENU_DATA_MAX_PAGES];
    i_lo = (uintptr_t)&g_live_items[0];
    i_hi = (uintptr_t)&g_live_items[MENU_DATA_MAX_ITEMS];

    for (c = 0; c < MENU_DATA_MAX_CATS; ++c) {
        ptr = (uintptr_t)g_menu[c].sidebar_label;
        if (!ptr || ptr < s_lo || ptr >= s_hi) return -10;
        if (ptr != image_base + img->categories[c].sidebar_off) return -15;
        ptr = (uintptr_t)g_menu[c].crumb_name;
        if (!ptr || ptr < s_lo || ptr >= s_hi) return -11;
        if (ptr != image_base + img->categories[c].crumb_off) return -16;
        ptr = (uintptr_t)g_menu[c].pages;
        if (!ptr || ptr < p_lo || ptr >= p_hi) return -12;
        if (ptr != (uintptr_t)&g_live_pages[img->categories[c].page_base]) return -13;
        if (g_menu[c].page_count != (int)img->categories[c].page_count) return -14;
    }
    for (p = 0; p < MENU_DATA_MAX_PAGES; ++p) {
        ptr = (uintptr_t)g_live_pages[p].name;
        if (!ptr || ptr < s_lo || ptr >= s_hi) return -20;
        if (ptr != image_base + img->pages[p].name_off) return -24;
        ptr = (uintptr_t)g_live_pages[p].items;
        if (!ptr || ptr < i_lo || ptr > i_hi) return -21;
        if (ptr != (uintptr_t)&g_live_items[img->pages[p].item_base]) return -22;
        if (g_live_pages[p].item_count != (int)img->pages[p].item_count) return -23;
    }
    for (i = 0; i < MENU_DATA_MAX_ITEMS; ++i) {
        const menu_image_item_t *it = &img->items[i];
        ptr = (uintptr_t)g_live_items[i].name;
        if (!ptr || ptr < s_lo || ptr >= s_hi) return -30;
        if (ptr != image_base + it->name_off) return -35; /* catches low self-bias */
        if (it->value_off == MENU_IMAGE_NO_OFF) {
            if (g_live_items[i].value != NULL) return -31;
        } else {
            ptr = (uintptr_t)g_live_items[i].value;
            if (!ptr || ptr < s_lo || ptr >= s_hi) return -32;
            if (ptr != image_base + it->value_off) return -33;
        }
        if (it->child_page == MENU_IMAGE_NO_CHILD) {
            if (g_live_items[i].child != NULL) return -36;
        } else {
            ptr = (uintptr_t)g_live_items[i].child;
            if (!ptr || ptr < p_lo || ptr >= p_hi) return -37;
            if (ptr != (uintptr_t)&g_live_pages[it->child_page]) return -38;
        }
        if (g_live_items[i].kind != it->kind || g_live_items[i].has_icon != it->has_icon)
            return -39;
    }
    return 0;
}

void menu_data_host_force_post_fail(int on) { g_host_force_post_fail = on ? 1 : 0; }
void menu_data_host_force_bind_error(int code) { g_host_force_bind_error = code; }
#endif

