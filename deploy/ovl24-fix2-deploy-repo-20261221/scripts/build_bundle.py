#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Deterministically assemble and pin the OVL24-fix2 four-segment bundle.

The fix2 change is the mod segment only.  core/req/guard are the separately
shipped exact runtime assets reused by the reviewed fix1 chain.  This script
never opens a camera and only writes the requested output after the result
matches the pinned size, SHA-256 and FNV-1a-32.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path

DEFAULT_ROOT = Path(__file__).resolve().parent.parent


def fnv1a32(data: bytes) -> str:
    h = 0x811C9DC5
    for b in data:
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return "%08x" % h


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Rebuild exact OVL24-fix2 bundle")
    ap.add_argument("--root", default=str(DEFAULT_ROOT))
    ap.add_argument("--out", default="", help="output path (default: <root>/build/rebuilt/ovl24-bundle.bin)")
    ap.add_argument("--check", action="store_true", help="verify in memory only; write nothing")
    args = ap.parse_args(argv)
    root = Path(args.root).resolve()
    manifest = json.loads((root / "assets" / "manifest.json").read_text(encoding="utf-8"))
    pins = manifest["pins"]
    pieces = []
    segment_info = []
    offset = 0
    for seg in manifest["bundle_layout"]:
        name = seg["pin"]
        pin = pins[name]
        path = root / pin["path"]
        data = path.read_bytes()
        if len(data) != pin["bytes"] or hashlib.sha256(data).hexdigest() != pin["sha256"]:
            raise SystemExit("HARD STOP: source segment %s not pinned" % name)
        if offset != int(seg["offset"]):
            raise SystemExit("HARD STOP: bundle layout offset mismatch at %s" % name)
        pieces.append(data)
        segment_info.append({"name": name, "offset": offset, "bytes": len(data),
                             "sha256": hashlib.sha256(data).hexdigest()})
        offset += len(data)
    bundle = b"".join(pieces)
    bpin = pins["bundle"]
    got_sha = hashlib.sha256(bundle).hexdigest()
    got_fnv = fnv1a32(bundle)
    if (len(bundle) != bpin["bytes"] or got_sha != bpin["sha256"]
            or got_fnv != bpin["fnv1a32"]):
        raise SystemExit("HARD STOP: rebuilt bundle pin mismatch %d %s %s"
                         % (len(bundle), got_sha, got_fnv))
    if args.check:
        existing = root / bpin["path"]
        if existing.read_bytes() != bundle:
            raise SystemExit("HARD STOP: shipped bundle differs from rebuilt bundle")
    else:
        out = Path(args.out) if args.out else root / "build" / "rebuilt" / "ovl24-bundle.bin"
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(bundle)
    print(json.dumps({"ok": True, "bytes": len(bundle), "sha256": got_sha,
                      "fnv1a32": got_fnv, "layout": segment_info},
                     ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
