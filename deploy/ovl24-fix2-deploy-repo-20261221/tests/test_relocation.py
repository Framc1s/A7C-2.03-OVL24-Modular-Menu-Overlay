#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Prove the deployment repository is self-contained when copied elsewhere."""
from __future__ import annotations

import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]


def clean_env(temp: Path) -> dict:
    keep = {
        "SYSTEMROOT", "WINDIR", "PATH", "PATHEXT", "TEMP", "TMP", "COMSPEC",
        "LOCALAPPDATA", "APPDATA", "PROGRAMFILES", "PROGRAMFILES(X86)", "OS",
    }
    env = {k: v for k, v in os.environ.items() if k.upper() in keep}
    env["PYTHONDONTWRITEBYTECODE"] = "1"
    env["TEMP"] = str(temp / "tmp")
    env["TMP"] = str(temp / "tmp")
    (temp / "tmp").mkdir(parents=True, exist_ok=True)
    return env


class RelocationTests(unittest.TestCase):
    def test_clean_copy_offline_preflight_static_audit_and_runner_tests(self):
        with tempfile.TemporaryDirectory(prefix="OVL24 relocated copy ") as td:
            base = Path(td)
            dst = base / "relocated repo"
            shutil.copytree(
                REPO_ROOT, dst,
                ignore=shutil.ignore_patterns(
                    "runs", "build", "__pycache__", "*.pyc", ".git",
                    "*.zip", "*.sha256"),
            )
            env = clean_env(base)
            pf = subprocess.run(
                [sys.executable, str(dst / "scripts" / "preflight.py"),
                 "--root", str(dst), "--offline", "--json"],
                cwd=str(base), env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                timeout=90, check=False)
            self.assertEqual(pf.returncode, 0,
                             pf.stdout.decode("utf-8", "replace") + pf.stderr.decode("utf-8", "replace"))
            report = json.loads(pf.stdout.decode("utf-8"))
            self.assertTrue(report["ok"])
            self.assertEqual(report["repo_name"], "relocated repo")
            self.assertFalse(report["usb_or_camera_touched"])
            self.assertNotIn(str(REPO_ROOT), pf.stdout.decode("utf-8", "replace"))
            self.assertNotIn(str(REPO_ROOT), pf.stderr.decode("utf-8", "replace"))

            audit_out = base / "static-audit-from-copy.json"
            audit = subprocess.run(
                [sys.executable, str(dst / "scripts" / "static_audit.py"),
                 "--root", str(dst), "--out", str(audit_out)],
                cwd=str(base), env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                timeout=90, check=False)
            self.assertEqual(audit.returncode, 0,
                             audit.stdout.decode("utf-8", "replace") + audit.stderr.decode("utf-8", "replace"))
            data = json.loads(audit_out.read_text(encoding="utf-8"))
            self.assertTrue(data["ok"], data.get("errors"))
            self.assertTrue(data["offline_only"])

            # The runner unit suite also runs from the moved folder without
            # the original checkout, DSH variables, or parent workspace.
            tests = subprocess.run(
                [sys.executable, str(dst / "tests" / "test_runner_offline.py")],
                cwd=str(dst), env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                timeout=120, check=False)
            self.assertEqual(tests.returncode, 0,
                             tests.stdout.decode("utf-8", "replace")[-3000:]
                             + tests.stderr.decode("utf-8", "replace")[-3000:])


if __name__ == "__main__":
    unittest.main(verbosity=2)
