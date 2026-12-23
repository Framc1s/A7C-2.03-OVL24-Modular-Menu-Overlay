/* menu_image.h - complete typed OVL7 offset image layout. */
#ifndef OVL15_MENU_IMAGE_H
#define OVL15_MENU_IMAGE_H

#include "menu_image_types.h"
#include "menu_image_sizes.h"

typedef struct {
    menu_image_header_t   header;
    menu_image_category_t categories[MENU_DATA_MAX_CATS];
    menu_image_page_t     pages[MENU_DATA_MAX_PAGES];
    menu_image_item_t     items[MENU_DATA_MAX_ITEMS];
    uint8_t               strings[MENU_IMAGE_STRINGS_SIZE];
} menu_image_t;

_Static_assert(offsetof(menu_image_t, categories) == 24u, "categories offset");
_Static_assert(offsetof(menu_image_t, pages) == 24u + MENU_DATA_MAX_CATS * 16u, "pages offset");
_Static_assert(offsetof(menu_image_t, items) ==
               24u + MENU_DATA_MAX_CATS * 16u + MENU_DATA_MAX_PAGES * 8u, "items offset");
_Static_assert(offsetof(menu_image_t, strings) ==
               24u + MENU_DATA_MAX_CATS * 16u + MENU_DATA_MAX_PAGES * 8u +
               MENU_DATA_MAX_ITEMS * 12u, "strings offset");
_Static_assert(sizeof(menu_image_t) == MENU_IMAGE_BLOB_SIZE, "image blob size");

extern const menu_image_t g_menu_image __attribute__((visibility("hidden")));

#endif /* OVL15_MENU_IMAGE_H */