/* ovl22_page_host.c - single-TU build of the accepted ABI v1.1 host core.
 *
 * The read-only sources under src/page_abi/host/ are compiled verbatim via
 * inclusion.  Keeping them in one translation unit turns cross-file calls
 * into PC-relative references (no GOT_BREL / BASE_PREL), which is required
 * because the SMOD v2 link discards .got and the zero-relocation gate forbids
 * runtime relocations.  No ABI v1.1 source line is modified.
 */
#include "page_core.c"
#include "page_registry.c"
#include "page_arena.c"
#include "page_resource.c"
#include "page_sha256.c"
#include "page_legacy_v1_0.c"