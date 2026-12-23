#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Scan deliverable text for secrets, personal paths, and live USB suffixes.

The report intentionally does not echo matched values, to avoid copying a
secret or hardware identifier into another file.  This script only reads files.
"""
from __future__ import annotations

import argparse
import json
import os
import re
from datetime import datetime
from pathlib import Path

DEFAULT_ROOT = Path(__file__).resolve().parent.parent
TEXT_SUFFIXES = {
    ".md", ".txt", ".py", ".ps1", ".sh", ".json", ".c", ".h", ".s", ".S",
    ".diff", ".log", ".lock", ".cfg", ".ini", ".yaml", ".yml",
}
TEXT_NAMES = {"LICENSE", "NOTICE", "SHA256SUMS", "requirements.txt", "requirements.lock", ".gitignore"}

PATTERNS = [
    ("windows_user_path", re.compile(r"[A-Za-z]:[\\/]Users[\\/](?!<)[^\\/\s\"']+")),
    ("posix_user_path", re.compile(r"/(?:mnt/[a-z]/Users|home)/[^/\s\"']+/")),
    ("live_usb_instance", re.compile(r"USB\\VID_[0-9A-Fa-f]{4}&PID_[0-9A-Fa-f]{4}\\(?!<)[A-Za-z0-9&]", re.I)),
    ("composite_usb_suffix", re.compile(r"\b5&[0-9A-Fa-f]{5,}&0&\d\b")),
    ("session_or_job_uuid", re.compile(
        r"\b(?:session|job)-[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}\b")),
    ("dsh_runtime_variable", re.compile(r"\bDSH_(?:SESSION_ID|JOB_ID|PROFILE_DIR)\b")),
    ("github_token", re.compile(r"\b(?:ghp|gho|ghu|ghs|ghr)_[A-Za-z0-9]{20,}\b")),
    ("github_pat", re.compile(r"\bgithub_pat_[A-Za-z0-9_]{20,}\b")),
    ("openai_like_key", re.compile(r"\bsk-[A-Za-z0-9_-]{20,}\b")),
    ("aws_access_key", re.compile(r"\bAKIA[0-9A-Z]{16}\b")),
    ("private_key_block", re.compile(r"-----BEGIN [A-Z ]*PRIVATE KEY-----")),
    ("bearer_token", re.compile(r"\bBearer\s+[A-Za-z0-9._~+/-]{16,}")),
]


def is_text(path: Path) -> bool:
    return path.name in TEXT_NAMES or path.suffix in TEXT_SUFFIXES


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Privacy/secret scan for OVL24-fix2 deliverable")
    ap.add_argument("--root", default=str(DEFAULT_ROOT))
    ap.add_argument("--out", default="")
    args = ap.parse_args(argv)
    root = Path(args.root).resolve()
    current_user = os.environ.get("USERPROFILE") or os.environ.get("HOME") or ""
    user_name = ""
    if current_user:
        user_name = Path(current_user).name
    patterns = list(PATTERNS)
    if user_name and len(user_name) >= 2:
        patterns.append(("current_host_username", re.compile(re.escape(user_name))))
    hits = []
    files_scanned = 0
    skipped_large = []
    for path in sorted(root.rglob("*")):
        if not path.is_file():
            continue
        rel = path.relative_to(root)
        parts = set(rel.parts)
        if parts & {".git", "__pycache__", "runs", "build", ".venv"}:
            continue
        if not is_text(path):
            continue
        if path.stat().st_size > 2_000_000:
            skipped_large.append(rel.as_posix())
            continue
        files_scanned += 1
        try:
            text = path.read_text(encoding="utf-8", errors="replace")
        except Exception:
            continue
        for lineno, line in enumerate(text.splitlines(), 1):
            for label, regex in patterns:
                if regex.search(line):
                    hits.append({"path": rel.as_posix(), "line": lineno, "pattern": label})
    out = {
        "schema": "ovl24-fix2-privacy-audit-v1",
        "time": datetime.now().astimezone().isoformat(timespec="seconds"),
        "repo_name": root.name,
        "offline_only": True,
        "files_scanned": files_scanned,
        "skipped_large": skipped_large,
        "pattern_count": len(patterns),
        "hits": hits,
        "ok": not hits,
        "note": "Matched values are intentionally not echoed; keys are not a token registry.",
    }
    target = Path(args.out) if args.out else root / "evidence" / "privacy-audit.json"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(json.dumps(out, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print("PRIVACY_SCAN ok=%s files=%d hits=%d" % (out["ok"], files_scanned, len(hits)))
    for hit in hits[:50]:
        print("HIT: %s:%d [%s]" % (hit["path"], hit["line"], hit["pattern"]))
    return 0 if out["ok"] else 2


if __name__ == "__main__":
    raise SystemExit(main())
