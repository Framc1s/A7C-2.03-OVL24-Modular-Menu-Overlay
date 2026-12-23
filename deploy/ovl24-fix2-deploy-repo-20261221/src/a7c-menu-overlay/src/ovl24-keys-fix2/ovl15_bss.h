/* ovl15_bss.h - fixed carve-out of the SMOD v2 --bss region.
 *
 * Inherited OVL15/OVL20 layout (unchanged):
 *   [8 .. 72)           menu state (64 B)
 *   [72 .. 360520)      OVL20 widget pool (360,448 B: 206 GEN_Panel + 80 GEN_Label)
 *   [360520 .. 368712)  OVL15 full-menu runtime (8,192 B)
 * OVL21 adds one independent 64 KiB native image backend carve-out at the
 * legacy 393,216 B boundary; total BSS reservation is 458,752 B.  The mod's
 * code+BSS budget gate remains strict code+BSS < 614,400 B.
 */
#ifndef OVL15_BSS_H
#define OVL15_BSS_H

#include <stdint.h>
#include <stddef.h>

#define OVL15_BSS_LEGACY_TOTAL 393216u
#define OVL15_BSS_MENU_OFF     8u
#define OVL15_BSS_MENU_SIZE    64u
#define OVL15_BSS_WIDGET_OFF   72u
#define OVL15_BSS_WIDGET_SIZE  360448u
#define OVL15_BSS_MOD_OFF      360520u
#define OVL15_BSS_MOD_SIZE     8192u

/* OVL21 native stock-composite image / SD resource backend (64 KiB cap). */
#define OVL21_NATIVE_BSS_OFF   OVL15_BSS_LEGACY_TOTAL
#define OVL21_NATIVE_BSS_SIZE  65536u
/* OVL22 modular page bridge (ABI v1.1 host core, registry, fixed arena,
 * per-page descriptors/ops, pack-record resource scratch). 32 KiB cap. */
#define OVL22_BRIDGE_BSS_OFF   (OVL21_NATIVE_BSS_OFF + OVL21_NATIVE_BSS_SIZE)
#define OVL22_BRIDGE_BSS_SIZE  32768u
#define OVL15_BSS_TOTAL        (OVL22_BRIDGE_BSS_OFF + OVL22_BRIDGE_BSS_SIZE)

_Static_assert(OVL15_BSS_MENU_OFF + OVL15_BSS_MENU_SIZE <= OVL15_BSS_WIDGET_OFF,
               "menu BSS overlap");
_Static_assert(OVL15_BSS_WIDGET_OFF + OVL15_BSS_WIDGET_SIZE <= OVL15_BSS_MOD_OFF,
               "widget BSS overlap");
_Static_assert((OVL15_BSS_MOD_OFF & 7u) == 0u, "widget BSS tail alignment");
_Static_assert(OVL15_BSS_MOD_OFF + OVL15_BSS_MOD_SIZE <= OVL15_BSS_LEGACY_TOTAL,
               "legacy BSS image too small");
_Static_assert((OVL21_NATIVE_BSS_OFF & 7u) == 0u, "native BSS alignment");
_Static_assert((OVL22_BRIDGE_BSS_OFF & 7u) == 0u, "OVL22 bridge BSS alignment");
_Static_assert(OVL22_BRIDGE_BSS_OFF + OVL22_BRIDGE_BSS_SIZE == OVL15_BSS_TOTAL,
               "OVL22 bridge BSS carve-out mismatch");

#if defined(OVL15_HOST_TEST) || defined(OVL15_CORE_HOST_TEST)
extern unsigned char g_ovl15_host_bss_storage[OVL15_BSS_TOTAL];
extern unsigned char *g_ovl15_host_bss;
#define OVL15_BSS_PTR(off) (g_ovl15_host_bss + (size_t)(off))
#else
extern uint8_t __smod_bss[] __attribute__((visibility("hidden")));
#define OVL15_BSS_PTR(off) ((unsigned char *)__smod_bss + (size_t)(off))
#endif

#endif /* OVL15_BSS_H */