#!/usr/bin/env bash
# Offline host-only keys truth-table C test for the public fix2 source tree.
# Run from any cwd; CC is an optional environment override (default: cc).
set -euo pipefail
ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"
CC_BIN="${CC:-cc}"
TMPBASE="${TMPDIR:-/tmp}"
WORK="$(mktemp -d "$TMPBASE/ovl24_keys_truth.XXXXXX")"
trap 'rm -rf -- "$WORK"' EXIT

SRC="$ROOT/src"
INC_FIX2="$SRC/ovl24-keys-fix2"
INC_COMMON="$SRC"
TEST="$ROOT/tests/keys_fix2/test_keys_truth_table_host.c"

"$CC_BIN" -O0 -w -I "$INC_FIX2" -I "$INC_COMMON" "$TEST" -o "$WORK/truth_fix2"
echo "=== fix2 positive control ==="
"$WORK/truth_fix2" | tee "$WORK/fix2.out"
grep -q "PASS OVL21 parent context" "$WORK/fix2.out"

# Negative control: ONLY the header's two direction constants are reverted in a
# scratch copy; the same reviewed test must fail, proving it detects the bug.
mkdir -p "$WORK/fix1_header"
python3 - "$INC_FIX2/ovl15_fullmenu.h" "$WORK/fix1_header/ovl15_fullmenu.h" <<'PY'
from pathlib import Path
import sys
s = Path(sys.argv[1]).read_text(encoding="utf-8")
s2 = s.replace("#define OVL15_KEY_LEFT_PRESS     0x15010082u",
               "#define OVL15_KEY_LEFT_PRESS     0x15010072u")
s2 = s2.replace("#define OVL15_KEY_RIGHT_PRESS    0x15010072u",
                "#define OVL15_KEY_RIGHT_PRESS    0x15010082u")
if s2 == s:
    raise SystemExit("negative-control header replacement did not apply")
Path(sys.argv[2]).write_text(s2, encoding="utf-8")
PY
"$CC_BIN" -O0 -w -I "$WORK/fix1_header" -I "$INC_FIX2" -I "$INC_COMMON" "$TEST" -o "$WORK/truth_fix1"
set +e
"$WORK/truth_fix1" > "$WORK/fix1.out" 2>&1
RC=$?
set -e
cat "$WORK/fix1.out"
if [ "$RC" -eq 0 ]; then
    echo "ERROR: fix1 counterexample unexpectedly passed" >&2
    exit 2
fi
echo "NEGATIVE_CONTROL_CAUGHT rc=$RC"
echo "HOST_TRUTH_TEST PASS"
