# OVL22 Modular Bridge (additive, read-only projection of ABI v1.1)

This tree is an independent copy of `src/ovl21-sd-visual/` with a minimal,
additive bridge that projects the accepted page ABI v1.1 (`src/page_abi/`,
byte-identical to the v1.1 handoff package) onto the OVL21 native panel/label
pool.  OVL21's menu model, menu data and menu state machine are untouched.

## Diff against OVL21 (minimal patches)

- `ovl15_bss.h` - carve a third BSS region: `OVL22_BRIDGE_BSS_OFF=458752`,
  `OVL22_BRIDGE_BSS_SIZE=32768`, total BSS 491520 (legacy 393216 + OVL21
  native 65536 + bridge 32768), compile-time static asserts.
- `overlay_widget_fullmenu.h/.c` - purely additive: a `g_bridge_refresh_hook`
  in `.text.ovdata` (so no BSS relocation), `ovw_fullmenu_refresh()` calls it
  first and continues OVL21 rendering when it returns `PASSTHROUGH(-100)`;
  append-only helper functions to set/measure/place/hide labels and panels
  and to reset caches/widgets.  No existing OVL21 code path is modified.
- `ovl15_fullmenu_mod.c` - hook points only: attach at end of `ov_mod_life(1)`,
  detach at start of `ov_mod_life(0)`; suspend/resume notifications next to
  the OVL21 suspend/resume code; `ovl22_bridge_handle_action(act)` before
  `menu_apply` in `ovl15_apply_raw`; `ovl22_bridge_tick()` at top of
  `ovl15_tick`; detach in fail-closed and stock-return paths.  No change to
  `menu_model.c` / menu data / input mapping / state machine.
- The other 33 OVL21 files are byte-identical copies.

## New files

- `ovl22_state.h` - all writable state in `OVL22_BSS` (`ovl22_rt()`), including
  `page_registry_t`, `page_core_t`, `page_render_backend_t`, 7 page slots,
  resource buffer and widget masks.  The runtime base is aligned up to 8 bytes
  at runtime because `__smod_bss` is only 4-byte aligned while the ABI fixed
  arena (`page_arena_alloc`) requires 8-byte alignment.
- `ovl22_bridge.h/.c` - lifecycle (attach/detach/suspend/resume/tick), fail
  closed/unwind, structured log `OVL22 ...` to `/tmp/jiritsu/ovl22_events.log`,
  bounded storage service, SD pack resource provider (a7c2 pack validate +
  lookup `rail.g02.i0476`, 5184 bytes, CRC32 verified), runtime MyMenu patch
  (appends row "模块化页面" only when registry_ok), action routing, host-event
  pump helpers and re-entrancy guards.
- `ovl22_backend.h/.c` - `page_render_backend_t` over OVL21's native
  GEN_Panel/GEN_Label pools (206 panels / 80 labels per present, sequential
  allocation with previous/used bitmaps).  Only the 58 CJK-font label slots
  {0,1,9..64} are used for text; icon-font slots 2..8 and 65..79 are never
  handed to page text.
- `ovl22_pages.c`, `ovl22_page_util.h`, `ovl22_page_host.c` - register 7 pages
  (hub + list + grid + custom list + dialog + adjust + progress) using the
  v1.1 `page_core.c`/`page_registry.c`/`page_*` sources compiled verbatim
  (single TU `#include`, read-only reference).
- `page_mymenu.c` - declarative root page; resource manifest declares the
  5184-byte `rail.g02.i0476` record (SHA-256 f98930ec...).
- `page_demo_list.c` - declarative LIST (8 rows, one disabled).
- `page_demo_grid.c` - declarative GRID 4x3 (12 cells).
- `page_demo_custom_list.c` - strict STANDARD_LIST_GRID (7 submit rows, value
  toggle, CONFIRM on slot 6 deliberately issues an illegal raw ROW probe to
  exercise render fail-closed).
- `page_demo_dialog.c` - strict MODAL_DIALOG (4 option rows, right toggles).
  Non-focused unselected radio is an explicit placeholder (Q12 open).
- `page_demo_adjust.c` - strict ADJUST_FULLSCREEN (8 tick marks, PROGRESS bar,
  value 3; RIGHT +1, LEFT -1, LEFT at 0 -> NOT_HANDLED -> bridge BACK).
- `page_demo_progress.c` - strict PROGRESS_RESULT + HOST_EVENTS, host-driven
  one-shot binding; records `ev:<kind>:v<value>:seq<seq>` via core log service.
  DOWN/RIGHT on this page are interpreted by the host adapter as offline
  progress-event steps (250 -> 620 -> DONE); suspend injects a coalescing
  burst and the core itself drops post-terminal events.

## Q11 / Q12 status (unchanged, open)

- Q11 chevron simultaneity/appearance: backend draws an arrow/chevron
  placeholder only; no official evidence, not claimed visually closed.
- Q12 non-focused unselected radio: explicit placeholder only; no official
  evidence, not claimed visually closed.

## Build

`bash a7c-menu-overlay/build_ovl22.sh mod` (ARMv7 hard-float, `-Os`,
freestanding, PIE, hidden visibility).  Hard gates: no
`R_ARM_(ABS32|RELATIVE|GOT|TARGET1|PLT32|JUMP_SLOT|GLOB_DAT)` in any object
or the final ELF; no `.rel/.rela` sections; BSS 491520; code+BSS < 614400;
RLC1 2 libs / 85 relocs.  Artifacts in `build/ovl22-modular-bridge/`.