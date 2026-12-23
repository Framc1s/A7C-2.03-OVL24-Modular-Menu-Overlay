/* page_registry.c - deterministic static registry validation, no allocation. */
#include "page_registry.h"
#include "page_arena.h"
#include "page_legacy_v1_0.h"
#include "page_host_policy.h"

typedef struct reg_work {
    const page_registration_t *registration;
    uint32_t original_index;
    uint32_t valid;
    uint32_t abi_version;
    uint32_t abi_minor;
    uint32_t strict;
    uint32_t archetype;
    uint32_t caps;
} reg_work_t;

static uint32_t abi_strlen_bounded(const char *s, uint32_t cap)
{
    uint32_t i = 0u;
    if (s == (const char *)0) {
        return 0u;
    }
    while (i < cap && s[i] != '\0') {
        ++i;
    }
    return i;
}

static int abi_streq(const char *a, const char *b)
{
    uint32_t i = 0u;
    if (a == (const char *)0 || b == (const char *)0) {
        return a == b;
    }
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) {
            return 0;
        }
        ++i;
    }
    return a[i] == b[i];
}

static int abi_strless(const char *a, const char *b)
{
    uint32_t i = 0u;
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) {
            return a[i] < b[i];
        }
        ++i;
    }
    return a[i] < b[i];
}

static void detail_append(char *dst, uint32_t cap, const char *src)
{
    uint32_t i = 0u;
    if (dst == (char *)0 || cap == 0u || src == (const char *)0) {
        return;
    }
    while (dst[i] != '\0' && i + 1u < cap) {
        ++i;
    }
    if (i > 0u && i + 1u < cap) {
        dst[i++] = ':';
    }
    while (*src != '\0' && i + 1u < cap) {
        dst[i++] = *src++;
    }
    dst[i] = '\0';
}

static void diag_add(page_registry_t *out, uint32_t entry_index, uint32_t code,
                     const char *a, const char *b)
{
    uint32_t slot;
    page_diag_t *d;
    out->error_count++;
    if (out->error_count > PAGE_ABI_MAX_DIAGNOSTICS) {
        return;
    }
    slot = out->error_count - 1u;
    d = &out->diagnostics[slot];
    d->entry_index = entry_index;
    d->code = code;
    d->detail[0] = '\0';
    detail_append(d->detail, (uint32_t)sizeof(d->detail), a);
    detail_append(d->detail, (uint32_t)sizeof(d->detail), b);
}

static int page_id_valid(const char *id)
{
    uint32_t i;
    uint32_t len;
    if (id == (const char *)0) {
        return 0;
    }
    len = abi_strlen_bounded(id, PAGE_ABI_MAX_PAGE_ID_LEN + 1u);
    if (len == 0u || len > PAGE_ABI_MAX_PAGE_ID_LEN) {
        return 0;
    }
    for (i = 0u; i < len; ++i) {
        unsigned char c = (unsigned char)id[i];
        int alnum = (c >= (unsigned char)'a' && c <= (unsigned char)'z') ||
                    (c >= (unsigned char)'0' && c <= (unsigned char)'9');
        int allowed = alnum || c == (unsigned char)'.' ||
                      c == (unsigned char)'_' || c == (unsigned char)'-';
        if (!allowed) {
            return 0;
        }
        if (i == 0u && !alnum) {
            return 0;
        }
    }
    return 1;
}

static int resource_id_valid(const char *id)
{
    uint32_t i;
    uint32_t len;
    if (id == (const char *)0) {
        return 0;
    }
    len = abi_strlen_bounded(id, 65u);
    if (len == 0u || len > 64u) {
        return 0;
    }
    for (i = 0u; i < len; ++i) {
        unsigned char c = (unsigned char)id[i];
        if (c < 0x21u || c > 0x7Eu) {
            return 0;
        }
    }
    return 1;
}

static int optional_page_id_valid(const char *id)
{
    if (id == (const char *)0 || id[0] == '\0') {
        return 1;
    }
    return page_id_valid(id);
}

static void work_invalidate(reg_work_t *work, page_registry_t *out,
                            uint32_t index, uint32_t code,
                            const char *a, const char *b)
{
    if (work[index].valid == 0u) {
        return;
    }
    work[index].valid = 0u;
    diag_add(out, work[index].original_index, code, a, b);
}

static int32_t work_find_valid(const reg_work_t *work, uint32_t count,
                               const char *page_id)
{
    uint32_t i;
    if (page_id == (const char *)0 || page_id[0] == '\0') {
        return -1;
    }
    for (i = 0u; i < count; ++i) {
        if (work[i].valid != 0u &&
            abi_streq(work[i].registration->descriptor->page_id, page_id)) {
            return (int32_t)i;
        }
    }
    return -1;
}

static int validate_decl_item(const page_decl_t *decl, uint16_t i)
{
    const page_decl_item_t *it = &decl->items[i];
    if (it->label == (const char *)0 || it->label[0] == '\0' ||
        abi_strlen_bounded(it->label, 257u) > 256u) {
        return 0;
    }
    if (it->kind != PAGE_DECL_ITEM_VALUE && it->kind != PAGE_DECL_ITEM_ARROW) {
        return 0;
    }
    if ((it->flags & ~((uint32_t)PAGE_DECL_ITEM_FLAG_DISABLED)) != 0u) {
        return 0;
    }
    if (it->kind == PAGE_DECL_ITEM_ARROW) {
        if (it->target_page_id == (const char *)0 ||
            it->target_page_id[0] == '\0' ||
            !page_id_valid(it->target_page_id)) {
            return 0;
        }
    } else if (it->target_page_id != (const char *)0 &&
               it->target_page_id[0] != '\0') {
        return 0;
    }
    if (decl->layout == PAGE_LAYOUT_GRID) {
        uint32_t span = (it->colspan == 0u) ? 0u : (uint32_t)it->colspan;
        if (span == 0u || it->row >= decl->grid_rows ||
            it->col >= decl->grid_cols ||
            span > (uint32_t)(decl->grid_cols - it->col)) {
            return 0;
        }
    }
    return 1;
}

static int validate_resources_basic(const page_descriptor_t *desc,
                                    page_registry_t *out, uint32_t orig_index)
{
    uint32_t i;
    uint32_t sum = 0u;
    if (desc->resource_count == 0u) {
        return 1;
    }
    if (desc->resource_count > PAGE_ABI_MAX_RESOURCES_PER_PAGE) {
        diag_add(out, orig_index, PAGE_VALIDATE_ERR_RESOURCE_COUNT_QUOTA,
                 desc->page_id, "resource_count");
        return 0;
    }
    if (desc->resources == (const page_resource_req_t *)0) {
        diag_add(out, orig_index,
                 PAGE_VALIDATE_ERR_RESOURCE_DESCRIPTOR_INVALID,
                 desc->page_id, "resources=NULL");
        return 0;
    }
    for (i = 0u; i < desc->resource_count; ++i) {
        const page_resource_req_t *r = &desc->resources[i];
        if (!resource_id_valid(r->id) || r->flags != 0u ||
            r->reserved[0] != 0u || r->reserved[1] != 0u ||
            r->reserved[2] != 0u) {
            diag_add(out, orig_index,
                     PAGE_VALIDATE_ERR_RESOURCE_DESCRIPTOR_INVALID,
                     desc->page_id, r->id);
            return 0;
        }
        if (r->size == 0u || r->size > PAGE_ABI_MAX_RESOURCE_BYTES ||
            r->size > (PAGE_ABI_PAGE_RESOURCE_BUDGET_BYTES - sum)) {
            diag_add(out, orig_index, PAGE_VALIDATE_ERR_RESOURCE_BUDGET,
                     desc->page_id, r->id);
            return 0;
        }
        sum += r->size;
    }
    return 1;
}

/* ---- v1.1 strict-path validation helpers -------------------------------- */

static int utf8_valid_bounded(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    if (s == (const char *)0) {
        return 0;
    }
    while (*p != 0u) {
        uint32_t c = (uint32_t)*p;
        uint32_t n;
        uint32_t cp;
        uint32_t k;
        if (c < 0x80u) {
            n = 1u;
            cp = c;
        } else if ((c & 0xE0u) == 0xC0u) {
            n = 2u;
            cp = c & 0x1Fu;
        } else if ((c & 0xF0u) == 0xE0u) {
            n = 3u;
            cp = c & 0x0Fu;
        } else if ((c & 0xF8u) == 0xF0u) {
            n = 4u;
            cp = c & 0x07u;
        } else {
            return 0;
        }
        p++;
        for (k = 1u; k < n; ++k) {
            if (((uint32_t)*p & 0xC0u) != 0x80u) {
                return 0;
            }
            cp = (cp << 6) | ((uint32_t)*p & 0x3Fu);
            p++;
        }
        if ((n == 2u && cp < 0x80u) || (n == 3u && cp < 0x800u) ||
            (n == 4u && (cp < 0x10000u || cp > 0x10FFFFu)) ||
            (cp >= 0xD800u && cp <= 0xDFFFu)) {
            return 0;
        }
    }
    return 1;
}

static uint32_t strict_measure(const page_validation_context_t *context,
                               uint16_t style, const char *utf8)
{
    if (utf8 == (const char *)0) {
        return 0u;
    }
    if (context != (const page_validation_context_t *)0 &&
        context->measure_text != 0) {
        return context->measure_text(context->measure_ctx, style, utf8);
    }
    return abi_strlen_bounded(utf8, 65535u) * 8u;
}

/* Joint declarative/custom row budget formula (same as submit_row runtime):
 * label_px + gap + (value ? value_px : 0) + (arrow ? 18 + gap : 0) <= avail. */
#define REG_ROW_ARROW_W 18u

static int strict_row_fits(const page_validation_context_t *context,
                           uint32_t avail, const char *label,
                           const char *value, int arrow)
{
    uint32_t total;
    if (label == (const char *)0) {
        return 0;
    }
    total = strict_measure(context, (uint16_t)PAGE_TEXT_LABEL, label) +
            PAGE_HOST_POLICY_ROW_GAP_MIN_PX;
    if (value != (const char *)0 && value[0] != '\0') {
        total += strict_measure(context, (uint16_t)PAGE_TEXT_VALUE, value);
    }
    if (arrow) {
        total += REG_ROW_ARROW_W + PAGE_HOST_POLICY_ROW_GAP_MIN_PX;
    }
    return total <= avail;
}

/* Strict v1.1 static validator (common minor == 1). Returns PAGE_VALIDATE_OK
 * or the first failing code; fills routing metadata on success. */
static uint32_t strict_validate_entry(const page_registration_t *registration,
                                      const page_validation_context_t *context,
                                      reg_work_t *meta)
{
    const page_descriptor_t *desc = registration->descriptor;
    const page_ops_t *ops = registration->ops;
    const uint32_t flags_allowed =
        PAGE_DESCRIPTOR_FLAG_HOST_EVENTS | PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE;
    uint32_t title_len;
    uint32_t archetype = (uint32_t)PAGE_ARCHETYPE_STANDARD_LIST_GRID;
    uint32_t desc_covers = 0u;
    uint32_t ops_covers = 0u;

    if (desc->struct_size != PAGE_ABI_DESCRIPTOR_SIZE_V1_0 &&
        (desc->struct_size < PAGE_ABI_DESCRIPTOR_SIZE_V1_1 ||
         desc->struct_size > PAGE_ABI_MAX_STRUCT_SIZE)) {
        return PAGE_VALIDATE_ERR_DESCRIPTOR_SIZE;
    }
    if (desc->struct_size >= PAGE_ABI_DESCRIPTOR_SIZE_V1_1) {
        desc_covers = 1u;
        archetype = desc->archetype;
    }
    if (archetype > (uint32_t)PAGE_ARCHETYPE_PROGRESS_RESULT) {
        return PAGE_VALIDATE_ERR_ARCHETYPE_INVALID;
    }
    if (desc->page_id == (const char *)0 || desc->page_id[0] == '\0') {
        return PAGE_VALIDATE_ERR_PAGE_ID_MISSING;
    }
    if (!page_id_valid(desc->page_id)) {
        return PAGE_VALIDATE_ERR_PAGE_ID_INVALID;
    }
    if (desc->title == (const char *)0 || desc->title[0] == '\0') {
        return PAGE_VALIDATE_ERR_TITLE_MISSING;
    }
    title_len = abi_strlen_bounded(desc->title, PAGE_ABI_MAX_TITLE_LEN + 1u);
    if (title_len == 0u || title_len > PAGE_ABI_MAX_TITLE_LEN ||
        !utf8_valid_bounded(desc->title)) {
        return PAGE_VALIDATE_ERR_TITLE_INVALID;
    }
    if (desc->page_type != PAGE_TYPE_DECLARATIVE &&
        desc->page_type != PAGE_TYPE_CUSTOM) {
        return PAGE_VALIDATE_ERR_TYPE_INVALID;
    }
    if ((desc->flags & ~flags_allowed) != 0u) {
        return PAGE_VALIDATE_ERR_BAD_FLAGS;
    }
    if (desc->reserved0 != 0u || desc->reserved1 != 0u) {
        return PAGE_VALIDATE_ERR_FLAGS_INVALID;
    }
    if (!optional_page_id_valid(desc->parent_id)) {
        return PAGE_VALIDATE_ERR_PARENT_ID_INVALID;
    }
    if ((desc->flags & PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE) != 0u &&
        (desc->parent_id == (const char *)0 || desc->parent_id[0] == '\0')) {
        return PAGE_VALIDATE_ERR_BAD_FLAGS;
    }

    if (desc->page_type == PAGE_TYPE_DECLARATIVE) {
        const page_decl_t *decl = desc->decl;
        uint32_t i;

        if (archetype != (uint32_t)PAGE_ARCHETYPE_STANDARD_LIST_GRID) {
            return PAGE_VALIDATE_ERR_ARCHETYPE_INVALID;
        }
        if (ops != (const page_ops_t *)0) {
            return PAGE_VALIDATE_ERR_OPS_UNEXPECTED;
        }
        if ((desc->flags & PAGE_DESCRIPTOR_FLAG_HOST_EVENTS) != 0u) {
            return PAGE_VALIDATE_ERR_BAD_FLAGS;
        }
        if (desc->state_bytes != 0u) {
            return PAGE_VALIDATE_ERR_STATE_INVALID;
        }
        if (desc->allowed_actions != 0u) {
            return PAGE_VALIDATE_ERR_ACTION_MASK_INVALID;
        }
        if (decl == (const page_decl_t *)0) {
            return PAGE_VALIDATE_ERR_DECL_MISSING;
        }
        if (!page_abi_version_compatible(decl->abi_version, PAGE_ABI_VERSION)) {
            return PAGE_VALIDATE_ERR_DECL_ABI_INCOMPATIBLE;
        }
        if (decl->struct_size < PAGE_ABI_DECL_SIZE_V1 ||
            decl->struct_size > PAGE_ABI_MAX_STRUCT_SIZE) {
            return PAGE_VALIDATE_ERR_DECL_SIZE;
        }
        if (decl->reserved[0] != 0u || decl->reserved[1] != 0u) {
            return PAGE_VALIDATE_ERR_FLAGS_INVALID;
        }
        if (decl->layout != PAGE_LAYOUT_LIST &&
            decl->layout != PAGE_LAYOUT_GRID) {
            return PAGE_VALIDATE_ERR_DECL_LAYOUT_INVALID;
        }
        if (decl->item_count == 0u ||
            decl->item_count > PAGE_ABI_MAX_DECL_ITEMS) {
            return PAGE_VALIDATE_ERR_DECL_ITEM_COUNT_INVALID;
        }
        if (decl->items == (const page_decl_item_t *)0) {
            return PAGE_VALIDATE_ERR_DECL_ITEMS_MISSING;
        }
        if (decl->default_cursor >= decl->item_count) {
            return PAGE_VALIDATE_ERR_DECL_ITEM_INVALID;
        }
        if (decl->layout == PAGE_LAYOUT_GRID) {
            if (decl->grid_rows == 0u ||
                decl->grid_rows > PAGE_ABI_MAX_DECL_GRID_ROWS ||
                decl->grid_cols == 0u ||
                decl->grid_cols > PAGE_ABI_MAX_DECL_GRID_COLS ||
                decl->visible_rows == 0u ||
                decl->visible_rows > decl->grid_rows) {
                return PAGE_VALIDATE_ERR_DECL_GRID_INVALID;
            }
        }
        for (i = 0u; i < decl->item_count; ++i) {
            const page_decl_item_t *it = &decl->items[i];
            int arrow;
            if (!validate_decl_item(decl, (uint16_t)i)) {
                return PAGE_VALIDATE_ERR_DECL_ITEM_INVALID;
            }
            if (!utf8_valid_bounded(it->label) ||
                (it->value != (const char *)0 &&
                 !utf8_valid_bounded(it->value))) {
                return PAGE_VALIDATE_ERR_DECL_ITEM_INVALID;
            }
            arrow = (it->kind == PAGE_DECL_ITEM_ARROW) ? 1 : 0;
            if (!strict_row_fits(context, PAGE_HOST_POLICY_ROW_INNER_W,
                                 it->label, it->value, arrow)) {
                return PAGE_VALIDATE_ERR_TEXT_TOO_LONG;
            }
        }
    } else {
        if (desc->decl != (const page_decl_t *)0) {
            return PAGE_VALIDATE_ERR_DECL_UNEXPECTED;
        }
        if (desc->state_bytes > PAGE_ABI_STATE_ARENA_BYTES) {
            return PAGE_VALIDATE_ERR_STATE_QUOTA;
        }
        if ((desc->allowed_actions & ~PAGE_ACTION_MASK_VALID) != 0u) {
            return PAGE_VALIDATE_ERR_ACTION_MASK_INVALID;
        }
        if (ops == (const page_ops_t *)0) {
            return PAGE_VALIDATE_ERR_OPS_MISSING;
        }
        if (ops->struct_size != PAGE_ABI_OPS_SIZE_V1_0 &&
            (ops->struct_size < PAGE_ABI_OPS_SIZE_V1_1 ||
             ops->struct_size > PAGE_ABI_MAX_STRUCT_SIZE)) {
            return PAGE_VALIDATE_ERR_OPS_SIZE;
        }
        if (ops->render == 0) {
            return PAGE_VALIDATE_ERR_RENDER_MISSING;
        }
        if (desc->allowed_actions != 0u && ops->handle_action == 0) {
            return PAGE_VALIDATE_ERR_ACTION_HANDLER_MISSING;
        }
        if (ops->struct_size >= PAGE_ABI_OPS_SIZE_V1_1) {
            ops_covers = 1u;
        }
        if ((desc->flags & PAGE_DESCRIPTOR_FLAG_HOST_EVENTS) != 0u) {
            if (ops_covers == 0u || ops->on_host_event == 0) {
                return PAGE_VALIDATE_ERR_BAD_FLAGS;
            }
        } else if (ops_covers != 0u && ops->on_host_event != 0) {
            return PAGE_VALIDATE_ERR_BAD_FLAGS;
        }
    }

    meta->abi_version = desc->abi_version;
    meta->abi_minor = PAGE_ABI_VERSION_MINOR(desc->abi_version);
    meta->strict = 1u;
    meta->archetype = archetype;
    meta->caps = (ops_covers != 0u ? PAGE_ENTRY_CAP_OPS_V11 : 0u) |
                 (desc_covers != 0u ? PAGE_ENTRY_CAP_ARCHETYPE_V11 : 0u);
    return PAGE_VALIDATE_OK;
}

/* Returns 1 when the complete entry is structurally valid; otherwise records
 * one deterministic diagnostic and returns 0.
 * v1.1: descriptor and ops abi_version must match exactly; common minor 0 is
 * routed to the frozen legacy validator, common minor 1 to the strict one. */
static int validate_entry_static(const page_registration_t *registration,
                                 uint32_t orig_index,
                                 const page_validation_context_t *context,
                                 page_registry_t *out,
                                 reg_work_t *meta)
{
    const page_descriptor_t *desc;
    uint32_t code;

    meta->abi_version = 0u;
    meta->abi_minor = 0u;
    meta->strict = 0u;
    meta->archetype = 0u;
    meta->caps = 0u;

    if (registration == (const page_registration_t *)0) {
        diag_add(out, orig_index, PAGE_VALIDATE_ERR_NULL_ENTRY,
                 "entry", "NULL");
        return 0;
    }
    desc = registration->descriptor;
    if (desc == (const page_descriptor_t *)0) {
        diag_add(out, orig_index, PAGE_VALIDATE_ERR_NULL_DESCRIPTOR,
                 "entry", "descriptor=NULL");
        return 0;
    }
    if (PAGE_ABI_VERSION_MAJOR(desc->abi_version) != PAGE_ABI_MAJOR ||
        PAGE_ABI_VERSION_MINOR(desc->abi_version) > PAGE_ABI_MINOR) {
        diag_add(out, orig_index, PAGE_VALIDATE_ERR_ABI_INCOMPATIBLE,
                 desc->page_id, "descriptor");
        return 0;
    }
    if (desc->page_type == PAGE_TYPE_CUSTOM) {
        const page_ops_t *ops = registration->ops;
        if (ops == (const page_ops_t *)0) {
            diag_add(out, orig_index, PAGE_VALIDATE_ERR_OPS_MISSING,
                     desc->page_id, "ops=NULL");
            return 0;
        }
        if (PAGE_ABI_VERSION_MAJOR(ops->abi_version) != PAGE_ABI_MAJOR ||
            PAGE_ABI_VERSION_MINOR(ops->abi_version) > PAGE_ABI_MINOR) {
            diag_add(out, orig_index, PAGE_VALIDATE_ERR_OPS_ABI_INCOMPATIBLE,
                     desc->page_id, "ops");
            return 0;
        }
        if (ops->abi_version != desc->abi_version) {
            diag_add(out, orig_index, PAGE_VALIDATE_ERR_ABI_VERSION_MISMATCH,
                     desc->page_id, "descriptor/ops minor mismatch");
            return 0;
        }
    }

    if (PAGE_ABI_VERSION_MINOR(desc->abi_version) == 0u) {
        code = page_legacy_v1_0_validate(desc, registration->ops);
        if (code != PAGE_VALIDATE_OK) {
            diag_add(out, orig_index, code,
                     (desc->page_id != (const char *)0) ? desc->page_id
                                                        : "descriptor",
                     "legacy");
            return 0;
        }
        meta->abi_version = desc->abi_version;
        meta->abi_minor = 0u;
        meta->strict = 0u;
        meta->archetype = 0u;
        meta->caps = 0u;
    } else {
        code = strict_validate_entry(registration, context, meta);
        if (code != PAGE_VALIDATE_OK) {
            diag_add(out, orig_index, code,
                     (desc->page_id != (const char *)0) ? desc->page_id
                                                        : "descriptor",
                     "strict");
            return 0;
        }
    }

    if (!validate_resources_basic(desc, out, orig_index)) {
        return 0;
    }
    return 1;
}

static void sort_registry_entries(page_registry_t *out)
{
    uint32_t i;
    for (i = 1u; i < out->count; ++i) {
        page_validated_entry_t key = out->entries[i];
        uint32_t j = i;
        while (j > 0u) {
            const page_descriptor_t *a = out->entries[j - 1u].descriptor;
            const page_descriptor_t *b = key.descriptor;
            int before = (a->sort_order < b->sort_order) ||
                         (a->sort_order == b->sort_order &&
                          abi_strless(a->page_id, b->page_id));
            if (before) {
                break;
            }
            out->entries[j] = out->entries[j - 1u];
            --j;
        }
        out->entries[j] = key;
    }
}

int32_t page_registry_build(const page_registry_image_t *image,
                            const page_validation_context_t *context,
                            uint32_t mode,
                            page_registry_t *out)
{
    reg_work_t work[PAGE_ABI_MAX_PAGES];
    uint32_t i;

    if (out == (page_registry_t *)0) {
        return PAGE_REGISTRY_ERR_ARG;
    }
    for (i = 0u; i < (uint32_t)sizeof(*out); ++i) {
        ((unsigned char *)out)[i] = 0u;
    }
    if (image == (const page_registry_image_t *)0) {
        return PAGE_REGISTRY_ERR_ARG;
    }
    if (mode != PAGE_REGISTRY_MODE_STRICT &&
        mode != PAGE_REGISTRY_MODE_QUARANTINE) {
        return PAGE_REGISTRY_ERR_ARG;
    }
    out->built = 1u;
    if (image->count == 0u || image->entries == (const page_registration_t *)0) {
        diag_add(out, 0xFFFFFFFFu, PAGE_VALIDATE_ERR_EMPTY_REGISTRY,
                 "image", "empty");
        return PAGE_REGISTRY_ERR_EMPTY;
    }
    if (image->count > PAGE_ABI_MAX_PAGES) {
        diag_add(out, 0xFFFFFFFFu, PAGE_VALIDATE_ERR_PAGE_LIMIT,
                 "image", "count>PAGE_ABI_MAX_PAGES");
        return PAGE_REGISTRY_ERR_TOO_MANY_PAGES;
    }

    for (i = 0u; i < image->count; ++i) {
        work[i].registration = &image->entries[i];
        work[i].original_index = i;
        work[i].valid = 0u;
        work[i].abi_version = 0u;
        work[i].abi_minor = 0u;
        work[i].strict = 0u;
        work[i].archetype = 0u;
        work[i].caps = 0u;
        work[i].valid = validate_entry_static(&image->entries[i], i,
                                               context, out, &work[i])
                            ? 1u
                            : 0u;
    }

    /* Duplicate ids: first structurally valid entry wins for lookup; every
     * later duplicate is rejected deterministically. */
    for (i = 0u; i < image->count; ++i) {
        uint32_t j;
        if (work[i].valid == 0u) {
            continue;
        }
        for (j = 0u; j < i; ++j) {
            if (work[j].valid != 0u &&
                abi_streq(work[j].registration->descriptor->page_id,
                          work[i].registration->descriptor->page_id)) {
                work_invalidate(work, out, i,
                                PAGE_VALIDATE_ERR_PAGE_ID_DUPLICATE,
                                work[i].registration->descriptor->page_id,
                                "duplicate");
                if (work[i].valid == 0u) {
                    diag_add(out, work[i].original_index,
                             PAGE_VALIDATE_ERR_DUP_ID,
                             work[i].registration->descriptor->page_id,
                             "duplicate");
                }
                break;
            }
        }
    }

    /* Fixed-point pass: parent topology, cycles, declarative child links,
     * state-chain budget, resource provider verification and registry-wide
     * resource budget. Each pass only invalidates entries, so it terminates. */
    for (;;) {
        int changed = 0;

        /* Dangling parents and direct self-parents. */
        for (i = 0u; i < image->count; ++i) {
            const page_descriptor_t *desc;
            int32_t parent;
            if (work[i].valid == 0u) {
                continue;
            }
            desc = work[i].registration->descriptor;
            if (desc->parent_id == (const char *)0 || desc->parent_id[0] == '\0') {
                continue;
            }
            parent = work_find_valid(work, image->count, desc->parent_id);
            if (parent < 0) {
                work_invalidate(work, out, i,
                                PAGE_VALIDATE_ERR_PARENT_DANGLING,
                                desc->page_id, desc->parent_id);
                changed = 1;
                break;
            }
            if (parent == (int32_t)i) {
                work_invalidate(work, out, i,
                                PAGE_VALIDATE_ERR_PARENT_SELF,
                                desc->page_id, desc->parent_id);
                changed = 1;
                break;
            }
        }
        if (changed) {
            continue;
        }

        /* Parent cycles: mark every member of a detected cycle invalid. */
        for (i = 0u; i < image->count && !changed; ++i) {
            uint32_t path[PAGE_ABI_MAX_PAGES];
            uint32_t path_len = 0u;
            int32_t cur;
            const page_descriptor_t *desc;
            if (work[i].valid == 0u) {
                continue;
            }
            desc = work[i].registration->descriptor;
            if (desc->parent_id == (const char *)0 || desc->parent_id[0] == '\0') {
                continue;
            }
            cur = (int32_t)i;
            path[path_len++] = i;
            while (path_len <= image->count) {
                int32_t parent;
                uint32_t k;
                int found = 0;
                const page_descriptor_t *cur_desc =
                    work[cur].registration->descriptor;
                if (cur_desc->parent_id == (const char *)0 ||
                    cur_desc->parent_id[0] == '\0') {
                    break;
                }
                parent = work_find_valid(work, image->count,
                                         cur_desc->parent_id);
                if (parent < 0) {
                    break;
                }
                for (k = 0u; k < path_len; ++k) {
                    if (path[k] == (uint32_t)parent) {
                        found = 1;
                        break;
                    }
                }
                if (found) {
                    uint32_t start = k;
                    uint32_t n;
                    for (n = start; n < path_len; ++n) {
                        work_invalidate(work, out, path[n],
                                        PAGE_VALIDATE_ERR_PARENT_CYCLE,
                                        work[path[n]].registration->descriptor->page_id,
                                        "parent_cycle");
                    }
                    changed = 1;
                    break;
                }
                path[path_len++] = (uint32_t)parent;
                cur = parent;
            }
        }
        if (changed) {
            continue;
        }

        /* V11 (strict): FEATURE_PAGE ancestry must reach mymenu through
         * already-registered (earlier) ancestors, depth <= 4, no cycles. */
        for (i = 0u; i < image->count && !changed; ++i) {
            const page_descriptor_t *desc;
            uint32_t visited[PAGE_ABI_MAX_PAGES];
            uint32_t depth = 0u;
            const char *cur;
            int ok = 0;
            if (work[i].valid == 0u || work[i].strict == 0u) {
                continue;
            }
            desc = work[i].registration->descriptor;
            if ((desc->flags & PAGE_DESCRIPTOR_FLAG_FEATURE_PAGE) == 0u) {
                continue;
            }
            cur = desc->parent_id;
            while (cur != (const char *)0 && cur[0] != '\0') {
                int32_t pj = -1;
                uint32_t j;
                uint32_t k;
                const char *next;
                if (abi_streq(cur, "mymenu")) {
                    ok = 1;
                    break;
                }
                if (depth >= 4u) {
                    break; /* more than 4 ancestor hops */
                }
                for (j = 0u; j < image->count; ++j) {
                    const page_descriptor_t *pd;
                    if (work[j].valid == 0u ||
                        work[j].original_index >= work[i].original_index) {
                        continue;
                    }
                    pd = work[j].registration->descriptor;
                    if (abi_streq(pd->page_id, cur)) {
                        pj = (int32_t)j;
                        break;
                    }
                }
                if (pj < 0) {
                    break; /* parent not registered before child */
                }
                for (k = 0u; k < depth; ++k) {
                    if (visited[k] == (uint32_t)pj) {
                        ok = 0;
                        pj = -2;
                        break;
                    }
                }
                if (pj == -2) {
                    break; /* cycle */
                }
                visited[depth++] = (uint32_t)pj;
                next = work[pj].registration->descriptor->parent_id;
                if (next == (const char *)0 || next[0] == '\0') {
                    break;
                }
                cur = next;
            }
            if (!ok) {
                work_invalidate(work, out, i, PAGE_VALIDATE_ERR_BAD_PARENT,
                                desc->page_id, desc->parent_id);
                changed = 1;
            }
        }
        if (changed) {
            continue;
        }

        /* Declarative child links must resolve and agree with parent_id. */
        for (i = 0u; i < image->count && !changed; ++i) {
            const page_descriptor_t *desc;
            const page_decl_t *decl;
            uint32_t k;
            if (work[i].valid == 0u) {
                continue;
            }
            desc = work[i].registration->descriptor;
            if (desc->page_type != PAGE_TYPE_DECLARATIVE) {
                continue;
            }
            decl = desc->decl;
            for (k = 0u; k < decl->item_count; ++k) {
                const char *target_id = decl->items[k].target_page_id;
                int32_t target;
                if (target_id == (const char *)0 || target_id[0] == '\0') {
                    continue;
                }
                target = work_find_valid(work, image->count, target_id);
                if (target < 0) {
                    work_invalidate(work, out, i,
                                    PAGE_VALIDATE_ERR_CHILD_MISSING,
                                    desc->page_id, target_id);
                    changed = 1;
                    break;
                }
                if (!abi_streq(work[target].registration->descriptor->parent_id,
                               desc->page_id)) {
                    work_invalidate(work, out, i,
                                    PAGE_VALIDATE_ERR_CHILD_PARENT_MISMATCH,
                                    desc->page_id, target_id);
                    changed = 1;
                    break;
                }
            }
        }
        if (changed) {
            continue;
        }

        /* Worst-case root-to-page state chain must fit the fixed arena. */
        for (i = 0u; i < image->count && !changed; ++i) {
            uint32_t sum = 0u;
            int32_t cur;
            uint32_t guard = 0u;
            if (work[i].valid == 0u) {
                continue;
            }
            cur = (int32_t)i;
            while (cur >= 0 && guard++ <= image->count) {
                const page_descriptor_t *d =
                    work[cur].registration->descriptor;
                uint32_t aligned = page_arena_align(d->state_bytes);
                if (aligned == 0xFFFFFFFFu ||
                    aligned > PAGE_ABI_STATE_ARENA_BYTES - sum) {
                    work_invalidate(work, out, i,
                                    PAGE_VALIDATE_ERR_STATE_CHAIN_QUOTA,
                                    work[i].registration->descriptor->page_id,
                                    "state chain");
                    changed = 1;
                    break;
                }
                sum += aligned;
                if (d->parent_id == (const char *)0 ||
                    d->parent_id[0] == '\0') {
                    break;
                }
                cur = work_find_valid(work, image->count, d->parent_id);
            }
        }
        if (changed) {
            continue;
        }

        /* Build-time resource presence, exact size and SHA-256 check. */
        for (i = 0u; i < image->count && !changed; ++i) {
            const page_descriptor_t *desc;
            uint32_t k;
            if (work[i].valid == 0u) {
                continue;
            }
            desc = work[i].registration->descriptor;
            if (desc->resource_count == 0u) {
                continue;
            }
            if (context == (const page_validation_context_t *)0 ||
                context->resources == (const page_resource_provider_t *)0) {
                work_invalidate(work, out, i,
                                PAGE_VALIDATE_ERR_RESOURCE_MISSING,
                                desc->page_id, desc->resources[0].id);
                changed = 1;
                break;
            }
            for (k = 0u; k < desc->resource_count; ++k) {
                int vr = page_resource_verify(context->resources,
                                              &desc->resources[k]);
                if (vr == PAGE_RES_VERIFY_OK) {
                    continue;
                }
                work_invalidate(
                    work, out, i,
                    (vr == PAGE_RES_VERIFY_SIZE_MISMATCH)
                        ? PAGE_VALIDATE_ERR_RESOURCE_SIZE
                        : ((vr == PAGE_RES_VERIFY_HASH_MISMATCH)
                               ? PAGE_VALIDATE_ERR_RESOURCE_HASH
                               : PAGE_VALIDATE_ERR_RESOURCE_MISSING),
                    desc->page_id, desc->resources[k].id);
                changed = 1;
                break;
            }
        }
        if (changed) {
            continue;
        }

        /* Conservative registry-wide resource budget over declared sizes. */
        {
            uint32_t total = 0u;
            for (i = 0u; i < image->count; ++i) {
                const page_descriptor_t *desc;
                uint32_t page_sum = 0u;
                uint32_t k;
                if (work[i].valid == 0u) {
                    continue;
                }
                desc = work[i].registration->descriptor;
                for (k = 0u; k < desc->resource_count; ++k) {
                    page_sum += desc->resources[k].size;
                }
                if (page_sum > PAGE_ABI_REGISTRY_RESOURCE_BUDGET_BYTES - total) {
                    work_invalidate(work, out, i,
                                    PAGE_VALIDATE_ERR_RESOURCE_TOTAL_BUDGET,
                                    desc->page_id, "registry budget");
                    changed = 1;
                    break;
                }
                total += page_sum;
            }
        }
        if (!changed) {
            break;
        }
    }

    for (i = 0u; i < image->count; ++i) {
        if (work[i].valid != 0u) {
            out->entries[out->count].descriptor =
                work[i].registration->descriptor;
            out->entries[out->count].ops = work[i].registration->ops;
            out->entries[out->count].registration_index = work[i].original_index;
            out->entries[out->count].abi_version = work[i].abi_version;
            out->entries[out->count].abi_minor = work[i].abi_minor;
            out->entries[out->count].strict = work[i].strict;
            out->entries[out->count].archetype = work[i].archetype;
            out->entries[out->count].caps = work[i].caps;
            out->count++;
        }
    }
    sort_registry_entries(out);
    out->quarantined_count = image->count - out->count;

    if (mode == PAGE_REGISTRY_MODE_STRICT && out->error_count != 0u) {
        out->usable = 0u;
        return PAGE_REGISTRY_ERR_REJECTED;
    }
    if (out->count == 0u && out->error_count == 0u) {
        diag_add(out, 0xFFFFFFFFu, PAGE_VALIDATE_ERR_EMPTY_REGISTRY,
                 "image", "no usable pages");
        return PAGE_REGISTRY_ERR_EMPTY;
    }
    if (out->count == 0u) {
        out->usable = 0u;
        return PAGE_REGISTRY_ERR_EMPTY;
    }
    out->usable = 1u;
    return PAGE_REGISTRY_OK;
}

const page_validated_entry_t *page_registry_find(const page_registry_t *registry,
                                                 const char *page_id)
{
    uint32_t i;
    if (registry == (const page_registry_t *)0 || registry->usable == 0u ||
        page_id == (const char *)0) {
        return (const page_validated_entry_t *)0;
    }
    for (i = 0u; i < registry->count; ++i) {
        if (abi_streq(registry->entries[i].descriptor->page_id, page_id)) {
            return &registry->entries[i];
        }
    }
    return (const page_validated_entry_t *)0;
}

const char *page_validate_code_name(uint32_t code)
{
    switch (code) {
    case PAGE_VALIDATE_OK: return "OK";
    case PAGE_VALIDATE_ERR_NULL_ENTRY: return "NULL_ENTRY";
    case PAGE_VALIDATE_ERR_NULL_DESCRIPTOR: return "NULL_DESCRIPTOR";
    case PAGE_VALIDATE_ERR_ABI_INCOMPATIBLE: return "ABI_INCOMPATIBLE";
    case PAGE_VALIDATE_ERR_DESCRIPTOR_SIZE: return "DESCRIPTOR_SIZE";
    case PAGE_VALIDATE_ERR_OPS_ABI_INCOMPATIBLE: return "OPS_ABI_INCOMPATIBLE";
    case PAGE_VALIDATE_ERR_OPS_SIZE: return "OPS_SIZE";
    case PAGE_VALIDATE_ERR_PAGE_ID_MISSING: return "PAGE_ID_MISSING";
    case PAGE_VALIDATE_ERR_PAGE_ID_INVALID: return "PAGE_ID_INVALID";
    case PAGE_VALIDATE_ERR_PAGE_ID_DUPLICATE: return "PAGE_ID_DUPLICATE";
    case PAGE_VALIDATE_ERR_TITLE_MISSING: return "TITLE_MISSING";
    case PAGE_VALIDATE_ERR_TITLE_INVALID: return "TITLE_INVALID";
    case PAGE_VALIDATE_ERR_TYPE_INVALID: return "TYPE_INVALID";
    case PAGE_VALIDATE_ERR_FLAGS_INVALID: return "FLAGS_INVALID";
    case PAGE_VALIDATE_ERR_PARENT_ID_INVALID: return "PARENT_ID_INVALID";
    case PAGE_VALIDATE_ERR_STATE_INVALID: return "STATE_INVALID";
    case PAGE_VALIDATE_ERR_STATE_QUOTA: return "STATE_QUOTA";
    case PAGE_VALIDATE_ERR_STATE_CHAIN_QUOTA: return "STATE_CHAIN_QUOTA";
    case PAGE_VALIDATE_ERR_ACTION_MASK_INVALID: return "ACTION_MASK_INVALID";
    case PAGE_VALIDATE_ERR_ACTION_HANDLER_MISSING: return "ACTION_HANDLER_MISSING";
    case PAGE_VALIDATE_ERR_DECL_MISSING: return "DECL_MISSING";
    case PAGE_VALIDATE_ERR_DECL_UNEXPECTED: return "DECL_UNEXPECTED";
    case PAGE_VALIDATE_ERR_DECL_ABI_INCOMPATIBLE: return "DECL_ABI_INCOMPATIBLE";
    case PAGE_VALIDATE_ERR_DECL_SIZE: return "DECL_SIZE";
    case PAGE_VALIDATE_ERR_DECL_LAYOUT_INVALID: return "DECL_LAYOUT_INVALID";
    case PAGE_VALIDATE_ERR_DECL_ITEMS_MISSING: return "DECL_ITEMS_MISSING";
    case PAGE_VALIDATE_ERR_DECL_ITEM_COUNT_INVALID: return "DECL_ITEM_COUNT_INVALID";
    case PAGE_VALIDATE_ERR_DECL_ITEM_INVALID: return "DECL_ITEM_INVALID";
    case PAGE_VALIDATE_ERR_DECL_GRID_INVALID: return "DECL_GRID_INVALID";
    case PAGE_VALIDATE_ERR_OPS_MISSING: return "OPS_MISSING";
    case PAGE_VALIDATE_ERR_OPS_UNEXPECTED: return "OPS_UNEXPECTED";
    case PAGE_VALIDATE_ERR_RENDER_MISSING: return "RENDER_MISSING";
    case PAGE_VALIDATE_ERR_RESOURCE_COUNT_QUOTA: return "RESOURCE_COUNT_QUOTA";
    case PAGE_VALIDATE_ERR_RESOURCE_DESCRIPTOR_INVALID: return "RESOURCE_DESCRIPTOR_INVALID";
    case PAGE_VALIDATE_ERR_RESOURCE_BUDGET: return "RESOURCE_BUDGET";
    case PAGE_VALIDATE_ERR_RESOURCE_MISSING: return "RESOURCE_MISSING";
    case PAGE_VALIDATE_ERR_RESOURCE_SIZE: return "RESOURCE_SIZE";
    case PAGE_VALIDATE_ERR_RESOURCE_HASH: return "RESOURCE_HASH";
    case PAGE_VALIDATE_ERR_RESOURCE_TOTAL_BUDGET: return "RESOURCE_TOTAL_BUDGET";
    case PAGE_VALIDATE_ERR_PARENT_DANGLING: return "PARENT_DANGLING";
    case PAGE_VALIDATE_ERR_PARENT_SELF: return "PARENT_SELF";
    case PAGE_VALIDATE_ERR_PARENT_CYCLE: return "PARENT_CYCLE";
    case PAGE_VALIDATE_ERR_CHILD_MISSING: return "CHILD_MISSING";
    case PAGE_VALIDATE_ERR_CHILD_PARENT_MISMATCH: return "CHILD_PARENT_MISMATCH";
    case PAGE_VALIDATE_ERR_PAGE_LIMIT: return "PAGE_LIMIT";
    case PAGE_VALIDATE_ERR_EMPTY_REGISTRY: return "EMPTY_REGISTRY";
    case PAGE_VALIDATE_ERR_DIAGNOSTICS_OVERFLOW: return "DIAGNOSTICS_OVERFLOW";
    case PAGE_VALIDATE_ERR_BAD_FLAGS: return "BAD_FLAGS";
    case PAGE_VALIDATE_ERR_ARCHETYPE_INVALID: return "ARCHETYPE_INVALID";
    case PAGE_VALIDATE_ERR_TEXT_TOO_LONG: return "TEXT_TOO_LONG";
    case PAGE_VALIDATE_ERR_ABI_VERSION_MISMATCH: return "ABI_VERSION";
    case PAGE_VALIDATE_ERR_DUP_ID: return "DUP_ID";
    case PAGE_VALIDATE_ERR_BAD_PARENT: return "BAD_PARENT";
    case PAGE_VALIDATE_ERR_BUSY: return "BUSY";
    default: return "UNKNOWN";
    }
}

/* v1.1 V11: self-bottom-up deregistration. */
int32_t page_registry_unregister(page_registry_t *registry,
                                 const char *page_id)
{
    uint32_t i;
    uint32_t found = 0xFFFFFFFFu;

    if (registry == (page_registry_t *)0 || page_id == (const char *)0 ||
        page_id[0] == '\0') {
        return PAGE_RC_ERR_ARG;
    }
    if (registry->usable == 0u) {
        return PAGE_RC_ERR_NOT_FOUND;
    }
    for (i = 0u; i < registry->count; ++i) {
        if (abi_streq(registry->entries[i].descriptor->page_id, page_id)) {
            found = i;
            break;
        }
    }
    if (found == 0xFFFFFFFFu) {
        return PAGE_RC_ERR_NOT_FOUND;
    }
    for (i = 0u; i < registry->count; ++i) {
        const char *parent;
        if (i == found) {
            continue;
        }
        parent = registry->entries[i].descriptor->parent_id;
        if (parent != (const char *)0 && abi_streq(parent, page_id)) {
            return PAGE_RC_ERR_BUSY;
        }
    }
    for (i = found; i + 1u < registry->count; ++i) {
        registry->entries[i] = registry->entries[i + 1u];
    }
    registry->count--;
    if (registry->count == 0u) {
        registry->usable = 0u;
    }
    return PAGE_RC_OK;
}