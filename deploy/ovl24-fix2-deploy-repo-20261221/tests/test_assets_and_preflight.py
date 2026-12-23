#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Offline asset, bundle, and pure-PnP-predicate tests (no USB access)."""
from __future__ import annotations

import copy
import hashlib
import importlib.util
import json
import re
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]


def load_preflight():
    spec = importlib.util.spec_from_file_location(
        "ovl24_fix2_preflight_test", REPO_ROOT / "scripts" / "preflight.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class AssetAndPreflightTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pf = load_preflight()
        cls.manifest = json.loads((REPO_ROOT / "assets" / "manifest.json").read_text(encoding="utf-8"))
        cls.good_row = {
            "pid": "0D29", "friendly_name": "ILCE-7C", "status": "OK",
            "problem": 0, "device_class": "libusb-win32 devices",
            "service": "libusb0", "present": True,
            "instance_redacted": "USB\\VID_054C&PID_0D29\\<redacted>",
        }

    def good_snapshot(self):
        return {
            "schema": "ovl24-fix2-pnp-probe-v1", "sony_usb": [copy.deepcopy(self.good_row)],
            "runner_processes": [], "usb_was_opened": False,
        }

    def test_manifest_verifies_and_exact_required_product_pins(self):
        rec = self.pf.verify_assets(REPO_ROOT, self.manifest)
        self.assertTrue(rec["ok"], rec["errors"])
        pins = self.manifest["pins"]
        self.assertEqual((pins["mod"]["bytes"], pins["mod"]["sha256"]),
                         (104760, "2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6"))
        self.assertEqual((pins["pack"]["bytes"], pins["pack"]["sha256"]),
                         (84032, "55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc"))
        self.assertEqual(pins["bundle"]["bytes"], 130396)
        self.assertEqual(pins["core"]["bytes"] + pins["req"]["bytes"] + pins["guard"]["bytes"] + pins["mod"]["bytes"],
                         pins["bundle"]["bytes"])
        self.assertEqual(pins["core"]["sha256"], "f38d18eb8433aa132e30773d0936ddd3786970a29f3f1f219e96965f7f2d06af")
        self.assertEqual(pins["req"]["sha256"], "e28a10863bd9a50800023967235583d1c1f2a0d7032b442713900cb40e9b9f65")
        self.assertEqual(pins["guard"]["sha256"], "b471c99624910def3f0d315a8a6e2381e987a433774e28de8fb784c228666cc5")

    def test_bundle_equals_segment_concat_and_is_not_fix1(self):
        pins = self.manifest["pins"]
        def blob(name):
            return (REPO_ROOT / pins[name]["path"]).read_bytes()
        bundle = blob("bundle")
        self.assertEqual(bundle, blob("core") + blob("req") + blob("guard") + blob("mod"))
        self.assertEqual(len(blob("mod")), 104760)
        forbidden = self.manifest["not_allowed"]["fix1_mod"]
        self.assertNotEqual(hashlib.sha256(blob("mod")).hexdigest(), forbidden["sha256"])
        self.assertNotEqual(len(blob("mod")), forbidden["bytes"])

    def test_host_runtime_launch_loader_is_pinned_for_root_bringup(self):
        pins = self.manifest["pins"]
        payload_pin = pins["host_payload"]
        path = REPO_ROOT / payload_pin["path"]
        self.assertTrue(path.is_file())
        data = path.read_bytes()
        self.assertEqual(len(data), 440)
        self.assertEqual(hashlib.sha256(data).hexdigest(), payload_pin["sha256"])
        self.assertEqual(payload_pin["sha256"],
                         "c22deba2d43a6643c628a0dd5e7f524fa7b50dcc766fcee0eb37d667895c4b24")
        host_src = (REPO_ROOT / "assets/host/a7c_jiritsu.py").read_text(encoding="utf-8")
        m = re.search(r'LAUNCH_SHA256\s*=\s*"([0-9a-f]{64})"', host_src)
        self.assertIsNotNone(m)
        self.assertEqual(m.group(1), payload_pin["sha256"])
        self.assertIn('"payload", "launch.so"', host_src)

    def test_tampering_any_shipped_pin_fails_closed(self):
        # Test the verifier in memory, never modifying the real repository.
        with tempfile.TemporaryDirectory(prefix="ovl24_tamper_") as td:
            root = Path(td)
            for pin in self.manifest["pins"].values():
                target = root / pin["path"]
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes((REPO_ROOT / pin["path"]).read_bytes())
            rec = self.pf.verify_assets(root, self.manifest)
            self.assertTrue(rec["ok"], rec["errors"])
            target = root / self.manifest["pins"]["mod"]["path"]
            target.write_bytes(target.read_bytes()[:-1] + b"\x00")
            rec = self.pf.verify_assets(root, self.manifest)
            self.assertFalse(rec["ok"])
            self.assertFalse(rec["files"]["mod"]["ok"])
            # A changed bundle segment must also break layout equality.
            target.write_bytes((REPO_ROOT / self.manifest["pins"]["mod"]["path"]).read_bytes())
            target = root / self.manifest["pins"]["bundle"]["path"]
            target.write_bytes(target.read_bytes() + b"x")
            rec = self.pf.verify_assets(root, self.manifest)
            self.assertFalse(rec["ok"])
            self.assertFalse(rec["files"]["bundle_layout"]["ok"])

    def test_cold_gate_good_and_wrong_pid_or_hot(self):
        good = self.good_snapshot()
        self.assertTrue(self.pf.evaluate_pnp(good)["ok"])
        hot = self.good_snapshot()
        hot["sony_usb"].append({"pid": "0336", "status": "OK", "problem": 0,
                                "device_class": "libusb-win32 devices", "service": "libusb0"})
        self.assertFalse(self.pf.evaluate_pnp(hot)["ok"])
        other = self.good_snapshot()
        other["sony_usb"][0]["pid"] = "0D2B"
        self.assertFalse(self.pf.evaluate_pnp(other)["ok"])
        extra = self.good_snapshot()
        extra["sony_usb"].append({"pid": "0994", "status": "OK", "problem": 0,
                                  "device_class": "USB", "service": "usbccgp"})
        self.assertFalse(self.pf.evaluate_pnp(extra)["ok"])

    def test_cold_gate_requires_status_problem_class_service_name_and_single_instance(self):
        mutations = {
            "status": "Error", "problem": 28, "device_class": "USB", "service": "WinUSB",
            "friendly_name": "Some other device", "pid": "0D2B",
        }
        for key, val in mutations.items():
            bad = self.good_snapshot()
            bad["sony_usb"][0][key] = val
            self.assertFalse(self.pf.evaluate_pnp(bad)["ok"], key)
        two = self.good_snapshot()
        two["sony_usb"].append(copy.deepcopy(self.good_row))
        self.assertFalse(self.pf.evaluate_pnp(two)["ok"])
        zero = self.good_snapshot()
        zero["sony_usb"] = []
        self.assertFalse(self.pf.evaluate_pnp(zero)["ok"])
        busy = self.good_snapshot()
        busy["runner_processes"] = [{"pid": 1234, "name": "python.exe"}]
        self.assertFalse(self.pf.evaluate_pnp(busy)["ok"])

    def test_postrun_gate_requires_one_healthy_0336_and_no_0d29(self):
        good = {
            "schema": "ovl24-fix2-pnp-probe-v1",
            "sony_usb": [{"pid": "0336", "friendly_name": "Sony USB Device", "status": "OK",
                          "problem": 0, "device_class": "libusb-win32 devices",
                          "service": "libusb0", "present": True,
                          "instance_redacted": "USB\\VID_054C&PID_0336\\<redacted>"}],
            "runner_processes": [], "usb_was_opened": False,
        }
        self.assertTrue(self.pf.evaluate_postrun_pnp(good)["ok"])
        bad = copy.deepcopy(good)
        bad["sony_usb"][0]["service"] = ""
        self.assertFalse(self.pf.evaluate_postrun_pnp(bad)["ok"])
        bad = copy.deepcopy(good)
        bad["sony_usb"].append(copy.deepcopy(self.good_row))
        self.assertFalse(self.pf.evaluate_postrun_pnp(bad)["ok"])
        bad = copy.deepcopy(good)
        bad["sony_usb"] = []
        self.assertFalse(self.pf.evaluate_postrun_pnp(bad)["ok"])

    def test_pnp_probe_source_is_read_only_and_redacts_instance_suffix(self):
        text = (REPO_ROOT / "scripts" / "pnp_probe.ps1").read_text(encoding="utf-8")
        self.assertIn("Get-PnpDevice -PresentOnly", text)
        self.assertIn("<redacted>", text)
        self.assertNotIn("StartSenser", text)
        self.assertNotIn("Set-PnpDevice", text)
        self.assertNotIn("pnputil", text.lower())


if __name__ == "__main__":
    unittest.main(verbosity=2)
