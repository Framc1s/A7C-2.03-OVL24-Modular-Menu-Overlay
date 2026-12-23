/* menu_data_fullmenu.h - OVL7 offset-image binding API.
 *
 * Route B: one-time runtime binding from the PC-relative g_menu_image base
 * into writable live menu_category_t/menu_page_t/menu_item_t tables.  The
 * existing src/menu_model.c consumes g_menu unchanged.
 */
#ifndef OVL15_MENU_DATA_FULLMENU_H
#define OVL15_MENU_DATA_FULLMENU_H

#include <stdint.h>
#include "menu_types.h"
#include "menu_image.h"

enum {
    MENU_BIND_OK = 0,
    MENU_BIND_ERR_MAGIC    = -1,
    MENU_BIND_ERR_VERSION  = -2,
    MENU_BIND_ERR_SIZE     = -3,
    MENU_BIND_ERR_COUNT    = -4,
    MENU_BIND_ERR_RANGE    = -5,
    MENU_BIND_ERR_STRING   = -6,
    MENU_BIND_ERR_KIND     = -7,
    MENU_BIND_ERR_CHILD    = -8,
    MENU_BIND_ERR_DEPTH    = -9,
    MENU_BIND_ERR_WRAP     = -10,
    MENU_BIND_ERR_POST     = -11
};

/* First ON: validate the whole typed image, then fill live g_menu/pages/items.
 * Repeated calls with ready=1 and identical image base/header fields are a
 * no-op returning 0.  A changed base/header or a cleared BSS (reload) forces a
 * full revalidation and refill.  Any failure leaves ready=0 and zeroed live
 * tables (no half-bound pointer set) and returns a negative error code. */
int menu_data_bind(void);

uintptr_t menu_data_image_base(void);
int menu_data_is_ready(void);
int menu_data_last_error(void);
uint32_t menu_data_bind_count(void);   /* successful fills (not cache hits) */
uint32_t menu_data_bind_calls(void);

/* Live tables (writable .text.ovdata on device; normal globals in host). */
extern menu_page_t g_live_pages[MENU_DATA_MAX_PAGES] __attribute__((visibility("hidden")));
extern menu_item_t g_live_items[MENU_DATA_MAX_ITEMS] __attribute__((visibility("hidden")));

#ifdef OVL15_HOST_TEST
/* Bind an arbitrary image copy at an explicit address.  force_u32=1 performs
 * all address arithmetic in 32-bit space (used by the bias matrix). */
int menu_data_bind_image(const menu_image_t *img, uintptr_t image_base, int force_u32);
void menu_data_host_reset(void);
int menu_data_host_validate_live(uintptr_t image_base, uint32_t blob_size);
void menu_data_host_force_post_fail(int on);
void menu_data_host_force_bind_error(int code);
#endif

#endif /* OVL15_MENU_DATA_FULLMENU_H */