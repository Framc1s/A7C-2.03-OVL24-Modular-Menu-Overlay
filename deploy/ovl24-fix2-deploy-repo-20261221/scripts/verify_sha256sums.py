#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Portable SHA-256 manifest verifier (uses relative paths and no shell)."""
from __future__ import annotations

import argparse
import hashlib
import sys
from pathlib import Path

DEFAULT_ROOT = Path(__file__).resolve().parent.parent


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Verify SHA256SUMS in this repository")
    ap.add_argument("--root", default=str(DEFAULT_ROOT))
    args = ap.parse_args(argv)
    root = Path(args.root).resolve()
    listing = root / "SHA256SUMS"
    errors = []
    checked = 0
    if not listing.is_file():
        print("FAIL: SHA256SUMS missing")
        return 2
    for lineno, raw in enumerate(listing.read_text(encoding="utf-8").splitlines(), 1):
        if not raw.strip():
            continue
        parts = raw.split(None, 1)
        if len(parts) != 2 or len(parts[0]) != 64:
            errors.append("line %d: malformed" % lineno)
            continue
        expected, rel = parts[0].lower(), parts[1].lstrip("*")
        if rel.startswith("/") or ".." in Path(rel).parts:
            errors.append("line %d: unsafe relative path" % lineno)
            continue
        path = root / rel
        if not path.is_file():
            errors.append("missing: %s" % rel)
            continue
        actual = hashlib.sha256(path.read_bytes()).hexdigest()
        if actual != expected:
            errors.append("SHA-256 mismatch: %s" % rel)
        checked += 1
    files = [p for p in root.rglob("*") if p.is_file()]
    listed = {line.split(None, 1)[1].lstrip("*"): line.split(None, 1)[0].lower()
              for line in listing.read_text(encoding="utf-8").splitlines()
              if len(line.split(None, 1)) == 2 and len(line.split(None, 1)[0]) == 64}
    for p in files:
        rel = p.relative_to(root).as_posix()
        if rel in {"SHA256SUMS"} or rel.startswith(".git/"):
            continue
        if rel not in listed:
            errors.append("not listed in SHA256SUMS: %s" % rel)
    print("SHA256SUMS checked=%d errors=%d" % (checked, len(errors)))
    for err in errors:
        print("ERROR:", err)
    return 0 if not errors else 2


if __name__ == "__main__":
    raise SystemExit(main())
