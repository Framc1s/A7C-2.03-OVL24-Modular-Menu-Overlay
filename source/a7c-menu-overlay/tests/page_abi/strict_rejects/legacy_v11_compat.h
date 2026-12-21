/* legacy_v11_compat.h - compile helper for the strict_rejects counterexample.
 *
 * Included with -include before an unchanged v1.0 fixture source so that the
 * old source compiles against the current v1.1 ABI headers. PAGE_ABI_VERSION
 * becomes 0x00010001 (major 1 / minor 1 -> strict path), while the legacy
 * v1.0 struct sizes keep the descriptor/ops prefixes (minor-1 page with the
 * old V1_0 layout sizes).
 */
#ifndef PAGE_ABI_LEGACY_V11_COMPAT_H
#define PAGE_ABI_LEGACY_V11_COMPAT_H
#include "page_abi.h"
#define PAGE_ABI_OPS_SIZE_V1 PAGE_ABI_OPS_SIZE_V1_0
#define PAGE_ABI_DESCRIPTOR_SIZE_V1 PAGE_ABI_DESCRIPTOR_SIZE_V1_0
#endif /* PAGE_ABI_LEGACY_V11_COMPAT_H */
