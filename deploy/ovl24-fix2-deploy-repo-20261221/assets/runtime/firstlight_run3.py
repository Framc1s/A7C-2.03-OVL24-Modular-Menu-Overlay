#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Portable helper subset for the OVL24-fix2 runner (no USB/driver access here).

The fix1 runner imported its sibling historical ``firstlight_run3.py`` module
for a handful of pure constants/parsers.  That original file hard-codes host
paths and executes setup at import, so this handoff carries only the helper
surface actually consumed by ``scripts/firstlight_ovl24_fix2.py``.  Function
bodies for set_transport/probe_cmd/parse_install/install_verdict are copied
from the reviewed run3 helper; the fix2 runner overwrites the live hook/cave
expectations from the pinned fix2 req before any camera action.
"""
from __future__ import annotations

import os
import re


def _runtime_path(name: str) -> str:
    return os.path.join(os.path.dirname(os.path.abspath(__file__)), name)


GUARD_LOCAL = _runtime_path("mlv2_guard_compact.elf")
GUARD_SIZE = 13436
GUARD_SHA256 = "b471c99624910def3f0d315a8a6e2381e987a433774e28de8fb784c228666cc5"
OLD_GUARD_SHA16 = "948074f6ce6675ed"
PIN_BUNDLE_SHA = "b0154d00705f2519890c3b5510875621f55edd3713823389d24164665eaa82a9"

REGIONS = {
    "sr":        (4, 95060720, 4),    # 16B @ 0x16AA0BC0 set_root
    "rf":        (4, 95060990, 4),    # 16B @ 0x16AA0FF8 refresh
    "oi":        (4, 95061359, 3),    # 12B @ 0x16AA15BC open_item
    "rect1":     (4, 95584536, 2),    #  8B @ 0x16CA0460
    "rect2":     (4, 95584568, 2),    #  8B @ 0x16CA04E0
    "cave_head": (4, 16792064, 8),    # 32B @ 0x0400E800
    "cave_tail": (4, 16792330, 8),    # 32B @ 0x0400EC28
}
FULL_ORDER = ["cave_head", "cave_tail", "rect1", "rect2", "sr", "rf", "oi"]

# rect1/rect2 are inert two-rectangle visual pins unchanged from fix1.  The
# other entries are intentionally filled/overwritten by the fix2 runner from
# its pinned req before the camera flow.  They are not acceptance values.
EXPECT = {
    "sr": "",
    "rf": "",
    "oi": "",
    "rect1": "150200005b004200",
    "rect2": "150200005b004200",
    "cave_head": "",
    "cave_tail": "",
}

SENSER = None
EV = None
CAMFILES = None
log = None


def ev(*_args, **_kwargs):
    """No-op compatibility shim; the fix2 runner owns all event logging."""
    return None


def set_transport(mode: str) -> None:
    """Match the reviewed run3 transport preference; no install retry here."""
    if mode == "freeze":
        SENSER.io_timeout = 8000
        SENSER.READ_TRIES = 20
    else:
        SENSER.io_timeout = 8000
        SENSER.READ_TRIES = 4
    log("  [transport] mode=%s io_timeout=%d READ_TRIES=%d"
        % (mode, SENSER.io_timeout, SENSER.READ_TRIES))


def probe_cmd(rb_file: str, regions: list[str]) -> str:
    lines = ["busybox grep -E 'State|Threads' /proc/162/status",
             "busybox ls /proc/162/task",
             "busybox cat /proc/162/stat",
             ": > %s" % rb_file]
    for r in regions:
        bs, sk, ct = REGIONS[r]
        lines.append("busybox dd if=/proc/162/mem bs=%d skip=%d count=%d 2>/dev/null >> %s"
                     % (bs, sk, ct, rb_file))
    return "\n".join(lines)


def parse_install(out: str) -> dict:
    """Parse install diagnostics only; the fix2 runner owns retry policy."""
    d: dict = {"raw_tail": out.strip()[-600:]}
    m = re.search(r"BASES_OK=(\d+)", out)
    d["bases_ok"] = int(m.group(1)) if m else None
    m = re.search(r"INSTALL_RC=(\d+)", out)
    d["install_rc"] = int(m.group(1)) if m else None
    m = re.search(r"MLV2_RESULT=(-?\d+)(?: changed=(\d+))?", out)
    if m:
        d["mlv2_result"] = int(m.group(1))
        if m.group(2) is not None:
            d["changed"] = int(m.group(2))
    m = re.search(r"FREEZE_(ABORT|TIMEOUT) tid=(\d+) state=(\S+)", out)
    if m:
        d["freeze_kind"] = m.group(1)
        d["freeze_tid"] = int(m.group(2))
        d["freeze_state"] = m.group(3)
    d["already"] = "ALREADY_INSTALLED" in out
    d["installed"] = "INSTALLED " in out
    m = re.search(r"(INSTALLED|UPGRADED) shim=([0-9a-fx.]+) hooks=([0-9a-fx,]+)", out)
    if m:
        d["installed_line"] = m.group(0)
    return d


def install_verdict(d: dict) -> str:
    """success | already | freeze_blocked | fail (pure classification)."""
    if d.get("install_rc") == 0 and d.get("mlv2_result") == 0:
        if d.get("changed", 0) >= 1:
            return "success"
        if d.get("already"):
            return "already"
        return "fail"
    if d.get("mlv2_result") in (-97, -98) or d.get("freeze_kind"):
        return "freeze_blocked"
    return "fail"
