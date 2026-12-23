#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Host-only runner unit tests.  USB modules are replaced with local stubs."""
from __future__ import annotations

import importlib.util
import json
import os
import shutil
import sys
import tempfile
import types
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
RUNNER_PATH = REPO_ROOT / "scripts" / "firstlight_ovl24_fix2.py"

STUB_JT = '''\
import os
EXPECTED_VERSION = b"39119_08.2026013101"
SVC_PID = 0x0336
MSC_PID = 0x0D29
STATE_FILE = os.environ.get("OVL24_HOST_STATE_FILE", "")
LOG_DIR = os.environ.get("OVL24_RUNS_DIR", ".")
class Log:
    def __init__(self, *args, **kwargs): pass
    def __call__(self, *args, **kwargs): return None
    def record(self, **kwargs): return None
    def save(self): return "stub-log"
'''

STUB_USB = '''\
class UsbLock:
    def __init__(self, *args, **kwargs): self.held = False
    def acquire(self): self.held = True; return True
    def release(self): self.held = False
'''


def mk_precheck(exists: bool, size=None, sha=None, dir_missing=False, mount_tmpfs=False):
    directory = ("ls: /tmp/images: No such file or directory" if dir_missing
                 else "drwxr-xr-x    2 0        0             4096 Dec 20 20:00 /tmp/images")
    lines = ["__PACK_DIR__", directory, "__PACK_LIST_PRE__", "total 100",
             "drwxr-xr-x    2 0        0             4096 Dec 20 20:00 .",
             "drwxr-xr-x   22 0        0             4096 Dec 20 20:00 ..",
             "-rw-r--r--    1 0        0          1150740 Dec 20 20:00 MYINGH~1.LTT",
             "-rw-r--r--    1 0        0          2054740 Dec 20 20:00 MYINGH~2.LTT",
             "-rw-r--r--    1 0        0           619664 Dec 20 20:00 SONY_D~1.TTF",
             "__PACK_TARGET__"]
    if exists:
        lines += ["PACK_EXISTS=1", "-rw-r--r--    1 0        0           %7d Dec 20 20:00 /tmp/images/a7c2_ui.pack" % (size or 0),
                  "PACK_REGULAR=1", "%d /tmp/images/a7c2_ui.pack" % (size or 0),
                  "%s  /tmp/images/a7c2_ui.pack" % (sha or "0" * 64)]
    else:
        lines += ["PACK_EXISTS=0"]
    lines += ["__PACK_MOUNT__",
              ("tmpfs /tmp tmpfs rw 0 0" if mount_tmpfs
               else "/dev/nflasha10 /tmp vfat rw,sync,dirsync,noatime 0 0"),
              "__PACK_PRE_END__"]
    return "\n".join(lines) + "\n"


def mk_readback(size, sha, alter_font=False, target_regular=True):
    font_line = ("-rw-r--r--    1 0        0          1150741 Dec 20 20:00 MYINGH~1.LTT"
                 if alter_font else
                 "-rw-r--r--    1 0        0          1150740 Dec 20 20:00 MYINGH~1.LTT")
    lines = ["__PACK_POST__", "__PACK_KEY__", "__PACK_LIST_POST__", "total 184",
             "drwxr-xr-x    2 0        0             4096 Dec 20 20:01 .",
             "drwxr-xr-x   22 0        0             4096 Dec 20 20:00 ..", font_line,
             "-rw-r--r--    1 0        0          2054740 Dec 20 20:00 MYINGH~2.LTT",
             "-rw-r--r--    1 0        0           619664 Dec 20 20:00 SONY_D~1.TTF",
             "-rw-r--r--    1 0        0            84032 Dec 20 20:01 a7c2_ui.pack",
             "__PACK_POST_END__"]
    return "\n".join(lines) + "\n"


def mk_post_section(size, sha, target_regular=True):
    return "\n".join([
        "__PACK_POST__",
        "-rw-r--r--    1 0        0            84032 Dec 20 20:01 /tmp/images/a7c2_ui.pack",
        "PACK_REGULAR=1" if target_regular else "PACK_REGULAR=0",
        "%d /tmp/images/a7c2_ui.pack" % size,
        "%s  /tmp/images/a7c2_ui.pack" % sha,
        "__PACK_LIST_POST__", "total 184",
        "drwxr-xr-x    2 0        0             4096 Dec 20 20:01 .",
        "drwxr-xr-x   22 0        0             4096 Dec 20 20:00 ..",
        "-rw-r--r--    1 0        0          1150740 Dec 20 20:00 MYINGH~1.LTT",
        "-rw-r--r--    1 0        0          2054740 Dec 20 20:00 MYINGH~2.LTT",
        "-rw-r--r--    1 0        0           619664 Dec 20 20:00 SONY_D~1.TTF",
        "-rw-r--r--    1 0        0            84032 Dec 20 20:01 a7c2_ui.pack",
        "__PACK_POST_END__",
    ]) + "\n"


class FakeJT:
    def __init__(self):
        self.put = []
        self.rm = []

    def guard_write_path(self, path, allow_outside_tmp=False):
        return path

    def put_file(self, cam, remote, data, log=None, allow_outside_tmp=False):
        self.put.append((remote, len(data), allow_outside_tmp))

    def rm_file(self, cam, remote, log=None, allow_outside_tmp=False):
        self.rm.append((remote, allow_outside_tmp))


class RunnerOfflineTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.td = tempfile.TemporaryDirectory(prefix="ovl24_runner_test_")
        cls.tmp = Path(cls.td.name)
        cls.stub = cls.tmp / "host_stub"
        cls.stub.mkdir()
        (cls.stub / "a7c_jiritsu.py").write_text(STUB_JT, encoding="utf-8")
        (cls.stub / "usb_lock.py").write_text(STUB_USB, encoding="utf-8")
        cls.old_env = {k: os.environ.get(k) for k in (
            "OVL24_HOST_RUNTIME", "OVL24_RUNS_ROOT", "OVL24_RUNS_DIR",
            "OVL24_HOST_STATE_FILE", "A7C_USB_LOCK_DIR", "PYTHONDONTWRITEBYTECODE")}
        os.environ["OVL24_HOST_RUNTIME"] = str(cls.stub)
        os.environ["OVL24_RUNS_ROOT"] = str(cls.tmp / "runs")
        os.environ["OVL24_RUNS_DIR"] = str(cls.tmp / "runs" / "session-test")
        os.environ["PYTHONDONTWRITEBYTECODE"] = "1"
        spec = importlib.util.spec_from_file_location("ovl24_fix2_runner_test", RUNNER_PATH)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        cls.m = mod
        cls.real_old_sha = mod.OLD_PIN_PACK_SHA
        cls.responses = {}

    @classmethod
    def tearDownClass(cls):
        for key, value in cls.old_env.items():
            if value is None:
                os.environ.pop(key, None)
            else:
                os.environ[key] = value
        cls.td.cleanup()

    def setUp(self):
        m = self.m
        m.EVENTS.clear()
        m.EV6 = str(self.tmp / "runs" / "session-test")
        m.CAMFILES = str(Path(m.EV6) / "camera-files")
        Path(m.EV6).mkdir(parents=True, exist_ok=True)
        Path(m.CAMFILES).mkdir(parents=True, exist_ok=True)
        m.PACK_INFO = {}
        m.INSTALL_USED = 0
        m.OLD_PIN_PACK_SHA = self.real_old_sha
        self.responses = {}
        self.fjt = FakeJT()
        m.jt = self.fjt
        m.run_step = lambda shell, tag, cmd, expect_rc=None, timeout=None: (True, self.responses[tag])

    def test_f5_predicate_requires_all_five_fields(self):
        m = self.m
        good = m.judge_state("STATE hooks=stock v1_build=-1 shim=zero\nMLV2_RESULT=0 changed=0\n")
        self.assertTrue(good["is_stock_zero"])
        for text in (
            "STATE hooks=v2 v1_build=-1 shim=shim\nMLV2_RESULT=0 changed=0\n",
            "STATE hooks=stock v1_build=0 shim=zero\nMLV2_RESULT=0 changed=0\n",
            "STATE hooks=stock v1_build=-1 shim=zero\nMLV2_RESULT=1 changed=0\n",
            "STATE hooks=stock v1_build=-1 shim=zero\nMLV2_RESULT=0 changed=1\n",
        ):
            self.assertFalse(m.judge_state(text)["is_stock_zero"], text)

    def test_fix2_local_assets_and_bundle_segments(self):
        rec = self.m.local_assets()
        self.assertTrue(rec["guard"]["pinned"])
        self.assertTrue(rec["bundle"]["pinned"])
        self.assertTrue(rec["mod_file"]["pinned"])
        self.assertTrue(rec["pack_file"]["pinned"])
        self.assertTrue(rec["watchdog"]["pinned"])
        self.assertTrue(rec["script23"]["pinned"])
        self.assertEqual(set(rec["bundle_segments"]), {"core", "req", "guard", "mod"})
        self.assertTrue(all(x["pinned"] for x in rec["bundle_segments"].values()))
        self.assertEqual(rec["mod_file"]["bytes"], 104760)

    def test_owner_no_return_note_is_battery_cold_restart(self):
        note = self.m.OWNER_NO_RETURN_NOTE
        self.assertIn("拔电池等待 10 秒", note)
        self.assertIn("不得补 install", note)
        self.assertIn("host no-return 不等于安装失败或成功", note)
        self.assertIn("不是 GO", note)

    def test_runtime_helper_install_classification_is_strict(self):
        r3 = self.m.r3
        good = r3.parse_install(
            "INSTALL_RC=0\nBASES_OK=1\nMLV2_RESULT=0 changed=1\n"
            "INSTALLED shim=shim hooks=v2\n")
        good.update({"install_rc": 0, "bases_ok": 1})
        self.assertEqual(r3.install_verdict(good), "success")
        already = r3.parse_install(
            "INSTALL_RC=0\nMLV2_RESULT=0 changed=0\nALREADY_INSTALLED\n")
        already["install_rc"] = 0
        self.assertEqual(r3.install_verdict(already), "already")
        bad = r3.parse_install("INSTALL_RC=0\nMLV2_RESULT=0 changed=0\n")
        bad["install_rc"] = 0
        self.assertEqual(r3.install_verdict(bad), "fail")
        frozen = r3.parse_install("INSTALL_RC=1\nMLV2_RESULT=-97\n")
        frozen["install_rc"] = 1
        self.assertEqual(r3.install_verdict(frozen), "freeze_blocked")
        # A positive RC must never be rescued by a stale installed line.
        rc_bad = r3.parse_install(
            "INSTALL_RC=1\nMLV2_RESULT=0 changed=1\nINSTALLED shim=shim hooks=v2\n")
        rc_bad["install_rc"] = 1
        self.assertEqual(r3.install_verdict(rc_bad), "fail")

    def test_pack_absent_ok_then_exact_readback(self):
        m = self.m
        self.responses["P0-pack-precheck"] = mk_precheck(False)
        self.assertTrue(m.pack_precheck(None))
        self.assertEqual(m.PACK_INFO["update_mode"], "fresh-absent")
        self.responses["P1-pack-target-recheck"] = "PACK_NOW_EXISTS=0\n"
        self.responses["P1b-pack-readback"] = mk_post_section(m.PIN_PACK_SIZE, m.PIN_PACK_SHA)
        self.assertTrue(m.pack_place_and_verify(None, None))
        self.assertEqual(m.PACK_INFO["state"], "verified")
        self.assertTrue(m.PACK_INFO["created_by_this_run"])
        self.assertIs(m.PACK_INFO["other_entries_unchanged"], True)
        self.assertEqual(self.fjt.put, [("/tmp/images/a7c2_ui.pack", 84032, True)])
        self.assertEqual(self.fjt.rm, [])

    def test_pack_conflict_and_unknown_change_never_write(self):
        m = self.m
        self.responses["P0-pack-precheck"] = mk_precheck(True, 123, "0" * 64)
        self.assertFalse(m.pack_precheck(None))
        self.assertFalse(m.pack_place_and_verify(None, None))
        self.assertEqual(self.fjt.put, [])
        self.assertEqual(self.fjt.rm, [])
        self.assertEqual(m.PACK_INFO["state"], "conflict-or-bad-target")

    def test_pack_fix2_old_exact_unchanged_path_reuses_without_write(self):
        m = self.m
        self.responses["P0-pack-precheck"] = mk_precheck(True, m.PIN_PACK_SIZE, m.PIN_PACK_SHA)
        self.assertTrue(m.pack_precheck(None))
        self.assertEqual(m.PACK_INFO["update_mode"], "update-verify-reuse-unchanged")
        self.assertFalse(m.PACK_INFO["write_permitted"])
        self.responses["P1b-pack-readback"] = mk_post_section(m.PIN_PACK_SIZE, m.PIN_PACK_SHA)
        self.assertTrue(m.pack_place_and_verify(None, None))
        self.assertFalse(m.PACK_INFO["created_by_this_run"])
        self.assertFalse(m.PACK_INFO["replaced_by_this_run"])
        self.assertEqual(m.PACK_INFO["write_action"], "reuse-no-write-exact-hash-verified")
        self.assertEqual(self.fjt.put, [])
        self.assertEqual(self.fjt.rm, [])

    def test_pack_changed_branch_requires_fresh_old_pin_recheck_and_no_delete(self):
        m = self.m
        old = "a" * 64
        m.OLD_PIN_PACK_SHA = old
        self.responses["P0-pack-precheck"] = mk_precheck(True, m.PIN_PACK_SIZE, old)
        self.assertTrue(m.pack_precheck(None))
        self.assertEqual(m.PACK_INFO["update_mode"], "update-replace-exact-old")
        # First, a mismatch on the immediate old-pin recheck refuses before write.
        self.responses["P1-update-old-pin-recheck"] = (
            "PACK_NOW_EXISTS=1\nPACK_NOW_REGULAR=1\n84032 /tmp/images/a7c2_ui.pack\n" + "b" * 64 + "  /tmp/images/a7c2_ui.pack\n")
        self.assertFalse(m.pack_place_and_verify(None, None))
        self.assertEqual(self.fjt.put, [])
        self.assertEqual(self.fjt.rm, [])
        self.assertEqual(m.PACK_INFO["state"], "old-pin-recheck-mismatch-no-write")
        # Then the exact old pin is confirmed and put_file targets only the exact path.
        self.responses["P0-pack-precheck"] = mk_precheck(True, m.PIN_PACK_SIZE, old)
        self.assertTrue(m.pack_precheck(None))
        self.responses["P1-update-old-pin-recheck"] = (
            "PACK_NOW_EXISTS=1\nPACK_NOW_REGULAR=1\n84032 /tmp/images/a7c2_ui.pack\n" + old + "  /tmp/images/a7c2_ui.pack\n")
        self.responses["P1b-pack-readback"] = mk_post_section(m.PIN_PACK_SIZE, m.PIN_PACK_SHA)
        self.assertTrue(m.pack_place_and_verify(None, None))
        self.assertTrue(m.PACK_INFO["replaced_by_this_run"])
        self.assertEqual(self.fjt.put, [("/tmp/images/a7c2_ui.pack", 84032, True)])
        self.assertEqual(self.fjt.rm, [])

    def test_pack_readback_requires_exact_hash_regular_and_directory_unchanged(self):
        m = self.m
        self.responses["P0-pack-precheck"] = mk_precheck(False)
        self.assertTrue(m.pack_precheck(None))
        self.responses["P1-pack-target-recheck"] = "PACK_NOW_EXISTS=0\n"
        self.responses["P1b-pack-readback"] = mk_post_section(m.PIN_PACK_SIZE, "f" * 64)
        self.assertFalse(m.pack_place_and_verify(None, None))
        self.assertEqual(m.PACK_INFO["state"], "readback-mismatch")
        self.responses["P0-pack-precheck"] = mk_precheck(False)
        self.assertTrue(m.pack_precheck(None))
        self.responses["P1-pack-target-recheck"] = "PACK_NOW_EXISTS=0\n"
        changed = mk_post_section(m.PIN_PACK_SIZE, m.PIN_PACK_SHA).replace(
            "1150740 Dec 20 20:00 MYINGH~1.LTT", "1150741 Dec 20 20:00 MYINGH~1.LTT")
        self.responses["P1b-pack-readback"] = changed
        self.assertFalse(m.pack_place_and_verify(None, None))
        self.assertIs(m.PACK_INFO["other_entries_unchanged"], False)

    def test_pack_readback_unknown_other_listing_is_fail_closed(self):
        m = self.m
        self.responses["P0-pack-precheck"] = mk_precheck(False)
        self.assertTrue(m.pack_precheck(None))
        # Simulate an unparseable pre-listing: the comparison is unknown, so
        # even a matching target hash must not be accepted.
        m.PACK_INFO["pre_other_lines"] = None
        self.responses["P1-pack-target-recheck"] = "PACK_NOW_EXISTS=0\n"
        self.responses["P1b-pack-readback"] = mk_post_section(m.PIN_PACK_SIZE, m.PIN_PACK_SHA)
        self.assertFalse(m.pack_place_and_verify(None, None))
        self.assertIsNone(m.PACK_INFO["other_entries_unchanged"])
        self.assertEqual(m.PACK_INFO["state"], "readback-mismatch")

    def test_pack_target_appearing_after_absent_precheck_refuses_write(self):
        m = self.m
        self.responses["P0-pack-precheck"] = mk_precheck(False)
        self.assertTrue(m.pack_precheck(None))
        self.responses["P1-pack-target-recheck"] = "PACK_NOW_EXISTS=1\n"
        self.assertFalse(m.pack_place_and_verify(None, None))
        self.assertEqual(self.fjt.put, [])
        self.assertEqual(m.PACK_INFO["state"], "target-appeared-no-overwrite")

    def test_pack_rollback_is_exact_and_only_for_created_file(self):
        m = self.m
        self.responses["P0-pack-precheck"] = mk_precheck(False)
        self.assertTrue(m.pack_precheck(None))
        self.responses["P1-pack-target-recheck"] = "PACK_NOW_EXISTS=0\n"
        self.responses["P1b-pack-readback"] = mk_post_section(m.PIN_PACK_SIZE, m.PIN_PACK_SHA)
        self.assertTrue(m.pack_place_and_verify(None, None))
        m.rollback_pack_exact(None, "unit-test")
        self.assertEqual(self.fjt.rm, [("/tmp/images/a7c2_ui.pack", True)])
        # A reused pre-existing file is never removed by rollback.
        self.fjt2 = FakeJT()
        m.jt = self.fjt2
        m.PACK_INFO = {"created_by_this_run": False}
        m.rollback_pack_exact(None, "unit-test-reused")
        self.assertEqual(self.fjt2.rm, [])


if __name__ == "__main__":
    unittest.main(verbosity=2)
