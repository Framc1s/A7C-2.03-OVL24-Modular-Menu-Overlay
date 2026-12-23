#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Offline static audit for the OVL24-fix2 handoff repository.

This program reads local files only.  It never imports pyusb, enumerates a
device, opens a camera, or launches the deployment runner.  The separate
runner unit tests use local stubs for the same reason.
"""
from __future__ import annotations

import argparse
import ast
import hashlib
import json
import re
import sys
from datetime import datetime
from pathlib import Path

DEFAULT_ROOT = Path(__file__).resolve().parent.parent


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def read_text(path: Path) -> str:
    return path.read_text(encoding="utf-8", errors="replace")


def module_constants(tree: ast.Module) -> dict:
    out = {}
    for node in tree.body:
        if isinstance(node, ast.Assign) and len(node.targets) == 1 and isinstance(node.targets[0], ast.Name):
            try:
                out[node.targets[0].id] = ast.literal_eval(node.value)
            except Exception:
                pass
    return out


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="OVL24-fix2 offline static audit")
    parser.add_argument("--root", default=str(DEFAULT_ROOT))
    parser.add_argument("--out", default="")
    args = parser.parse_args(argv)
    root = Path(args.root).resolve()
    out = {
        "schema": "ovl24-fix2-static-audit-v1",
        "time": datetime.now().astimezone().isoformat(timespec="seconds"),
        "repo_name": root.name,
        "offline_only": True,
        "checks": {},
        "errors": [],
    }

    def chk(name: str, ok: bool, **detail) -> None:
        out["checks"][name] = {"ok": bool(ok), **detail}
        if not ok:
            out["errors"].append("%s: %s" % (name, detail))

    manifest_path = root / "assets" / "manifest.json"
    manifest = {}
    try:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        if manifest.get("schema") != "ovl24-fix2-asset-manifest-v1":
            raise ValueError("unexpected schema")
        chk("manifest_schema", True)
    except Exception as exc:
        chk("manifest_schema", False, error=repr(exc)[:200])

    pins = manifest.get("pins", {})
    asset_results = {}
    for name, pin in pins.items():
        path = root / pin.get("path", "")
        if not path.is_file():
            asset_results[name] = {"ok": False, "error": "missing"}
            continue
        data = path.read_bytes()
        asset_results[name] = {
            "path": pin.get("path"), "bytes": len(data),
            "sha256": sha256_bytes(data),
            "ok": len(data) == pin.get("bytes") and sha256_bytes(data) == pin.get("sha256"),
        }
    chk("manifest_pins_exact", bool(pins) and all(x.get("ok") for x in asset_results.values()),
        pins={name: x.get("ok") for name, x in asset_results.items()})

    runner_path = root / pins.get("runner", {}).get("path", "scripts/firstlight_ovl24_fix2.py")
    wrapper_path = root / pins.get("deploy_wrapper", {}).get("path", "scripts/deploy.ps1")
    preflight_path = root / pins.get("preflight", {}).get("path", "scripts/preflight.py")
    staging_path = root / pins.get("script23", {}).get("path", "scripts/mount-script-3a-steps1-23.sh")
    src = read_text(runner_path)
    try:
        tree = ast.parse(src)
        chk("runner_ast_parses", True, bytes=len(src.encode("utf-8")),
            sha256=sha256_bytes(src.encode("utf-8")))
    except Exception as exc:
        chk("runner_ast_parses", False, error=repr(exc)[:200])
        tree = ast.Module(body=[], type_ignores=[])
    consts = module_constants(tree)

    # Exact product and runtime pins.  old first-deploy pins are read-only
    # compatibility anchors, never the fix1 or fix2 product identity.
    expected = {
        "PIN_MOD_SIZE": pins.get("mod", {}).get("bytes"),
        "PIN_MOD_SHA": pins.get("mod", {}).get("sha256"),
        "PIN_PACK_SIZE": pins.get("pack", {}).get("bytes"),
        "PIN_PACK_SHA": pins.get("pack", {}).get("sha256"),
        "PIN_BUNDLE_SIZE": pins.get("bundle", {}).get("bytes"),
        "PIN_BUNDLE_SHA": pins.get("bundle", {}).get("sha256"),
        "PIN_BUNDLE_FNV": pins.get("bundle", {}).get("fnv1a32"),
        "PIN_CORE_SIZE": pins.get("core", {}).get("bytes"),
        "PIN_CORE_SHA": pins.get("core", {}).get("sha256"),
        "PIN_CORE_FNV": pins.get("core", {}).get("fnv1a32"),
        "PIN_REQ_SIZE": pins.get("req", {}).get("bytes"),
        "PIN_REQ_SHA": pins.get("req", {}).get("sha256"),
        "PIN_REQ_FNV": pins.get("req", {}).get("fnv1a32"),
        "PIN_GUARD_SIZE": pins.get("guard", {}).get("bytes"),
        "PIN_GUARD_SHA": pins.get("guard", {}).get("sha256"),
        "PIN_GUARD_FNV": pins.get("guard", {}).get("fnv1a32"),
        "PIN_WATCHDOG_SHA": pins.get("watchdog", {}).get("sha256"),
        "PIN_SCRIPT23_SHA": pins.get("script23", {}).get("sha256"),
    }
    chk("runner_pins_match_manifest",
        all(consts.get(key) == value for key, value in expected.items()) and all(v is not None for v in expected.values()),
        pins={key: consts.get(key) for key in expected})
    chk("fix2_mod_identity_exact",
        consts.get("PIN_MOD_SIZE") == 104760 and
        consts.get("PIN_MOD_SHA") == "2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6")
    chk("pack_identity_exact",
        consts.get("PIN_PACK_SIZE") == 84032 and
        consts.get("PIN_PACK_SHA") == "55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc")
    old_fix1 = manifest.get("not_allowed", {}).get("fix1_mod", {})
    mod_path = root / pins.get("mod", {}).get("path", "")
    chk("not_fix1_mod",
        not (mod_path.is_file() and len(mod_path.read_bytes()) == old_fix1.get("bytes")
             and sha256_bytes(mod_path.read_bytes()) == old_fix1.get("sha256"))
        and old_fix1.get("sha256", "not-present") not in src)
    machine_path_hit = re.search(
        r"(?:[A-Za-z]:[\\/]Users[\\/]|/mnt/[a-z]/[A-Za-z]+/)", src)
    chk("no_fix1_product_or_external_workspace_in_runner",
        all(token not in src for token in (
            "firstlight_ovl24.py", "a7c-adaptkit", "OVL24_ADAPT_ROOT"))
        and machine_path_hit is None,
        machine_path_hit=machine_path_hit.group(0) if machine_path_hit else None)

    # Path constants: every internal input is rooted at this repo's DEPLOY_ROOT.
    required_inputs = {
        "bundle": "assets/bundle/ovl24-bundle.bin",
        "mod": "assets/mod/MenuOverlay.mod",
        "pack": "assets/pack/a7c2_ui.pack",
        "watchdog": "assets/runtime/a7c_sd_watchdog.sh",
        "req": "assets/runtime/mlv2.req",
        "guard": "assets/runtime/mlv2_guard_compact.elf",
        "runtime_helper": "assets/runtime/firstlight_run3.py",
        "host_jiritsu": "assets/host/a7c_jiritsu.py",
        "host_usb_lock": "assets/host/usb_lock.py",
        "host_payload": "assets/host/payload/launch.so",
        "staging_script": "scripts/mount-script-3a-steps1-23.sh",
    }
    input_files = []
    inputs_ok = True
    for label, rel in required_inputs.items():
        path = root / rel
        inputs_ok = inputs_ok and path.is_file()
        input_files.append({"role": label, "relative_path": rel, "present": path.is_file()})
    chk("runner_inputs_statically_present", inputs_ok and "assets" in src
        and "DEPLOY_ROOT" in src and "HOST_RUNTIME" in src, inputs=input_files)
    chk("no_base_or_workspace_fallback",
        "BASE = os.environ" not in src and "WORKSPACE =" not in src
        and "OVL24_HOST_RUNTIME" in src and 'assets", "host' in src
        and 'assets", "runtime", "mlv2.req' in src)
    chk("runtime_subset_exports_used_by_runner",
        all(name in read_text(root / "assets/runtime/firstlight_run3.py")
            for name in ("REGIONS", "EXPECT", "FULL_ORDER", "GUARD_LOCAL",
                         "GUARD_SIZE", "GUARD_SHA256", "parse_install",
                         "install_verdict", "set_transport", "probe_cmd")))
    host_src = read_text(root / "assets/host/a7c_jiritsu.py")
    payload_pin = pins.get("host_payload", {})
    payload_path = root / payload_pin.get("path", "")
    chk("host_root_loader_payload_pinned_for_ensure_root",
        payload_path.is_file() and len(payload_path.read_bytes()) == 440
        and payload_pin.get("bytes") == 440
        and '"payload", "launch.so"' in host_src
        and ('LAUNCH_SHA256 = "%s"' % payload_pin.get("sha256")) in host_src
        and "payload = open(LAUNCH_SO" in host_src)

    # Transport: fail closed before auth when hot 0336 is already present.
    hot_pattern = (
        'if pid == jt.SVC_PID:\n'
        '            raise SystemExit("ovl24 cold-only: found hot 0x0336; battery cold restart required")'
    )
    chk("hot_0336_rejected_before_auth", hot_pattern in src)
    bad_calls = []
    for node in ast.walk(tree):
        if isinstance(node, ast.Call):
            f = node.func
            name = f.attr if isinstance(f, ast.Attribute) else (f.id if isinstance(f, ast.Name) else "")
            if name in {"service_session", "StopSenser", "stop_senser"}:
                bad_calls.append(name)
    chk("no_StopSenser_or_fallback_service_session_call", not bad_calls, calls=bad_calls)
    chk("no_automatic_key_or_os_command_helpers",
        not any(token in src for token in (
            "pyautogui", "keybd_event", "mouse_event", "SendInput", "uinput",
            "inject_key(", "press_key(", "send_key(", "subprocess", "os.system(")))

    # F5: require exact stock / v1_build=-1 / zero AND MLV2_RESULT=0 changed=0.
    f5_required = (
        'd["is_stock_zero"] = bool(', 'd["state_hooks"] == "stock"',
        'd["v1_build"] == -1', 'd["shim"] == "zero"',
        'd["mlv2_result"] == 0', 'd["changed"] == 0',
        'if not st["is_stock_zero"]:',
    )
    chk("f5_stock_zero_result_changed_gate", all(x in src for x in f5_required))
    chk("f5_gate_before_pack_write_and_install",
        all(x in src for x in (
            'if not st["is_stock_zero"]:',
            'write_phase("P7b-pack-place")',
            'write_phase("P8-install")',
            'if not pack_place_and_verify(cam, SHELL):',
        ))
        and 0 < src.find('if not st["is_stock_zero"]:')
        < src.find('write_phase("P7b-pack-place")')
        < src.find('write_phase("P8-install")'))

    # One install call, cap checked before use and before the call.
    install_calls = []
    for node in ast.walk(tree):
        if isinstance(node, ast.Call):
            f = node.func
            if isinstance(f, ast.Name) and f.id == "run_step_install":
                install_calls.append(node.lineno)
    p_cap = src.find("if INSTALL_USED >= 1:")
    p_set = src.find("    INSTALL_USED = 1\n")
    p_call = src.find("returned, out, elapsed, err = run_step_install(SHELL)")
    chk("single_install_call_cap_one_order",
        len(install_calls) == 1 and 0 < p_cap < p_set < p_call
        and consts.get("INSTALL_BUDGET_S") == 60.0,
        call_lines=install_calls, cap_pos=p_cap, set_pos=p_set, call_pos=p_call)
    no_return_pos = src.find("if not returned:")
    parsed_pos = src.find("parsed = parse_install_bundle(out)", no_return_pos)
    no_return_block = src[no_return_pos:parsed_pos] if no_return_pos >= 0 and parsed_pos > no_return_pos else ""
    chk("no_return_no_retry_no_success_return_and_battery_10s",
        bool(no_return_block) and "return 0" not in no_return_block
        and "OWNER_NO_RETURN_NOTE" in no_return_block
        and "preserve_scene=True" in no_return_block
        and "INSTALL_USED = 1" in src[max(0, no_return_pos - 1500):no_return_pos])
    chk("no_return_note_explicit_stop",
        "OWNER_NO_RETURN_NOTE =" in src and "不得补 install" in src
        and "拔电池等待 10 秒" in src
        and "host no-return 不等于安装失败或成功" in src)
    chk("single_60s_install_budget",
        "INSTALL_BUDGET_S = 60.0" in src and "deadline = t0 + budget_s" in src
        and src.find("deadline = t0 + budget_s") < src.find('jt.put_file(shell.cam, shell.ram + "/go"'))

    # Pack exact-path size+SHA state machine and positive directory comparison.
    pack_checks = (
        'PACK_REMOTE = "/tmp/images/a7c2_ui.pack"',
        '"update-verify-reuse-unchanged"', '"update-replace-exact-old"',
        '"conflict-or-bad-target-no-write"',
        "old_exact = bool(exists and regular and size == OLD_PIN_PACK_SIZE and sha == OLD_PIN_PACK_SHA)",
        "old_ok = bool(exists and regular and rsize == OLD_PIN_PACK_SIZE and rsha == OLD_PIN_PACK_SHA)",
        "and unchanged is True",
        'if PACK_REMOTE != "/tmp/images/a7c2_ui.pack":',
        "created_by_this_run",
    )
    chk("pack_exact_size_sha_state_machine_and_directory_gate",
        all(x in src for x in pack_checks))
    repl = src.find('elif mode == "update-replace-exact-old":')
    chk("pack_old_pin_rechecked_immediately_before_exact_write",
        repl > 0 and repl < src.find("P1-update-old-pin-recheck", repl)
        < src.find("jt.put_file(cam, PACK_REMOTE, pack_bytes", repl)
        and "busybox rm -rf" not in src and "rm -f /tmp/images" not in src)
    write_calls = []
    for node in ast.walk(tree):
        if isinstance(node, ast.Call) and isinstance(node.func, ast.Attribute) and node.func.attr in ("put_file", "rm_file"):
            arg = node.args[1] if len(node.args) > 1 else None
            write_calls.append("%s:%s" % (node.func.attr, ast.unparse(arg) if arg is not None else "?"))
    chk("no_camera_write_to_forbidden_locations",
        not any(any(x in w for x in ("/etc", "/setting", "/usr", "/dev", "/system",
                                    "Backup.bin", "Backup.bak", "Sony_DI_Icons"))
                for w in write_calls), calls=sorted(set(write_calls)))
    chk("four_segment_staged_readback_gate",
        all(x in src for x in ("verify_staged_readback(results)", "STAGED_PINS",
                              '"/tmp_bt/mlv2/core.bin"', '"/tmp_bt/mlv2.req"',
                              '"/tmp_bt/mlv2_guard"', '"/tmp_bt/mods/MenuOverlay.mod"')))
    chk("watchdog_and_preclear_before_install",
        "verify_watchdog_running(cam)" in src and "preclear_install_logs(SHELL)" in src
        and src.find("verify_watchdog_running(cam)") < p_set
        and src.find("preclear_install_logs(SHELL)") < p_set)
    chk("version_lock_exact_string",
        "39119_08.2026013101" in read_text(root / "assets/host/a7c_jiritsu.py")
        and "v1 != jt.EXPECTED_VERSION or v2 != jt.EXPECTED_VERSION or v1 != v2" in src)

    # Staging script remains the reviewed 23 command bodies.
    staging = read_text(staging_path)
    commands = [line for line in staging.splitlines()
                if line.strip() and not line.strip().startswith("#")]
    chk("staging_23_commands_and_offsets",
        len(commands) == 23 and "tail -c +25637" in staging
        and "skip=0 count=11032" in staging and "skip=11032 count=1168" in staging
        and "skip=12200 count=13436" in staging)

    # Wrapper and probe are ASCII, static gates are before runner launch.
    wrapper = read_text(wrapper_path)
    probe = read_text(root / pins.get("pnp_probe", {}).get("path", "scripts/pnp_probe.ps1"))
    try:
        wrapper.encode("ascii")
        probe.encode("ascii")
        chk("windows_support_scripts_ascii", True)
    except UnicodeEncodeError as exc:
        chk("windows_support_scripts_ascii", False, error=repr(exc))
    chk("wrapper_preflight_before_start_and_confirmation_flags",
        all(x in wrapper for x in ("--offline", "--live-pnp", "Start-Process",
                                   "firstlight_ovl24_fix2.py", "-OwnerAuthorized",
                                   "-BackupVerified", "480000"))
        and wrapper.find("--live-pnp") < wrapper.find("Start-Process")
        and "pnputil" not in wrapper.lower() and "pip install" not in wrapper.lower())
    chk("pnp_probe_is_read_only_surface",
        "Get-PnpDevice -PresentOnly" in probe and "<redacted>" in probe
        and all(t not in probe for t in ("StartSenser", "StopSenser", "SendPacket", "Set-PnpDevice")))

    out["runner_input_trace"] = input_files
    out["ok"] = not out["errors"]
    report_path = Path(args.out) if args.out else root / "evidence" / "static-audit.json"
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps(out, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print("STATIC_AUDIT ok=%s checks=%d errors=%d" % (
        out["ok"], len(out["checks"]), len(out["errors"])))
    for error in out["errors"]:
        print("ERROR:", error)
    return 0 if out["ok"] else 2


if __name__ == "__main__":
    raise SystemExit(main())
