#!/usr/bin/env bash
# build_ovl24_keys_fix2.sh - OVL24 fix2 source rebuild (independent builder).
# Fix2 corrects the shared event->ACT mapper (physical RIGHT=0x72, LEFT=0x82)
# and restores canonical bridge/gateway mappings. The source tree next to this
# script is complete. External ARM tools are supplied by environment:
#   ARM_GCC  path to arm-linux-gcc or an equivalent cross compiler, required
#   ARM_LD / ARM_NM / ARM_OBJDUMP / ARM_READELF  optional sibling overrides
#   OVL24_BUILD_OUT  optional output directory (default: <repo>/build/fix2-mod)
# A successful rebuild must reproduce 104760 B and SHA-256 2210e24a...c189b6.
set -euo pipefail
ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"
MLV2="$ROOT/work/sony-a7c-lut-and-menu/fw202_src/mlv2"
PACK="$MLV2/pack_smod.py"
MODLD="$MLV2/mod_v2.ld"
REFLOC="$MLV2/reference_layout_a7c203.txt"
OUT="${OVL24_BUILD_OUT:-$ROOT/../../build/fix2-mod}"
FORK="$ROOT/src/ovl24-keys-fix2"
ABI="$ROOT/src/page_abi"
TOOLS="$ROOT/tools/ovl24"
TARGET="${1:-mod}"
TC="${ARM_GCC:-}"
[ -n "$TC" ] || { echo "ERROR: set ARM_GCC to the reviewed ARM cross compiler" >&2; exit 2; }
TCDIR="$(cd -- "$(dirname -- "$TC")" && pwd)"
TCNAME="$(basename -- "$TC")"
TCPREFIX="${TCNAME%gcc}"
TCLD="${ARM_LD:-$TCDIR/${TCPREFIX}ld}"
NM="${ARM_NM:-$TCDIR/${TCPREFIX}nm}"
OBJDUMP="${ARM_OBJDUMP:-$TCDIR/${TCPREFIX}objdump}"
READELF="${ARM_READELF:-$TCDIR/${TCPREFIX}readelf}"
BSS="${OVL24_BSS:-491520}"
fail() { echo "ERROR: $*" >&2; exit 1; }
need() { [ -e "$1" ] || fail "missing required input: $1"; }

build_mod() {
    echo "== OVL24 fix2 parent context SMOD v2 mod build (BSS=$BSS) =="
    for tool in "$TC" "$TCLD" "$NM" "$OBJDUMP" "$READELF"; do
        [ -x "$tool" ] || fail "missing or non-executable ARM tool: $tool"
    done
    for f in "$ABI/abi/page_abi.h" "$ABI/host/page_core.c" "$ABI/host/page_registry.c"; do need "$f"; done
    mkdir -p "$OUT"
    local CFLAGS="-mthumb -mcpu=cortex-a5 -mfpu=vfpv3-d16 -mfloat-abi=softfp -Os"
    CFLAGS="$CFLAGS -ffreestanding -fno-builtin -nostdlib -nostartfiles"
    CFLAGS="$CFLAGS -fno-stack-protector -fomit-frame-pointer -fpie -fvisibility=hidden -fno-semantic-interposition"
    CFLAGS="$CFLAGS -DOV_MOD_BUILD -DOVL15_FULLMENU -DOVL21_FULLMENU -DOVL5A_PRESENT_ONLY ${OVL24_EXTRA_CFLAGS:-}"
    CFLAGS="$CFLAGS -I$ROOT/src -I$FORK -I$ABI -I$ABI/abi -I$ABI/host -I$ROOT/build/include"
    local AFLAGS="-mthumb -mcpu=cortex-a5 -mfpu=vfpv3-d16 -mfloat-abi=softfp"
    # inherited OVL21 visual/full-menu objects (OVL22 copy, menu_model.c and
    # menu_image_data.c byte-identical to the OVL21 baseline)
    "$TC" $CFLAGS -c "$FORK/ovl15i_row_icons.c" -o "$OUT/ovl15i_row_icons.o"
    "$TC" $CFLAGS -c "$FORK/menu_image_data.c" -o "$OUT/menu_image_data.o"
    "$TC" $CFLAGS -c "$FORK/menu_data_fullmenu.c" -o "$OUT/menu_data_bind.o"
    "$TC" $CFLAGS -c "$FORK/menu_grid_data.c" -o "$OUT/menu_grid_data.o"
    "$TC" $CFLAGS -c "$FORK/overlay_widget_fullmenu.c" -o "$OUT/overlay_widget_fullmenu.o"
    "$TC" $CFLAGS -c "$FORK/ovl15_fullmenu_mod.c" -o "$OUT/ovl24_fullmenu_mod.o"
    "$TC" $CFLAGS -c "$FORK/menu_model.c" -o "$OUT/menu_model.o"
    "$TC" $CFLAGS -c "$FORK/ovl5_trace.c" -o "$OUT/ovl5_trace.o"
    "$TC" $CFLAGS -c "$FORK/a7c2_pack.c" -o "$OUT/a7c2_pack.o"
    "$TC" $CFLAGS -c "$FORK/ovl18_file.c" -o "$OUT/ovl18_file.o"
    "$TC" $CFLAGS -c "$FORK/ovl18_sha256.c" -o "$OUT/ovl18_sha256.o"
    "$TC" $CFLAGS -c "$FORK/ovl21_native.c" -o "$OUT/ovl21_native.o"
    "$TC" $CFLAGS -c "$FORK/mod_support.c" -o "$OUT/mod_support.o"
    # OVL22 modular bridge + ABI v1.1 host core (single-TU read-only inclusion)
    "$TC" $CFLAGS -c "$FORK/ovl22_page_host.c" -o "$OUT/ovl22_page_host.o"
    "$TC" $CFLAGS -c "$FORK/ovl22_bridge.c" -o "$OUT/ovl22_bridge.o"
    "$TC" $CFLAGS -c "$FORK/ovl22_backend.c" -o "$OUT/ovl22_backend.o"
    "$TC" $CFLAGS -c "$FORK/ovl22_pages.c" -o "$OUT/ovl22_pages.o"
    "$TC" $CFLAGS -c "$FORK/page_mymenu.c" -o "$OUT/page_mymenu.o"
    "$TC" $CFLAGS -c "$FORK/page_demo_list.c" -o "$OUT/page_demo_list.o"
    "$TC" $CFLAGS -c "$FORK/page_demo_grid.c" -o "$OUT/page_demo_grid.o"
    "$TC" $CFLAGS -c "$FORK/page_demo_custom_list.c" -o "$OUT/page_demo_custom_list.o"
    "$TC" $CFLAGS -c "$FORK/page_demo_dialog.c" -o "$OUT/page_demo_dialog.o"
    "$TC" $CFLAGS -c "$FORK/page_demo_adjust.c" -o "$OUT/page_demo_adjust.o"
    "$TC" $CFLAGS -c "$FORK/page_demo_progress.c" -o "$OUT/page_demo_progress.o"
    "$TCLD" -r "$OUT/menu_image_data.o" "$OUT/menu_data_bind.o" -o "$OUT/menu_data.o"
    "$TC" $AFLAGS -c src/overlay5a_api.S -o "$OUT/overlay5a_api.o"
    "$TC" $AFLAGS -c "$FORK/overlay13_api.S" -o "$OUT/overlay13_api.o"
    "$TC" $AFLAGS -c "$FORK/overlay13_widget_api.S" -o "$OUT/overlay13_widget_api.o"
    "$TC" $AFLAGS -c "$FORK/ovl18_api.S" -o "$OUT/ovl18_api.o"
    "$TC" $AFLAGS -c "$FORK/ovl24_text_api.S" -o "$OUT/ovl24_text_api.o"
    "$TCLD" --build-id=none -T "$MODLD" \
        "$OUT/ovl24_fullmenu_mod.o" "$OUT/menu_model.o" "$OUT/menu_data.o" \
        "$OUT/menu_grid_data.o" "$OUT/overlay_widget_fullmenu.o" "$OUT/ovl15i_row_icons.o" "$OUT/ovl5_trace.o" \
        "$OUT/a7c2_pack.o" "$OUT/ovl18_file.o" "$OUT/ovl18_sha256.o" "$OUT/ovl21_native.o" "$OUT/mod_support.o" \
        "$OUT/overlay5a_api.o" "$OUT/overlay13_api.o" "$OUT/overlay13_widget_api.o" "$OUT/ovl18_api.o" "$OUT/ovl24_text_api.o" \
        "$OUT/ovl22_page_host.o" "$OUT/ovl22_bridge.o" "$OUT/ovl22_backend.o" "$OUT/ovl22_pages.o" \
        "$OUT/page_mymenu.o" "$OUT/page_demo_list.o" "$OUT/page_demo_grid.o" \
        "$OUT/page_demo_custom_list.o" "$OUT/page_demo_dialog.o" "$OUT/page_demo_adjust.o" "$OUT/page_demo_progress.o" \
        -o "$OUT/menu_overlay_ovl24_parent_context.elf"
    local BAD='R_ARM_(ABS32|RELATIVE|GOT|TARGET1|PLT32|JUMP_SLOT|GLOB_DAT)'
    for obj in menu_grid_data menu_data menu_model overlay_widget_fullmenu ovl24_fullmenu_mod ovl15i_row_icons ovl5_trace a7c2_pack ovl18_file ovl18_sha256 ovl21_native mod_support overlay5a_api overlay13_api overlay13_widget_api ovl18_api ovl24_text_api ovl22_page_host ovl22_bridge ovl22_backend ovl22_pages page_mymenu page_demo_list page_demo_grid page_demo_custom_list page_demo_dialog page_demo_adjust page_demo_progress; do
        local O="$OUT/$obj.o"
        [ -f "$O" ] || fail "missing object $O"
        if "$READELF" -rW "$O" | grep -E "$BAD" > "$O.bad-relocs.txt"; then
            cat "$O.bad-relocs.txt" >&2; fail "$obj.o contains prohibited relocations"
        fi
        : > "$O.bad-relocs.txt"
    done
    echo "all objects prohibited relocs=0 (hard gate PASS; includes ABS32/RELATIVE/GOT)"
    "$READELF" -rW "$OUT/menu_overlay_ovl24_parent_context.elf" > "$OUT/elf_relocs.txt"
    if grep -E "$BAD" "$OUT/elf_relocs.txt" > "$OUT/elf.bad-relocs.txt"; then
        cat "$OUT/elf.bad-relocs.txt" >&2; fail "final ELF contains prohibited relocations"
    fi
    : > "$OUT/elf.bad-relocs.txt"
    if "$READELF" -SW "$OUT/menu_overlay_ovl24_parent_context.elf" | grep -E '\.rel(a)?\.' > "$OUT/elf.reloc-sections.txt"; then
        cat "$OUT/elf.reloc-sections.txt" >&2; fail "final ELF contains relocation sections"
    fi
    : > "$OUT/elf.reloc-sections.txt"
    echo "final ELF no prohibited relocations and no relocation sections (hard gate PASS)"
    python3 "$TOOLS/layout_budget.py" "$OUT/menu_overlay_ovl24_parent_context.elf" "$OUT/ovl24_entry.sha256" "$BSS" || fail "layout/BSS budget"
    python3 "$TOOLS/ovl24_layout_from_elf.py" "$NM" "$OUT/menu_overlay_ovl24_parent_context.elf" "$OUT/ovl24_layout.h"
    python3 "$PACK" --elf "$OUT/menu_overlay_ovl24_parent_context.elf" \
        --name "A7CII OVL24 Parent Context" \
        --on ov_mod_life --off ov_mod_life --bss "$BSS" \
        --hook "0x0659ffd6:90b583b000af04467960:ovl15_evq_push_trampoline" \
        --reloc-layout "$REFLOC" \
        --no-reloc 0x06050104 \
        --data-symbol g_menu_image \
        --data-symbol g_ovl15_grid_tiles --data-symbol g_ovl15_grid_descs \
        --data-symbol g_ovl15_bot_rects \
        --data-symbol g_keys --data-symbol g_pack_sha256 --data-symbol g_k \
        --data-symbol g_ovl21_native_rt_bytes \
        --data-symbol g_page_sha256_k \
        --out "$OUT/MenuOverlay_ovl24_parent_context.mod" | tee "$OUT/pack_smod_ovl24.json"
    "$OBJDUMP" -d "$OUT/menu_overlay_ovl24_parent_context.elf" > "$OUT/arm_disasm_full_ovl24.txt"
    "$READELF" -sW "$OUT/menu_overlay_ovl24_parent_context.elf" > "$OUT/elf_symbols.txt"
    if [ -f "$TOOLS/verify_ovl24_mod.py" ]; then
        python3 "$TOOLS/verify_ovl24_mod.py" --mod "$OUT/MenuOverlay_ovl24_parent_context.mod" --layout "$OUT/ovl24_layout.h" --bss "$BSS" | tee "$OUT/mod_audit.json"
    fi
}

case "$TARGET" in
    mod) build_mod ;;
    *) echo "usage: bash build_ovl24_keys_fix2.sh [mod]" >&2; exit 2 ;;
esac
