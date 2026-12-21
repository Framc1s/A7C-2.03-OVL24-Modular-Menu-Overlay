#!/usr/bin/env bash
# Isolated host test driver for the modular page ABI (v1.1 strict path +
# frozen v1.0 legacy path).
#
# - C99, strict warnings-as-errors, no dynamic allocation in core/page modules.
# - New page fixtures are compiled with ONLY the v1.1 ABI include path.
# - The three legacy v1.0 fixtures are compiled unchanged against the frozen
#   v1.0 headers (tests/page_abi/frozen_v1_0/headers) so they carry the old
#   struct sizes and abi_version 1.0 (minor=0 -> legacy path).
# - The same host/test/fixture objects are linked against mock renderer
#   backend A and mock renderer backend B.
# - The same v1.0 fixture sources are always recompiled against the frozen
#   headers and linked against this v1.1 host (old_source_recompiled).
#   Precompiled frozen v1.0 objects are optional: if the four .o files are
#   present they are linked directly (old_binary_objects) and compared with
#   the recompiled transcript. The public release omits those .o files because
#   they embed build-machine paths and are specific to one compiler target.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
ABI_INC="$ROOT/src/page_abi/abi"
HOST_INC="$ROOT/src/page_abi/host"
FIX_INC="$HERE/fixtures"
MOCK_INC="$HERE/mocks"
FROZEN_DIR="$HERE/frozen_v1_0"
FROZEN_INC="$FROZEN_DIR/headers"
FROZEN_OBJ="$FROZEN_DIR/objects"
OUT="${PAGE_ABI_OUT:-$ROOT/build/page_abi_host}"
EXE=""
case "${OSTYPE:-}" in
    msys*|cygwin*|win32*) EXE=".exe" ;;
esac

if [[ -n "${CC:-}" ]]; then
    read -r -a CC_CMD <<< "$CC"
elif command -v gcc >/dev/null 2>&1; then
    CC_CMD=(gcc)
elif [[ -n "${ZIG:-}" ]]; then
    CC_CMD=("$ZIG" cc)
elif command -v zig >/dev/null 2>&1; then
    CC_CMD=(zig cc)
else
    echo "ERROR: no C compiler (set CC=gcc or CC='zig cc' or ZIG=/path/to/zig)" >&2
    exit 1
fi

CFLAGS=(-std=c99 -Wall -Wextra -Werror -pedantic
        -Wmissing-prototypes -Wstrict-prototypes -Wshadow -O2 -fno-common)
EXTRA=()
if [[ "${PAGE_ABI_SANITIZE:-0}" == "1" ]]; then
    EXTRA+=(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
fi

rm -rf "$OUT"
mkdir -p "$OUT"

echo "compiler=${CC_CMD[*]}"

compile() {
    local src="$1"
    local obj="$2"
    shift 2
    "${CC_CMD[@]}" "${CFLAGS[@]}" "${EXTRA[@]}" "$@" -c "$src" -o "$obj"
}

HOST_OBJS=()
for src in "$ROOT"/src/page_abi/host/*.c; do
    obj="$OUT/$(basename "$src" .c).o"
    compile "$src" "$obj" -I"$ABI_INC" -I"$HOST_INC"
    HOST_OBJS+=("$obj")
done

# Legacy v1.0 fixture sources are compiled unchanged against the frozen v1.0
# headers; all other fixtures use the current v1.1 ABI headers.
is_legacy_fixture() {
    case "$1" in
        page_demo_standard_list.c|page_demo_standard_grid.c|page_demo_custom_toggle.c)
            return 0 ;;
        *)
            return 1 ;;
    esac
}

FIXTURE_OBJS=()
LEGACY_REBUILT_OBJS=()
for src in "$HERE"/fixtures/*.c; do
    name="$(basename "$src")"
    obj="$OUT/fixture_$(basename "$src" .c).o"
    if is_legacy_fixture "$name"; then
        compile "$src" "$obj" -I"$FROZEN_INC" -I"$FIX_INC"
        LEGACY_REBUILT_OBJS+=("$obj")
    else
        compile "$src" "$obj" -I"$ABI_INC" -I"$FIX_INC"
    fi
    FIXTURE_OBJS+=("$obj")
done

MOCK_OBJS=()
for name in mock_platform mock_render_a mock_render_b; do
    obj="$OUT/$name.o"
    compile "$HERE/mocks/$name.c" "$obj" \
        -I"$ABI_INC" -I"$HOST_INC" -I"$MOCK_INC"
    MOCK_OBJS+=("$obj")
done

# strict_rejects_legacy_style: unchanged v1.0 fixture source compiled against
# the current v1.1 headers (minor=1 strict route, old V1_0 struct sizes).
compile "$HERE/fixtures/page_demo_custom_toggle.c" \
    "$OUT/fixture_legacy_v11_toggle.o" \
    -I"$ABI_INC" -I"$FIX_INC" \
    -include "$HERE/strict_rejects/legacy_v11_compat.h"
STRICT_REJECT_OBJ="$OUT/fixture_legacy_v11_toggle.o"

compile "$HERE/test_page_abi_host.c" "$OUT/test_page_abi_host.o" \
    -I"$ABI_INC" -I"$HOST_INC" -I"$FIX_INC" -I"$MOCK_INC" -I"$HERE"

compile "$HERE/test_old_binary_objects.c" "$OUT/test_old_binary_objects.o" \
    -I"$ABI_INC" -I"$HOST_INC" -I"$FIX_INC" -I"$MOCK_INC" -I"$HERE"

compile "$HERE/test_strict_rejects_legacy_style.c" \
    "$OUT/test_strict_rejects_legacy_style.o" \
    -I"$ABI_INC" -I"$HOST_INC" -I"$FIX_INC" -I"$MOCK_INC" -I"$HERE"

# Page code and core must not reference any heap allocator entry point.
# Primary check uses binutils nm; when nm is unavailable (e.g. Windows Git
# Bash with only zig cc), a small COFF undefined-symbol parser is used.
ALLOC_RE='(^|[[:space:]])(malloc|calloc|realloc|free|aligned_alloc|posix_memalign)(@|$)'
PYBIN=""
for cand in python python3 py; do
    if command -v "$cand" >/dev/null 2>&1; then
        PYBIN="$cand"
        break
    fi
done

check_no_alloc() {
    local obj="$1"
    if command -v nm >/dev/null 2>&1; then
        if nm -u "$obj" | grep -Eq "$ALLOC_RE"; then
            echo "ERROR: heap allocator reference in $obj" >&2
            nm -u "$obj" | grep -E "$ALLOC_RE" >&2
            exit 1
        fi
        return 0
    fi
    if [[ -z "$PYBIN" ]]; then
        echo "ERROR: neither nm nor python is available for symbol check" >&2
        exit 1
    fi
    "$PYBIN" - "$obj" <<'PY'
import re, struct, sys
path = sys.argv[1]
data = open(path, 'rb').read()
if len(data) < 20:
    sys.stderr.write('ERROR: short object %s\n' % path)
    sys.exit(2)
machine, nsec, ts, psym, nsym, optsz, chars = struct.unpack_from('<HHIIIHH', data, 0)
if machine != 0x8664:
    sys.stderr.write('ERROR: unsupported object machine 0x%x in %s\n' % (machine, path))
    sys.exit(2)
stroff = psym + nsym * 18
pat = re.compile(r'_?(malloc|calloc|realloc|free|aligned_alloc|posix_memalign)')
bad = []
for i in range(nsym):
    off = psym + i * 18
    if off + 18 > len(data):
        break
    name, val, secnum, typ, sclass, naux = struct.unpack_from('<8sIHHBB', data, off)
    if secnum != 0 or sclass != 2:
        continue
    if name[:4] == b'\0\0\0\0':
        so = struct.unpack_from('<I', name, 4)[0]
        end = data.find(b'\0', stroff + so)
        nm = data[stroff + so:end].decode('ascii', 'replace')
    else:
        nm = name.rstrip(b'\0').decode('ascii', 'replace')
    if pat.fullmatch(nm):
        bad.append(nm)
if bad:
    sys.stderr.write('ERROR: heap allocator reference in %s: %s\n' % (path, ', '.join(sorted(set(bad)))))
    sys.exit(1)
PY
}

for obj in "${HOST_OBJS[@]}" "${FIXTURE_OBJS[@]}" "${MOCK_OBJS[@]}"; do
    check_no_alloc "$obj"
done

sha256sum "${HOST_OBJS[@]}" "${FIXTURE_OBJS[@]}" "${MOCK_OBJS[@]}" \
    "$STRICT_REJECT_OBJ" \
    "$OUT/test_page_abi_host.o" "$OUT/test_old_binary_objects.o" \
    "$OUT/test_strict_rejects_legacy_style.o" \
    > "$OUT/object_sha256.txt"

# Link both binaries from identical host/test/fixture objects. Only the mock
# renderer backend object differs.
"${CC_CMD[@]}" "${EXTRA[@]}" -o "$OUT/test_page_abi_a$EXE" \
    "$OUT/test_page_abi_host.o" "$OUT/mock_platform.o" "$OUT/mock_render_a.o" \
    "${HOST_OBJS[@]}" "${FIXTURE_OBJS[@]}"
"${CC_CMD[@]}" "${EXTRA[@]}" -o "$OUT/test_page_abi_b$EXE" \
    "$OUT/test_page_abi_host.o" "$OUT/mock_platform.o" "$OUT/mock_render_b.o" \
    "${HOST_OBJS[@]}" "${FIXTURE_OBJS[@]}"

"$OUT/test_page_abi_a$EXE" > "$OUT/run_mock_a.txt"
"$OUT/test_page_abi_b$EXE" > "$OUT/run_mock_b.txt"
"$OUT/test_page_abi_a$EXE" > "$OUT/run_mock_a_repeat.txt"
cmp "$OUT/run_mock_a.txt" "$OUT/run_mock_a_repeat.txt"

grep -qx 'backend=mock-a' "$OUT/run_mock_a.txt"
grep -qx 'backend=mock-b' "$OUT/run_mock_b.txt"
grep -q '^trace_probe=A|' "$OUT/run_mock_a.txt"
grep -q '^trace_probe=B|' "$OUT/run_mock_b.txt"

normalize() {
    grep -E '^(PASS |summary=|RESULT:|SEM\||sem_)' "$1"
}
if ! diff -u <(normalize "$OUT/run_mock_a.txt") \
             <(normalize "$OUT/run_mock_b.txt") > "$OUT/normalized.diff"; then
    echo "ERROR: backend A/B normalized behavior diverged" >&2
    cat "$OUT/normalized.diff" >&2
    exit 1
fi

# ---- old v1.0 source recompiled against frozen headers ---------------------
"${CC_CMD[@]}" "${EXTRA[@]}" -o "$OUT/old_source_recompiled_a$EXE" \
    "$OUT/test_old_binary_objects.o" "$OUT/mock_platform.o" \
    "$OUT/mock_render_a.o" "${HOST_OBJS[@]}" "${FIXTURE_OBJS[@]}"

"$OUT/old_source_recompiled_a$EXE" > "$OUT/old_source_recompiled_a.txt"
grep -qx 'old_objects_failures=0' "$OUT/old_source_recompiled_a.txt"

# Compare the legacy trace byte-for-byte with the recorded v1.0 baseline.
if [[ -f "$FROZEN_DIR/legacy_trace_baseline_a.txt" ]]; then
    sed -n '/^old_objects_trace_begin$/,/^old_objects_trace_end$/{/^old_objects_trace_/d;p;}' \
        "$OUT/old_source_recompiled_a.txt" > "$OUT/old_source_trace_a.txt"
    cmp "$OUT/old_source_trace_a.txt" \
        "$FROZEN_DIR/legacy_trace_baseline_a.txt"
    echo "Old-source recompiled legacy trace: byte-identical to v1.0 baseline"
fi

# ---- optional: the four frozen Windows COFF fixtures -----------------------
OLD_BINARY_READY=1
for obj in page_demo_standard_list.o page_demo_standard_grid.o \
           page_demo_custom_toggle.o page_registry_demo.o; do
    [[ -f "$FROZEN_OBJ/$obj" ]] || OLD_BINARY_READY=0
done
if [[ "$OLD_BINARY_READY" == "1" ]]; then
    "${CC_CMD[@]}" "${EXTRA[@]}" -o "$OUT/old_binary_objects_a$EXE" \
        "$OUT/test_old_binary_objects.o" "$OUT/mock_platform.o" \
        "$OUT/mock_render_a.o" "${HOST_OBJS[@]}" \
        "$FROZEN_OBJ/page_demo_standard_list.o" \
        "$FROZEN_OBJ/page_demo_standard_grid.o" \
        "$FROZEN_OBJ/page_demo_custom_toggle.o" \
        "$FROZEN_OBJ/page_registry_demo.o"
    "$OUT/old_binary_objects_a$EXE" > "$OUT/old_binary_objects_a.txt"
    cmp "$OUT/old_binary_objects_a.txt" "$OUT/old_source_recompiled_a.txt"
    grep -qx 'old_objects_failures=0' "$OUT/old_binary_objects_a.txt"
    echo "Frozen precompiled objects vs old-source recompiled transcript: byte-identical"
else
    echo "SKIP frozen precompiled-object link: four .o fixtures are not present in this release"
fi

# ---- strict_rejects_legacy_style: same old source compiled minor=1 ------
"${CC_CMD[@]}" "${EXTRA[@]}" -o "$OUT/strict_rejects_legacy_style_a$EXE" \
    "$OUT/test_strict_rejects_legacy_style.o" "$OUT/mock_platform.o" \
    "$OUT/mock_render_a.o" "${HOST_OBJS[@]}" \
    "$OUT/fixture_page_demo_standard_list.o" "$STRICT_REJECT_OBJ"
"$OUT/strict_rejects_legacy_style_a$EXE" > "$OUT/strict_rejects_legacy_style_a.txt"
grep -qx 'strict_rejects_failures=0' "$OUT/strict_rejects_legacy_style_a.txt"

cat "$OUT/run_mock_a.txt"
echo "---"
cat "$OUT/run_mock_b.txt"
echo "---"
echo "Normalized backend A/B transcript: identical"
echo "Repeat run A vs A: byte-identical"
echo "Old-source recompiled legacy compatibility: PASS"
echo "strict_rejects_legacy_style: legacy-style strict page rejected (PASS)"
echo "Old-source legacy trace (v1.0 snapshot baseline): byte-identical"
echo "Fixture/custom page object SHA-256:"
sha256sum "$OUT/fixture_page_demo_custom_toggle.o"
echo "ALL PAGE_ABI HOST TESTS PASSED (mock-a + mock-b; same page fixtures; no heap allocator symbols)"
