#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Run host-only OVL24-fix2 tests and write reproducible local evidence."""
from __future__ import annotations

import argparse
import io
import json
import sys
import time
import unittest
from datetime import datetime
from pathlib import Path

sys.dont_write_bytecode = True
DEFAULT_ROOT = Path(__file__).resolve().parent.parent


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="OVL24-fix2 host-only offline tests")
    parser.add_argument("--root", default=str(DEFAULT_ROOT))
    parser.add_argument("--json-out", default="")
    parser.add_argument("--log-out", default="")
    parser.add_argument("--quiet", action="store_true")
    args = parser.parse_args(argv)
    root = Path(args.root).resolve()
    tests_dir = root / "tests"
    if str(tests_dir) not in sys.path:
        sys.path.insert(0, str(tests_dir))
    started = time.monotonic()
    suite = unittest.defaultTestLoader.discover(str(tests_dir), pattern="test_*.py")
    stream = io.StringIO()
    result = unittest.TextTestRunner(stream=stream, verbosity=2).run(suite)
    log_text = stream.getvalue()
    elapsed = round(time.monotonic() - started, 3)
    report = {
        "schema": "ovl24-fix2-offline-tests-v1",
        "time": datetime.now().astimezone().isoformat(timespec="seconds"),
        "repo_name": root.name,
        "offline_only": True,
        "usb_or_camera_touched": False,
        "tests_run": result.testsRun,
        "failures": len(result.failures),
        "errors": len(result.errors),
        "skipped": len(result.skipped),
        "ok": result.wasSuccessful(),
        "elapsed_s": elapsed,
        "failed_test_ids": [str(test) for test, _ in result.failures + result.errors],
    }
    if not args.quiet:
        print(log_text, end="")
        print("OFFLINE_TESTS ok=%s run=%d failures=%d errors=%d elapsed=%.3fs"
              % (report["ok"], report["tests_run"], report["failures"],
                 report["errors"], elapsed))
    log_path = Path(args.log_out) if args.log_out else root / "evidence" / "offline-tests.log"
    json_path = Path(args.json_out) if args.json_out else root / "evidence" / "offline-tests.json"
    log_path.parent.mkdir(parents=True, exist_ok=True)
    json_path.parent.mkdir(parents=True, exist_ok=True)
    log_path.write_text(log_text, encoding="utf-8")
    json_path.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return 0 if report["ok"] else 2


if __name__ == "__main__":
    raise SystemExit(main())
