# OVL21 SDVisual — independent merge candidate (source notes)

This directory is a new, additive source tree. It does **not** modify OVL18, OVL19
or OVL20 sources, mods, fonts, reports or evidence; those inputs were used
read-only. OVL21 combines three independently accepted pieces into one SMOD:

1. the OVL20 clean glyph rail and fullmenu/ticker/interaction state machine as
   the single UI lifecycle owner;
2. the OVL18 verified stock-composite image backend `a7c2_ui.pack`
   (16 records, `54x48 RGBA4444 LE`, six transparent right padding columns,
   5184 B per record, 84032 B total) drawn through the stock
   `PAS_FooterGuide` / `GEN_Icon` / `ImageData` resource-manager widgets;
3. the OVL18 corrected lifecycle semantics: MENU-only resume with the stock
   state gate, suspended UP passed through natively, and no swallowed UP.

## Baselines (read-only, unchanged)

| Item | Size | SHA-256 |
|---|---:|---|
| OVL18 mod `MenuOverlay_ovl18_stock_composite.mod` | — | `07b7e98c6f8948c2e29fd47a37c334246f6f794041b276fb8c8ea0a79675fbed` |
| OVL19 mod `MenuOverlay_ovl19.mod` | — | `c9cff32047ae200f9a0be3f455ff8f918de2d626b3aa3d816ab30750ea2085a4` |
| OVL20 mod `MenuOverlay_ovl20_rail_clean.mod` | 42912 B | `2520492c0bf1937b2af5d565378328336354890d12dd06f05358ae2263c00af1` |
| OVL18 `a7c2_ui.pack` | 84032 B | `55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc` |
| OVL20 custom `A7C2MenuIcons.ttf` | 20048 B | `0dac3e4194e22360404de469265339406291bd54217b28543ba9687c12dd1173` |
| OVL18 observer source `ui-observe-ovl18.c` | 63060 B | `d8df3649f9702b2a7eb14c6f9f79db68f9297a9239aebd00f570c4188a87ac1f` |

The observer is copied verbatim into `qemu-native-bridge/ovl21/src/`; only the
TTF slots and pack variant are changed while assembling OVL21 initramfs trees.
The custom TTF has 2/2 runtime font-sha verifications and the fontlist/.ltt files
are left unchanged.

## Architecture of the merge

* **Fullmenu layer / ticker** are the OVL20 implementation. OVL20 remains the
  single callback and state machine; there is no second EventQueue hook, no
  separate ticker, no UP resume path and no second composite pump.
* **Native backend** (`ovl21_native.c`) owns a dedicated transparent stock layer
  (clear=0), created once, activated once, and kept active (empty after OFF,
  matching the OVL18 vpool-safe route). Eight `PAS_FooterGuide` composites and
  sixteen `ImageData` objects are created on ON, attached at the eight real rail
  cells `(x=0..47, y=43+48*slot)`. ON preloads all 16 images into the small
  OVL18-style cache (capacity 8; observed 16 lookups, 8 evictions, 8 valid).
  `ovw_fullmenu_raise()` moves the menu layer last and then calls
  `ovl21_native_raise()` so the native rail stays above the menu.
* **Category mapping** (OVL20 category -> pack record `{selected,normal}`):
  `C0 MyMenu {6,7}`, `C1 Main {4,5}`, `C2 Shooting {14,15}`,
  `C3 Exposure {0,1}`, `C4 AF/MF {2,3}`, `C5 Playback {10,11}`,
  `C6 Network {8,9}`, `C7 Setup {12,13}`. The eight real rail images use the
  opaque official-derived pack record; the glyph rail is hidden in the same
  refresh pass while native mode is active.
* **Suspend / resume**: PLAY and S1 suspend hide the native leaves
  (`Widget::setMode(3)`) and deactivate the OVL20 fullmenu layer; stock remains
  clean. Resume is armed only by MENU while suspended, requires `mx != 0`
  (stock menu open) and a 180 ms settle target, then re-activates the menu
  layer, resumes native leaves, syncs the category and raises.
* **Suspended UP**: the OVL15 hook explicitly detects UP press and release in
  suspended mode **before** the swallow table and calls the original handler;
  it never sets `want_resume`, never swallows UP, and increments pass/release
  counters logged as `UP_PASS` / `UP_RELEASE_PASS`. MENU/OFF after UP behave
  normally; MENU resumes and the synthetic return row toggles OFF.
* **OFF**: destroys all 8 composites and 16 ImageData objects, closes the file
  and pack, resets the cache (`cache_valid=0`), and leaves only the empty
  native layer active. Pack/fd/cache/object counts are balanced and logged.

## Native-first with preserved glyph fallback (the one deliberate adaptation vs OVL18)

The standalone OVL18 probe fell back to stock on resource failure. In the
integrated OVL21 product, OVL20's accepted clean glyph rail is already in the
same mod, so it is used as an atomic, fail-closed fallback renderer. On any
native open/IO/size/SHA256/format/index/stock-API failure the backend:

1. destroys any partially created composites/images and closes fd/pack;
2. clears cache and native active/visible state;
3. logs `OVL21 NATIVE_FAIL_CLOSED code=<c> ... comp_creates=0 img_creates=0
   opens=... closes=... fallback=1`;
4. returns the failure code to `ov_mod_life(1)`, which keeps the OVL20 glyph
   rail visible and logs `RAIL_FALLBACK` + `ON_OK native_mode=0`.

Failure codes: `1001` open/IO error, `1010` size != 84032, `1011` SHA-256
mismatch/read error, `1020/1021` pack open/index validation, `1100+` stock layer
creation error, `1120+` composite creation error, `1130+` image creation/fill
error. Whole fullmenu failure still fails closed to stock as in OVL20.

## Deliberate corrections vs OVL20/OVL18

* `ovl15_now_ms()` uses the verified ARM EABI `gettimeofday` syscall **78**
  with a zeroed/validated `struct timeval` (OVL20/OVL15 used syscall 169).
* MENU-only resume with stock `mx != 0` gate and 180 ms settle; UP in suspended
  PLAY/S1 passes through and never arms resume.
* The old OVL18 defect (suspended UP setting `want_resume` and being swallowed)
  is removed and is covered by dedicated five-round PLAY and S1 injection runs.
* For acceptance evidence, PLAY's clean stock playback is proven by the QMP
  physical display buffer (`nonzero_words == 0`, uniform black AP-only stock),
  never by a transition frame. S1's clean stock main must byte-match the
  same-boot factory main frame.

## Memory / build facts

* Code `56812 B` (code FNV `7748ba5f`); whole mod `57336 B`, SHA-256
  `a98f858b1dacd640184df640936b6c78c81e9ce50a76b022aff5116646d5f12c`.
* BSS `458752 B` = legacy OVL20 BSS `393216 B` + new native carve-out
  `65536 B`. Code+BSS `515564 B` of `614400 B` budget (`98836 B` headroom).
* Native runtime `sizeof = 43712 B` (`g_ovl21_native_rt_bytes` = `0x0000aac0`);
  headroom in the 64 KiB carve-out `21816 B` after 8 B alignment slack.
* RLC1: 2 libraries, 85 relocations (OVL20 base 37 + 48 native API words);
  no bad relocations and no relocation sections.

## Files added/changed relative to the OVL20 source copy

Added: `a7c2_pack.c/.h`, `ovl18_file.c/.h`, `ovl18_sha256.c/.h`, `string.h`,
`ovl18_api.h/.S` (48-word table, no second EventQueue hook), `ovl21_native.h/.c`,
`README_OVL21.md`.

Patched: `ovl15_bss.h` (native carve-out constants), `overlay_widget_fullmenu.h/.c`
(native-rail flag + hide/raise integration), `ovl15_fullmenu_mod.c` (ON/OFF/hide/
resume/category sync, UP pass-through counters, corrected now syscall),
`menu_grid_data.c` regenerated identically from the OVL20 grid data, and
`mod_support.c` (`memcmp`/`strncmp` added for the native backend).

## Reproduction

Run from `a7c-menu-overlay/` inside the Linux build environment (WSL):

```
bash build_ovl21.sh                         # -> build/ovl21-sd-visual/
bash qemu-native-bridge/ovl21/build_initramfs.sh   # ok variant default
cd qemu-native-bridge/ovl21
bash run_scenario_ovl21.sh native_rail_ok rail_diag ok 3.5 0.4 0.35 20
```

The bridge accepts `OVL21_PACK_VARIANT=ok|missing|truncated|badsha|badsize|dir`
for fresh fail-closed initramfs variants. All evidence and the acceptance report
are produced by independent new QEMU sessions; see
`evidence/ovl21-sd-visual-qemu-20261220/` and
`verify/ovl21-sd-visual-qemu-20261220.md`.
