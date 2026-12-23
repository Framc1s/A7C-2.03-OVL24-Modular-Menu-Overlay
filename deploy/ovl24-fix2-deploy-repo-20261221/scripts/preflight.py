#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Offline repository gate and optional read-only Windows PnP gate.

Default mode is --offline: it performs no USB, PnP, driver, network, install,
or camera operation.  --live-pnp is an explicit one-shot read-only gate for the
actual deployment host.  It queries Windows PnP metadata only; it never opens
the camera, authenticates, sends a service command, or writes a device.
"""
from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import os
import platform
import re
import subprocess
import sys
import tempfile
from datetime import datetime
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
SUPPORTED_PYTHON = {(3, 11), (3, 12), (3, 13)}
REQUIRED_IMPORTS = {
    "usb": "pyusb",
    "libusb_package": "libusb-package",
    "Cryptodome": "pycryptodomex",
    "tlslite": "tlslite-ng",
    "asn1crypto": "asn1crypto",
    "yaml": "PyYAML",
    "comtypes": "comtypes",
    "win32file": "pywin32",
    "axmlparserpy": "axmlparserpy",
}


def utc_now() -> str:
    return datetime.now().astimezone().isoformat(timespec="seconds")


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def fnv1a32(data: bytes) -> str:
    h = 0x811C9DC5
    for b in data:
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return "%08x" % h


def load_manifest(root: Path) -> tuple[dict | None, str | None]:
    path = root / "assets" / "manifest.json"
    try:
        value = json.loads(path.read_text(encoding="utf-8"))
    except Exception as exc:
        return None, "cannot read assets/manifest.json: %s: %s" % (
            type(exc).__name__, exc)
    if not isinstance(value, dict) or value.get("schema") != "ovl24-fix2-asset-manifest-v1":
        return None, "assets/manifest.json has an unsupported schema"
    return value, None


def verify_assets(root: Path, manifest: dict) -> dict:
    """Verify every shipped pin, the four-segment bundle layout and anti-fix1 pins."""
    errors: list[str] = []
    files: dict[str, dict] = {}
    pins = manifest.get("pins", {})
    for name, pin in pins.items():
        rel = pin.get("path", "")
        path = root / rel
        rec = {"path": rel, "expected_bytes": pin.get("bytes"),
               "expected_sha256": pin.get("sha256")}
        if not rel or not path.is_file():
            rec["ok"] = False
            rec["error"] = "missing file"
            errors.append("%s: missing %s" % (name, rel))
        else:
            data = path.read_bytes()
            rec["bytes"] = len(data)
            rec["sha256"] = sha256_bytes(data)
            rec["fnv1a32"] = fnv1a32(data)
            ok = True
            if len(data) != pin.get("bytes"):
                ok = False
                errors.append("%s: size %d != %s" % (name, len(data), pin.get("bytes")))
            if rec["sha256"] != pin.get("sha256"):
                ok = False
                errors.append("%s: SHA-256 mismatch" % name)
            if pin.get("fnv1a32") is not None and rec["fnv1a32"] != pin.get("fnv1a32"):
                ok = False
                errors.append("%s: FNV-1a-32 mismatch" % name)
            rec["ok"] = ok
        files[name] = rec

    layout = manifest.get("bundle_layout", [])
    assembled = b""
    offset = 0
    layout_ok = True
    for seg in layout:
        name = seg.get("pin", "")
        pin = pins.get(name, {})
        path = root / pin.get("path", "")
        if not path.is_file():
            layout_ok = False
            errors.append("bundle layout: missing segment file for %s" % name)
            continue
        data = path.read_bytes()
        if int(seg.get("offset", -1)) != offset or len(data) != int(seg.get("bytes", -1)):
            layout_ok = False
            errors.append("bundle layout: offset/size mismatch at %s" % name)
        assembled += data
        offset += len(data)
    bundle_pin = pins.get("bundle", {})
    bundle_path = root / bundle_pin.get("path", "")
    if not bundle_path.is_file() or bundle_path.read_bytes() != assembled:
        layout_ok = False
        errors.append("bundle is not exactly core||req||guard||mod")
    if not layout_ok:
        files["bundle_layout"] = {"ok": False}
    else:
        files["bundle_layout"] = {"ok": True, "bytes": len(assembled),
                                  "sha256": sha256_bytes(assembled)}

    forbidden = manifest.get("not_allowed", {}).get("fix1_mod", {})
    mod_path = root / pins.get("mod", {}).get("path", "")
    if mod_path.is_file() and forbidden:
        data = mod_path.read_bytes()
        if (len(data) == forbidden.get("bytes")
                and sha256_bytes(data) == forbidden.get("sha256")):
            errors.append("shipped mod is the forbidden fix1 mod")
            files["not_fix1_mod"] = {"ok": False}
        elif "fix1_mod" not in files:
            files["not_fix1_mod"] = {
                "ok": True, "forbidden_bytes": forbidden.get("bytes"),
                "forbidden_sha256": forbidden.get("sha256"),
            }
    return {"ok": not errors, "errors": errors, "files": files}


def check_python() -> dict:
    ver = sys.version_info[:2]
    bits = platform.architecture()[0]
    ok = ver in SUPPORTED_PYTHON and bits == "64bit"
    return {
        "ok": ok,
        "version": platform.python_version(),
        "implementation": platform.python_implementation(),
        "architecture": bits,
        "supported_minors": sorted("3.%d" % minor for _, minor in SUPPORTED_PYTHON),
    }


def check_imports() -> dict:
    missing = []
    found = {}
    for module, package in sorted(REQUIRED_IMPORTS.items()):
        try:
            ok = importlib.util.find_spec(module) is not None
        except Exception:
            ok = False
        found[module] = ok
        if not ok:
            missing.append(package)
    return {"ok": not missing, "modules": found, "missing": missing}


def check_pmca_root() -> dict:
    value = os.environ.get("OVL24_PMCA_ROOT") or os.environ.get("PMCA_ROOT")
    if not value:
        return {"ok": False, "error": "OVL24_PMCA_ROOT is not set"}
    root = Path(value).expanduser()
    required = [
        root / "pmca" / "usb" / "sony.py",
        root / "pmca" / "commands" / "usb.py",
    ]
    missing = [str(p.relative_to(root)).replace("\\", "/")
               for p in required if not p.is_file()]
    return {"ok": not missing, "present": bool(root.is_dir()), "missing": missing}


def probe_backend() -> dict:
    """Load only the libusb backend; never call usb.core.find or open a device."""
    code = "\n".join([
        "import json, sys",
        "try:",
        "    import usb.backend.libusb1 as l1",
        "    import libusb_package",
        "    lib = libusb_package.find_library('usb-1.0')",
        "    b = l1.get_backend(find_library=libusb_package.find_library) if lib else None",
        "    print(json.dumps({'ok': b is not None, 'library': lib, 'backend_type': type(b).__name__ if b else None}))",
        "except Exception as exc:",
        "    print(json.dumps({'ok': False, 'error': type(exc).__name__ + ': ' + str(exc)}))",
        "    raise SystemExit(2)",
        "raise SystemExit(0 if b is not None else 3)",
    ])
    try:
        cp = subprocess.run(
            [sys.executable, "-c", code],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            timeout=30, check=False,
        )
    except Exception as exc:
        return {"ok": False, "error": "%s: %s" % (type(exc).__name__, exc)}
    out = (cp.stdout or b"").decode("utf-8", "replace").strip().splitlines()
    parsed = None
    if out:
        try:
            parsed = json.loads(out[-1])
        except Exception:
            parsed = None
    if parsed is None:
        parsed = {"ok": False,
                  "error": "backend probe returned no JSON (rc=%d)" % cp.returncode,
                  "stderr_tail": (cp.stderr or b"").decode("utf-8", "replace")[-400:]}
    parsed["bad_exit_code"] = cp.returncode not in (0, 3)
    parsed["ok"] = bool(parsed.get("ok")) and cp.returncode == 0
    parsed["enumeration_or_device_open_called"] = False
    return parsed


def evaluate_pnp(snapshot: dict) -> dict:
    """Pure cold-entry predicate used by live preflight and offline fixtures."""
    errors: list[str] = []
    if not isinstance(snapshot, dict) or snapshot.get("schema") != "ovl24-fix2-pnp-probe-v1":
        return {"ok": False, "errors": ["unsupported PnP probe snapshot"], "rows": []}
    rows = snapshot.get("sony_usb")
    if not isinstance(rows, list):
        errors.append("sony_usb is not a list")
        rows = []
    target_rows = []
    hot_rows = []
    for row in rows:
        if not isinstance(row, dict):
            errors.append("malformed Sony PnP row")
            continue
        pid = str(row.get("pid", "")).upper()
        if pid == "0D29":
            target_rows.append(row)
        elif pid == "0336":
            hot_rows.append(row)
        else:
            errors.append("unexpected online Sony USB PID %s; require only cold 0D29" % pid)
    if hot_rows:
        errors.append("online 0336 count is %d; cold gate requires 0" % len(hot_rows))
    target = None
    if len(target_rows) != 1:
        errors.append("online 0D29 count is %d; cold gate requires exactly 1"
                      % len(target_rows))
        if target_rows:
            target = target_rows[0]
    else:
        target = target_rows[0]
        checks = [
            ("Status=OK", str(target.get("status", "")).upper() == "OK"),
            ("Problem=0", str(target.get("problem", "")) == "0"),
            ("Class=libusb-win32 devices",
             str(target.get("device_class", "")).casefold() == "libusb-win32 devices"),
            ("Service=libusb0", str(target.get("service", "")).casefold() == "libusb0"),
            ("FriendlyName contains ILCE-7C",
             "ilce-7c" in str(target.get("friendly_name", "")).casefold()),
        ]
        for label, passed in checks:
            if not passed:
                errors.append("cold 0D29 failed %s (got status=%r problem=%r class=%r service=%r name=%r)"
                              % (label, target.get("status"), target.get("problem"),
                                 target.get("device_class"), target.get("service"),
                                 target.get("friendly_name")))
    runners = snapshot.get("runner_processes", [])
    if not isinstance(runners, list):
        errors.append("runner_processes is not a list")
        runners = []
    if runners:
        errors.append("another OVL24 runner process is active: %s"
                      % ", ".join(str(x.get("pid")) for x in runners if isinstance(x, dict)))
    public_target = None
    if target:
        public_target = {
            key: target.get(key) for key in (
                "pid", "friendly_name", "status", "problem", "device_class",
                "service", "present", "instance_redacted")
        }
    return {
        "ok": not errors,
        "errors": errors,
        "rows": rows,
        "target_0d29": public_target,
        "online_0d29": len(target_rows),
        "online_0336": len(hot_rows),
        "runner_processes": runners,
    }


def evaluate_postrun_pnp(snapshot: dict) -> dict:
    """Read-only post-run predicate: one healthy 0336 and no online 0D29."""
    errors: list[str] = []
    if not isinstance(snapshot, dict) or snapshot.get("schema") != "ovl24-fix2-pnp-probe-v1":
        return {"ok": False, "errors": ["unsupported PnP probe snapshot"]}
    rows = snapshot.get("sony_usb")
    if not isinstance(rows, list):
        rows = []
        errors.append("sony_usb is not a list")
    target_rows = [r for r in rows if isinstance(r, dict)
                   and str(r.get("pid", "")).upper() == "0336"]
    cold_rows = [r for r in rows if isinstance(r, dict)
                 and str(r.get("pid", "")).upper() == "0D29"]
    other_rows = [r for r in rows if isinstance(r, dict)
                  and str(r.get("pid", "")).upper() not in ("0336", "0D29")]
    if cold_rows:
        errors.append("online 0D29 still present after run")
    if other_rows:
        errors.append("unexpected online Sony USB PID after run")
    if len(target_rows) != 1:
        errors.append("online 0336 count is %d; expected exactly 1" % len(target_rows))
    target = target_rows[0] if len(target_rows) == 1 else None
    if target is not None:
        for label, passed in (
            ("Status=OK", str(target.get("status", "")).upper() == "OK"),
            ("Problem=0", str(target.get("problem", "")) == "0"),
            ("Class=libusb-win32 devices",
             str(target.get("device_class", "")).casefold() == "libusb-win32 devices"),
            ("Service=libusb0", str(target.get("service", "")).casefold() == "libusb0"),
        ):
            if not passed:
                errors.append("post-run 0336 failed %s" % label)
    return {
        "ok": not errors,
        "errors": errors,
        "target_0336": target,
        "online_0d29": len(cold_rows),
        "online_0336": len(target_rows),
    }


def run_live_pnp(root: Path) -> dict:
    probe = root / "scripts" / "pnp_probe.ps1"
    if not probe.is_file():
        return {"ok": False, "error": "scripts/pnp_probe.ps1 is missing", "pnp": None}
    fd, tmp_name = tempfile.mkstemp(prefix="ovl24_pnp_", suffix=".json")
    os.close(fd)
    try:
        cmd = [
            "powershell.exe", "-NoProfile", "-NonInteractive",
            "-ExecutionPolicy", "Bypass", "-File", str(probe),
            "-OutFile", tmp_name,
        ]
        try:
            cp = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                timeout=45, check=False)
        except Exception as exc:
            return {"ok": False,
                    "error": "PnP probe could not run: %s: %s" % (type(exc).__name__, exc),
                    "pnp": None}
        raw = None
        try:
            raw = json.loads(Path(tmp_name).read_text(encoding="utf-8-sig"))
        except Exception as exc:
            return {"ok": False,
                    "error": "PnP probe wrote no valid JSON (rc=%d): %s" % (cp.returncode, exc),
                    "stderr_tail": (cp.stderr or b"").decode("utf-8", "replace")[-400:],
                    "pnp": None}
        if cp.returncode != 0 or raw.get("ok") is False:
            return {"ok": False,
                    "error": "PnP probe failed: %s" % raw.get("error", "unknown error"),
                    "pnp": raw}
        evaluated = evaluate_pnp(raw)
        return {"ok": bool(evaluated["ok"]), "error": "; ".join(evaluated["errors"]),
                "pnp": evaluated, "raw_snapshot": raw, "probe_schema": raw.get("schema")}
    finally:
        try:
            os.remove(tmp_name)
        except OSError:
            pass


def offline_checks(root: Path, manifest: dict) -> dict:
    assets = verify_assets(root, manifest)
    py = check_python()
    ok = bool(assets["ok"] and py["ok"])
    return {
        "schema": "ovl24-fix2-preflight-v1",
        "mode": "offline",
        "time": utc_now(),
        "repo_name": root.name,
        "status": "PASS" if ok else "FAIL",
        "ok": ok,
        "assets": assets,
        "python": py,
        "usb_or_camera_touched": False,
        "plaintext": ("PASS: repository pins only; USB/camera/driver were NOT inspected"
                      if ok else "FAIL: repository pin/Python check failed"),
    }


def live_checks(root: Path, manifest: dict) -> dict:
    result = offline_checks(root, manifest)
    result["mode"] = "live-pnp"
    errors: list[str] = []
    if not result["assets"]["ok"]:
        errors.extend(result["assets"]["errors"])
    if not result["python"]["ok"]:
        errors.append("Python must be 64-bit 3.11/3.12/3.13; got %s %s"
                      % (result["python"]["version"], result["python"]["architecture"]))
    deps = check_imports()
    if not deps["ok"]:
        errors.append("missing Python packages: %s" % ", ".join(deps["missing"]))
    pmca = check_pmca_root()
    if not pmca["ok"]:
        errors.append("PMCA root check failed: %s" % (pmca.get("error") or pmca.get("missing")))
    backend = probe_backend()
    if not backend.get("ok"):
        errors.append("libusb backend unavailable: %s"
                      % (backend.get("error") or backend.get("library")))
    runs_root = Path(os.environ.get("OVL24_RUNS_ROOT")
                     or (root / "runs")).expanduser().resolve()
    lock_path = Path(os.environ.get("A7C_USB_LOCK_DIR") or (runs_root / "locks")) / "USB-BUSY.lock"
    state_path = Path(os.environ.get("OVL24_HOST_STATE_FILE")
                      or (runs_root / "state" / "root.json"))
    busy = {"lock_present": lock_path.is_file(), "state_present": state_path.is_file(),
            "ok": not lock_path.is_file() and not state_path.is_file()}
    if not busy["ok"]:
        errors.append("concurrency gate: %s" % (
            "USB lock present; " if busy["lock_present"] else "")
            + ("host ready state present" if busy["state_present"] else ""))
    live = run_live_pnp(root)
    if not live.get("ok"):
        errors.append("PnP gate failed: %s" % live.get("error"))
    result["environment"] = {
        "dependencies": deps,
        "pmca": pmca,
        "backend": backend,
        "concurrency": busy,
        "pnp": live,
        "usb_opened_by_preflight": False,
    }
    result["ok"] = not errors
    result["status"] = "PASS" if result["ok"] else "FAIL"
    result["errors"] = errors
    result["usb_or_camera_touched"] = False
    result["plaintext"] = (
        "PASS: local pins/deps/backend and cold 0D29 PnP gate passed; no device was opened or written"
        if result["ok"] else "FAIL: live preflight gate stopped: %s" % "; ".join(errors))
    return result


def postrun_checks(root: Path, manifest: dict) -> dict:
    result = offline_checks(root, manifest)
    result["mode"] = "postrun-pnp"
    errors: list[str] = []
    if not result["assets"]["ok"]:
        errors.extend(result["assets"]["errors"])
    if not result["python"]["ok"]:
        errors.append("unsupported Python")
    live = run_live_pnp(root)
    snapshot = live.get("raw_snapshot")
    post = evaluate_postrun_pnp(snapshot) if snapshot is not None else {
        "ok": False, "errors": [live.get("error", "PnP probe returned no snapshot")]}
    if not post.get("ok"):
        errors.append("post-run PnP gate failed: %s" % "; ".join(post.get("errors", [])))
    runs_root = Path(os.environ.get("OVL24_RUNS_ROOT")
                     or (root / "runs")).expanduser().resolve()
    lock_path = Path(os.environ.get("A7C_USB_LOCK_DIR") or (runs_root / "locks")) / "USB-BUSY.lock"
    state_path = Path(os.environ.get("OVL24_HOST_STATE_FILE")
                      or (runs_root / "state" / "root.json"))
    if lock_path.is_file():
        errors.append("post-run: USB lock is still present (runner may not have finished)")
    if state_path.is_file():
        errors.append("post-run: host ready state still present")
    result["environment"] = {"pnp": live, "postrun": post,
                             "usb_opened_by_preflight": False}
    result["ok"] = not errors
    result["status"] = "PASS" if result["ok"] else "FAIL"
    result["errors"] = errors
    result["usb_or_camera_touched"] = False
    result["plaintext"] = (
        "PASS: read-only post-run PnP shows exactly one healthy 0336 with libusb0 and no 0D29"
        if result["ok"] else "FAIL: post-run PnP check: %s" % "; ".join(errors))
    return result


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="OVL24-fix2 offline/live-PnP preflight")
    parser.add_argument("--root", default=str(REPO_ROOT),
                        help="repository root (default: parent of scripts/)")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--offline", action="store_true",
                      help="verify repository only; default; never enumerates USB")
    mode.add_argument("--live-pnp", action="store_true",
                      help="explicit Windows read-only cold-0D29 PnP gate")
    mode.add_argument("--postrun-pnp", action="store_true",
                      help="explicit Windows read-only post-run 0336/libusb0 check")
    parser.add_argument("--json", action="store_true", help="print machine-readable JSON")
    parser.add_argument("--report", default="", help="optional path for the JSON report")
    args = parser.parse_args(argv)
    root = Path(args.root).expanduser().resolve()
    manifest, error = load_manifest(root)
    if manifest is None:
        payload = {
            "schema": "ovl24-fix2-preflight-v1",
            "mode": ("live-pnp" if args.live_pnp
                     else ("postrun-pnp" if args.postrun_pnp else "offline")),
            "time": utc_now(), "repo_name": root.name, "ok": False,
            "status": "FAIL", "errors": [error],
            "usb_or_camera_touched": False,
            "plaintext": "FAIL: " + str(error),
        }
    else:
        if args.live_pnp:
            payload = live_checks(root, manifest)
        elif args.postrun_pnp:
            payload = postrun_checks(root, manifest)
        else:
            payload = offline_checks(root, manifest)
    if args.report:
        report = Path(args.report)
        report.parent.mkdir(parents=True, exist_ok=True)
        report.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + "\n",
                          encoding="utf-8")
    if args.json:
        print(json.dumps(payload, ensure_ascii=False, indent=2))
    else:
        print("OVL24 fix2 PREFLIGHT mode=%s status=%s" % (payload["mode"], payload["status"]))
        print(payload.get("plaintext", ""))
        if not payload.get("ok"):
            for item in payload.get("errors", []):
                print("ERROR: %s" % item)
            assets = payload.get("assets", {})
            for item in assets.get("errors", []):
                print("ASSET-ERROR: %s" % item)
    return 0 if payload.get("ok") else 2


if __name__ == "__main__":
    raise SystemExit(main())
