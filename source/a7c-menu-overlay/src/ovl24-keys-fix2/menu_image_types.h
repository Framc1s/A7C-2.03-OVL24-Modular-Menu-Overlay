/* menu_image_types.h - OVL7 fullmenu typed offset descriptors (fixed width,
 * no pointers; shared by generator, bind code and host checks).
 */
#ifndef OVL15_MENU_IMAGE_TYPES_H
#define OVL15_MENU_IMAGE_TYPES_H

#include <stdint.h>
#include <stddef.h>

#define MENU_IMAGE_MAGIC        0x474D494Du /* "MIMG" little-endian */
#define MENU_IMAGE_VERSION      1u
#define MENU_DATA_MAX_CATS      8u
#define MENU_DATA_MAX_PAGES     35u
#define MENU_DATA_MAX_ITEMS     170u
#define MENU_IMAGE_NO_OFF       0xFFFFFFFFu
#define MENU_IMAGE_NO_CHILD     0xFFFFu

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t category_count;
    uint16_t page_count;
    uint16_t item_count;
    uint32_t blob_size;
    uint32_t strings_off;
    uint32_t strings_size;
} menu_image_header_t;

typedef struct {
    uint32_t sidebar_off;
    uint32_t crumb_off;
    uint32_t accent;
    uint16_t page_base;
    uint8_t  page_count;
    uint8_t  reserved;
} menu_image_category_t;

typedef struct {
    uint32_t name_off;
    uint16_t item_base;
    uint16_t item_count;
} menu_image_page_t;

typedef struct {
    uint32_t name_off;
    uint32_t value_off;   /* MENU_IMAGE_NO_OFF when absent */
    uint16_t child_page;  /* MENU_IMAGE_NO_CHILD when absent */
    uint8_t  kind;        /* ITEM_VALUE / ITEM_ARROW / ITEM_DISABLED */
    uint8_t  has_icon;    /* 0 or 1 */
} menu_image_item_t;

_Static_assert(sizeof(menu_image_header_t) == 24u, "menu_image_header_t size");
_Static_assert(sizeof(menu_image_category_t) == 16u, "menu_image_category_t size");
_Static_assert(sizeof(menu_image_page_t) == 8u, "menu_image_page_t size");
_Static_assert(sizeof(menu_image_item_t) == 12u, "menu_image_item_t size");

#endif /* OVL15_MENU_IMAGE_TYPES_H */