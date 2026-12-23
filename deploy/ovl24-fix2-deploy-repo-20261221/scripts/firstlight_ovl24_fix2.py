#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""firstlight_ovl24_fix2.py — OVL24-fix2 authorized single update deployment.

Derived from the preserved fix1-era runner (archived separately). Gate functions are
byte-identical to fix1; only the product version/pins, output tag, owner note,
and portable asset/runtime paths were updated for the independent fix2 handoff.
Install cap=1 / 60s no-return / no retry / no automatic keys / cold 0D29->0336 /
version lock / four-piece readback / 23-step BASES_OK / F5 stock-zero gates are
inherited unchanged from the fix1 runner.
产品：A7CII OVL24 Parent Context fix2 mod 104,760 B sha256 2210e24a...c189b6；
bundle 130,396 B sha256 b0154d00...a82a9 (core/req/guard unchanged, fix2 mod new)；
pack 84,032 B sha256 55b4ccba...b938fc unchanged and reused after exact old-pin camera readback.
QEMU/host evidence only; fix2 is a candidate awaiting real-device acceptance, NOT GO.

保留的硬约束：
  * 传输层不调用 jt.service_session（其兜底会发 StopSenser）。direct_service_session 只做
    「0x0D29 直接切 0x0336」；遇到热 0x0336 在认证/任何相机写入前立即 SystemExit 停止，
    绝不热认证、绝不调用 StopSenser、绝不做恢复回退。
  * install 只发一次（INSTALL_USED 上限 1，不重试）；硬预算 60s：发 go 同刻装 absolute-deadline
    读包装，任何无数据读到 60s 截止点失败 -> no-return，不二次 install。
  * 主机 no-return 不等于安装失败或成功；安装后保持部署态，不补 install、不卸载 /tmp_bt、不删除现场。
  * 固件版本锁 39119_08.2026013101；F5 硬门禁：安装前 check 必须 stock/zero，否则立即停止且不 install。
  * 四件上传回读尺寸/SHA/FNV 全中；23 步 staging 与 BASES_OK；SD 看门狗双快照；I0 三日志清零回读。
  * 不自动 MENU/ON/PLAY/S1/ENTER/导航/触控；不热认证 0x0336；不 StopSenser。
  * 失败分支：install 日志 + req 头 + guard check 原文；能拉则拉，通道已死则记录 service channel dead。
"""
from __future__ import annotations

import hashlib
import json
import os
import re
import shutil
import sys
import time
import traceback
import types
from contextlib import contextmanager
from datetime import datetime


def fnv1a32(data: bytes) -> int:
    h = 0x811C9DC5
    for b in data:
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


DEPLOY_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RUNS_ROOT = os.path.abspath(os.environ.get("OVL24_RUNS_ROOT")
                            or os.path.join(DEPLOY_ROOT, "runs"))
EVP = os.path.join(DEPLOY_ROOT, "evidence")
EV6 = os.path.abspath(os.environ.get("OVL24_RUNS_DIR")
                      or os.path.join(RUNS_ROOT, "session"))
HOST_RUNTIME = os.environ.get("OVL24_HOST_RUNTIME") or os.path.join(
    DEPLOY_ROOT, "assets", "host"
)
BUNDLE_LOCAL = os.path.join(DEPLOY_ROOT, "assets", "bundle", "ovl24-bundle.bin")
MOD_LOCAL = os.path.join(DEPLOY_ROOT, "assets", "mod", "MenuOverlay.mod")
PACK_LOCAL = os.path.join(DEPLOY_ROOT, "assets", "pack", "a7c2_ui.pack")
WATCHDOG_LOCAL = os.path.join(DEPLOY_ROOT, "assets", "runtime", "a7c_sd_watchdog.sh")
RUN3DIR = os.path.join(DEPLOY_ROOT, "assets", "runtime")
TAG = "firstlight-ovl24-fix2"

OWNER_NOTE = (
    "【机主最小人工测试】runner 结束后只拔 USB，不拔电池、不让相机自动关机；不要重连电脑、不要补 install。"
    "fix2 最小复测（候选，未实机验收，不得写 GO）：保持 OFF 起步，在原厂 Mods 页确认 A7CII OVL24 Parent Context 为 OFF，原厂菜单/我的菜单基线正常；"
    "只手动 ON 一次 → 我的菜单父层：RIGHT=展开/进入、LEFT=折叠/返回；"
    "进入模块化页面 hub 与只读单 A：RIGHT 进入/重入，LEFT 从 A 返回 hub 再返回父层，并重复一次进入/重入；"
    "其他原厂栏目只按方向路径观察 canonical 恢复，不遍历；UI 与 1/2/3/4/5 数字应保持 fix1 实机已见状态（如实记录，不承诺字体）；"
    "仅测 A，不遍历全部只读项，不测 progress/adjust；不做资源缺失破坏性测试、不测触控；异常立即停，不补 install。"
    "任何卡死/黑屏/异常重启：立即停止，拔电池等待 10 秒救机；同冷会话禁止补 install、禁止连续重试；之后只读取证。"
    "没有机主实机目验，不得宣称实机 GO。"
)
OWNER_NO_RETURN_NOTE = (
    "【host no-return 安全停止】host 在 60 秒预算内没有收到 install 返回；不得补 install、重跑 runner、"
    "不得自动清理或卸载。请机主立即停止操作，仅由机主拔电池等待 10 秒再装回冷启；"
    "冷启后按 docs/ACCEPTANCE.md 人工检查，后续动作仅由机主执行。"
    "host no-return 不等于安装失败或成功；即使持久 flash 日志看似完成，也只是待核实的相机侧证据，"
    "fix2 仍是待实机验收候选，不是 GO。"
)
SCRIPT23 = os.path.join(DEPLOY_ROOT, "scripts", "mount-script-3a-steps1-23.sh")
CAMFILES = os.path.join(EV6, "camera-files")

os.makedirs(EV6, exist_ok=True)
os.makedirs(CAMFILES, exist_ok=True)
# Shared lock/state paths live outside the per-run evidence directory so
# evidence rotation can never hide a concurrent lock or a stale ready marker.
os.environ.setdefault("A7C_USB_LOCK_DIR", os.path.join(RUNS_ROOT, "locks"))
os.environ.setdefault("OVL24_HOST_STATE_FILE", os.path.join(RUNS_ROOT, "state", "root.json"))
if not os.path.isfile(os.path.join(HOST_RUNTIME, "a7c_jiritsu.py")) or not os.path.isfile(
    os.path.join(HOST_RUNTIME, "usb_lock.py")
):
    raise SystemExit(
        "host runtime missing: set OVL24_HOST_RUNTIME to the reviewed directory "
        "containing a7c_jiritsu.py and usb_lock.py"
    )
sys.path.insert(0, RUN3DIR)
sys.path.insert(0, HOST_RUNTIME)

import firstlight_run3 as r3              # noqa: E402  — run3 引擎/常量
PIN_BUNDLE_SIZE = 130396
PIN_BUNDLE_SHA = "b0154d00705f2519890c3b5510875621f55edd3713823389d24164665eaa82a9"
PIN_BUNDLE_FNV = "d0d5f5f3"
PIN_CORE_SIZE = 11032
PIN_CORE_SHA = "f38d18eb8433aa132e30773d0936ddd3786970a29f3f1f219e96965f7f2d06af"
PIN_CORE_FNV = "01dfa030"
PIN_REQ_SIZE = 1168
PIN_REQ_SHA = "e28a10863bd9a50800023967235583d1c1f2a0d7032b442713900cb40e9b9f65"
PIN_REQ_FNV = "12e386f8"
PIN_GUARD_SIZE = 13436
PIN_GUARD_SHA = "b471c99624910def3f0d315a8a6e2381e987a433774e28de8fb784c228666cc5"
PIN_GUARD_FNV = "87d13be7"
PIN_MOD_SIZE = 104760
PIN_MOD_SHA = "2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6"
PIN_MOD_FNV = "90e1e169"
PIN_PACK_SIZE = 84032
PIN_PACK_SHA = "55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc"
PIN_PACK_FNV = "393ded2c"
PIN_WATCHDOG_SHA = "dbb1898eff73382b8aaa35f4cc29362845b8930b3ab7acb205ac63cdfd71c1fe"
# Previous first-deploy product pins: read-only audit anchors for the update.
OLD_PIN_MOD_SIZE = 103620
OLD_PIN_MOD_SHA = "43d7c54c21572565c1b5ec4d2cf4d035bcb11672174956b32c65e31fa91af658"
OLD_PIN_MOD_FNV = "908c31c0"
OLD_PIN_BUNDLE_SIZE = 129256
OLD_PIN_BUNDLE_SHA = "aabd82caddb35eb79d33791e8c3c482c48f8d60eb4b1df29bd9f0e40a2a22c9c"
OLD_PIN_BUNDLE_FNV = "3889d19e"
OLD_PIN_PACK_SIZE = 84032
OLD_PIN_PACK_SHA = "55b4ccbabefcd6b36bf77a825d10ff6604ad0d92f56a3b05dd5eca4551b938fc"
PIN_SCRIPT23_SHA = "43497c3f60aed74f14a0fd519aed74b7571d434abb29808c1707023f9ac7208c"
PACK_DIR_REMOTE = "/tmp/images"
PACK_REMOTE = "/tmp/images/a7c2_ui.pack"
r3.PIN_BUNDLE_SHA = PIN_BUNDLE_SHA  # OVL24-fix2 bundle (same core+req+guard + fix2 mod)

STAGED_PINS = {
    "/tmp_bt/mlv2/core.bin": {"size": PIN_CORE_SIZE, "sha256": PIN_CORE_SHA, "fnv": PIN_CORE_FNV},
    "/tmp_bt/mlv2.req": {"size": PIN_REQ_SIZE, "sha256": PIN_REQ_SHA, "fnv": PIN_REQ_FNV},
    "/tmp_bt/mlv2_guard": {"size": PIN_GUARD_SIZE, "sha256": PIN_GUARD_SHA, "fnv": PIN_GUARD_FNV},
    "/tmp_bt/mods/MenuOverlay.mod": {"size": PIN_MOD_SIZE, "sha256": PIN_MOD_SHA, "fnv": PIN_MOD_FNV},
}


# run50: rebuild all post-install expectations from the NEW req, not run3's
# old 1,096-byte shim.  Guard relocations are part of the ML2Q protocol.
REQ18 = os.path.join(DEPLOY_ROOT, "assets", "runtime", "mlv2.req")
req18 = open(REQ18, "rb").read()
if len(req18) != PIN_REQ_SIZE or hashlib.sha256(req18).hexdigest() != PIN_REQ_SHA:
    raise SystemExit("LOCAL REQ NOT PINNED — refuse to start")
assert int.from_bytes(req18[:4], "little") == 0x5132484D and int.from_bytes(req18[4:8], "little") == 2
shim_size18 = int.from_bytes(req18[12:16], "little")
entries18 = [int.from_bytes(req18[16 + 4*i:20 + 4*i], "little") for i in range(3)]
shim18 = bytearray(req18[48:48 + shim_size18])
pos18 = 48 + shim_size18
nrel18 = int.from_bytes(req18[pos18:pos18 + 4], "little")
for i in range(nrel18):
    rel = int.from_bytes(req18[pos18 + 4 + 4*i:pos18 + 8 + 4*i], "little")
    off, kind = rel & 0x3FFFFFFF, rel >> 30
    bias = 0x00CBA000 if kind else 0xFE9AC000
    word = int.from_bytes(shim18[off:off + 4], "little")
    shim18[off:off + 4] = ((word + bias) & 0xFFFFFFFF).to_bytes(4, "little")
assert shim_size18 == 1052 and nrel18 == 16
runtime_entries18 = [0x0400E800 + (x - 0x05662800) for x in entries18]
assert runtime_entries18 == [0x0400EB21, 0x0400EB71, 0x0400EB81]
r3.EXPECT["cave_head"] = bytes(shim18[:32]).hex()
r3.EXPECT["cave_tail"] = bytes(shim18[-32:]).hex()
# run50 read-only probe fix: r3.REGIONS entries are (bs, skip_blocks, count_blocks).
# The tail offset below is a BYTE address; busybox dd uses bs=4, so skip
# must be the 4-byte block index (the template previously passed the byte address).
cave_tail_byte18 = 0x0400E800 + shim_size18 - 32
assert cave_tail_byte18 % 4 == 0, hex(cave_tail_byte18)
r3.REGIONS["cave_tail"] = (4, cave_tail_byte18 // 4, 8)
r3.EXPECT["sr"] = (bytes.fromhex("dff800f0") + runtime_entries18[0].to_bytes(4, "little")
                    + bytes.fromhex("00bf00bf00bf00bf")).hex()
r3.EXPECT["rf"] = (bytes.fromhex("dff800f0") + runtime_entries18[1].to_bytes(4, "little")
                    + bytes.fromhex("00bf00bf00bf4ff0")).hex()
r3.EXPECT["oi"] = (bytes.fromhex("dff800f0") + runtime_entries18[2].to_bytes(4, "little")
                    + bytes.fromhex("2de9f043")).hex()
import a7c_jiritsu as jt                  # noqa: E402
from usb_lock import UsbLock              # noqa: E402

r3.EV = EV6
r3.CAMFILES = CAMFILES
jt.LOG_DIR = os.path.join(EV6, "mother-logs")
os.makedirs(jt.LOG_DIR, exist_ok=True)
r3.log = jt.Log(TAG)
log = r3.log

# ---------------------------------------------------------------- constants / state

INSTALL_BUDGET_S = 60.0        # 用户铁律 3 / 简报 §3：60s 无返回即停
POST_FAIL_PULL_S = 10.0        # no-return 后只读一次持久 flash 日志的预算（不重试 install）
SURVIVAL_S = 8
OVL_GRACE_S = 60               # 仅日志未出现时的只读等待窗（不重试 install）
OVL_POLL_S = 5
PRE_CMD_TIMEOUT = 30
DEFAULT_STEP_TIMEOUT = 60

EVENTS: list[dict] = []
PHASES: list[str] = []
FREEZE_POINT: dict | None = None
INSTALL_USED = 0
INSTALL_INFO: dict | None = None
STATE_INFO: dict | None = None
LIGHTUP: dict | None = None
PRECHECK: dict = {}
PATH_KIND: str | None = None       # cold-direct-0D29 / hot-0336
PATH_TAKEN: str | None = None
CHANNEL_DEAD = False
SHELL = None
RAM = None
REQ_HEADER_RAW = ""
PRE_INSTALL_CHECK_RAW = ""
INSTALL_RAW_OUT = ""
POST_FAIL_PULL_INFO: dict = {}
ACCEPTANCE_DONE = False
IM_ALIVE_T0: bool | None = None
IM_ALIVE_T8: bool | None = None
IM_ALIVE_LAST: bool | None = None
LAST_IM_RAW = ""
OVL_PROC_HITS: list[str] = []
OVL_THREAD_HITS: list[str] = []
LIBOBJ_HITS: list[str] = []
PROC_LIST: list[str] = []
LOGS_INFO: dict = {}
RB_INFO: dict = {}
MAPS_INFO: dict = {}
CLEANUP_INFO: dict = {}
PACK_INFO: dict = {}

STATE_RE = re.compile(r"STATE hooks=(\S+) v1_build=(-?\d+) shim=(\S+)")
RES_RE = re.compile(r"MLV2_RESULT=(-?\d+)(?: changed=(\d+))?")

PULLS6 = [
    ("/tmp/jiritsu/ovl5_trace.log", "ovl5_trace.log"),
    ("/tmp/jiritsu/wd-launch.log", "wd-launch.log"),
    ("/tmp/jiritsu/watchdog.alive", "watchdog.alive"),
    ("/tmp/jiritsu/a7c-watchdog/LAST-KNOWN.txt", "wd-LAST-KNOWN.txt"),
    ("/tmp/jiritsu/a7c-watchdog/heartbeat.log", "wd-heartbeat.log"),
    ("/tmp/jiritsu/a7c-watchdog/events.log", "wd-events.log"),
    ("/tmp/jiritsu/a7c-watchdog/snapshots/ovl_state-latest.log", "wd-ovl_state-latest.log"),
    ("/tmp/jiritsu/a7c-watchdog/snapshots/mod_loader-latest.log", "wd-mod_loader-latest.log"),
    ("/tmp/jiritsu/mlv2_install.log", "flash-mlv2_install.log"),
    ("/tmp/jiritsu/mlv2_install.stderr", "flash-mlv2_install.stderr"),
    ("/tmp_bt/mlv2_install.log", "mlv2_install.log"),
    ("/tmp_bt/mlv2_install.stderr", "mlv2_install.stderr"),
    ("/tmp_bt/mods/ovl_state.log", "ovl_state.log"),
    ("/tmp_bt/mods/mod_loader.log", "mod_loader.log"),
    ("/tmp_bt/mlv2/reload.result", "reload.result"),
    ("/tmp_bt/maps_post.txt", "maps_post.txt"),
    ("/tmp_bt/maps_pre.txt", "maps_pre.txt"),
    ("/tmp_bt/hook_sr_post.bin", "hook_sr_post.bin"),
    ("/tmp_bt/hook_rf_post.bin", "hook_rf_post.bin"),
    ("/tmp_bt/hook_oi_post.bin", "hook_oi_post.bin"),
    ("/tmp_bt/cave_post_head.bin", "cave_post_head.bin"),
    ("/tmp_bt/cave_post_tail.bin", "cave_post_tail.bin"),
    ("/tmp_bt/rect1_post.bin", "rect1_post.bin"),
    ("/tmp_bt/rect2_post.bin", "rect2_post.bin"),
    ("/tmp_bt/r3_rb_post.bin", "r3_rb_post.bin"),
    ("/tmp_bt/cave_pre.bin", "cave_pre.bin"),
    ("/tmp_bt/mlv2.req", "mlv2.req"),
    ("/tmp_bt/mlv2/core.bin", "core.bin"),
    ("/tmp_bt/mlv2_guard", "mlv2_guard.readback.elf"),
]

PRE_CMD = "\n".join([
    "echo __LS__; busybox ls -la /tmp_bt/ 2>&1",
    "echo __LS_MODS__; busybox ls -la /tmp_bt/mods/ 2>&1",
    "echo __MOUNT__; busybox grep ' /tmp_bt ' /proc/mounts 2>&1 || echo NOT_MOUNTED",
    "echo __GUARD__; busybox sha256sum /tmp_bt/mlv2_guard 2>&1;"
    " busybox wc -c /tmp_bt/mlv2_guard 2>&1",
    "echo __REQ__; busybox sha256sum /tmp_bt/mlv2.req 2>&1;"
    " busybox wc -c /tmp_bt/mlv2.req 2>&1",
    "echo __CORE__; busybox sha256sum /tmp_bt/mlv2/core.bin 2>&1;"
    " busybox wc -c /tmp_bt/mods/MenuOverlay.mod 2>&1",
    "echo __INSTLOG__; busybox cat /tmp_bt/mlv2_install.log 2>&1",
    "echo __PRE_END__",
])

REBUILD_CMD = (
    "busybox umount /tmp_bt 2>&1; echo UMOUNT_RC=$?;"
    " busybox mkdir -p /tmp_bt;"
    " busybox mount -t tmpfs -o size=16m,mode=0755 tmpfs /tmp_bt 2>&1;"
    " echo MOUNT_RC=$?;"
    " busybox grep ' /tmp_bt ' /proc/mounts 2>&1 || echo TMP_BT_NOT_MOUNTED"
)

# install + 立刻 post-check；stdout/stderr 分文件落持久 flash，再复制到 /tmp_bt。
# 注意：guard 二进制本身没有运行时日志开关；外层 ( set -x; ... ) 2>> 打开 shell trace。
INSTALL_CMD6 = (
    'BASES_OK=0; busybox grep -q \'^063bd000-\' /proc/162/maps'
    ' && busybox grep -q \'^0400c000-\' /proc/162/maps'
    ' && busybox grep -q \'^162a0000-\' /proc/162/maps && BASES_OK=1;'
    ' echo BASES_OK=$BASES_OK;'
    ' if [ "$BASES_OK" = 1 ]; then'
    ' : > /tmp/jiritsu/mlv2_install.log;'
    ' : > /tmp/jiritsu/mlv2_install.stderr;'
    ' ( set -x; /tmp_bt/mlv2_guard install /tmp_bt/mlv2.req'
    ' > /tmp/jiritsu/mlv2_install.log 2>> /tmp/jiritsu/mlv2_install.stderr )'
    ' 2>> /tmp/jiritsu/mlv2_install.stderr;'
    ' IRC=$?; echo INSTALL_RC=$IRC;'
    ' busybox cp /tmp/jiritsu/mlv2_install.log /tmp_bt/mlv2_install.log 2>/dev/null;'
    ' busybox cp /tmp/jiritsu/mlv2_install.stderr /tmp_bt/mlv2_install.stderr 2>/dev/null;'
    ' echo __INSTALL_LOG__; busybox cat /tmp/jiritsu/mlv2_install.log 2>&1;'
    ' echo __INSTALL_STDERR__; busybox cat /tmp/jiritsu/mlv2_install.stderr 2>&1;'
    ' echo __POSTCHECK__; /tmp_bt/mlv2_guard check /tmp_bt/mlv2.req;'
    ' echo POST_CHECK_RC=$?;'
    ' else echo INSTALL_SKIPPED_BASES; fi;'
    ' echo __INSTALL_END__'
)

A1_CMD = "\n".join([
    "echo __IMELF__",
    "IMPID=$(busybox pidof im.elf); echo PID_LIST=$IMPID",
    "busybox cat /proc/162/stat",
    "busybox grep -E 'State|Threads' /proc/162/status",
    "echo __LOGS__",
    "echo '=== ovl_state.log ==='",
    "busybox cat /tmp_bt/mods/ovl_state.log 2>/dev/null || echo NO_OVL_LOG",
    "echo '=== mod_loader.log ==='",
    "busybox cat /tmp_bt/mods/mod_loader.log 2>/dev/null || echo NO_MOD_LOADER_LOG",
    "echo '=== reload.result ==='",
    "busybox cat /tmp_bt/mlv2/reload.result 2>/dev/null || echo NO_RELOAD_RESULT",
    "echo __OVL__",
    "busybox ps 2>&1 || echo NO_PS_APPLET",
    "ps 2>&1 || echo NO_PS_CMD",
    "busybox cat /proc/162/comm",
    "busybox ls /proc/162/task | busybox wc -l",
    "echo __PROC_HITS__",
    "busybox grep -H -i -E 'ovl|mod_loader|menu' /proc/[0-9]*/comm 2>/dev/null || echo NO_OVL_NAMED_PROCESS",
    "echo __THREAD_HITS__",
    "busybox grep -H -i -E 'ovl|mod|menu|mnu' /proc/162/task/*/comm 2>/dev/null || echo NO_OVL_NAMED_THREAD",
    "echo __LIBOBJ_MAPS__",
    "busybox grep -l libObj.so /proc/[0-9]*/maps 2>/dev/null || echo NO_LIBOBJ_MAP",
    "echo __PROC_LIST__",
    'for p in /proc/[0-9]*; do c=$(busybox cat "$p/comm" 2>/dev/null) && echo "$p $c"; done',
    "echo __A1_END__",
])

A4_CMD = "\n".join([
    "echo __DUMPS__",
    "busybox dd if=/proc/162/mem of=/tmp_bt/hook_sr_post.bin bs=1 skip=380242880 count=16 2>/dev/null",
    "busybox dd if=/proc/162/mem of=/tmp_bt/hook_rf_post.bin bs=1 skip=380243960 count=16 2>/dev/null",
    "busybox dd if=/proc/162/mem of=/tmp_bt/hook_oi_post.bin bs=1 skip=380245436 count=12 2>/dev/null",
    "busybox dd if=/proc/162/mem of=/tmp_bt/cave_post_head.bin bs=1 skip=67168256 count=256 2>/dev/null",
    "busybox dd if=/proc/162/mem of=/tmp_bt/cave_post_tail.bin bs=1 skip=67170048 count=256 2>/dev/null",
    "busybox dd if=/proc/162/mem of=/tmp_bt/rect1_post.bin bs=1 skip=382338144 count=8 2>/dev/null",
    "busybox dd if=/proc/162/mem of=/tmp_bt/rect2_post.bin bs=1 skip=382338272 count=8 2>/dev/null",
    "busybox cat /proc/162/maps > /tmp_bt/maps_post.txt",
    "busybox wc -c /tmp_bt/hook_sr_post.bin /tmp_bt/hook_rf_post.bin /tmp_bt/hook_oi_post.bin"
    " /tmp_bt/cave_post_head.bin /tmp_bt/cave_post_tail.bin /tmp_bt/rect1_post.bin"
    " /tmp_bt/rect2_post.bin /tmp_bt/maps_post.txt 2>&1",
    "echo __PROBE__",
    r3.probe_cmd("/tmp_bt/r3_rb_post.bin", r3.FULL_ORDER),
    "echo __A4_END__",
])

A2_CMD = "\n".join([
    "IMPID=$(busybox pidof im.elf); echo PID_LIST=$IMPID",
    "busybox cat /proc/162/stat",
    "busybox grep -E 'State|Threads' /proc/162/status",
    "echo __LOGS_RECHECK__",
    "echo '=== ovl_state.log ==='",
    "busybox cat /tmp_bt/mods/ovl_state.log 2>/dev/null || echo NO_OVL_LOG",
    "echo '=== mod_loader.log ==='",
    "busybox cat /tmp_bt/mods/mod_loader.log 2>/dev/null || echo NO_MOD_LOADER_LOG",
    "echo '=== reload.result ==='",
    "busybox cat /tmp_bt/mlv2/reload.result 2>/dev/null || echo NO_RELOAD_RESULT",
    "echo __RECHECK_END__",
])


# OVL24 resource pack precheck / write / readback commands (all ASCII; root shell).
# The pack target is the ONLY persistent /tmp file this run may add.
PACK_PRECHECK_CMD = "\n".join([
    "echo __PACK_DIR__",
    "busybox ls -ld /tmp/images 2>&1",
    "echo __PACK_LIST_PRE__",
    "busybox ls -la /tmp/images 2>&1",
    "echo __PACK_TARGET__",
    "if [ -e /tmp/images/a7c2_ui.pack ]; then",
    "  echo PACK_EXISTS=1",
    "  busybox ls -ld /tmp/images/a7c2_ui.pack 2>&1",
    "  if [ -f /tmp/images/a7c2_ui.pack ]; then echo PACK_REGULAR=1; else echo PACK_REGULAR=0; fi",
    "  busybox wc -c /tmp/images/a7c2_ui.pack 2>&1",
    "  busybox sha256sum /tmp/images/a7c2_ui.pack 2>&1",
    "else",
    "  echo PACK_EXISTS=0",
    "fi",
    "echo __PACK_MOUNT__",
    "busybox grep ' /tmp ' /proc/mounts 2>&1 || echo TMP_MOUNT_UNKNOWN",
    "echo __PACK_PRE_END__",
])

PACK_TARGET_RECHECK_CMD = (
    "if [ -e /tmp/images/a7c2_ui.pack ]; then echo PACK_NOW_EXISTS=1;"
    " busybox ls -ld /tmp/images/a7c2_ui.pack 2>&1;"
    " if [ -f /tmp/images/a7c2_ui.pack ]; then echo PACK_NOW_REGULAR=1; else echo PACK_NOW_REGULAR=0; fi;"
    " busybox wc -c /tmp/images/a7c2_ui.pack 2>&1;"
    " busybox sha256sum /tmp/images/a7c2_ui.pack 2>&1;"
    " else echo PACK_NOW_EXISTS=0; fi"
)

PACK_READBACK_CMD = "\n".join([
    "echo __PACK_POST__",
    "busybox ls -ld /tmp/images/a7c2_ui.pack 2>&1",
    "if [ -f /tmp/images/a7c2_ui.pack ]; then echo PACK_REGULAR=1; else echo PACK_REGULAR=0; fi",
    "busybox wc -c /tmp/images/a7c2_ui.pack 2>&1",
    "busybox sha256sum /tmp/images/a7c2_ui.pack 2>&1",
    "echo __PACK_LIST_POST__",
    "busybox ls -la /tmp/images 2>&1",
    "echo __PACK_POST_END__",
])

HOOK_EXPECT = {r: r3.EXPECT[r] for r in ("sr", "rf", "oi")}


# ---------------------------------------------------------------- basic helpers


def ts() -> str:
    return datetime.now().isoformat(timespec="seconds")


def prepare_evidence_dir() -> dict:
    """Rotate any previous-run evidence so this real run starts clean."""
    stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
    archive = os.path.join(EV6, "_previous-" + stamp)
    keep = {"firstlight_ovl24_fix2.py", "deploy.ps1", "preflight.py",
            "mount-script-3a-steps1-23.sh",
            "ovl24-console.out", "ovl24-console.err",
            "host-launch.json", "host-guard-result.json"}
    moved = []
    for d in ("camera-files", "mother-logs", "mount-out"):
        p = os.path.join(EV6, d)
        if os.path.isdir(p) and os.listdir(p):
            os.makedirs(archive, exist_ok=True)
            shutil.move(p, os.path.join(archive, d))
            moved.append(d)
    for name in list(os.listdir(EV6)):
        p = os.path.join(EV6, name)
        if not os.path.isfile(p) or name in keep:
            continue
        os.makedirs(archive, exist_ok=True)
        target = os.path.join(archive, name)
        if os.path.exists(target):
            os.remove(target)
        shutil.move(p, target)
        moved.append(name)
    for d in ("camera-files", "mother-logs", "mount-out"):
        os.makedirs(os.path.join(EV6, d), exist_ok=True)
    rec = {"archive": archive if moved else None, "moved": moved}
    ev("evidence_prepared_clean", **rec)
    return rec


def ev(event: str, **kw) -> None:
    kw = dict(kw)
    kw["event"] = event
    kw["ts"] = ts()
    EVENTS.append(kw)
    try:
        with open(os.path.join(EV6, "events.jsonl"), "a", encoding="utf-8") as fh:
            fh.write(json.dumps(kw, ensure_ascii=False) + "\n")
    except Exception:
        pass
    try:
        log.record(**kw)
    except Exception:
        pass


def save_text(name: str, text: str) -> None:
    try:
        with open(os.path.join(EV6, name), "w", encoding="utf-8", errors="replace") as fh:
            fh.write(text)
    except Exception as exc:
        log("  save_text %s failed: %r" % (name, exc))


def write_phase(phase: str, **kw) -> None:
    if not PHASES or PHASES[-1] != phase:
        PHASES.append(phase)
    try:
        with open(os.path.join(EV6, "phase.json"), "w", encoding="utf-8") as fh:
            json.dump({"phase": phase, "ts": ts(), "phases_done": list(PHASES),
                       "path_kind": PATH_KIND, "path_taken": PATH_TAKEN,
                       "install_used": INSTALL_USED, **kw}, fh, indent=1,
                      ensure_ascii=False)
    except Exception:
        pass


def section(text: str, start: str, end: str) -> str:
    """Return text between literal line markers; tolerates an empty section."""
    text = (text or "").replace("\r\n", "\n")
    i = text.find(start + "\n")
    if i < 0:
        # marker may be at EOF or immediately followed by end marker
        if text.startswith(start + "\n") or text == start:
            i = 0
        else:
            return ""
    else:
        i += len(start) + 1
    j = text.find(end, i)
    if j < 0:
        return ""
    body = text[i:j]
    if body.endswith("\n"):
        body = body[:-1]
    return body


def judge_state(out: str) -> dict:
    m = STATE_RE.search(out or "")
    r = RES_RE.search(out or "")
    d = {
        "state_hooks": m.group(1) if m else None,
        "v1_build": int(m.group(2)) if m else None,
        "shim": m.group(3) if m else None,
        "mlv2_result": int(r.group(1)) if r else None,
        "changed": int(r.group(2)) if r and r.group(2) is not None else None,
        "state_line": (m.group(0) if m else ""),
    }
    d["is_target"] = (d["state_hooks"] == "v2" and d["shim"] == "shim")
    d["is_stock"] = (d["state_hooks"] == "stock" and d["shim"] == "zero")
    d["is_stock_zero"] = bool(
        d["state_hooks"] == "stock"
        and d["v1_build"] == -1
        and d["shim"] == "zero"
        and d["mlv2_result"] == 0
        and d["changed"] == 0
    )
    return d


def parse_imelf(text: str) -> dict:
    """Parse PID_LIST / /proc/162/stat / status from an IMELF snippet."""
    text = text or ""
    m = re.search(r"PID_LIST=([^\n]*)", text)
    pids = m.group(1).split() if m else []
    stat = re.search(r"(?m)^([0-9]+) \(([^)]+)\) ([A-Za-z]) ", text)
    st = re.search(r"State:\s+(\S+)", text)
    th = re.search(r"Threads:\s+(\d+)", text)
    alive = bool(
        "162" in pids and stat and stat.group(1) == "162"
        and stat.group(2) == "im.elf" and stat.group(3) not in ("Z", "X", "T", "t")
    )
    return {
        "pid_list": pids,
        "stat": stat.group(0) if stat else "",
        "stat_pid": stat.group(1) if stat else None,
        "stat_comm": stat.group(2) if stat else None,
        "stat_state": stat.group(3) if stat else None,
        "proc_state": st.group(1) if st else None,
        "threads": int(th.group(1)) if th else None,
        "alive": alive,
    }


def parse_logs_text(ovl_text: str, mod_text: str, reload_text: str = "") -> dict:
    ovl_text = ovl_text or ""
    mod_text = mod_text or ""
    m_on = re.search(r"OVL_STATE life arg=([0-9a-fA-F]+)\b", ovl_text)
    m_off = re.findall(r"OVL_STATE life arg=0+\b", ovl_text)
    life_on = bool(m_on and int(m_on.group(1), 16) != 0)
    return {
        "ovl_text_present": ("NO_OVL_LOG" not in ovl_text and "OVL_STATE" in ovl_text),
        "mod_text_present": ("NO_MOD_LOADER_LOG" not in mod_text
                             and bool(re.search(r"(?m)^(auto_on|mod_on|core_init|scan_bad|mod_off)\b", mod_text))),
        "life_on": life_on,
        "life_off": bool(m_off),
        "touch_lines": len(re.findall(r"OVL_STATE touch\b", ovl_text)),
        "auto_on": bool(re.search(r"(?m)^auto_on\b", mod_text)),
        "mod_on": bool(re.search(r"(?m)^mod_on\b", mod_text)),
        "core_init": bool(re.search(r"(?m)^core_init\b", mod_text)),
        "scan_bad": bool(re.search(r"(?m)^scan_bad\b", mod_text)),
        "ovl_active": life_on,
        "reload_present": bool(reload_text and "NO_RELOAD_RESULT" not in reload_text),
        "raw_ovl": ovl_text.strip()[:1200],
        "raw_mod": mod_text.strip()[:1600],
    }


def has_life_on(text: str) -> bool:
    """Real producer writes 8 hex digits: OVL_STATE life arg=00000001 ms=..."""
    m = re.search(r"OVL_STATE life arg=([0-9a-fA-F]+)\b", text or "")
    return bool(m and int(m.group(1), 16) != 0)


def split_logs_block(block: str):
    """Split the labeled three-log block from A1/A2 into (ovl, mod, reload) text."""
    block = (block or "").replace("\r\n", "\n")
    ovl_m = re.search(r"=== ovl_state\.log ===\n(.*?)(?=\n=== mod_loader\.log ===)", block, re.S)
    mod_m = re.search(r"=== mod_loader\.log ===\n(.*?)(?=\n=== reload\.result ===)", block, re.S)
    rel_m = re.search(r"=== reload\.result ===\n(.*)$", block, re.S)
    return (ovl_m.group(1) if ovl_m else "",
            mod_m.group(1) if mod_m else "",
            rel_m.group(1) if rel_m else "")


def read_camfile(name: str) -> str:
    p = os.path.join(CAMFILES, name)
    try:
        with open(p, "rb") as fh:
            return fh.read().decode("utf-8", "replace")
    except Exception:
        return ""


def read_camfile_bytes(name: str) -> bytes:
    try:
        return open(os.path.join(CAMFILES, name), "rb").read()
    except Exception:
        return b""


def refresh_logs_from_disk() -> dict:
    global LOGS_INFO
    ovl = read_camfile("ovl_state.log")
    mod = read_camfile("mod_loader.log")
    rel = read_camfile("reload.result")
    if ovl or mod:
        d = parse_logs_text(ovl, mod, rel)
        # pulled files are authoritative for the log-derived fields
        LOGS_INFO.update(d)
        LOGS_INFO["disk_ovl_present"] = bool(ovl)
        LOGS_INFO["disk_mod_present"] = bool(mod)
    return LOGS_INFO


def verify_rb_file() -> dict:
    global RB_INFO
    p = os.path.join(CAMFILES, "r3_rb_post.bin")
    blob = open(p, "rb").read() if os.path.isfile(p) else b""
    results = {}
    pos = 0
    for r in r3.FULL_ORDER:
        n = r3.REGIONS[r][2] * 4
        got = blob[pos:pos + n].hex()
        want = r3.EXPECT[r]
        if r == "cave_head":
            # first u32 is shim mlv2_slot (written at runtime with a state ptr)
            match = (got[8:] == want[8:])
            extra = {"slot_word": got[:8], "slot_nonzero": bool(int(got[:8] or "0", 16))}
        else:
            match = (got == want)
            extra = {}
        results[r] = {"got": got, "want": want, "match": match, **extra}
        pos += n
    size_ok = (len(blob) == pos and pos > 0)
    hooks_ok = all(results[r]["match"] for r in ("sr", "rf", "oi"))
    rects_ok = all(results[r]["match"] for r in ("rect1", "rect2"))
    cave_tail_ok = results["cave_tail"]["match"]
    cave_head_ok = results["cave_head"]["match"]
    RB_INFO = {
        "size": len(blob), "size_ok": size_ok, "results": results,
        "hooks_ok": hooks_ok, "rects_ok": rects_ok, "cave_tail_ok": cave_tail_ok,
        "cave_head_static_ok": cave_head_ok,
        "slot_word": results["cave_head"].get("slot_word"),
        "slot_nonzero": results["cave_head"].get("slot_nonzero"),
        "rb_ok": bool(size_ok and hooks_ok and rects_ok and cave_tail_ok and cave_head_ok),
    }
    save_text("readback-post-verify.txt",
              json.dumps(RB_INFO, indent=1, ensure_ascii=False))
    ev("readback_post", ok=RB_INFO["rb_ok"], size=len(blob),
       hooks_ok=hooks_ok, rects_ok=rects_ok, cave_head_static_ok=cave_head_ok,
       cave_tail_ok=cave_tail_ok, slot_word=RB_INFO["slot_word"])
    for r in r3.FULL_ORDER:
        log("  [rb post] %-10s %s%s" % (
            r, "MATCH" if results[r]["match"] else "MISMATCH",
            (" slot_word=%s" % results[r]["slot_word"]) if r == "cave_head" else ""))
    # raw hook dumps (same values; independently pulled files)
    hd = {}
    for nm, want in HOOK_EXPECT.items():
        got = read_camfile_bytes("hook_%s_post.bin" % nm).hex()
        hd[nm] = {"got": got, "want": want, "match": got == want}
    save_text("hook-dump-verify.txt", json.dumps(hd, indent=1))
    ev("hook_dump_verify", **{k: v["match"] for k, v in hd.items()})
    return RB_INFO


def verify_maps_file() -> dict:
    global MAPS_INFO
    text = read_camfile("maps_post.txt")
    lines = text.splitlines()
    checks = {}
    for label, prefix, lib in (
        ("libObj", "063bd000-", "libObj.so"),
        ("libtestcmd", "0400c000-", "libtestcmd.so"),
        ("viewUnified2", "162a0000-", "viewUnified2.so"),
    ):
        checks[label] = any(l.startswith(prefix) and lib in l for l in lines)
    pre_lines = read_camfile("maps_pre.txt").splitlines()
    MAPS_INFO = {
        "post_bytes": len(text.encode("utf-8")), "post_lines": len(lines),
        "pre_lines": len(pre_lines), "checks": checks,
        "all_bases_present": all(checks.values()),
        "sha256": hashlib.sha256(text.encode("utf-8")).hexdigest() if text else None,
    }
    save_text("maps-post-verify.txt", json.dumps(MAPS_INFO, indent=1))
    ev("maps_post_verify", **MAPS_INFO)
    log("  [maps post] bases=%s lines=%d" % (checks, len(lines)))
    return MAPS_INFO


def load_proc_evidence_from_a1(out: str) -> dict:
    global OVL_PROC_HITS, OVL_THREAD_HITS, LIBOBJ_HITS, PROC_LIST
    imsec = section(out, "__IMELF__", "__LOGS__")
    ovlsec = section(out, "__OVL__", "__PROC_HITS__")
    ph = section(out, "__PROC_HITS__", "__THREAD_HITS__")
    th = section(out, "__THREAD_HITS__", "__LIBOBJ_MAPS__")
    lb = section(out, "__LIBOBJ_MAPS__", "__PROC_LIST__")
    pl = section(out, "__PROC_LIST__", "__A1_END__")

    def hits(sec):
        return [x.strip() for x in sec.splitlines()
                if x.strip() and not x.strip().startswith("NO_")]

    OVL_PROC_HITS = hits(ph)
    OVL_THREAD_HITS = hits(th)
    LIBOBJ_HITS = hits(lb)
    PROC_LIST = [x.strip() for x in pl.splitlines() if x.strip()]
    return {
        "imelf": parse_imelf(imsec),
        "ovl_section": ovlsec.strip(),
        "proc_hits": OVL_PROC_HITS,
        "thread_hits": OVL_THREAD_HITS,
        "libobj_hits": LIBOBJ_HITS,
        "proc_list": PROC_LIST,
    }


def named_ovl_proc() -> bool:
    # grep -H output is "/proc/<pid>/comm:<name>" — inspect the comm value,
    # not the path.  Fall back to resolving the path through PROC_LIST.
    names = {}
    for line in PROC_LIST:
        m = re.match(r"/proc/(\d+)\s+(.+)$", line.strip())
        if m:
            names[m.group(1)] = m.group(2).strip()
    for hit in OVL_PROC_HITS:
        m = re.match(r"/proc/(\d+)/comm:(.*)$", hit.strip())
        if m:
            nm = m.group(2).strip() or names.get(m.group(1), "")
            if re.search(r"ovl|mod_loader", nm, re.I):
                return True
        else:
            m2 = re.match(r"/proc/(\d+)/comm$", hit.strip())
            if m2 and re.search(r"ovl|mod_loader", names.get(m2.group(1), ""), re.I):
                return True
    return False


def named_ovl_thread() -> bool:
    for hit in OVL_THREAD_HITS:
        m = re.match(r"/proc/\d+/task/\d+/comm:(.*)$", hit.strip())
        if m and re.search(r"ovl|mod_loader", m.group(1), re.I):
            return True
    return False


def evaluate_acceptance() -> dict:
    """Final success judgment from evidence collected on disk / in globals."""
    global LIGHTUP
    st = STATE_INFO or {}
    refresh_logs_from_disk()
    logs = LOGS_INFO or {}
    ovl_proc = named_ovl_proc()
    ovl_thread = named_ovl_thread()
    ovl_active = bool(logs.get("life_on")) or bool(logs.get("ovl_active"))
    ovl_present = bool(ovl_proc or ovl_thread or ovl_active)
    t0 = bool(IM_ALIVE_T0)
    t8 = bool(IM_ALIVE_T8)
    alive = bool(t0 and t8)
    target = bool(st.get("is_target"))
    if target and alive and ovl_present:
        verdict = "success"
    elif target and (t0 or t8) and not ovl_present:
        verdict = "patched-deployed-mod-off-awaiting-owner-on"
    elif target:
        verdict = "patched-but-imelf-unverified"
    elif st.get("is_stock"):
        verdict = "not-lighted"
    else:
        verdict = "unknown-state"
    LIGHTUP = {
        "verdict": verdict,
        "state_hooks": st.get("state_hooks"), "shim": st.get("shim"),
        "v1_build": st.get("v1_build"),
        "mlv2_result": st.get("mlv2_result"), "changed": st.get("changed"),
        "state_line": st.get("state_line", ""),
        "im_elf_alive_t0": t0, "im_elf_alive_t8": t8,
        "im_elf_alive": alive,
        "ovl_process_named": ovl_proc,
        "ovl_thread_named": ovl_thread,
        "ovl_inprocess_active": ovl_active,
        "ovl_present": ovl_present,
        "ovl_evidence": {
            "proc_hits": OVL_PROC_HITS, "thread_hits": OVL_THREAD_HITS,
            "libobj_hits": LIBOBJ_HITS,
            "life_on": bool(logs.get("life_on")),
            "auto_on": bool(logs.get("auto_on")),
            "mod_on": bool(logs.get("mod_on")),
            "core_init": bool(logs.get("core_init")),
            "scan_bad": bool(logs.get("scan_bad")),
            "raw_ovl": logs.get("raw_ovl", ""), "raw_mod": logs.get("raw_mod", ""),
        },
        "readback_ok": bool(RB_INFO.get("rb_ok")),
        "maps_bases_ok": bool(MAPS_INFO.get("all_bases_present")),
        "success_criteria": {
            "state_patched": target,
            "im_elf_alive": alive,
            "ovl_present": ovl_present,
            "ovl_process_named": ovl_proc,
            "ovl_thread_named": ovl_thread,
            "ovl_inprocess_active": ovl_active,
        },
        "note": ("mod 在 im.elf 进程内运行；独立 ovl 进程名未发现时按 in-process 证据 "
                 "（mod_loader.log auto_on/mod_on + ovl_state.log life=1）判定"),
        "owner_verify": "请机主目验",
    }
    save_text("lightup-final.json", json.dumps(LIGHTUP, indent=1, ensure_ascii=False))
    ev("lightup", **{k: v for k, v in LIGHTUP.items() if k != "ovl_evidence"})
    log("  [lightup] verdict=%s patched=%s im_alive(t0=%s,t8=%s) ovl_proc=%s "
        "ovl_active=%s" % (verdict, target, t0, t8, ovl_proc, ovl_active))
    return LIGHTUP


def failure_lightup(verdict: str, **kw) -> dict:
    global LIGHTUP
    st = STATE_INFO or {}
    LIGHTUP = {
        "verdict": verdict,
        "state_hooks": st.get("state_hooks"), "shim": st.get("shim"),
        "v1_build": st.get("v1_build"), "mlv2_result": st.get("mlv2_result"),
        "changed": st.get("changed"), "state_line": st.get("state_line", ""),
        "install_used": INSTALL_USED, "install": INSTALL_INFO,
        "owner_verify": "请机主目验",
        **kw,
    }
    save_text("lightup-final.json", json.dumps(LIGHTUP, indent=1, ensure_ascii=False))
    ev("lightup", **LIGHTUP)
    return LIGHTUP


# ---------------------------------------------------------------- step runners


def run_step(shell, tag, cmd, expect_rc=None, timeout=DEFAULT_STEP_TIMEOUT):
    global FREEZE_POINT
    log("")
    log("== [%s] ==" % tag)
    log("[%s] $ %s" % (tag, cmd.replace("\n", " ; ")))
    t0 = datetime.now()
    try:
        rc, out = shell.run(cmd, timeout=timeout)
    except Exception as exc:
        elapsed = (datetime.now() - t0).total_seconds()
        log("  !! [%s] NO-RETURN after %.1fs: %s: %s"
            % (tag, elapsed, type(exc).__name__, exc))
        FREEZE_POINT = {"step": tag, "cmd": cmd, "elapsed_s": round(elapsed, 1),
                        "error": "%s: %s" % (type(exc).__name__, exc), "ts": ts()}
        ev("freeze_point", **FREEZE_POINT)
        save_text("step-%s.txt" % tag, "$ %s\n--- rc=NO-RETURN ---\n%s"
                  % (cmd, traceback.format_exc()[-2500:]))
        return False, ""
    elapsed = (datetime.now() - t0).total_seconds()
    ok = True
    if expect_rc is not None and rc not in expect_rc:
        ok = False
        log("  !! [%s] unexpected rc=%d (want %s)" % (tag, rc, expect_rc))
    body = out.rstrip("\n")
    for line in body.splitlines():
        log("     " + line)
    log("  [%s] rc=%d elapsed=%.1fs" % (tag, rc, elapsed))
    ev("step", step=tag, rc=rc, elapsed_s=round(elapsed, 1),
       expect_rc=expect_rc, ok=ok, out_tail=body[-500:])
    save_text("step-%s.txt" % tag, "$ %s\n--- rc=%s ---\n%s" % (cmd, rc, out))
    return ok, out


def arm_bounded_reads(cam, deadline: float, budget_s: float):
    """Instance-level _read_nonempty replacement: every empty/blocked read is
    bounded by one absolute deadline.  Returns a restore closure."""
    senser = cam.dev
    orig = senser._read_nonempty
    delay = float(getattr(senser, "RETRY_DELAY", 0.02))

    def bounded(n, timeout=None):
        last = None
        while True:
            rem = deadline - time.monotonic()
            if rem <= 0:
                raise IOError("read(%d): no data before %.0fs install deadline (last=%r)"
                              % (n, budget_s, last))
            io_ms = min(int(timeout) if timeout else 8000, max(100, int(rem * 1000)))
            try:
                d = senser.driver.read(n, timeout=io_ms)
            except Exception as exc:
                last = exc
                d = b""
            if d:
                return bytes(d)
            if time.monotonic() >= deadline:
                raise IOError("read(%d): no data before %.0fs install deadline (last=%r)"
                              % (n, budget_s, last))
            time.sleep(min(delay, max(0.0, deadline - time.monotonic())))

    senser._read_nonempty = bounded

    def restore():
        try:
            del senser._read_nonempty
        except Exception:
            try:
                senser._read_nonempty = orig
            except Exception:
                pass
    return restore


def run_install_budget(shell, command: str, budget_s: float = INSTALL_BUDGET_S):
    """RootShell.run equivalent for install; deadline armed before GO."""
    if not command.isascii():
        raise ValueError("root commands must be ASCII")
    if len(command) > 8192:
        raise ValueError("root command too long (%d)" % len(command))
    shell.n += 1
    # unique marker: even if a previous command's output file is still on the
    # camera, it must not collide with this install command's marker.
    marker = "__A7C_INSTALL_%d_%d__" % (shell.n, int(time.time() * 1000) % 100000000)
    if shell.n > 1:
        try:
            jt.rm_file(shell.cam, shell.ram + "/go", shell.log)
        except jt.JiritsuError as exc:
            if exc.code != 0x10000006:
                raise
    jt.put_file(shell.cam, shell.ram + "/input",
                ("printf '%s\\n'\n" % marker + command + "\n").encode(), shell.log)
    t0 = time.monotonic()
    deadline = t0 + budget_s
    restore = arm_bounded_reads(shell.cam, deadline, budget_s)
    try:
        jt.put_file(shell.cam, shell.ram + "/go", b"go\n", shell.log)
        while True:
            rem = deadline - time.monotonic()
            if rem <= 0:
                raise TimeoutError("install command did not return within %.1fs"
                                   % budget_s)
            try:
                data = jt.get_file(shell.cam, shell.ram + "/output", 1 << 20)
            except jt.JiritsuError as exc:
                if exc.code != 0x10000006:
                    raise
                data = b""
            if data.startswith((marker + "\n").encode()):
                m = re.search(rb"\n__A7C_RC__:(\d+)\n$", data)
                if m:
                    body = data[len(marker) + 1:m.start()].decode("utf8", "replace")
                    return int(m.group(1)), body, time.monotonic() - t0
            time.sleep(0.05)
    finally:
        restore()


def verify_watchdog_running(cam):
    """Require two distinct persistent snapshots before the sole install."""
    first = jt.get_file(cam, "/tmp/jiritsu/a7c-watchdog/LAST-KNOWN.txt", 65536, log)
    hb1 = jt.get_file(cam, "/tmp/jiritsu/a7c-watchdog/heartbeat.log", 1 << 20, log)
    save_text("WD-gate-first.txt", first.decode("utf-8", "replace") + "\n--- heartbeat ---\n" + hb1.decode("utf-8", "replace"))
    if not first.strip() or not hb1.strip():
        raise SystemExit("watchdog gate FAIL: empty persistent heartbeat")
    time.sleep(3)
    second = jt.get_file(cam, "/tmp/jiritsu/a7c-watchdog/LAST-KNOWN.txt", 65536, log)
    hb2 = jt.get_file(cam, "/tmp/jiritsu/a7c-watchdog/heartbeat.log", 1 << 20, log)
    save_text("WD-gate-second.txt", second.decode("utf-8", "replace") + "\n--- heartbeat ---\n" + hb2.decode("utf-8", "replace"))
    alive = jt.get_file(cam, "/tmp/jiritsu/watchdog.alive", 16, log)
    changed = (first != second and hb1 != hb2)
    ev("watchdog_gate", ok=changed, alive_bytes=len(alive), first_bytes=len(first), second_bytes=len(second), heartbeat_before=len(hb1), heartbeat_after=len(hb2))
    if not changed:
        raise SystemExit("watchdog gate FAIL: heartbeat did not advance; install refused")
    log("  [WD] gate OK: persistent heartbeat advanced; install permitted")


def preclear_install_logs(shell):
    """run50: install 前截断 install.log+stderr 并回读必须 0B（防 run6 旧日志假阳性）。"""
    ok, out = run_step(shell, "I0-preclear-logs",
        ": > /tmp/jiritsu/mlv2_install.log; : > /tmp/jiritsu/mlv2_install.stderr; : > /tmp/jiritsu/ovl5_trace.log;"
        " busybox wc -c /tmp/jiritsu/mlv2_install.log /tmp/jiritsu/mlv2_install.stderr /tmp/jiritsu/ovl5_trace.log 2>&1",
        timeout=30)
    save_text("I0-preclear-readback.txt", out)
    zero = [l for l in out.splitlines()
            if re.match(r"^\s*0\s+/tmp/jiritsu/mlv2_install", l)]
    if len(zero) < 2:
        raise SystemExit("preclear readback NOT zero -> refuse install (anti stale-log)")
    trace_zero = re.search(r"^\s*0\s+/tmp/jiritsu/ovl5_trace.log", out, re.M)
    if not trace_zero:
        raise SystemExit("ovl5 trace preclear NOT zero -> refuse install")
    ev("preclear_logs", ok=True, ovl5_trace_zero=True, raw=out.strip()[-200:])
    log("  [I0] preclear OK: both persistent logs truncated to 0 B")


def run_step_install(shell, tag="I1-install"):
    """One install only. Returns (returned, out, elapsed_s, error_repr)."""
    global FREEZE_POINT
    log("")
    log("== [%s] == (ONE install; %.0fs hard budget; NO quiet window; NO retry)"
        % (tag, INSTALL_BUDGET_S))
    log("[%s] $ %s" % (tag, INSTALL_CMD6.replace("\n", " ; ")))
    t0 = datetime.now()
    try:
        rc, out, elapsed = run_install_budget(shell, INSTALL_CMD6, INSTALL_BUDGET_S)
    except Exception as exc:
        elapsed = (datetime.now() - t0).total_seconds()
        log("  !! [%s] NO-RETURN after %.1fs: %s: %s"
            % (tag, elapsed, type(exc).__name__, exc))
        FREEZE_POINT = {"step": tag, "cmd": INSTALL_CMD6,
                        "elapsed_s": round(elapsed, 1),
                        "error": "%s: %s" % (type(exc).__name__, exc),
                        "ts": ts()}
        ev("freeze_point", **FREEZE_POINT)
        ev("install_no_return", attempt=1, elapsed_s=round(elapsed, 1),
           error="%s: %s" % (type(exc).__name__, exc), budget_s=INSTALL_BUDGET_S)
        save_text("step-%s.txt" % tag, "$ %s\n--- rc=NO-RETURN ---\n%s"
                  % (INSTALL_CMD6, traceback.format_exc()[-2500:]))
        return False, "", elapsed, "%s: %s" % (type(exc).__name__, exc)
    elapsed = (datetime.now() - t0).total_seconds()
    body = out.rstrip("\n")
    for line in body.splitlines():
        log("     " + line)
    log("  [%s] rc=%d elapsed=%.1fs" % (tag, rc, elapsed))
    ev("install_response", step=tag, rc=rc, elapsed_s=round(elapsed, 1),
       out_tail=body[-600:])
    save_text("step-%s.txt" % tag, "$ %s\n--- rc=%s ---\n%s" % (INSTALL_CMD6, rc, out))
    return True, out, elapsed, None


def parse_install_bundle(out: str) -> dict:
    global INSTALL_RAW_OUT
    INSTALL_RAW_OUT = out
    text = (out or "").replace("\r\n", "\n")
    ilog = section(text, "__INSTALL_LOG__", "__INSTALL_STDERR__")
    ierr = section(text, "__INSTALL_STDERR__", "__POSTCHECK__")
    post = section(text, "__POSTCHECK__", "__INSTALL_END__")
    save_text("I1-install-log.txt", ilog)
    save_text("I1-install-stderr.txt", ierr)
    save_text("I1-postcheck-raw.txt", post)
    m = re.search(r"(?m)^INSTALL_RC=(\d+)", text)
    inst_rc = int(m.group(1)) if m else None
    m = re.search(r"(?m)^BASES_OK=(\d+)", text)
    bases_ok = int(m.group(1)) if m else None
    m = re.search(r"(?m)^POST_CHECK_RC=(\d+)", post)
    post_rc = int(m.group(1)) if m else None
    st = judge_state(post)
    d = r3.parse_install(ilog)
    d["install_rc"] = inst_rc
    d["bases_ok"] = bases_ok
    d["post_check_rc"] = post_rc
    d["post_state"] = st
    verdict = r3.install_verdict(d)
    return {
        "install_rc": inst_rc, "bases_ok": bases_ok,
        "post_check_rc": post_rc, "post_state": st,
        "install_log": ilog, "install_stderr": ierr,
        "raw_tail": text[-1000:], "parsed": d,
        "verdict": verdict,
    }


def attempt_post_failure_pull(cam) -> dict:
    """After a 60s no-return, try ONE bounded read-only GET_FILE of the persistent
    flash logs.  This never sends install/root commands, never retries install,
    and never touches StopSenser; it only attempts to recover failure evidence."""
    global POST_FAIL_PULL_INFO
    info = {"budget_s": POST_FAIL_PULL_S, "attempts": [], "got": []}
    senser = getattr(cam, "dev", None)
    if senser is None:
        info["error"] = "no senser"
        POST_FAIL_PULL_INFO = info
        return info
    # The 60s deadline marked the senser dead inside sendSenserPacket.  Reset
    # that flag for this bounded read-only attempt only; failure sets it again.
    try:
        senser.dead = False
        senser.dead_reason = ""
    except Exception:
        pass
    deadline = time.monotonic() + POST_FAIL_PULL_S
    restore = arm_bounded_reads(cam, deadline, POST_FAIL_PULL_S)
    log("")
    log("== [FAIL-post-readonly-pull] flash logs; budget=%.0fs; no install/root retry =="
        % POST_FAIL_PULL_S)
    try:
        for remote, name in (
            ("/tmp/jiritsu/mlv2_install.log", "flash-mlv2_install.log"),
            ("/tmp/jiritsu/mlv2_install.stderr", "flash-mlv2_install.stderr"),
        ):
            if getattr(senser, "dead", False):
                info["attempts"].append({"remote": remote, "skipped": "senser.dead"})
                break
            try:
                data = jt.get_file(cam, remote, 1 << 20, log)
            except Exception as exc:
                info["attempts"].append({"remote": remote,
                                         "error": "%s: %s" % (type(exc).__name__, str(exc)[:180])})
                log("  post-fail pull %s FAILED: %s: %s"
                    % (remote, type(exc).__name__, str(exc)[:160]))
                continue
            p = os.path.join(CAMFILES, name)
            with open(p, "wb") as fh:
                fh.write(data)
            rec = {"remote": remote, "local": name, "bytes": len(data),
                   "sha256": hashlib.sha256(data).hexdigest()}
            info["attempts"].append(rec)
            info["got"].append(name)
            log("  post-fail pulled %-30s %d B sha=%s"
                % (name, len(data), rec["sha256"][:16]))
    finally:
        restore()
    info["channel_dead_after"] = bool(getattr(senser, "dead", True))
    POST_FAIL_PULL_INFO = info
    save_text("post-fail-pull.json", json.dumps(info, indent=1, ensure_ascii=False))
    ev("post_fail_readonly_pull", **info)
    return info


def pull_file(cam, remote: str, name: str, max_bytes: int = 2097152) -> dict:
    rec = {"remote": remote, "local": name}
    try:
        data = jt.get_file(cam, remote, max_bytes, log)
        with open(os.path.join(CAMFILES, name), "wb") as fh:
            fh.write(data)
        rec.update(bytes=len(data), sha256=hashlib.sha256(data).hexdigest())
        log("  pulled %-30s %d B sha=%s" % (name, len(data), rec["sha256"][:16]))
    except Exception as exc:
        rec.update(missing="%s: %s" % (type(exc).__name__, str(exc)[:180]))
        log("  pull %-30s MISSING %s" % (name, rec["missing"]))
    ev("pull", **rec)
    return rec


def pull_all(cam, label="fin") -> list:
    out = []
    for remote, name in PULLS6:
        out.append(pull_file(cam, remote, name))
    ev("pull_all", label=label, attempted=len(out),
       got=sum(1 for x in out if "bytes" in x),
       missing=[x["local"] for x in out if "missing" in x])
    return out


def guard_swap(shell, cam, prefix="G"):
    ok, out = run_step(shell, prefix + "1-pre-swap-sha",
                       "busybox sha256sum /tmp_bt/mlv2_guard;"
                       " busybox wc -c /tmp_bt/mlv2_guard", timeout=60)
    ev("guard_preswap", out=out.strip()[:200],
       is_old=(r3.OLD_GUARD_SHA16 in out))
    guard = open(r3.GUARD_LOCAL, "rb").read()
    gsha = hashlib.sha256(guard).hexdigest()
    if len(guard) != r3.GUARD_SIZE or gsha != r3.GUARD_SHA256:
        raise SystemExit("local guard wrong: %d B sha=%s" % (len(guard), gsha))
    jt.put_file(cam, "/tmp_bt/mlv2_guard", guard, log, allow_outside_tmp=True)
    ev("guard_uploaded", bytes=len(guard), sha256=gsha)
    ok, out = run_step(shell, prefix + "2-post-swap-verify",
                       "busybox chmod 700 /tmp_bt/mlv2_guard;"
                       " busybox sha256sum /tmp_bt/mlv2_guard;"
                       " busybox wc -c /tmp_bt/mlv2_guard",
                       expect_rc=(0,), timeout=60)
    swapped = (r3.GUARD_SHA256 in out) and (str(r3.GUARD_SIZE) in out)
    ev("guard_swap", ok=swapped, sha256=r3.GUARD_SHA256,
       bytes=r3.GUARD_SIZE, out=out.strip()[:200])
    if not ok or not swapped:
        raise SystemExit("guard swap readback mismatch")
    log("  [%s] guard pinned: %s %d B" % (prefix, r3.GUARD_SHA256[:16], r3.GUARD_SIZE))


# ---------------------------------------------------------------- staged readback gate


def _parse_wc_sizes(out: str) -> dict:
    sizes = {}
    for line in (out or "").replace("\r\n", "\n").splitlines():
        m = re.match(r"^\s*(\d+)\s+(/tmp_bt/\S+)\s*$", line)
        if m:
            sizes[m.group(2)] = int(m.group(1))
    return sizes


def _parse_sha_map(out: str) -> dict:
    shas = {}
    for line in (out or "").replace("\r\n", "\n").splitlines():
        m = re.match(r"^\s*([0-9a-fA-F]{64})\s+(/tmp_bt/\S+)\s*$", line)
        if m:
            shas[m.group(2)] = m.group(1).lower()
    return shas


def _parse_fnv(out: str):
    m = re.search(r"FNV size=(\d+)\s+fnv=([0-9a-fA-F]{8})\b", out or "")
    if not m:
        return None, None
    return int(m.group(1)), m.group(2).lower()


def verify_staged_readback(results: list) -> dict:
    """Four uploaded pieces must match size + SHA-256 + FNV before install."""
    wc_out = results[10].get("out", "") if len(results) > 10 else ""
    sha_out = results[17].get("out", "") if len(results) > 17 else ""
    sizes = _parse_wc_sizes(wc_out)
    shas = _parse_sha_map(sha_out)
    fnv_by_path = {}
    for idx, path in ((13, "/tmp_bt/mlv2/core.bin"),
                      (14, "/tmp_bt/mlv2.req"),
                      (15, "/tmp_bt/mlv2_guard"),
                      (16, "/tmp_bt/mods/MenuOverlay.mod")):
        fnv_by_path[path] = _parse_fnv(results[idx].get("out", "") if len(results) > idx else "")
    pieces = {}
    all_ok = len(results) == 23
    for path, pin in STAGED_PINS.items():
        got_size = sizes.get(path)
        got_sha = shas.get(path)
        got_fsize, got_fnv = fnv_by_path.get(path, (None, None))
        ok = (got_size == pin["size"] and got_sha == pin["sha256"]
              and got_fsize == pin["size"] and got_fnv == pin["fnv"])
        pieces[path] = {
            "got_size": got_size, "got_sha256": got_sha,
            "got_fnv_size": got_fsize, "got_fnv1a_32": got_fnv,
            "expected_size": pin["size"], "expected_sha256": pin["sha256"],
            "expected_fnv1a_32": pin["fnv"], "match": ok,
        }
        all_ok = all_ok and ok
    total_ok = (sum(v for v in sizes.values() if isinstance(v, int)) == PIN_BUNDLE_SIZE)
    info = {"ok": bool(all_ok and total_ok), "total_wc_matches_bundle": bool(total_ok),
            "pieces": pieces}
    save_text("staged-readback-verify.txt", json.dumps(info, indent=1, ensure_ascii=False))
    ev("staged_readback", ok=info["ok"], total_wc_matches_bundle=total_ok,
       pieces={k: {"size": v["got_size"],
                   "sha_match": v["got_sha256"] == v["expected_sha256"],
                   "fnv": v["got_fnv1a_32"], "match": v["match"]}
               for k, v in pieces.items()})
    for path, v in pieces.items():
        log("  [staged readback] %-32s size=%s sha=%s fnv=%s -> %s"
            % (path, v["got_size"],
               "OK" if v["got_sha256"] == v["expected_sha256"] else "BAD",
               v["got_fnv1a_32"], "MATCH" if v["match"] else "MISMATCH"))
    if not info["ok"]:
        raise SystemExit("staged readback pin mismatch -> refuse guard swap/install")
    return info



# ---------------------------------------------------------------- OVL24 pack staging helpers

def _parse_ls_names(out: str) -> list:
    names = []
    for line in (out or "").replace("\r\n", "\n").splitlines():
        s = line.rstrip()
        if not s or s.startswith("total ") or s.startswith("busybox ") or s.startswith("---"):
            continue
        parts = s.split(None, 8)
        if len(parts) >= 9:
            names.append(parts[8])
        else:
            toks = s.split()
            if toks:
                names.append(toks[-1])
    return names


def _parse_pack_size(out: str):
    m = re.search(r"(?m)^\s*(\d+)\s+/tmp/images/a7c2_ui\.pack\s*$", out or "")
    return int(m.group(1)) if m else None


def _parse_pack_sha(out: str):
    m = re.search(r"(?m)^\s*([0-9a-fA-F]{64})\s+/tmp/images/a7c2_ui\.pack\s*$", out or "")
    return m.group(1).lower() if m else None


def _ls_other_lines(text: str) -> list:
    out = []
    for line in (text or "").replace("\r\n", "\n").splitlines():
        s = line.rstrip()
        if not s or s.startswith("total "):
            continue
        parts = s.split(None, 8)
        name = parts[8] if len(parts) >= 9 else (s.split()[-1] if s.split() else "")
        if name in (".", "..", "a7c2_ui.pack"):
            continue
        out.append(s)
    return out


def pack_precheck(shell) -> bool:
    """Read-only precheck of /tmp/images and pack target before any persistent write."""
    global PACK_INFO
    ok, out = run_step(shell, "P0-pack-precheck", PACK_PRECHECK_CMD, timeout=30)
    save_text("pack-precheck-raw.txt", out)
    if not out:
        PACK_INFO = {"ok": False, "state": "precheck-no-return"}
        ev("pack_precheck", ok=False, reason="no output")
        return False
    dir_raw = section(out, "__PACK_DIR__", "__PACK_LIST_PRE__").strip()
    list_pre = section(out, "__PACK_LIST_PRE__", "__PACK_TARGET__")
    tgt = section(out, "__PACK_TARGET__", "__PACK_MOUNT__")
    mount_raw = section(out, "__PACK_MOUNT__", "__PACK_PRE_END__").strip()
    first_dir_line = dir_raw.splitlines()[0].strip() if dir_raw else ""
    dir_is_dir = first_dir_line.startswith("d")
    exists = bool(re.search(r"(?m)^PACK_EXISTS=1\s*$", tgt))
    regular = bool(re.search(r"(?m)^PACK_REGULAR=1\s*$", tgt))
    size = _parse_pack_size(tgt)
    sha = _parse_pack_sha(tgt)
    mount_vfat_rw = bool(re.search(r"/dev/nflasha10\s+/tmp\s+vfat\s+rw", mount_raw))
    pre_names = _parse_ls_names(list_pre)
    old_exact = bool(exists and regular and size == OLD_PIN_PACK_SIZE and sha == OLD_PIN_PACK_SHA)
    new_exact = bool(exists and regular and size == PIN_PACK_SIZE and sha == PIN_PACK_SHA)
    new_differs = bool(PIN_PACK_SIZE != OLD_PIN_PACK_SIZE or PIN_PACK_SHA != OLD_PIN_PACK_SHA)
    if not exists:
        update_mode = "fresh-absent"
    elif old_exact and not new_differs:
        # Actual fix2 update path: old pack hash is the exact first-deploy pin,
        # new pack bytes are unchanged -> read-only verify and reuse, no write.
        update_mode = "update-verify-reuse-unchanged"
    elif old_exact and new_differs:
        # Only this branch may replace the exact pack path, after a fresh
        # camera-side old-pin recheck and only via put_file (no delete).
        update_mode = "update-replace-exact-old"
    elif new_exact:
        update_mode = "already-identical-new-pin-verify-only"
    else:
        update_mode = "conflict-or-bad-target-no-write"
    ok = bool(dir_is_dir and mount_vfat_rw and update_mode != "conflict-or-bad-target-no-write")
    PACK_INFO = {
        "ok": ok,
        "remote": PACK_REMOTE,
        "dir_remote": PACK_DIR_REMOTE,
        "dir_is_dir": dir_is_dir,
        "dir_line": first_dir_line,
        "mount_line": mount_raw,
        "mount_flash_vfat_rw": mount_vfat_rw,
        "target_existed": exists,
        "target_regular": regular,
        "target_size": size,
        "target_sha256": sha,
        "target_identical_to_pin": new_exact,
        "target_exact_old_deploy_pin": old_exact,
        "old_pin_size": OLD_PIN_PACK_SIZE,
        "old_pin_sha256": OLD_PIN_PACK_SHA,
        "new_pin_size": PIN_PACK_SIZE,
        "new_pin_sha256": PIN_PACK_SHA,
        "new_pack_differs_from_old": new_differs,
        "update_mode": update_mode,
        "write_permitted": update_mode in ("fresh-absent", "update-replace-exact-old"),
        "reuse_without_write": update_mode in ("update-verify-reuse-unchanged", "already-identical-new-pin-verify-only"),
        "pre_names": pre_names,
        "pre_other_lines": _ls_other_lines(list_pre),
        "state": ("absent-ready" if not exists else
                  ("update-old-exact-reuse" if update_mode == "update-verify-reuse-unchanged" else
                   ("update-old-exact-replace" if update_mode == "update-replace-exact-old" else
                    ("already-identical" if new_exact else "conflict-or-bad-target")))),
        "created_by_this_run": False,
        "replaced_by_this_run": False,
    }
    save_text("pack-precheck-parsed.json", json.dumps(PACK_INFO, indent=1, ensure_ascii=False))
    ev("pack_precheck", ok=ok, state=PACK_INFO["state"], dir_is_dir=dir_is_dir,
       mount_flash_vfat_rw=mount_vfat_rw, target_existed=exists,
       target_regular=regular, target_size=size, target_sha256=sha,
       target_identical_to_pin=new_exact, target_exact_old_deploy_pin=old_exact,
       update_mode=update_mode, pre_names=pre_names)
    if not ok:
        log("  [PACK] precheck FAILED: dir_is_dir=%s mount_vfat_rw=%s existed=%s regular=%s size=%s sha=%s"
            % (dir_is_dir, mount_vfat_rw, exists, regular, size, sha))
    else:
        log("  [PACK] precheck OK: state=%s pre_entries=%s" % (PACK_INFO["state"], len(pre_names)))
    return ok


def pack_place_and_verify(cam, shell) -> bool:
    """Exact-path pack update state machine + camera size/SHA readback.

    fresh-absent: create only the exact absent target via put_file.
    update-verify-reuse-unchanged: no write; reuse after exact old/new pin check.
    update-replace-exact-old: immediately before writing, re-read target and
    require the exact old size/hash, then put_file replaces only that exact
    path.  No rm/delete of pack, directory, font or any other entry.  A rerun
    whose target no longer matches old/new pins stops before any write.
    """
    global PACK_INFO, CHANNEL_DEAD
    if not PACK_INFO.get("ok"):
        return False
    pack_bytes = open(PACK_LOCAL, "rb").read()
    pack_sha = hashlib.sha256(pack_bytes).hexdigest()
    if len(pack_bytes) != PIN_PACK_SIZE or pack_sha != PIN_PACK_SHA:
        PACK_INFO["state"] = "local-pack-pin-mismatch"
        ev("pack_place", ok=False, error="local pack pin mismatch")
        return False
    mode = PACK_INFO.get("update_mode")
    if PACK_REMOTE != "/tmp/images/a7c2_ui.pack":
        raise SystemExit("internal pack target changed")
    norm = jt.guard_write_path(PACK_REMOTE, allow_outside_tmp=True)
    if norm != PACK_REMOTE:
        raise SystemExit("pack remote path guard mismatch: %r" % norm)
    if mode == "fresh-absent":
        ok, out = run_step(shell, "P1-pack-target-recheck", PACK_TARGET_RECHECK_CMD, timeout=30)
        save_text("pack-target-recheck-raw.txt", out)
        if "PACK_NOW_EXISTS=0" not in (out or ""):
            PACK_INFO["state"] = "target-appeared-no-overwrite"
            PACK_INFO["recheck_raw"] = out[-600:]
            ev("pack_target_recheck", ok=False, out=out[-400:])
            log("  [PACK] target appeared before write -> REFUSE overwrite")
            return False
        PACK_INFO["write_action"] = "create-absent-exact-path"
        ev("pack_upload_start", remote=PACK_REMOTE, bytes=len(pack_bytes), sha256=pack_sha)
        try:
            jt.put_file(cam, PACK_REMOTE, pack_bytes, log, allow_outside_tmp=True)
        except Exception as exc:
            PACK_INFO["state"] = "upload-exception"
            PACK_INFO["error"] = "%s: %s" % (type(exc).__name__, str(exc)[:220])
            PACK_INFO["created_by_this_run"] = True
            ev("pack_upload", ok=False, error=PACK_INFO["error"])
            log("  [PACK] upload exception: %s" % PACK_INFO["error"])
            return False
        PACK_INFO["created_by_this_run"] = True
        PACK_INFO["state"] = "uploaded"
        ev("pack_upload", ok=True, remote=PACK_REMOTE, bytes=len(pack_bytes), sha256=pack_sha)
    elif mode == "update-replace-exact-old":
        ok, out = run_step(shell, "P1-update-old-pin-recheck", PACK_TARGET_RECHECK_CMD, timeout=30)
        save_text("pack-update-old-recheck-raw.txt", out)
        exists = bool(re.search(r"(?m)^PACK_NOW_EXISTS=1\s*$", out or ""))
        regular = bool(re.search(r"(?m)^PACK_NOW_REGULAR=1\s*$", out or ""))
        rsize = _parse_pack_size(out)
        rsha = _parse_pack_sha(out)
        old_ok = bool(exists and regular and rsize == OLD_PIN_PACK_SIZE and rsha == OLD_PIN_PACK_SHA)
        PACK_INFO["recheck_before_replace"] = {
            "ok": old_ok, "exists": exists, "regular": regular, "size": rsize, "sha256": rsha,
            "expected_old_size": OLD_PIN_PACK_SIZE, "expected_old_sha256": OLD_PIN_PACK_SHA,
        }
        ev("pack_update_old_pin_recheck", ok=old_ok, exists=exists, regular=regular,
           size=rsize, sha256=rsha, expected_old_size=OLD_PIN_PACK_SIZE,
           expected_old_sha256=OLD_PIN_PACK_SHA)
        if not old_ok:
            PACK_INFO["state"] = "old-pin-recheck-mismatch-no-write"
            log("  [PACK] old-pin recheck mismatch -> REFUSE replace; nothing written")
            return False
        PACK_INFO["write_action"] = "replace-exact-path-after-old-pin-recheck"
        PACK_INFO["replace_attempted"] = True
        ev("pack_replace_start", remote=PACK_REMOTE, old_size=OLD_PIN_PACK_SIZE,
           old_sha256=OLD_PIN_PACK_SHA, new_bytes=len(pack_bytes), new_sha256=pack_sha)
        try:
            # put_file selects+writes this exact path in place; no rm/delete.
            jt.put_file(cam, PACK_REMOTE, pack_bytes, log, allow_outside_tmp=True)
        except Exception as exc:
            PACK_INFO["state"] = "replace-exception"
            PACK_INFO["error"] = "%s: %s" % (type(exc).__name__, str(exc)[:220])
            ev("pack_replace", ok=False, error=PACK_INFO["error"])
            log("  [PACK] exact-path replace exception: %s" % PACK_INFO["error"])
            return False
        PACK_INFO["created_by_this_run"] = False
        PACK_INFO["replaced_by_this_run"] = True
        PACK_INFO["state"] = "replaced-exact-old"
        ev("pack_replace", ok=True, remote=PACK_REMOTE, old_size=OLD_PIN_PACK_SIZE,
           old_sha256=OLD_PIN_PACK_SHA, new_bytes=len(pack_bytes), new_sha256=pack_sha)
    elif mode in ("update-verify-reuse-unchanged", "already-identical-new-pin-verify-only"):
        PACK_INFO["created_by_this_run"] = False
        PACK_INFO["replaced_by_this_run"] = False
        PACK_INFO["write_action"] = "reuse-no-write-exact-hash-verified"
        ev("pack_upload", skipped=True, reason="reuse-no-write: old exact pin verified; new pack bytes unchanged",
           update_mode=mode, old_pin_exact=PACK_INFO.get("target_exact_old_deploy_pin"))
    else:
        PACK_INFO["state"] = "write-refused-unknown-update-mode"
        ev("pack_place", ok=False, error="write refused: unknown update mode %r" % (mode,))
        return False

    ok, out = run_step(shell, "P1b-pack-readback", PACK_READBACK_CMD, timeout=30)
    save_text("pack-readback-raw.txt", out)
    post = section(out, "__PACK_POST__", "__PACK_LIST_POST__")
    list_post = section(out, "__PACK_LIST_POST__", "__PACK_POST_END__")
    regular = bool(re.search(r"(?m)^PACK_REGULAR=1\s*$", post))
    size = _parse_pack_size(post)
    sha = _parse_pack_sha(post)
    pre_lines = PACK_INFO.get("pre_other_lines")
    post_lines = _ls_other_lines(list_post)
    unchanged = (pre_lines == post_lines) if pre_lines is not None else None
    # Fail closed if the pre- or post-directory listing could not be compared:
    # other_entries_unchanged must be positively True, never unknown/None.
    readback_ok = bool(regular and size == PIN_PACK_SIZE and sha == PIN_PACK_SHA
                       and unchanged is True)
    PACK_INFO.update({
        "readback_regular": regular,
        "readback_size": size,
        "readback_sha256": sha,
        "post_other_lines": post_lines,
        "other_entries_unchanged": unchanged,
        "readback_ok": readback_ok,
    })
    if readback_ok:
        PACK_INFO["state"] = "verified"
    else:
        PACK_INFO["state"] = "readback-mismatch"
    save_text("pack-verify.json", json.dumps(PACK_INFO, indent=1, ensure_ascii=False))
    ev("pack_readback", ok=readback_ok, regular=regular, size=size, sha256=sha,
       expected_size=PIN_PACK_SIZE, expected_sha256=PIN_PACK_SHA,
       other_entries_unchanged=unchanged)
    if readback_ok:
        log("  [PACK] camera-side readback OK: %s size=%s sha256=%s" % (PACK_REMOTE, size, sha))
    else:
        log("  [PACK] camera-side readback MISMATCH: regular=%s size=%s sha=%s other_unchanged=%s"
            % (regular, size, sha, unchanged))
    return readback_ok


def rollback_pack_exact(cam, reason: str) -> None:
    """Delete ONLY the exact pack path, and only if this run created it; never wildcard."""
    global PACK_INFO
    if not PACK_INFO.get("created_by_this_run"):
        ev("pack_rollback", skipped=True, reason="not created by this run", why=reason)
        return
    try:
        if PACK_REMOTE != "/tmp/images/a7c2_ui.pack":
            raise RuntimeError("exact pack path assertion failed")
        jt.rm_file(cam, PACK_REMOTE, log, allow_outside_tmp=True)
        PACK_INFO["rollback_rm"] = "ok"
        ev("pack_rollback", ok=True, remote=PACK_REMOTE, why=reason)
        log("  [PACK] exact-file rollback OK: %s" % PACK_REMOTE)
    except Exception as exc:
        PACK_INFO["rollback_rm"] = "%s: %s" % (type(exc).__name__, str(exc)[:180])
        ev("pack_rollback", ok=False, error=PACK_INFO["rollback_rm"], why=reason)
        log("  [PACK] exact-file rollback FAILED: %s" % PACK_INFO["rollback_rm"])


def pull_pack_readback(cam) -> dict:
    """Optional post-run read-only GET_FILE pull of the pack for evidence (no write)."""
    global PACK_INFO
    rec = {"remote": PACK_REMOTE}
    try:
        data = jt.get_file(cam, PACK_REMOTE, PIN_PACK_SIZE + 4096, log)
        p = os.path.join(CAMFILES, "a7c2_ui.pack")
        with open(p, "wb") as fh:
            fh.write(data)
        sha = hashlib.sha256(data).hexdigest()
        rec.update(bytes=len(data), local="a7c2_ui.pack", sha256=sha,
                   match=(len(data) == PIN_PACK_SIZE and sha == PIN_PACK_SHA))
        log("  pulled %-30s %d B sha=%s match=%s" % ("a7c2_ui.pack", len(data), sha[:16], rec["match"]))
    except Exception as exc:
        rec.update(missing="%s: %s" % (type(exc).__name__, str(exc)[:180]))
        log("  pull %-30s MISSING %s" % ("a7c2_ui.pack", rec["missing"]))
    PACK_INFO["pulled_back_readback"] = dict(rec)
    ev("pack_pull_readback", **rec)
    return rec


# ---------------------------------------------------------------- direct service session


def _peek_device(drv):
    """Return (vid,pid,classname) for the first Sony device without retaining it."""
    for d in jt.listDevices(drv, quiet=True):
        try:
            vid, pid = d.driver.getId()[0], d.driver.getId()[1]
            return int(vid), int(pid), type(d).__name__
        finally:
            d = None
    return None


@contextmanager
def direct_service_session(log, wait=30):
    """STRICT: only cold 0x0D29 -> 0x0336 direct; hot 0x0336 fails closed.

    Never calls StopSenser, never calls jt.service_session's fallback.
    """
    global PATH_KIND
    senser = None
    auth = None
    with jt.importDriver("libusb") as drv:
        log("waiting for camera (VID 0x054C, PID 0x0D29 or 0x0336), %ds" % wait)
        deadline = time.time() + wait
        info = None
        while time.time() < deadline:
            try:
                info = _peek_device(drv)
            except Exception as exc:
                log("  device scan transient: %r" % (exc,))
                info = None
            if info is not None:
                break
            time.sleep(1.0)
        if info is None:
            raise SystemExit("no Sony camera found within %ds" % wait)
        vid, pid, cls = info
        log("  device: VID 0x%04X PID 0x%04X class=%s" % (vid, pid, cls))
        ev("device_seen", vid="0x%04X" % vid, pid="0x%04X" % pid, cls=cls)
        if vid != 0x054C:
            raise SystemExit("wrong VID 0x%04X (need 0x054C)" % vid)

        if pid == jt.SVC_PID:
            raise SystemExit("ovl24 cold-only: found hot 0x0336; battery cold restart required")
            PATH_KIND = "hot-0336"
            ev("path_decision", path_kind=PATH_KIND, hot=True,
               stop_senser_sent=False)
            log("  already in service mode (0x0336): in-place auth ONLY; "
                "if it fails -> STOP (StopSenser forbidden)")
            senser = jt._find(drv, jt.LengthSenserDevice, tries=2, gap=0.1)
            if senser is None:
                raise SystemExit("0x0336 disappeared before in-place auth; STOP")
            # Brief: 0x0336 in-place auth fail -> STOP and report immediately.
            # One auth call only; no reacquire loop, no StopSenser, no fallback.
            auth = jt._auth(senser.driver, "0336", log, tries=1)
            if auth is None:
                ev("path_abort", reason="0x0336 in-place auth failed; STOP without StopSenser",
                   stop_senser_sent=False)
                raise SystemExit("0x0336 in-place auth failed; STOP (StopSenser forbidden)")
            log("  [0336] hot in-place auth OK; recording hot state")

        elif pid == jt.MSC_PID:
            PATH_KIND = "cold-direct-0D29"
            ev("path_decision", path_kind=PATH_KIND, hot=False,
               stop_senser_sent=False)
            msc = jt._find(drv, jt.pmca_usb.SonyMscExtCmdDevice, tries=40)
            if msc is None:
                raise SystemExit("no 0x0D29 mass-storage device")
            log("switch 0x0D29 -> 0x0336 (direct StartSenser; no StopSenser)")
            if jt._auth(msc.driver, "0D29", log) is None:
                ev("path_abort", reason="MSC auth failed; STOP", stop_senser_sent=False)
                raise SystemExit("MSC authentication failed; STOP")
            try:
                jt.usb.util.dispose_resources(msc.driver.backend.dev)
            except Exception:
                pass
            msc = None
            senser = jt._find(drv, jt.LengthSenserDevice, tries=40)
            if senser is None:
                ev("path_abort", reason="0x0336 never appeared after direct switch; STOP",
                   stop_senser_sent=False)
                raise SystemExit("0x0336 never appeared after direct switch; STOP")
            auth = jt._auth(senser.driver, "0336", log, tries=3)
            if auth is None:
                ev("path_abort", reason="service auth failed after direct switch; STOP",
                   stop_senser_sent=False)
                raise SystemExit("service authentication failed after direct switch; STOP")
            log("  direct path OK: 0x0D29 -> 0x0336, auth OK")

        else:
            raise SystemExit("unexpected PID 0x%04X; STOP" % pid)

        senser.io_timeout = 30000
        try:
            senser.driver.backend.dev.default_timeout = 30000
        except Exception:
            pass
        try:
            yield senser, auth, PATH_KIND
        finally:
            log("left in service mode (0x0336); StopSenser NOT sent")
            ev("transport_detached", stop_senser_sent=False, path_kind=PATH_KIND)


# ---------------------------------------------------------------- acceptance


def parse_recheck(out: str):
    imsec = out.split("__LOGS_RECHECK__")[0] if out else ""
    logsec = section(out, "__LOGS_RECHECK__", "__RECHECK_END__")
    return parse_imelf(imsec), logsec


def run_acceptance(cam):
    global ACCEPTANCE_DONE, CHANNEL_DEAD, IM_ALIVE_T0, IM_ALIVE_T8, IM_ALIVE_LAST
    global LAST_IM_RAW, LOGS_INFO, PROC_LIST, OVL_PROC_HITS, OVL_THREAD_HITS, LIBOBJ_HITS
    global STATE_INFO
    write_phase("A-acceptance")
    if CHANNEL_DEAD:
        log("  [accept] channel already dead; cannot collect acceptance bundle")
        ACCEPTANCE_DONE = True
        pull_all(cam, "accept-dead-channel")
        return evaluate_acceptance()

    # A1 (cheap): im.elf status + process scan + logs; keep this separate from
    # the heavier /proc/mem dumps so one slow dd cannot lose the STATE/logs.
    ok, out = run_step(SHELL, "A1-accept-bundle", A1_CMD, timeout=60)
    save_text("accept-bundle-raw.txt", out)
    if not out:
        CHANNEL_DEAD = True
        log("  [accept] A1 NO-RETURN/empty -> channel dead")
        ACCEPTANCE_DONE = True
        pull_all(cam, "accept-a1-noreturn")
        return evaluate_acceptance()

    p = load_proc_evidence_from_a1(out)
    im0 = p["imelf"]
    IM_ALIVE_T0 = bool(im0["alive"])
    LAST_IM_RAW = out
    save_text("imelf-t0-status.txt", json.dumps(im0, indent=1))
    ev("accept_imelf_t0", **im0)
    log("  [accept] im.elf t0: alive=%s pid=%s state=%s threads=%s"
        % (im0["alive"], im0["stat_pid"], im0["proc_state"] or im0["stat_state"],
           im0["threads"]))

    logsec = section(out, "__LOGS__", "__OVL__")
    ovl_t, mod_t, rel_t = split_logs_block(logsec)
    LOGS_INFO = parse_logs_text(ovl_t, mod_t, rel_t)
    save_text("accept-logs-first.txt",
              "=== ovl_state.log ===\n%s\n=== mod_loader.log ===\n%s\n=== reload.result ===\n%s\n"
              % (ovl_t, mod_t, rel_t))
    ev("accept_logs_first", **{k: v for k, v in LOGS_INFO.items()
                               if not k.startswith("raw_")})
    log("  [accept] logs first: life_on=%s auto_on=%s mod_on=%s scan_bad=%s"
        % (LOGS_INFO.get("life_on"), LOGS_INFO.get("auto_on"),
           LOGS_INFO.get("mod_on"), LOGS_INFO.get("scan_bad")))

    # A4 (heavy): post-install dumps + maps_post + concatenated readback.
    ok4, out4 = run_step(SHELL, "A4-post-dumps", A4_CMD, timeout=60)
    save_text("accept-dumps-raw.txt", out4)
    if not out4:
        CHANNEL_DEAD = True
        log("  [accept] A4 post dumps NO-RETURN/empty; keeping A1 evidence")

    # pull everything immediately (before any wait)
    pull_all(cam, "accept-initial")
    refresh_logs_from_disk()
    verify_rb_file()
    verify_maps_file()
    if CHANNEL_DEAD:
        ACCEPTANCE_DONE = True
        pull_all(cam, "accept-final")
        refresh_logs_from_disk()
        return evaluate_acceptance()

    # survive t+8s and re-read logs
    time.sleep(SURVIVAL_S)
    ok2, out2 = run_step(SHELL, "A2-survive-t8", A2_CMD, timeout=45)
    im8, log2 = parse_recheck(out2)
    IM_ALIVE_T8 = bool(im8["alive"])
    IM_ALIVE_LAST = IM_ALIVE_T8
    save_text("survive-t8-raw.txt", out2)
    ev("accept_imelf_t8", **im8)
    if out2 and log2:
        o2, m2, r2 = split_logs_block(log2)
        d2 = parse_logs_text(o2, m2, r2)
        for k in ("life_on", "auto_on", "mod_on", "core_init", "scan_bad"):
            if d2.get(k):
                LOGS_INFO[k] = True
        if d2.get("raw_ovl"):
            LOGS_INFO["raw_ovl"] = d2["raw_ovl"]
        if d2.get("raw_mod"):
            LOGS_INFO["raw_mod"] = d2["raw_mod"]
    log("  [accept] im.elf t8: alive=%s state=%s threads=%s"
        % (im8["alive"], im8["proc_state"] or im8["stat_state"], im8["threads"]))
    pull_all(cam, "accept-t8")
    refresh_logs_from_disk()
    if not out2:
        CHANNEL_DEAD = True

    # grace window only if overlay evidence has not shown up yet
    if not CHANNEL_DEAD and not LOGS_INFO.get("ovl_active"):
        grace_end = time.monotonic() + OVL_GRACE_S
        n = 0
        while time.monotonic() < grace_end and not CHANNEL_DEAD:
            n += 1
            time.sleep(OVL_POLL_S)
            okp, outp = run_step(SHELL, "A3-ovl-poll-%02d" % n, A2_CMD, timeout=45)
            if not outp:
                CHANNEL_DEAD = True
                break
            imP, _lp = parse_recheck(outp)
            IM_ALIVE_LAST = bool(imP["alive"])
            save_text("ovl-poll-%02d-raw.txt" % n, outp)
            ev("ovl_poll", n=n, alive=imP["alive"],
               has_life=has_life_on(outp),
               has_auto_on=bool(re.search(r"(?m)^auto_on\b", outp)),
               has_mod_on=bool(re.search(r"(?m)^mod_on\b", outp)))
            log("  [ovl-poll %02d] alive=%s life=%s auto_on=%s mod_on=%s"
                % (n, imP["alive"],
                   has_life_on(outp),
                   bool(re.search(r"(?m)^auto_on\b", outp)),
                   bool(re.search(r"(?m)^mod_on\b", outp))))
            if has_life_on(outp):
                LOGS_INFO["life_on"] = True
                LOGS_INFO["ovl_active"] = True
            if re.search(r"(?m)^auto_on\b", outp):
                LOGS_INFO["auto_on"] = True
            if re.search(r"(?m)^mod_on\b", outp):
                LOGS_INFO["mod_on"] = True
            pull_file(cam, "/tmp_bt/mods/ovl_state.log", "ovl_state.log")
            pull_file(cam, "/tmp_bt/mods/mod_loader.log", "mod_loader.log")
            pull_file(cam, "/tmp_bt/mlv2/reload.result", "reload.result")
            refresh_logs_from_disk()
            if LOGS_INFO.get("ovl_active"):
                break
        ev("ovl_grace_done", polls=n, ovl_active=bool(LOGS_INFO.get("ovl_active")),
           alive_last=IM_ALIVE_LAST)

    # final independent check if channel still alive
    if not CHANNEL_DEAD:
        okc, outc = run_step(SHELL, "A9-final-check",
                             "/tmp_bt/mlv2_guard check /tmp_bt/mlv2.req; echo CHECK_RC=$?",
                             timeout=30)
        if outc:
            stf = judge_state(outc)
            save_text("A9-final-check-raw.txt", outc)
            if stf.get("state_hooks"):
                STATE_INFO = stf
                ev("final_check_state", **stf, raw=outc.strip()[-300:])
                log("  [accept] final STATE hooks=%s shim=%s"
                    % (stf["state_hooks"], stf["shim"]))
        else:
            CHANNEL_DEAD = True

    pull_all(cam, "accept-final")
    refresh_logs_from_disk()
    verify_rb_file()
    verify_maps_file()
    ACCEPTANCE_DONE = True
    write_phase("A-acceptance-done")
    return evaluate_acceptance()


# ---------------------------------------------------------------- failure evidence


def gather_failure_evidence(cam, reason: str):
    """Failure branch: pull install log + req header + guard check original text."""
    global CHANNEL_DEAD
    ev("failure_branch", reason=reason, install_used=INSTALL_USED,
       channel_dead=CHANNEL_DEAD, no_retry=True)
    attempts = []
    if not CHANNEL_DEAD and SHELL is not None:
        for tag, cmd in (
            ("FAIL-req-header",
             "busybox xxd -l 64 /tmp_bt/mlv2.req 2>&1; echo XXD_RC=$?;"
             " busybox wc -c /tmp_bt/mlv2.req 2>&1;"
             " busybox sha256sum /tmp_bt/mlv2.req 2>&1"),
            ("FAIL-guard-check",
             "/tmp_bt/mlv2_guard check /tmp_bt/mlv2.req; echo CHECK_RC=$?"),
            ("FAIL-imelf-status",
             "IMPID=$(busybox pidof im.elf); echo PID_LIST=$IMPID;"
             " busybox cat /proc/162/stat;"
             " busybox grep -E 'State|Threads' /proc/162/status"),
        ):
            try:
                ok, out = run_step(SHELL, tag, cmd, timeout=30)
                attempts.append({"step": tag, "ok": bool(out), "rc_body": out[-300:]})
                if not out:
                    CHANNEL_DEAD = True
                    break
            except Exception as exc:
                attempts.append({"step": tag, "error": repr(exc)[:180]})
                CHANNEL_DEAD = True
                break
    # pull files regardless; if channel is disabled these fail immediately and are recorded
    tries = [
        ("/tmp/jiritsu/mlv2_install.log", "flash-mlv2_install.log"),
        ("/tmp/jiritsu/mlv2_install.stderr", "flash-mlv2_install.stderr"),
        ("/tmp_bt/mlv2_install.log", "mlv2_install.log"),
        ("/tmp_bt/mlv2_install.stderr", "mlv2_install.stderr"),
        ("/tmp_bt/maps_post.txt", "maps_post.txt"),
    ]
    for remote, name in tries:
        rec = pull_file(cam, remote, name)
        attempts.append({"pull": name, **({} if "bytes" in rec else {"missing": rec.get("missing")})})
    parts = [
        "FAILURE EVIDENCE BUNDLE (ovl24-first-deploy)", "time=" + ts(), "reason=" + reason,
        "install_used=%d (cap=1; NO retry)" % INSTALL_USED,
        "StopSenser sent: NO", "channel_dead=%s" % CHANNEL_DEAD,
        "", "== install command ==", INSTALL_CMD6,
        "", "== install output returned to host ==",
        (INSTALL_RAW_OUT if INSTALL_RAW_OUT else "(/no return/empty: see step-I1-install.txt)"),
        "", "== F4b req header (pre-install camera original) ==", REQ_HEADER_RAW,
        "", "== F5 guard check baseline (pre-install camera original) ==",
        PRE_INSTALL_CHECK_RAW,
        "", "== step files ==",
        "I1-install.txt / I1-install-log.txt / I1-install-stderr.txt / I1-postcheck-raw.txt",
        "step-F4b-req-header.txt / step-F5-check-smoke.txt",
        "", "== failure-branch step attempts ==", json.dumps(attempts, indent=1, ensure_ascii=False),
        "", "== post-fail bounded read-only flash pull ==",
        json.dumps(POST_FAIL_PULL_INFO, indent=1, ensure_ascii=False),
    ]
    save_text("FAIL-evidence-bundle.txt", "\n".join(parts) + "\n")
    ev("failure_evidence_attempts", attempts=attempts)


# ---------------------------------------------------------------- finish


def finish6(cam, exit_code: int, note: str = "", preserve_scene: bool = False):
    """Pull evidence; optionally remove logs/umount/cleanup; never alters /tmp/images pack."""
    global CLEANUP_INFO, CHANNEL_DEAD
    log("")
    log("== finish6 (exit_code=%d %s preserve_scene=%s) ==" % (exit_code, note, preserve_scene))
    ev("finish", exit_code=exit_code, note=note, phases_done=list(PHASES),
       install_used=INSTALL_USED, path_kind=PATH_KIND, path_taken=PATH_TAKEN,
       preserve_scene=preserve_scene, pack=PACK_INFO)

    # 1) all evidence first (read-only)
    pulls = pull_all(cam, "fin")
    refresh_logs_from_disk()
    if os.path.isfile(os.path.join(CAMFILES, "r3_rb_post.bin")):
        verify_rb_file()
    if os.path.isfile(os.path.join(CAMFILES, "maps_post.txt")):
        verify_maps_file()
    if ACCEPTANCE_DONE:
        evaluate_acceptance()
        exit_code = 0 if (LIGHTUP or {}).get("verdict") == "success" else 3

    # 2) remove the two persistent flash logs after they have been pulled (unless preserving scene)
    if SHELL is not None and not CHANNEL_DEAD and not preserve_scene:
        try:
            ok, out = run_step(
                SHELL, "FIN-remove-flash-logs",
                "busybox rm -f /tmp/jiritsu/mlv2_install.log /tmp/jiritsu/mlv2_install.stderr;"
                " echo RM_RC=$?; busybox ls -la /tmp/jiritsu/ 2>&1",
                timeout=30)
            CLEANUP_INFO["flash_logs_rm"] = {"ok": bool(ok), "raw": out[-600:]}
        except Exception as exc:
            CLEANUP_INFO["flash_logs_rm"] = {"error": repr(exc)[:200]}
    else:
        CLEANUP_INFO["flash_logs_rm"] = {"skipped": True, "channel_dead": CHANNEL_DEAD,
                                         "shell": SHELL is not None,
                                         "preserve_scene": preserve_scene}

    # 3) umount /tmp_bt (root shell must still be alive; before cleanup kills daemon)
    if SHELL is not None and not CHANNEL_DEAD and not preserve_scene:
        try:
            ok, out = run_step(
                SHELL, "FIN-umount-tmpbt",
                "cd /; busybox umount /tmp_bt 2>&1; echo UMOUNT_RC=$?;"
                " busybox grep ' /tmp_bt ' /proc/mounts 2>&1 || echo TMP_BT_NOT_MOUNTED",
                timeout=30)
            unmounted = ("TMP_BT_NOT_MOUNTED" in out and "UMOUNT_RC=0" in out)
            if not unmounted:
                ok2, out2 = run_step(
                    SHELL, "FIN-umount-tmpbt-retry",
                    "cd /; busybox umount -l /tmp_bt 2>&1; echo UMOUNT_LAZY_RC=$?;"
                    " busybox grep ' /tmp_bt ' /proc/mounts 2>&1 || echo TMP_BT_NOT_MOUNTED",
                    timeout=30)
                out = out + "\n--- lazy retry ---\n" + out2
                unmounted = ("TMP_BT_NOT_MOUNTED" in out2
                             and ("UMOUNT_LAZY_RC=0" in out2 or "UMOUNT_LAZY_RC=" in out2))
            CLEANUP_INFO["umount_tmpbt"] = {"ok": bool(unmounted), "raw": out[-800:]}
            ev("umount_tmpbt", ok=bool(unmounted), raw=out[-500:])
        except Exception as exc:
            CLEANUP_INFO["umount_tmpbt"] = {"error": repr(exc)[:200]}
            ev("umount_tmpbt", error=repr(exc)[:200])
    else:
        CLEANUP_INFO["umount_tmpbt"] = {"skipped": True, "channel_dead": CHANNEL_DEAD,
                                        "shell": SHELL is not None,
                                        "preserve_scene": preserve_scene}
        ev("umount_tmpbt", skipped=True, channel_dead=CHANNEL_DEAD, preserve_scene=preserve_scene)

    # 4) cleanup loader / RAM workspace / Jiritsu mount (allowed to lose response)
    if not CHANNEL_DEAD and SHELL is not None and not preserve_scene:
        try:
            jt.cmd_cleanup(cam, types.SimpleNamespace(enable_write=True, timeout=6.0), log)
            CLEANUP_INFO["cmd_cleanup"] = {"called": True}
            ev("cleanup", ok=True)
        except Exception as exc:
            CLEANUP_INFO["cmd_cleanup"] = {"called": True, "error": repr(exc)[:200]}
            ev("cleanup", ok=False, error=repr(exc)[:200])
            log("  cleanup EXCEPTION %r" % (exc,))
    else:
        CLEANUP_INFO["cmd_cleanup"] = {"skipped": True, "channel_dead": CHANNEL_DEAD,
                                       "shell": SHELL is not None,
                                       "preserve_scene": preserve_scene}
        ev("cleanup", skipped=True, channel_dead=CHANNEL_DEAD, preserve_scene=preserve_scene)

    if SHELL is not None and not preserve_scene:
        try:
            st2, _ = jt.jcmd(cam, jt.J_CMD_MOUNT, b"\x00\x01", log)
            CLEANUP_INFO["unmount_jiritsu_status"] = "0x%08X" % st2
            ev("unmount_retry", status="0x%08X" % st2)
            log("  unmount jiritsu retry -> 0x%08X" % st2)
        except Exception as exc:
            CLEANUP_INFO["unmount_jiritsu_status"] = {"error": repr(exc)[:200]}
            ev("unmount_retry", error=repr(exc)[:200])
    else:
        CLEANUP_INFO["unmount_jiritsu_status"] = ("skipped (preserve_scene)" if preserve_scene
                                                  else "skipped (no root bringup)")
        ev("unmount_retry", skipped=True, preserve_scene=preserve_scene)

    try:
        if os.path.isfile(jt.STATE_FILE):
            os.remove(jt.STATE_FILE)
            ev("state_removed", path=jt.STATE_FILE)
        else:
            ev("state_removed", path=jt.STATE_FILE, note="absent")
    except Exception as exc:
        ev("state_removed", error=repr(exc)[:200])

    save_text("cleanup-summary.json", json.dumps(CLEANUP_INFO, indent=1, ensure_ascii=False))
    ev("session_end", camera_state="0x0336 (service mode; StopSenser NOT sent)",
       install=INSTALL_INFO, freeze_point=FREEZE_POINT, lightup=LIGHTUP, pack=PACK_INFO,
       path_kind=PATH_KIND, path_taken=PATH_TAKEN, preserve_scene=preserve_scene)
    write_phase("P10-finished", install=(INSTALL_INFO or {}).get("verdict"),
                lightup=(LIGHTUP or {}).get("verdict"), pack=PACK_INFO.get("state"))
    return exit_code


# ---------------------------------------------------------------- main inner flow


def run_inner(cam) -> int:
    global SHELL, RAM, STATE_INFO, LIGHTUP, PATH_TAKEN, REQ_HEADER_RAW
    global PRE_INSTALL_CHECK_RAW, INSTALL_USED, INSTALL_INFO, CHANNEL_DEAD

    # -- P1 版本锁两读 + mount + root --
    write_phase("P1-version-lock")
    v1 = jt._read_version(cam, log, "ovl24 #1")
    v2 = jt._read_version(cam, log, "ovl24 #2")
    if v1 != jt.EXPECTED_VERSION or v2 != jt.EXPECTED_VERSION or v1 != v2:
        raise SystemExit("version lock FAIL %r/%r != %r"
                         % (v1, v2, jt.EXPECTED_VERSION))
    ev("version_lock", ok=True, version=v1.decode("latin1"))
    jt.require_mount(cam, log)
    ev("mount_ok")
    NS = types.SimpleNamespace(enable_write=True, i_understand_code_exec=True,
                               force=True, timeout=30.0, script=None,
                               outdir=None, pull=None, max_pull=1 << 20,
                               keep_going=False)
    RAM = jt._ensure_root(cam, NS, log)
    SHELL = jt.RootShell(cam, RAM, log)
    ev("bringup_root", ok=True, ram=RAM, force=True)
    log("  ROOT ready ram=%s" % RAM)

    # -- P2 precheck inventory (cold baseline context; full flow still runs) --
    write_phase("P2-precheck")
    ok, out = run_step(SHELL, "PRECHECK-inventory", PRE_CMD, timeout=PRE_CMD_TIMEOUT)
    save_text("precheck-inventory-raw.txt", out)
    PRECHECK.update({"old_mount_tmpfs": ("tmpfs" in out and "/tmp_bt" in out),
                     "old_install_log_present": ("No such file" not in section(out, "__INSTLOG__", "__PRE_END__")
                                                 and bool(section(out, "__INSTLOG__", "__PRE_END__").strip()))})
    ev("precheck_inventory", **PRECHECK)
    if not out:
        CHANNEL_DEAD = True
        raise SystemExit("precheck inventory NO-RETURN")

    # -- P2b resource pack read-only precheck (NO write yet) --
    write_phase("P2b-pack-precheck")
    if not pack_precheck(SHELL):
        PATH_TAKEN = (PATH_KIND or "unknown") + "+pack-precheck-stop"
        failure_lightup("pack-precheck-stop",
                        why="pack dir/target/mount precheck failed; no pack write, no install",
                        pack=PACK_INFO,
                        owner_verify="未写 pack、未 install；停止并保持现场；如需清会话请机主拔电池10秒")
        ev("deployment_kept_for_pack_precheck", stop_senser_sent=False,
           cleanup=False, install_used=0, pack=PACK_INFO)
        write_phase("P2b-pack-precheck-stop")
        return finish6(cam, 3, "pack precheck failed; install not sent")

    # -- P3 asset c2.bin sha --
    write_phase("P3-asset")
    ok, out = run_step(SHELL, "F1-asset-sha",
                       "busybox sha256sum /tmp/jiritsu/c2.bin 2>&1", timeout=120)
    ev("asset_sha", sha_pin=r3.PIN_BUNDLE_SHA, match=(r3.PIN_BUNDLE_SHA in out),
       out=out[:200])
    if r3.PIN_BUNDLE_SHA not in out:
        log("  [F1] c2.bin missing/mismatch -> re-upload local ovl24-bundle.bin")
        bpath = BUNDLE_LOCAL
        blob = open(bpath, "rb").read()
        lsha = hashlib.sha256(blob).hexdigest()
        if lsha != r3.PIN_BUNDLE_SHA:
            raise SystemExit("local ovl24-bundle.bin sha mismatch: %s" % lsha)
        if "No such file" not in out:
            try:
                jt.rm_file(cam, "/tmp/jiritsu/c2.bin", log)
            except Exception as exc:
                log("  [F1] rm existing c2.bin failed: %r" % (exc,))
        jt.put_file(cam, "/tmp/jiritsu/c2.bin", blob, log)
        ok, out2 = run_step(SHELL, "F1-asset-sha-reup",
                            "busybox sha256sum /tmp/jiritsu/c2.bin 2>&1", timeout=120)
        ev("asset_reupload", sha_match=(r3.PIN_BUNDLE_SHA in out2), out=out2[:200])
        if r3.PIN_BUNDLE_SHA not in out2:
            raise SystemExit("c2.bin re-upload readback sha mismatch")
    ev("asset_confirmed", sha_match=True)

    # -- P4 rebuild /tmp_bt --
    write_phase("P4-rebuild-tmpbt")
    ok, out = run_step(SHELL, "F2-rebuild-tmpbt", REBUILD_CMD, timeout=60)
    save_text("step-F2-rebuild-tmpbt.txt", "$ %s\n--- rc=%s ---\n%s" % (REBUILD_CMD, "see", out))
    mounted = ("tmpfs" in out and "/tmp_bt" in out and "TMP_BT_NOT_MOUNTED" not in out)
    ev("rebuild_tmpbt", mounted=mounted, out=out.strip()[-300:])
    log("  [F2] /tmp_bt rebuilt mounted=%s" % mounted)
    if not mounted:
        raise SystemExit("rebuild /tmp_bt failed: %r" % out[-200:])

    # -- P5 replay 23 steps --
    write_phase("P5-unpack")
    # jt._run_script creates a FRESH RootShell whose first command has n=1 and
    # therefore does not delete a stale "go" left by our SHELL.  Remove it here,
    # otherwise step 01 could race the daemon while its input/go are being uploaded.
    try:
        jt.rm_file(cam, RAM + "/go", log)
        log("  [replay] removed stale /go before fresh RootShell sequence")
    except jt.JiritsuError as exc:
        if exc.code != 0x10000006:
            raise
    script_ns = types.SimpleNamespace(script=SCRIPT23,
                                      outdir=os.path.join(EV6, "mount-out"),
                                      pull=None, max_pull=2097152,
                                      keep_going=False, timeout=120.0)
    results = jt._run_script(cam, RAM, script_ns, log)
    rcs = [r.get("rc") for r in results]
    ev("replay_steps1_23", ran=len(results), rcs=rcs,
       last_tail=(results[-1].get("out", "")[-300:] if results else ""))
    log("  [replay] %d steps rcs=%s" % (len(results), rcs))
    if len(results) != 23 or any(rc != 0 for rc in rcs):
        raise SystemExit("step1-23 replay incomplete/failed: %d steps rcs=%s"
                         % (len(results), rcs))
    bases_out = results[-1].get("out", "")
    if "BASES_OK=1" not in bases_out:
        raise SystemExit("BASES gate failed after unpack: %r" % bases_out[-120:])
    ev("bases_gate", ok=True, out=bases_out.strip()[-200:])

    # -- P5b four-piece staged readback gate (size + SHA-256 + FNV) --
    # run50: verify all four uploaded files before guard swap and the single install.
    verify_staged_readback(results)

    # -- P6 fixed guard swap --
    write_phase("P6-guard-swap")
    guard_swap(SHELL, cam, prefix="G")

    # -- F4b pre-install req header (failure evidence secured before any freeze) --
    ok, reqh = run_step(SHELL, "F4b-req-header",
                        "busybox xxd -l 64 /tmp_bt/mlv2.req 2>&1; echo XXD_RC=$?;"
                        " busybox wc -c /tmp_bt/mlv2.req 2>&1;"
                        " busybox sha256sum /tmp_bt/mlv2.req 2>&1", timeout=30)
    REQ_HEADER_RAW = reqh
    save_text("req-header-pre.txt", reqh)
    ev("req_header_pre", ok=bool(reqh), sha_ok=("e28a10863bd9a508" in reqh),
       out=reqh.strip()[-400:])

    # -- P7 baseline check (guard stock gate) --
    write_phase("P7-check-baseline")
    ok, out = run_step(SHELL, "F5-check-smoke",
                       "/tmp_bt/mlv2_guard check /tmp_bt/mlv2.req",
                       expect_rc=(0,), timeout=60)
    save_text("F5-check-smoke-raw.txt", out)
    PRE_INSTALL_CHECK_RAW = out
    if not out:
        CHANNEL_DEAD = True
        raise SystemExit("F5 baseline check NO-RETURN/empty")
    st = judge_state(out)
    STATE_INFO = st
    ev("guard_smoke", **st, raw=out.strip()[-300:])
    log("  [F5] baseline STATE hooks=%s shim=%s MLV2_RESULT=%s changed=%s"
        % (st["state_hooks"], st["shim"], st["mlv2_result"], st["changed"]))
    # run50 key stock gate: install is permitted ONLY when F5 reads stock/zero.
    # If a previous v2/shim deployment is still live (or any other non-stock
    # state is seen), stop immediately: NO cleanup, NO umount, NO install retry.
    if not st["is_stock_zero"]:
        PATH_TAKEN = (PATH_KIND or "unknown") + "+f5-stock-gate-stop"
        log("  [F5] STOCK/ZERO REQUIRED -> stop immediately: hooks=%s v1_build=%s shim=%s "
            "MLV2_RESULT=%s changed=%s; "
            "no cleanup; no install retry"
            % (st["state_hooks"], st["v1_build"], st["shim"],
               st["mlv2_result"], st["changed"]))
        gate_lines = [
            "ovl24 F5 stock gate: REFUSED (install not sent)",
            "time=" + ts(),
            "STATE hooks=%s v1_build=%s shim=%s"
            % (st["state_hooks"], st["v1_build"], st["shim"]),
            "MLV2_RESULT=%s changed=%s" % (st["mlv2_result"], st["changed"]),
            "action=stop immediately; NO cleanup; NO umount; NO install",
        ]
        save_text("F5-stock-gate-stop.txt", "\n".join(gate_lines) + "\n")
        ev("f5_stock_gate", ok=False, state_hooks=st["state_hooks"],
           shim=st["shim"], v1_build=st["v1_build"],
           mlv2_result=st["mlv2_result"], changed=st["changed"],
           is_stock_zero=False,
           action="stop_no_cleanup_no_install")
        failure_lightup("f5-not-stock-stop",
                        why="F5 baseline must be stock/zero before install; "
                            "stopped immediately with deployment/state untouched",
                        owner_verify="未执行 install；停止并保持部署态；不自动 MENU/ON")
        ev("deployment_kept_for_f5_gate", stop_senser_sent=False,
           cleanup=False, install_used=INSTALL_USED)
        write_phase("P7-stock-gate-stop")
        return 3
    ev("f5_stock_gate", ok=True, state_hooks=st["state_hooks"],
       shim=st["shim"], v1_build=st["v1_build"],
       mlv2_result=st["mlv2_result"], changed=st["changed"], is_stock_zero=True,
       action="proceed_single_install")

    # -- P7b resource pack placement + camera-side size/SHA-256 readback (only after F5 stock gate) --
    write_phase("P7b-pack-place")
    if not pack_place_and_verify(cam, SHELL):
        rollback_pack_exact(cam, "pack placement/readback failed before install")
        failure_lightup("pack-place-failed",
                        why="resource pack upload or camera-side size/SHA-256 readback failed; install not sent",
                        pack=PACK_INFO,
                        owner_verify="未 install；仅按回退文档精确处理 /tmp/images/a7c2_ui.pack；停止并保持现场")
        ev("deployment_kept_for_pack_place", stop_senser_sent=False,
           cleanup=False, install_used=0, pack=PACK_INFO)
        write_phase("P7b-pack-place-failed")
        return finish6(cam, 3, "pack place/readback failed; install not sent")

    # -- P8 ONE install --
    write_phase("P8-install")
    PATH_TAKEN = (PATH_KIND or "unknown") + "+install"
    save_text("I1-log-switch.txt", "\n".join([
        "ovl24 install observability (set before the single install):",
        "- fixed guard b471c996... has NO runtime logging env/flag in its ELF (13,436 B).",
        "  The pinned binary is immutable; no guard patch or alternate binary is used.",
        "- shell trace switch ON: ( set -x; guard install ... ) 2>> stderr file",
        "- guard stdout (unbuffered) -> /tmp/jiritsu/mlv2_install.log (flash; copied to /tmp_bt)",
        "- guard stderr + xtrace -> /tmp/jiritsu/mlv2_install.stderr (flash; copied to /tmp_bt)",
        "- host python stdout/stderr -> ovl24-console.out / ovl24-console.err (pwsh redirect)",
        "- outer process watchdog: 480s hard kill (background Start-Process + polling).",
    ]) + "\n")
    ev("install_log_switch", on=True, xtrace=True,
       stdout="/tmp/jiritsu/mlv2_install.log",
       stderr="/tmp/jiritsu/mlv2_install.stderr",
       guard_has_runtime_switch=False)

    try:
        # install 前启动 SD 卡看门狗（卡死/拔电池都留现场）
        wd_src = WATCHDOG_LOCAL
        wd = open(wd_src, "rb").read().replace(b"\r\n", b"\n")
        jt.put_file(cam, "/tmp/jiritsu/a7c_sd_watchdog.sh", wd, log, allow_outside_tmp=True)
        ok, out = run_step(SHELL, "WD-start",
            "busybox rm -f /tmp/jiritsu/watchdog.alive;"
            " busybox chmod 700 /tmp/jiritsu/a7c_sd_watchdog.sh;"
            " busybox sh /tmp/jiritsu/a7c_sd_watchdog.sh </dev/null >/tmp/jiritsu/wd-launch.log 2>&1 &"
            " busybox sleep 5;"
            " busybox ls -la /tmp/jiritsu/a7c-watchdog/ 2>&1;"
            " busybox cat /tmp/jiritsu/wd-launch.log 2>&1;"
            " busybox cat /tmp/jiritsu/a7c-watchdog/LAST-KNOWN.txt 2>&1",
            timeout=40)
        save_text("WD-start-raw.txt", out)
        ev("watchdog_started", raw=out.strip()[-400:])
        log("  [WD] watchdog launched; output tail: %s" % out.strip()[-200:])
        verify_watchdog_running(cam)

        preclear_install_logs(SHELL)
        if INSTALL_USED >= 1:
            raise RuntimeError("install cap already reached")
    except BaseException:
        if INSTALL_USED == 0:
            rollback_pack_exact(cam, "pre-install watchdog/preclear gate failed before install")
        raise
    INSTALL_USED = 1
    r3.set_transport("freeze")
    try:
        returned, out, elapsed, err = run_step_install(SHELL)
    finally:
        r3.set_transport("normal")

    if not returned:
        INSTALL_INFO = {"verdict": "host-no-return-owner-battery-cold-restart", "attempt": 1,
                        "host_result": "no-return",
                        "camera_side_result": "unknown",
                        "elapsed_s": round(elapsed, 1),
                        "budget_s": INSTALL_BUDGET_S,
                        "why": "install command did not return within 60s budget; no retry; owner battery cold restart required",
                        "error": err}
        CHANNEL_DEAD = True
        ev("install_result", verdict="host-no-return-owner-battery-cold-restart",
           host_result="no-return", camera_side_result="unknown",
           elapsed_s=round(elapsed, 1), error=err, install_used=1)
        attempt_post_failure_pull(cam)
        # I0 truncated both logs earlier in THIS session; fresh content is authoritative.
        fl = os.path.join(CAMFILES, "flash-mlv2_install.log")
        data = open(fl, "rb").read() if os.path.isfile(fl) else b""
        sha = hashlib.sha256(data).hexdigest() if data else ""
        fresh_success = (b"MLV2_RESULT=0" in data and b"changed=1" in data and bool(sha))
        INSTALL_INFO["fresh_flash_log_sha256"] = sha or None
        INSTALL_INFO["fresh_flash_log_completed_hint"] = bool(fresh_success)
        if fresh_success:
            INSTALL_INFO["camera_side_result"] = (
                "fresh-flash-log-shows-completed-changed1-evidence-only-not-accepted")
            log("  [ovl24] install host no-return; fresh flash-log hint only; STOP, no retry, "
                "owner must pull battery for 10 seconds and cold restart")
        else:
            INSTALL_INFO["camera_side_result"] = "unknown"
            log("  [ovl24] install host no-return; camera-side unknown; STOP, no retry, "
                "owner must pull battery for 10 seconds and cold restart")
        ev("install_result", verdict="host-no-return-owner-battery-cold-restart",
           host_result="no-return", camera_side_result=INSTALL_INFO["camera_side_result"],
           fresh_flash_log_completed_hint=bool(fresh_success),
           flash_log_sha256=sha or None, elapsed_s=round(elapsed, 1),
           error=err, install_used=1)
        gather_failure_evidence(cam, "install no-return within 60s")
        failure_lightup("host-no-return-owner-battery-cold-restart",
                        host_install="no-return (60s budget; no retry)",
                        camera_side_install=INSTALL_INFO["camera_side_result"],
                        fresh_flash_log_completed_hint=bool(fresh_success),
                        why="host no-return; one attempt only; no auto retry; owner battery "
                            "cold restart (10 seconds) required before any further inspection",
                        freeze_point=FREEZE_POINT, pack=PACK_INFO,
                        owner_verify=OWNER_NO_RETURN_NOTE)
        save_text("ovl24-deployed-note.txt", OWNER_NO_RETURN_NOTE + "\n")
        return finish6(cam, 3,
                       "install host no-return; 1 attempt no retry; scene kept; "
                       "owner battery cold restart (10s) required",
                       preserve_scene=True)

    parsed = parse_install_bundle(out)
    INSTALL_INFO = {
        "verdict": parsed["verdict"], "attempt": 1,
        "host_result": "returned", "camera_side_result": parsed["verdict"],
        "elapsed_s": round(elapsed, 1), "budget_s": INSTALL_BUDGET_S,
        "install_rc": parsed["install_rc"], "bases_ok": parsed["bases_ok"],
        "post_check_rc": parsed["post_check_rc"],
        "parsed": {k: v for k, v in parsed["parsed"].items() if k != "raw_tail"},
        "embedded_post_state": parsed["post_state"],
    }
    ev("install_result", verdict=parsed["verdict"], elapsed_s=round(elapsed, 1),
       install_used=1, **{k: v for k, v in INSTALL_INFO.items()
                          if k not in ("verdict", "elapsed_s", "parsed", "embedded_post_state")})
    log("  [install] verdict=%s INSTRC=%s BASES=%s POST_RC=%s MLV2_RESULT=%s changed=%s"
        % (parsed["verdict"], parsed["install_rc"], parsed["bases_ok"],
           parsed["post_check_rc"], parsed["parsed"].get("mlv2_result"),
           parsed["parsed"].get("changed")))
    if parsed["post_state"].get("state_hooks"):
        STATE_INFO = parsed["post_state"]
        log("  [install] embedded post-check STATE hooks=%s shim=%s"
            % (STATE_INFO["state_hooks"], STATE_INFO["shim"]))

    # Immediately issue standalone check in same session
    if not CHANNEL_DEAD:
        okc, outc = run_step(SHELL, "A0-check-now",
                             "/tmp_bt/mlv2_guard check /tmp_bt/mlv2.req; echo CHECK_RC=$?",
                             timeout=30)
        if outc:
            st_now = judge_state(outc)
            save_text("A0-check-now-raw.txt", outc)
            ev("post_install_check_now", **st_now, raw=outc.strip()[-300:])
            log("  [A0] immediate STATE hooks=%s shim=%s MLV2_RESULT=%s changed=%s"
                % (st_now["state_hooks"], st_now["shim"],
                   st_now["mlv2_result"], st_now["changed"]))
            if st_now.get("state_hooks"):
                STATE_INFO = st_now
        else:
            CHANNEL_DEAD = True
            ev("post_install_check_now", ok=False, channel_dead=True)
    else:
        ev("post_install_check_now", skipped=True, channel_dead=True)

    st_final = STATE_INFO or {}
    if st_final.get("is_target"):
        run_acceptance(cam)
        # OVL24 has no AUTO_ON: loaded mod is expected to remain OFF until the owner manually enables it.
        save_text("ovl24-deployed-note.txt",
                  "STATE patched; deployment KEPT: /tmp_bt mounted with mods, flash logs kept, "
                  "no cmd_cleanup; OVL24 expected default OFF (SMOD flags 0x4, no AUTO_ON). "
                  + OWNER_NOTE + " Watchdog remains active.")
        ev("deployed_kept", verdict=(LIGHTUP or {}).get("verdict"),
           note="tmp_bt+mods+pack kept for owner manual OFF-start test", pack=PACK_INFO)
        pull_all(cam, "deployed")
        pull_pack_readback(cam)
        return 0

    gather_failure_evidence(cam, "install returned but STATE not patched (verdict=%s)"
                            % parsed["verdict"])
    failure_lightup("not-lighted" if st_final.get("is_stock") else "unknown-state",
                    why="install returned but STATE not patched; no retry",
                    host_install="returned", camera_side_install=parsed["verdict"],
                    pack=PACK_INFO)
    return finish6(cam, 3, "install returned but STATE not patched; scene kept",
                   preserve_scene=True)


def write_failure_bundle_pre(reason: str):
    save_text("FAIL-evidence-bundle.txt", "\n".join([
        "FAILURE EVIDENCE BUNDLE (ovl24-first-deploy)", "time=" + ts(), "reason=" + reason,
        "install_used=%d" % INSTALL_USED, "StopSenser sent: NO",
        "", "== F4b req header ==", REQ_HEADER_RAW,
        "", "== F5 guard check raw ==", PRE_INSTALL_CHECK_RAW,
    ]) + "\n")


# ---------------------------------------------------------------- top-level


def host_preflight() -> dict:
    rec = {"path": jt.STATE_FILE, "ts": ts()}
    if os.path.isfile(jt.STATE_FILE):
        try:
            content = open(jt.STATE_FILE, "r", encoding="utf-8").read()
            rec["present"] = True
            rec["content"] = content[:400]
            st = json.loads(content)
            rec["fake_ready"] = (st.get("phase") == "ready")
            rec["ram"] = st.get("ram")
            log("  state/root.json FOUND phase=%s ram=%s -> %s"
                % (st.get("phase"), st.get("ram"),
                   "FAKE READY (removing)" if rec["fake_ready"] else "non-ready (removing)"))
        except Exception as exc:
            rec["present"] = True
            rec["parse_error"] = repr(exc)[:160]
            rec["fake_ready"] = None
        os.remove(jt.STATE_FILE)
        rec["removed"] = True
    else:
        rec["present"] = False
        rec["fake_ready"] = False
        rec["removed"] = False
        log("  state/root.json absent — no fake ready")
    ev("state_preready_check", **rec)
    return rec


def local_assets() -> dict:
    rec = {}
    guard = open(r3.GUARD_LOCAL, "rb").read()
    gsha = hashlib.sha256(guard).hexdigest()
    gfnv = "%08x" % fnv1a32(guard)
    rec["guard"] = {"path": r3.GUARD_LOCAL, "bytes": len(guard), "sha256": gsha,
                    "fnv1a32": gfnv,
                    "pinned": (len(guard) == r3.GUARD_SIZE and gsha == r3.GUARD_SHA256
                               and gfnv == PIN_GUARD_FNV)}
    log("  guard local: %d B sha256=%s fnv=%s pinned=%s"
        % (len(guard), gsha, gfnv, rec["guard"]["pinned"]))
    if not rec["guard"]["pinned"]:
        raise SystemExit("LOCAL GUARD NOT PINNED — refuse to start")
    bpath = BUNDLE_LOCAL
    blob = open(bpath, "rb").read() if os.path.isfile(bpath) else b""
    bsha = hashlib.sha256(blob).hexdigest()
    bfnv = "%08x" % fnv1a32(blob)
    bundle_pinned = (len(blob) == PIN_BUNDLE_SIZE and bsha == PIN_BUNDLE_SHA
                     and bfnv == PIN_BUNDLE_FNV)
    rec["bundle"] = {"path": bpath, "bytes": len(blob), "sha256": bsha,
                     "fnv1a32": bfnv,
                     "pinned": bundle_pinned,
                     "size_pinned": len(blob) == PIN_BUNDLE_SIZE}
    log("  bundle local (ovl24-bundle.bin): %d B sha256=%s fnv=%s pinned=%s"
        % (len(blob), bsha, bfnv, rec["bundle"]["pinned"]))
    if not rec["bundle"]["pinned"]:
        raise SystemExit("LOCAL BUNDLE NOT PINNED — refuse to start")
    rec["bundle_segments"] = {}
    for seg_name, seg_off, seg_len, seg_pin, seg_fnv in (
        ("core", 0, PIN_CORE_SIZE, PIN_CORE_SHA, PIN_CORE_FNV),
        ("req", 11032, PIN_REQ_SIZE, PIN_REQ_SHA, PIN_REQ_FNV),
        ("guard", 12200, PIN_GUARD_SIZE, PIN_GUARD_SHA, PIN_GUARD_FNV),
        ("mod", 25636, PIN_MOD_SIZE, PIN_MOD_SHA, PIN_MOD_FNV),
    ):
        sl = blob[seg_off:seg_off + seg_len]
        ssha = hashlib.sha256(sl).hexdigest()
        sfnv = "%08x" % fnv1a32(sl)
        seg_ok = (len(sl) == seg_len and ssha == seg_pin and sfnv == seg_fnv)
        rec["bundle_segments"][seg_name] = {
            "offset": seg_off, "bytes": len(sl), "sha256": ssha,
            "fnv1a32": sfnv,
            "expected_bytes": seg_len, "expected_sha256": seg_pin,
            "expected_fnv1a_32": seg_fnv,
            "pinned": seg_ok,
        }
        log("  bundle segment %-5s off=%d len=%d sha256=%s fnv=%s pinned=%s"
            % (seg_name, seg_off, len(sl), ssha, sfnv, seg_ok))
        if not seg_ok:
            raise SystemExit("LOCAL BUNDLE SEGMENT %s NOT PINNED — refuse to start" % seg_name)
    mod_blob = open(MOD_LOCAL, "rb").read() if os.path.isfile(MOD_LOCAL) else b""
    mod_sha = hashlib.sha256(mod_blob).hexdigest()
    mod_fnv = "%08x" % fnv1a32(mod_blob)
    rec["mod_file"] = {"path": MOD_LOCAL, "bytes": len(mod_blob), "sha256": mod_sha,
                       "fnv1a32": mod_fnv,
                       "pinned": (len(mod_blob) == PIN_MOD_SIZE and mod_sha == PIN_MOD_SHA
                                  and mod_fnv == PIN_MOD_FNV)}
    log("  standalone OVL24 mod local (MenuOverlay.mod): %d B sha256=%s fnv=%s pinned=%s"
        % (len(mod_blob), mod_sha, mod_fnv, rec["mod_file"]["pinned"]))
    if not rec["mod_file"]["pinned"]:
        raise SystemExit("LOCAL OVL24 MOD NOT PINNED — refuse to start")
    pack_blob = open(PACK_LOCAL, "rb").read() if os.path.isfile(PACK_LOCAL) else b""
    pack_sha = hashlib.sha256(pack_blob).hexdigest()
    pack_fnv = "%08x" % fnv1a32(pack_blob)
    rec["pack_file"] = {"path": PACK_LOCAL, "bytes": len(pack_blob), "sha256": pack_sha,
                        "fnv1a32": pack_fnv,
                        "pinned": (len(pack_blob) == PIN_PACK_SIZE and pack_sha == PIN_PACK_SHA
                                   and pack_fnv == PIN_PACK_FNV)}
    log("  OVL24 resource pack local (a7c2_ui.pack): %d B sha256=%s fnv=%s pinned=%s"
        % (len(pack_blob), pack_sha, pack_fnv, rec["pack_file"]["pinned"]))
    if not rec["pack_file"]["pinned"]:
        raise SystemExit("LOCAL OVL24 PACK NOT PINNED — refuse to start")
    wd_blob = open(WATCHDOG_LOCAL, "rb").read() if os.path.isfile(WATCHDOG_LOCAL) else b""
    wd_sha = hashlib.sha256(wd_blob).hexdigest()
    rec["watchdog"] = {"path": WATCHDOG_LOCAL, "bytes": len(wd_blob), "sha256": wd_sha,
                       "pinned": (wd_sha == PIN_WATCHDOG_SHA)}
    log("  watchdog local (a7c_sd_watchdog.sh): %d B sha256=%s pinned=%s"
        % (len(wd_blob), wd_sha, rec["watchdog"]["pinned"]))
    if not rec["watchdog"]["pinned"]:
        raise SystemExit("LOCAL WATCHDOG NOT PINNED — refuse to start")
    s23 = open(SCRIPT23, "rb").read()
    s23_sha = hashlib.sha256(s23).hexdigest()
    rec["script23"] = {"bytes": len(s23), "sha256": s23_sha,
                       "pinned": (s23_sha == PIN_SCRIPT23_SHA)}
    if not rec["script23"]["pinned"]:
        raise SystemExit("LOCAL STAGING SCRIPT23 NOT PINNED — refuse to start")
    rec["install_cmd"] = {"bytes": len(INSTALL_CMD6), "ascii": INSTALL_CMD6.isascii()}
    rec["a1_cmd"] = {"bytes": len(A1_CMD), "ascii": A1_CMD.isascii()}
    rec["a2_cmd"] = {"bytes": len(A2_CMD), "ascii": A2_CMD.isascii()}
    ev("local_assets", **rec)
    return rec


def run(cam) -> int:
    try:
        return run_inner(cam)
    except BaseException as exc:
        code = exc.code if isinstance(exc, SystemExit) and isinstance(exc.code, int) else 2
        log("  RUN-EXCEPTION %s: %s" % (type(exc).__name__, exc))
        ev("run_exception", msg=repr(exc)[:400],
           tb=traceback.format_exc()[-2500:])
        try:
            return finish6(cam, code, "run_exception %s" % type(exc).__name__,
                           preserve_scene=(INSTALL_USED >= 1))
        except Exception as exc2:
            log("  finish6 failed: %r" % (exc2,))
            return code


def main() -> int:
    global INSTALL_INFO, LIGHTUP, CHANNEL_DEAD
    log("== %s %s ==" % (TAG, ts()))
    prepare_evidence_dir()
    log("  flow: direct 0x0D29->0x0336 -> version/mount/root -> rebuild /tmp_bt ->"
        " replay23 -> fixed guard -> baseline check -> ONE install (+embedded check)"
        " -> immediate standalone check -> evidence/acceptance -> pull -> umount /tmp_bt"
        " -> cleanup -> leave 0x0336")
    local_assets()
    host_preflight()

    lock = UsbLock(os.environ.get("A7C_USB_OWNER", "ovl24-fix2-operator"),
                   TAG, deadline_s=480, log=log)
    if not lock.acquire():
        log("ABORT: USB busy")
        ev("abort", msg="USB busy")
        log.save()
        return 3
    rc = 0
    try:
        with direct_service_session(log, wait=30) as (sens, _auth, kind):
            r3.SENSER = sens
            cam = jt.SonySenserCamera(sens)
            rc = run(cam)
    except SystemExit as exc:
        log("ABORT: %s" % exc)
        ev("abort", msg=str(exc), stop_senser_sent=False)
        rc = exc.code if isinstance(exc.code, int) else 4
    except Exception as exc:
        log("ERROR: %s: %s" % (type(exc).__name__, exc))
        ev("error", msg=repr(exc), tb=traceback.format_exc()[-2500:])
        rc = 1
    finally:
        try:
            lock.release()
        except Exception:
            pass
        # ensure stale host ready marker is gone even on an aborted session
        try:
            if os.path.isfile(jt.STATE_FILE):
                os.remove(jt.STATE_FILE)
                ev("state_removed_final", path=jt.STATE_FILE)
        except Exception as exc:
            ev("state_removed_final", error=repr(exc)[:160])
        base = log.save()
        summary = {
            "tag": TAG, "time": ts(), "exit_code": rc,
            "path_kind": PATH_KIND, "path_taken": PATH_TAKEN,
            "precheck": PRECHECK, "install": INSTALL_INFO,
            "install_used": INSTALL_USED, "state": STATE_INFO,
            "post_install_state": STATE_INFO,
            "lightup": LIGHTUP, "freeze_point": FREEZE_POINT,
            "pack": PACK_INFO,
            "install_host_result": (INSTALL_INFO or {}).get("host_result"),
            "install_camera_side_result": (INSTALL_INFO or {}).get("camera_side_result"),
            "phases_done": PHASES, "cleanup": CLEANUP_INFO,
            "stop_senser_sent": False,
            "im_alive_t0": IM_ALIVE_T0, "im_alive_t8": IM_ALIVE_T8,
            "events": EVENTS,
        }
        with open(os.path.join(EV6, "%s-summary.json" % TAG), "w",
                  encoding="utf-8") as fh:
            json.dump(summary, fh, indent=1, ensure_ascii=False)
        log("log: %s.log / .json" % base)
    return rc


if __name__ == "__main__":
    code = main()
    with open(os.path.join(EV6, "%s-exit.txt" % TAG), "w", encoding="utf-8") as fh:
        fh.write("exit=%s path_kind=%s path_taken=%s pack_state=%s lightup=%s install=%s\n"
                 % (code, PATH_KIND, PATH_TAKEN, (PACK_INFO or {}).get("state"),
                    json.dumps(LIGHTUP, ensure_ascii=False),
                    json.dumps(INSTALL_INFO, ensure_ascii=False)))
    raise SystemExit(code)
