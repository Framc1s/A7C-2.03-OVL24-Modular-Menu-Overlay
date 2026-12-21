/* page_abi_version.h - stable page ABI version and compatibility policy.
 *
 * This header is part of the page-facing stable ABI. Pages must include the
 * umbrella page_abi.h and must not include host-only headers in this tree.
 *
 * Compatibility policy (v1):
 *   - The target compiler, ISA, endianness, pointer width and C calling
 *     convention are fixed when the image is built. This ABI is not a serialized
 *     cross-architecture format.
 *   - A host accepts a page when the major version matches exactly and the
 *     page minor version is less than or equal to the host minor version.
 *   - Minor revisions are additive only: new fields are appended at the end of
 *     a versioned struct and struct_size grows. Existing fields, enum values,
 *     callback signatures and callback order never change in a major line.
 *   - A host accepts a struct only when struct_size covers the prefix required
 *     for that page's minor. A newer host reads no trailing field beyond the
 *     extent declared by the page's abi_version/struct_size; an absent optional
 *     trailing field takes its documented default. A page compiled for a newer
 *     minor is rejected by an older host instead of guessing at layout.
 *   - Function-pointer tables are versioned by this version plus struct_size.
 *     Callbacks are never inserted into or reordered inside an existing table.
 *   - A breaking change (field resize/reorder, callback change, semantic break)
 *     requires a new PAGE_ABI_MAJOR and a new validator branch.
 *
 * v1.1 (PAGE_ABI_MINOR=1): additive semantic row submission (submit_row),
 * archetype descriptor tail field, host event callback tail field, new panel
 * and text semantic styles. A v1.0 page (minor=0) is routed to the frozen
 * legacy validation/presentation path; a v1.1 page (minor=1) is routed to the
 * strict path. Descriptor and ops abi_version major/minor must match exactly.
 * Runtime structs (page_ui_row_t, page_ui_service_t, page_host_event_t) require
 * their exact V1_1 struct_size; larger unknown tails are rejected (not read).
 */
#ifndef PAGE_ABI_VERSION_H
#define PAGE_ABI_VERSION_H

#include <stdint.h>

#define PAGE_ABI_MAJOR 1u
#define PAGE_ABI_MINOR 1u

/* Packed as (major << 16) | minor. Kept as a uint32_t in every ABI struct. */
#define PAGE_ABI_VERSION ((uint32_t)((PAGE_ABI_MAJOR << 16) | PAGE_ABI_MINOR))

#define PAGE_ABI_VERSION_MAJOR(v) (((uint32_t)(v) >> 16) & 0xFFFFu)
#define PAGE_ABI_VERSION_MINOR(v) ((uint32_t)(v) & 0xFFFFu)
#define PAGE_ABI_VERSION_MAKE(maj, min) \
    ((uint32_t)((((uint32_t)(maj) & 0xFFFFu) << 16) | ((uint32_t)(min) & 0xFFFFu)))

/* Upper sanity bound for struct_size values received across the ABI. The
 * host still checks each struct against its own known v1 prefix size. */
#define PAGE_ABI_MAX_STRUCT_SIZE 4096u

static inline int page_abi_version_compatible(uint32_t page_version,
                                               uint32_t host_version)
{
    return PAGE_ABI_VERSION_MAJOR(page_version) ==
               PAGE_ABI_VERSION_MAJOR(host_version) &&
           PAGE_ABI_VERSION_MINOR(page_version) <=
               PAGE_ABI_VERSION_MINOR(host_version);
}

#endif /* PAGE_ABI_VERSION_H */
